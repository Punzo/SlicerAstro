"""Music in the headset: an ambient "space" drone while in AstroVR.

The drone is made here, not shipped: a low chord on A (open fifths, a few
detuned oscillators a voice), a few high glints, and band-limited noise like
a far wind, each voice swelling slowly. Every partial and every swell turns a
whole number of times in the loop (LOOP_SECONDS), so the loop has no seam.
It is written once as a WAV file in the cache of the application and played
in a loop with Qt Multimedia (QSoundEffect), fading in and out.

The setting VRSetup.music (default on; the settings and the Session tab of
the panel) turns it on and off, also while in the headset. Without Qt
Multimedia in the application (a 3D Slicer built without it) there is no
music: available() is False.
"""

import os
import wave

import numpy as np
import qt
import slicer

from . import VRSetup

SAMPLE_RATE = 32000
LOOP_SECONDS = 48.0
# the version of the sound: a new name when the synthesis changes
FILE_NAME = "AstroVR-drone-1.wav"
# the volume of the music (0-1) and its fades (ms)
VOLUME = 0.45
FADE_IN_MS = 4000
FADE_OUT_MS = 1500
FADE_STEP_MS = 50
# peak of the sound in the file (0-1)
PEAK = 0.6
# the voices of the chord: (Hz, level)
VOICES = ((55.00, 1.00), (82.41, 0.55), (110.00, 0.45), (164.81, 0.28), (246.94, 0.10), (329.63, 0.06))
# the glints: (Hz, swells in the loop)
GLINTS = ((880.0, 3), (1318.51, 2), (1760.0, 5), (2637.02, 4))


def available():
    """Qt Multimedia is in the application (QSoundEffect wrapped)."""
    return hasattr(qt, "QSoundEffect")


def synthesize(seconds=LOOP_SECONDS, rate=SAMPLE_RATE, seed=7):
    """The drone: float32 samples (frames, 2) within ±PEAK, a loop of
    seconds: built in the spectrum, every partial a whole number of cycles
    in the loop."""
    n = int(round(seconds * rate))
    rng = np.random.default_rng(seed)
    bins = n // 2 + 1
    turn = 2 * np.pi * np.arange(n) / n

    def swell(cycles, offset):
        return 0.5 - 0.5 * np.cos(cycles * turn + offset)

    def tones(partials):
        spectrum = np.zeros(bins, complex)
        for frequency, level in partials:
            k = max(1, round(frequency * seconds))
            spectrum[k] += level * n / 2 * np.exp(1j * rng.uniform(0, 2 * np.pi))
        return np.fft.irfft(spectrum, n)

    out = np.zeros((2, n))
    # the chord: three detuned oscillators a voice and channel (slow beats),
    # with two soft harmonics
    for i, (frequency, level) in enumerate(VOICES):
        envelope = level * (0.55 + 0.45 * swell(1 + i % 3, rng.uniform(0, 2 * np.pi)))
        for channel, side in ((0, -1.0), (1, 1.0)):
            partials = []
            for k in (-1, 0, 1):
                f = frequency * (1 + 0.0022 * (k + 0.35 * side))
                partials += [(f, 1 / 3), (2 * f, 0.22 / 3), (3 * f, 0.08 / 3)]
            out[channel] += envelope * tones(partials)
    # the glints: high, now and then
    for frequency, cycles in GLINTS:
        envelope = 0.035 * swell(cycles, rng.uniform(0, 2 * np.pi)) ** 4
        for channel in (0, 1):
            out[channel] += envelope * tones([(frequency * (1 + 0.0015 * (channel - 0.5)), 1.0)])
    # the wind: noise around 450 Hz
    frequencies = np.fft.rfftfreq(n, 1 / rate)
    band = (np.exp(-0.5 * (np.log(np.maximum(frequencies, 1) / 450.0) / 0.55) ** 2)
            / np.sqrt(np.maximum(frequencies, 20)))
    for channel in (0, 1):
        noise = np.fft.irfft(band * np.exp(1j * rng.uniform(0, 2 * np.pi, bins)), n)
        noise /= np.abs(noise).max()
        out[channel] += 0.12 * noise * (0.35 + 0.65 * swell(2, channel * 1.3)) * (0.6 + 0.4 * swell(3, 0.7))
    out *= PEAK / np.abs(out).max()
    return out.T.astype(np.float32)


def writeWav(path, samples, rate=SAMPLE_RATE):
    data = (np.clip(samples, -1, 1) * 32767).astype("<i2")
    with wave.open(path, "wb") as f:
        f.setnchannels(samples.shape[1])
        f.setsampwidth(2)
        f.setframerate(rate)
        f.writeframes(data.tobytes())


def filePath():
    """The WAV of the drone, made the first time."""
    folder = os.path.join(slicer.app.cachePath, "SlicerAstro")
    path = os.path.join(folder, FILE_NAME)
    if not os.path.isfile(path):
        os.makedirs(folder, exist_ok=True)
        partial = path + ".part"
        writeWav(partial, synthesize())
        os.replace(partial, path)
    return path


class VRMusic:
    """The drone of a session: play() and stop() fade it in and out;
    sync(on) plays or stops it as on asks. A plain Python object (see
    VRSession)."""

    def __init__(self):
        self.effect = None
        self.target = 0.0
        self.fadeTimer = qt.QTimer()
        self.fadeTimer.setInterval(FADE_STEP_MS)
        self.fadeTimer.connect("timeout()", self.fadeStep)
        self.step = 0.0

    def playing(self):
        """Playing or fading in (not fading out)."""
        return self.effect is not None and self.target > 0

    def sync(self, on):
        """Play (on, the setting on) or stop."""
        if on and VRSetup.music():
            self.play()
        else:
            self.stop()

    def play(self):
        if self.playing() or not available():
            return
        if self.effect is None:
            try:
                source = filePath()
            except OSError as error:
                print(f"AstroVR: no music ({error})")
                return
            self.effect = qt.QSoundEffect()
            self.effect.setSource(qt.QUrl.fromLocalFile(source))
            self.effect.setLoopCount(qt.QSoundEffect.Infinite)
            self.effect.setVolume(0.0)
        if not self.effect.isPlaying():
            self.effect.play()
        self.fade(VOLUME, FADE_IN_MS)

    def stop(self):
        if not self.playing():
            return
        self.fade(0.0, FADE_OUT_MS)

    def fade(self, target, ms):
        self.target = target
        steps = max(1, ms // FADE_STEP_MS)
        self.step = abs(target - self.effect.volume) / steps or 1.0
        self.fadeTimer.start()

    def fadeStep(self):
        effect = self.effect
        if effect is None:
            self.fadeTimer.stop()
            return
        volume = effect.volume
        if volume < self.target:
            volume = min(self.target, volume + self.step)
        else:
            volume = max(self.target, volume - self.step)
        effect.setVolume(volume)
        if volume == self.target:
            self.fadeTimer.stop()
            if self.target == 0:
                effect.stop()

    def release(self):
        """Stops at once (the application is closing)."""
        self.fadeTimer.stop()
        self.target = 0.0
        if self.effect is not None:
            self.effect.stop()
            self.effect = None
