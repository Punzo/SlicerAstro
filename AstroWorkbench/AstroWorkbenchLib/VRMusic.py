"""Music in the headset: Holst's "Venus, the Bringer of Peace" while in the
headset.

Gustav Holst, The Planets, Op. 32: II. Venus, the Bringer of Peace, the
full orchestral score rendered with MuseScore 4 by Omega13a (CC BY 4.0, from
Wikimedia Commons). Resources/VR/Holst-Venus-MuseScore.ogg is Venus cut from
the recording of the whole suite (431.5-835.5 s), 1.5 dB quieter, with short
fades at both ends, encoded with Opus. It is played in a loop with Qt Multimedia
(QMediaPlayer, which decodes and plays on its own threads), fading in and
out.

The setting VRSetup.music (default on; the settings and the Session tab of
the panel) turns it on and off, also while in the headset. Without Qt 6
Multimedia in the application (a 3D Slicer built without it) there is no
music: available() is False.
"""

import os

import qt

from . import VRSetup

MUSIC_FILE = os.path.join(os.path.dirname(os.path.dirname(__file__)), "Resources", "VR", "Holst-Venus-MuseScore.ogg")
# the title on the toggle of the panel (Session tab)
TITLE = "Venus, the Bringer of Peace"
CREDIT = ("Gustav Holst, The Planets: Venus, the Bringer of Peace. Rendered with MuseScore 4 by "
          "Omega13a (CC BY 4.0), via Wikimedia Commons; cut from the whole suite, with fades.")
# the volume of the music (0-1) and its fades (ms)
VOLUME = 1.0
FADE_IN_MS = 4000
FADE_OUT_MS = 2000
FADE_STEP_MS = 50


def available():
    """Qt 6 Multimedia is in the application (QMediaPlayer and QAudioOutput
    wrapped; Qt 5 has other classes of these names)."""
    return (hasattr(qt, "QMediaPlayer") and hasattr(qt, "QAudioOutput")
            and int(qt.qVersion().split(".")[0]) >= 6)


class VRMusic:
    """The music of a session: play() and stop() fade it in and out;
    sync(on) plays or stops it as on asks. A plain Python object (see
    VRSession)."""

    def __init__(self):
        self.player = None
        self.output = None
        self.failed = False
        self.target = 0.0
        self.step = 0.0
        self.fadeTimer = qt.QTimer()
        self.fadeTimer.setInterval(FADE_STEP_MS)
        self.fadeTimer.connect("timeout()", self.fadeStep)

    def playing(self):
        """Playing or fading in (not fading out)."""
        return self.player is not None and self.target > 0

    def sync(self, on):
        """Play (on, the setting on) or stop."""
        if on and VRSetup.music():
            self.play()
        else:
            self.stop()

    def play(self):
        if self.playing() or self.failed or not available():
            return
        if self.player is None:
            self.output = qt.QAudioOutput()
            self.output.setVolume(0.0)
            self.player = qt.QMediaPlayer()
            self.player.setAudioOutput(self.output)
            self.player.setLoops(qt.QMediaPlayer.Infinite)
            self.player.setSource(qt.QUrl.fromLocalFile(MUSIC_FILE))
        if self.player.error != qt.QMediaPlayer.NoError:
            # (a missing backend or file: no music, said once)
            print(f"AstroVR: no music ({self.player.errorString})")
            self.failed = True
            self.release()
            return
        if self.player.playbackState != qt.QMediaPlayer.PlayingState:
            self.player.play()
        self.fade(VOLUME, FADE_IN_MS)

    def stop(self):
        if not self.playing():
            return
        self.fade(0.0, FADE_OUT_MS)

    def fade(self, target, ms):
        self.target = target
        steps = max(1, ms // FADE_STEP_MS)
        self.step = abs(target - self.output.volume) / steps or 1.0
        self.fadeTimer.start()

    def fadeStep(self):
        if self.player is None:
            self.fadeTimer.stop()
            return
        volume = self.output.volume
        if volume < self.target:
            volume = min(self.target, volume + self.step)
        else:
            volume = max(self.target, volume - self.step)
        self.output.setVolume(volume)
        if volume == self.target:
            self.fadeTimer.stop()
            if self.target == 0:
                # paused: the next session goes on from here
                self.player.pause()

    def release(self):
        """Stops at once (the application is closing)."""
        self.fadeTimer.stop()
        self.target = 0.0
        if self.player is not None:
            self.player.stop()
            self.player = None
            self.output = None
