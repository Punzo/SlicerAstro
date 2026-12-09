"""The music of AstroVR: a slow theme for a soft solo violin over a harp, a
string pad and a cello, in D major, written for SlicerAstro.

16 bars of 4 beats (THEME, HARMONY): the violin sings a lyrical line, the
harp rocks up and down the chord in eighth notes, the strings hold the
chord and the cello its root. The instruments are synthesized here
(additive synthesis: harmonics shaped by a violin body, the decay of a
plucked string), the hall is a convolution reverb.

Seamless loop: every note is written into the loop modulo its length (a
note that rings past the end goes on at the start), and the reverb is a
circular convolution, so the end of the loop flows into its start.

The theme is shipped: Resources/VR/AstroVRTheme.wav was written by this
script (numpy only, no Qt, no Slicer; the same file every time), and
VRMusic plays it. After a change of the score, write it again:

    python AstroWorkbenchLib/VRScore.py Resources/VR/AstroVRTheme.wav
"""

import wave

import numpy as np

# (the theme has little above 7 kHz)
SAMPLE_RATE = 32000
TEMPO_BPM = 60
BEATS_PER_BAR = 4
PEAK = 0.7

# the chords, one a bar (two chords: half a bar each)
HARMONY = (
    ("G",), ("A",), ("F#m",), ("Bm",),
    ("G",), ("A",), ("D",), ("D",),
    ("Em7",), ("F#m",), ("G",), ("A",),
    ("Bm",), ("G",), ("Em7", "A"), ("D",),
)
CHORDS = {
    "D": ("D", "F#", "A"),
    "Em7": ("E", "G", "B", "D"),
    "F#m": ("F#", "A", "C#"),
    "G": ("G", "B", "D"),
    "A": ("A", "C#", "E"),
    "Bm": ("B", "D", "F#"),
}
# the violin: (note, beats) bar by bar; the last bar ends with the upbeat
# into the first one
THEME = (
    (("B4", 1.5), ("C#5", 0.5), ("D5", 2)),
    (("E5", 1.5), ("F#5", 0.5), ("E5", 1), ("C#5", 1)),
    (("F#5", 3), ("E5", 0.5), ("D5", 0.5)),
    (("D5", 2), ("B4", 1), ("C#5", 1)),
    (("D5", 1.5), ("E5", 0.5), ("G5", 2)),
    (("F#5", 1), ("E5", 1), ("A5", 2)),
    (("F#5", 3), ("E5", 1)),
    (("D5", 4),),
    (("G5", 1.5), ("F#5", 0.5), ("E5", 2)),
    (("A5", 1.5), ("F#5", 0.5), ("C#5", 2)),
    (("B5", 2), ("A5", 1), ("G5", 1)),
    (("A5", 3), ("E5", 1)),
    (("F#5", 1.5), ("G5", 0.5), ("A5", 1), ("B5", 1)),
    (("D6", 2), ("B5", 1), ("G5", 1)),
    (("A5", 1), ("G5", 1), ("F#5", 1), ("E5", 1)),
    (("D5", 3), ("A4", 1)),
)
SEMITONES = {"C": 0, "C#": 1, "D": 2, "D#": 3, "E": 4, "F": 5, "F#": 6, "G": 7, "G#": 8, "A": 9, "A#": 10, "B": 11}


def frequency(note):
    """Hz of a note name with its octave (A4 = 440 Hz)."""
    name, octave = note[:-1], int(note[-1])
    return 440.0 * 2 ** ((SEMITONES[name] - 9) / 12 + octave - 4)


def pitch(name, low):
    """Hz of the pitch class name, at low (Hz) or just above."""
    f = frequency(name + "0")
    while f < low * 0.999:
        f *= 2
    return f


