"""Music in the headset: the theme of AstroVR while in the headset.

The theme (Resources/VR/AstroVRTheme.wav, written by VRScore: a slow
melody for a soft solo violin over a harp, a string pad and a cello, a
seamless loop of about a minute) is played in a loop with Qt Multimedia
(QSoundEffect), fading in and out.

The setting VRSetup.music (default on; the settings and the Session tab of
the panel) turns it on and off, also while in the headset. Without Qt
Multimedia in the application (a 3D Slicer built without it) there is no
music: available() is False.
"""

import os

import qt

from . import VRSetup

THEME_FILE = os.path.join(os.path.dirname(os.path.dirname(__file__)), "Resources", "VR", "AstroVRTheme.wav")
# the volume of the music (0-1) and its fades (ms)
VOLUME = 0.5
FADE_IN_MS = 4000
FADE_OUT_MS = 2000
FADE_STEP_MS = 50


def available():
    """Qt Multimedia is in the application (QSoundEffect wrapped)."""
    return hasattr(qt, "QSoundEffect")


class VRMusic:
    """The theme of a session: play() and stop() fade it in and out;
    sync(on) plays or stops it as on asks. A plain Python object (see
    VRSession)."""

    def __init__(self):
        self.effect = None
        self.target = 0.0
        self.step = 0.0
        self.fadeTimer = qt.QTimer()
        self.fadeTimer.setInterval(FADE_STEP_MS)
        self.fadeTimer.connect("timeout()", self.fadeStep)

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
            self.effect = qt.QSoundEffect()
            self.effect.setSource(qt.QUrl.fromLocalFile(THEME_FILE))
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
