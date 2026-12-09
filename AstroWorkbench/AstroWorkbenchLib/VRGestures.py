"""The gestures of the bare hands, read from their joints
(XR_EXT_hand_tracking: VRHands.locateJoints) rather than from the actions
of the runtime, which make a pinch of nearly everything (a fist pinches
too):

    pinch        the thumb and the index tips together, the other fingers
                 not closed: the mask brush (right hand)
    fist         the four fingers closed: take the data (one hand), move,
                 turn and zoom them (both hands; VRNavigation)
    palm         the left hand open, its palm towards the eyes: the panel
                 is shown (VRControls); both palms, held: back to the start
    poke         the right index tip on the panel: its items
                 (VRControls.updatePoke)

A fist and a pinch count once held for HOLD_S (a hand closing or relaxing
by chance does nothing); they end at once when the hand opens. The palms:
their delays are in VRControls.

The joints are in the world (the scale of the room in them): the
distances are measured in the size of the hand (HAND_SIZE_JOINTS), so the
thresholds hold at any zoom. Each gesture goes on past one threshold and off
past another (no flicker on the edge).
"""

import numpy as np

LEFT, RIGHT = 0, 1
# XrHandJointEXT
PALM, WRIST = 0, 1
THUMB_TIP = 5
INDEX_PROXIMAL, INDEX_TIP = 7, 10
MIDDLE_PROXIMAL, MIDDLE_TIP = 12, 15
RING_TIP = 20
LITTLE_PROXIMAL, LITTLE_TIP = 22, 25
FINGER_TIPS = (INDEX_TIP, MIDDLE_TIP, RING_TIP, LITTLE_TIP)
# the size of the hand: the wrist to the knuckle of the middle finger
# (about 9 cm)
HAND_SIZE_JOINTS = (WRIST, MIDDLE_PROXIMAL)

# a finger is closed when its tip is nearer the palm than CLOSED (in sizes
# of the hand; open, about 1.5), open again past OPEN
FINGER_CLOSED = 0.75
FINGER_OPEN = 0.95
# a fist: the four fingers closed (on), three of them open again (off)
# a pinch: the thumb and index tips nearer than PINCH_ON sizes of the hand
# (about 2 cm), apart again past PINCH_OFF
PINCH_ON = 0.22
PINCH_OFF = 0.38
# the palm towards the eyes: the cosine of the angle between the normal of
# the palm and the eyes, on and off
PALM_ON = 0.6
PALM_OFF = 0.3
# how long a gesture is held before it counts (s)
HOLD_S = {"fist": 0.4, "pinch": 0.3}


def palmNormal(points, hand):
    """The normal of the palm (out of it), unit, or None."""
    wrist = points[WRIST]
    across = np.cross(points[INDEX_PROXIMAL] - wrist, points[LITTLE_PROXIMAL] - wrist)
    norm = np.linalg.norm(across)
    if norm < 1e-12:
        return None
    # index to little: the back of the right hand, the palm of the left one
    return across / norm if hand == RIGHT else -across / norm


class HandGestures:
    """The gestures of one hand, frame by frame."""

    def __init__(self, hand):
        self.hand = hand
        self.reset()

    def reset(self):
        self.tracked = False
        self.fist = False
        self.pinch = False
        # the shapes of the hand now, and since when (before HOLD_S)
        self.shape = {"fist": False, "pinch": False}
        self.since = {"fist": None, "pinch": None}
        self.palmFacing = False
        self.closed = [False] * len(FINGER_TIPS)
        self.pinchPoint = None
        self.indexTip = None

    def update(self, points, eyes=None, now=None):
        """points: the 26 joints (world), or None (not tracked); eyes: the
        head (world); now: the time (s), a fist or a pinch counting once
        held HOLD_S (None: at once, the shapes only). The changes: a set of
        "fist", "pinch", "palm"."""
        before = (self.fist, self.pinch, self.palmFacing)
        if points is None:
            self.reset()
            return self.changes(before)
        points = np.asarray(points, dtype=float)
        size = np.linalg.norm(points[HAND_SIZE_JOINTS[1]] - points[HAND_SIZE_JOINTS[0]])
        if size < 1e-9:
            self.reset()
            return self.changes(before)
        self.tracked = True
        palm = points[PALM]
        for index, tip in enumerate(FINGER_TIPS):
            reach = np.linalg.norm(points[tip] - palm) / size
            self.closed[index] = reach < (FINGER_OPEN if self.closed[index] else FINGER_CLOSED)
        closed = sum(self.closed)
        fist = closed >= (3 if self.shape["fist"] else 4)
        apart = np.linalg.norm(points[THUMB_TIP] - points[INDEX_TIP]) / size
        # a fist is no pinch, though the thumb lies on the index
        pinch = not fist and not self.closed[1] and apart < (PINCH_OFF if self.shape["pinch"] else PINCH_ON)
        self.fist = self.held("fist", fist, now)
        self.pinch = self.held("pinch", pinch, now)
        self.pinchPoint = (points[THUMB_TIP] + points[INDEX_TIP]) / 2.0
        self.indexTip = points[INDEX_TIP]
        facing = False
        normal = palmNormal(points, self.hand)
        if eyes is not None and normal is not None and closed <= 1:
            toEyes = np.asarray(eyes, dtype=float) - palm
            distance = np.linalg.norm(toEyes)
            if distance > 1e-9:
                cosine = float(np.dot(normal, toEyes / distance))
                facing = cosine > (PALM_OFF if self.palmFacing else PALM_ON)
        self.palmFacing = facing
        return self.changes(before)

    def held(self, name, shape, now):
        """The gesture on once its shape has lasted HOLD_S (at once
        without a time), off at once."""
        self.shape[name] = shape
        if not shape:
            self.since[name] = None
            return False
        if now is None:
            return True
        if self.since[name] is None:
            self.since[name] = now
        return now - self.since[name] >= HOLD_S[name]

    def changes(self, before):
        now = (self.fist, self.pinch, self.palmFacing)
        return {name for name, old, new in zip(("fist", "pinch", "palm"), before, now) if old != new}