class Loop:
    """A stereo loop the notes are added to, modulo its length."""

    def __init__(self, seconds, rate=SAMPLE_RATE):
        self.rate = rate
        self.n = int(round(seconds * rate))
        self.data = np.zeros((2, self.n))

    def add(self, start, mono, pan=0.0, gain=1.0):
        """mono from start (s); pan -1 (left) to 1 (right)."""
        left, right = np.cos((pan + 1) * np.pi / 4), np.sin((pan + 1) * np.pi / 4)
        at = int(round(start * self.rate)) % self.n
        done = 0
        while done < mono.size:
            count = min(mono.size - done, self.n - at)
            self.data[0, at:at + count] += gain * left * mono[done:done + count]
            self.data[1, at:at + count] += gain * right * mono[done:done + count]
            done += count
            at = 0


def envelope(n, rate, attack, release, hold):
    """Rises in attack (s), holds until hold (s), falls in release (s)."""
    t = np.arange(n) / rate
    rise = np.clip(t / attack, 0, 1)
    rise = 0.5 - 0.5 * np.cos(np.pi * rise)
    fall = np.clip(1 - (t - hold) / release, 0, 1)
    return rise * fall * fall


def vibrato(n, rate, hz, depth, delay, rng):
    """A factor around 1: the vibrato (depth: fraction of the pitch) after
    delay (s), at a rate wandering a little."""
    t = np.arange(n) / rate
    onset = np.clip((t - delay) / 0.4, 0, 1)
    wander = 1 + 0.06 * np.sin(2 * np.pi * 0.7 * t + rng.uniform(0, 6.28))
    phase = 2 * np.pi * np.cumsum(hz * wander) / rate + rng.uniform(0, 6.28)
    return 1 + depth * onset * np.sin(phase)


def violinBody(f):
    """The gain of the violin body and of a soft bow at f (Hz): resonances
    near 280 Hz, 460 Hz and 2.5-3 kHz, little above 4 kHz."""
    g = 0.35
    for centre, width, level in ((280, 0.25, 0.8), (460, 0.25, 0.9), (1000, 0.5, 0.35), (2700, 0.35, 0.5)):
        g = g + level * np.exp(-0.5 * (np.log(f / centre) / width) ** 2)
    return g / (1 + (f / 3200.0) ** 4)


def violin(f, seconds, rate, rng, previous=None):
    """A bowed note of seconds (and its release): slides from previous (Hz)
    in 80 ms, swells, then vibrato."""
    release = 0.25
    n = int((seconds + release) * rate)
    t = np.arange(n) / rate
    glide = np.ones(n)
    if previous:
        glide = (previous / f) ** np.clip(1 - t / 0.08, 0, 1)
    fi = f * glide * vibrato(n, rate, 5.4, 0.0045, min(0.25, seconds * 0.3), rng)
    phase = 2 * np.pi * np.cumsum(fi) / rate
    out = np.zeros(n)
    for k in range(1, 24):
        if k * f > 9000:
            break
        out += violinBody(k * fi) / k ** 1.45 * np.sin(k * phase)
    # a swell on the long notes (messa di voce)
    swell = 0.8 + 0.2 * np.sin(np.pi * np.clip(t / max(seconds, 0.3), 0, 1))
    return out * swell * envelope(n, rate, min(0.12, seconds * 0.4), release, seconds)


def harp(f, rate, rng):
    """A plucked note, ringing for about 3 s."""
    n = int(3.2 * rate)
    t = np.arange(n) / rate
    out = np.zeros(n)
    phase = rng.uniform(0, 6.28)
    for k, level in enumerate((1.0, 0.45, 0.25, 0.12, 0.06, 0.03), start=1):
        if k * f > 8000:
            break
        out += level * np.exp(-t * (1.1 + 0.9 * k * f / 400)) * np.sin(2 * np.pi * k * f * t + k * phase)
    attack = np.clip(t / 0.004, 0, 1)
    tail = np.clip((3.2 - t) / 0.3, 0, 1)
    return out * attack * tail


def strings(f, seconds, rate, rng, release=1.2):
    """A soft section note: two players with their own vibrato."""
    n = int((seconds + release) * rate)
    out = np.zeros(n)
    for _ in range(2):
        fi = f * vibrato(n, rate, rng.uniform(4.6, 5.6), 0.0025, 0.3, rng)
        phase = 2 * np.pi * np.cumsum(fi) / rate + rng.uniform(0, 6.28)
        for k in range(1, 12):
            if k * f > 5000:
                break
            out += np.sin(k * phase) / k ** 1.7
    return out * envelope(n, rate, 0.7, release, seconds) / 2


def hall(loop, seconds=2.4, wet=0.32, rng=None):
    """The hall: a circular convolution with decaying noise (both channels
    on their own), darker with time; and a gentle top cut."""
    rng = rng or np.random.default_rng(3)
    rate, n = loop.rate, loop.n
    m = int(seconds * 1.3 * rate)
    t = np.arange(m) / rate
    frequencies = np.fft.rfftfreq(n, 1 / rate)
    top = 1 / (1 + (frequencies / 7000.0) ** 4)
    out = np.empty_like(loop.data)
    for channel in (0, 1):
        ir = rng.standard_normal(m) * np.exp(-6.9 * t / seconds)
        ir[: int(0.02 * rate)] = 0  # the first reflections after 20 ms
        # darker: a one-pole low-pass on the response
        spectrum = np.fft.rfft(ir, n)
        spectrum /= 1 + 1j * frequencies / 3500.0
        spectrum *= wet / np.sqrt(np.sum(np.abs(np.fft.irfft(spectrum, n)) ** 2))
        dry = np.fft.rfft(loop.data[channel])
        out[channel] = np.fft.irfft(dry * (1 + spectrum) * top, n)
    return out


def compose(rate=SAMPLE_RATE, seed=11):
    """The loop: float32 samples (frames, 2) within ±PEAK."""
    rng = np.random.default_rng(seed)
    beat = 60.0 / TEMPO_BPM
    bar = beat * BEATS_PER_BAR
    loop = Loop(len(HARMONY) * bar, rate)

    # the violin
    notes = [(note, beats) for measure in THEME for note, beats in measure]
    time = 0.0
    previous = frequency(notes[-1][0])
    for note, beats in notes:
        f = frequency(note)
        legato = 1.0 if beats < 1 else 0.95
        loop.add(time, violin(f, beats * beat * legato, rate, rng, previous), pan=0.15, gain=0.32)
        previous = f
        time += beats * beat

    for index, chords in enumerate(HARMONY):
        start = index * bar
        length = bar / len(chords)
        for part, chord in enumerate(chords):
            at = start + part * length
            names = CHORDS[chord]
            root = names[0]
            # the cello: the root, low
            loop.add(at, strings(pitch(root, 65.0), length * 0.95, rate, rng, release=0.8), gain=0.30)
            # the strings: the chord around middle C
            for i, name in enumerate(names[:3]):
                loop.add(at, strings(pitch(name, 196.0), length * 0.98, rate, rng),
                         pan=(-0.5, 0.0, 0.5)[i], gain=0.10)
        # the harp: eighth notes up and down the chord (of the bar's
        # first chord, the second one from the middle of the bar)
        for eighth in range(8):
            chord = chords[0] if eighth < 4 or len(chords) == 1 else chords[1]
            names = CHORDS[chord]
            ladder = [pitch(names[0], 110.0), pitch(names[2], 146.8), pitch(names[1], 220.0),
                      pitch(names[0], 293.6), pitch(names[2], 293.6)]
            step = (0, 1, 2, 3, 4, 3, 2, 1)[eighth]
            loop.add(start + eighth * beat / 2, harp(ladder[step], rate, rng),
                     pan=-0.4 + 0.15 * step, gain=0.13 * (1.0 if eighth % 2 == 0 else 0.8))

    out = hall(loop)
    out *= PEAK / np.abs(out).max()
    return out.T.astype(np.float32)


def writeWav(path, samples, rate=SAMPLE_RATE):
    data = (np.clip(samples, -1, 1) * 32767).astype("<i2")
    with wave.open(path, "wb") as f:
        f.setnchannels(samples.shape[1])
        f.setsampwidth(2)
        f.setframerate(rate)
        f.writeframes(data.tobytes())


if __name__ == "__main__":
    import sys

    writeWav(sys.argv[1], compose())
