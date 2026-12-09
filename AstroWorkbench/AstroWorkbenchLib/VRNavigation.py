"""Moving the data in the headset: the room (the physical space of VTK) and
the scene (the world) are tied by the PhysicalToWorld matrix of the render
window; moving it moves the data, the orb and the panel's world with them,
while the sky stays level with the floor (VRScene.setUp after each change).

    grip (one)       take the data: they follow the hand, turned with it
    grips (both)     move, turn and zoom: the line between the hands
                     carries the data, its length zooms
    right stick      across: turn the data about the vertical through the
                     centre of the orb; along: zoom about that centre

With bare hands a fist is the grip: read from the joints of the hand
(VRGestures, through setGrip), the grip of the runtime ignored for that
hand (deviceGripIgnored); without the joints the grip of the runtime (the
bindings of SlicerVirtualReality).

In place of the ones of VTK and SlicerVirtualReality: the right stick flies
(dolly) there, the grip grabs the selected node (a transform added to the
scene) and A + X together (both fists) do the two-hand gesture of VTK; they
are turned off while AstroVR runs.
"""

import math
import time

import numpy as np
import vtk

LEFT, RIGHT = 0, 1
DEVICES = (vtk.vtkEventDataDevice.LeftController, vtk.vtkEventDataDevice.RightController)
GRIP_EVENTS = ("LeftGripClickEvent", "RightGripClickEvent")
# the right stick: degrees per second and zoom factor per second at full
# deflection; below the dead zone it rests
TURN_DEGREES_PER_S = 90.0
ZOOM_FACTOR_PER_S = 2.0
STICK_DEAD_ZONE = 0.15
# the hands closer than this (m) do not zoom (the ratio would jump)
MIN_HAND_DISTANCE_M = 0.03
# the zoom stays within this factor of the start, either way
ZOOM_RANGE = 200.0
# frames longer than this (s) count as this (a pause of the headset)
MAX_FRAME_S = 0.1
# the two-hand gesture of VTK (interactor events, swallowed)
GESTURE_EVENTS = (
    vtk.vtkCommand.StartPinchEvent, vtk.vtkCommand.PinchEvent, vtk.vtkCommand.EndPinchEvent,
    vtk.vtkCommand.StartRotateEvent, vtk.vtkCommand.RotateEvent, vtk.vtkCommand.EndRotateEvent,
    vtk.vtkCommand.StartPanEvent, vtk.vtkCommand.PanEvent, vtk.vtkCommand.EndPanEvent,
)


def toArray(matrix):
    return np.array([[matrix.GetElement(i, j) for j in range(4)] for i in range(4)])


def toMatrix(array, matrix=None):
    matrix = matrix if matrix is not None else vtk.vtkMatrix4x4()
    for i in range(4):
        for j in range(4):
            matrix.SetElement(i, j, float(array[i, j]))
    return matrix


def rotationBetween(a, b):
    """The smallest rotation (3x3) that takes the direction a to b."""
    a = a / np.linalg.norm(a)
    b = b / np.linalg.norm(b)
    axis = np.cross(a, b)
    s = np.linalg.norm(axis)
    c = float(np.dot(a, b))
    if s < 1e-9:
        if c > 0:
            return np.eye(3)
        # opposite: half a turn about any axis across a
        other = np.array([1.0, 0.0, 0.0]) if abs(a[0]) < 0.9 else np.array([0.0, 1.0, 0.0])
        axis = np.cross(a, other)
        axis /= np.linalg.norm(axis)
        return 2.0 * np.outer(axis, axis) - np.eye(3)
    k = np.array([[0.0, -axis[2], axis[1]], [axis[2], 0.0, -axis[0]], [-axis[1], axis[0], 0.0]]) / s
    return np.eye(3) + s * k + (1.0 - c) * (k @ k)


def similarity(scale, rotation, center, target):
    """The 4x4 that turns and scales about `center`, then puts it at
    `target`: p -> target + scale R (p - center)."""
    t = np.eye(4)
    t[:3, :3] = scale * rotation
    t[:3, 3] = np.asarray(target) - scale * rotation @ np.asarray(center)
    return t


def aboutVertical(degrees):
    """Rotation about the physical up (y)."""
    a = math.radians(degrees)
    return np.array([[math.cos(a), 0.0, math.sin(a)], [0.0, 1.0, 0.0], [-math.sin(a), 0.0, math.cos(a)]])


class VRNavigation:
    """The grips and the right stick of a session (VRControls)."""

    def __init__(self, scene):
        self.scene = scene
        self.renderWindow = None
        self.interactor = None
        self.observers = []
        self.gripped = [False, False]
        self.start = None
        self.stick = (0.0, 0.0)
        self.lastTime = None
        self.startScale = None
        self.enabled = True
        # hand -> True when its grip comes from the gestures (setGrip)
        self.deviceGripIgnored = lambda hand: False

    # ------------------------------------------------------------------
    def install(self, renderWindow, controllerEvent, view=None):
        self.remove()
        self.renderWindow = renderWindow
        self.interactor = renderWindow.GetInteractor()
        self.startScale = renderWindow.GetPhysicalScale()
        if view is not None:
            # not the fly of the stick, not the grab of nodes
            view.setDolly3DEnabled(False)
            view.setGrabObjectsEnabled(False)
        if self.interactor is not None:
            for hand, name in enumerate(GRIP_EVENTS):
                self.observeDevice(controllerEvent(name),
                                   lambda action, hand=hand: self.onGrip(hand, action))
            self.observeDevice(controllerEvent("RightThumbstickEvent"), None, stick=True)
            self.observeDevice(controllerEvent("RightThumbstickTouchEvent"),
                               lambda action: self.onStickTouch(action))
            for event in GESTURE_EVENTS:
                self.swallow(event)
        tag = renderWindow.AddObserver(vtk.vtkCommand.StartEvent, self.onFrame)
        self.observers.append((renderWindow, tag))

    def observeDevice(self, event, onAction, stick=False):
        @vtk.calldata_type(vtk.VTK_OBJECT)
        def callback(caller, eventName, callData=None):
            device = callData.GetAsEventDataDevice3D() if callData is not None else None
            if device is None:
                return
            try:
                if stick:
                    position = device.GetTrackPadPosition()
                    self.stick = (position[0], position[1])
                else:
                    onAction(device.GetAction())
            except Exception:  # noqa: BLE001 - never break the loop of the headset
                import traceback
                traceback.print_exc()
        tag = self.interactor.AddObserver(event, callback)
        self.observers.append((self.interactor, tag))

    def swallow(self, event):
        """Stops the event before the interactor style (a higher priority)."""
        tags = []

        def callback(caller, eventName):
            caller.GetCommand(tags[0]).SetAbortFlag(1)
        tags.append(self.interactor.AddObserver(event, callback, 10.0))
        self.observers.append((self.interactor, tags[0]))

    def remove(self):
        for obj, tag in self.observers:
            obj.RemoveObserver(tag)
        self.observers = []
        self.renderWindow = None
        self.interactor = None
        self.gripped = [False, False]
        self.start = None
        self.stick = (0.0, 0.0)
        self.lastTime = None

    # ------------------------------------------------------------------
    def devicePose(self, hand):
        """The pose of a hand in the room (4x4, m), or None."""
        if self.renderWindow is None:
            return None
        matrix = self.renderWindow.GetDeviceToPhysicalMatrixForDevice(DEVICES[hand])
        return toArray(matrix) if matrix is not None else None

    def physicalToWorld(self):
        matrix = vtk.vtkMatrix4x4()
        self.renderWindow.GetPhysicalToWorldMatrix(matrix)
        return toArray(matrix)

    def setPhysicalToWorld(self, array):
        """The new tie of the room and the scene: the scale kept within
        ZOOM_RANGE of the start, the sky level."""
        scale = float(np.linalg.norm(array[:3, 0]))
        if self.startScale and scale > 0:
            low, high = self.startScale / ZOOM_RANGE, self.startScale * ZOOM_RANGE
            if not low <= scale <= high:
                return False
        self.renderWindow.SetPhysicalToWorldMatrix(toMatrix(array))
        self.scene.setUp(self.renderWindow.GetPhysicalViewUp(), self.renderWindow.GetPhysicalViewDirection())
        renderer = self.renderWindow.GetRenderers().GetFirstRenderer()
        if renderer is not None:
            renderer.ResetCameraClippingRange()
        return True

    def grabbing(self):
        return any(self.gripped)

    # ------------------------------------------------------------------
    def onGrip(self, hand, action):
        """The grip of the runtime (a controller, or a hand without its
        joints)."""
        if self.deviceGripIgnored(hand):
            return
        if action == vtk.vtkEventDataAction.Press:
            self.gripped[hand] = True
        elif action == vtk.vtkEventDataAction.Release:
            self.gripped[hand] = False
        else:
            return
        self.beginGrab()

    def setGrip(self, hand, down):
        """The grip from the gestures (a fist)."""
        if self.gripped[hand] != bool(down):
            self.gripped[hand] = bool(down)
            self.beginGrab()

    def beginGrab(self):
        """The hands down now and the tie at this moment: the grab is
        measured from here (no drift from frame to frame)."""
        self.start = None
        if self.renderWindow is None or not self.enabled:
            return
        hands = [hand for hand in (LEFT, RIGHT) if self.gripped[hand]]
        poses = {hand: self.devicePose(hand) for hand in hands}
        if not hands or any(pose is None for pose in poses.values()):
            return
        self.start = {"hands": hands, "poses": poses, "physicalToWorld": self.physicalToWorld()}

    def grabMotion(self):
        """The motion of the room since the grab began (4x4: start ->
        now), or None."""
        if self.start is None:
            return None
        hands = self.start["hands"]
        poses = {hand: self.devicePose(hand) for hand in hands}
        if any(pose is None for pose in poses.values()):
            return None
        if len(hands) == 1:
            hand = hands[0]
            return poses[hand] @ np.linalg.inv(self.start["poses"][hand])
        left0, right0 = (self.start["poses"][hand][:3, 3] for hand in (LEFT, RIGHT))
        left, right = (poses[hand][:3, 3] for hand in (LEFT, RIGHT))
        before, now = right0 - left0, right - left
        if np.linalg.norm(before) < MIN_HAND_DISTANCE_M or np.linalg.norm(now) < MIN_HAND_DISTANCE_M:
            return None
        scale = np.linalg.norm(now) / np.linalg.norm(before)
        return similarity(scale, rotationBetween(before, now), (left0 + right0) / 2.0, (left + right) / 2.0)

    def onStickTouch(self, action):
        if action in (vtk.vtkEventDataAction.Release, vtk.vtkEventDataAction.Untouch):
            self.stick = (0.0, 0.0)

    def stickMotion(self, seconds):
        """The motion of the room for this frame from the right stick (4x4),
        or None: about the centre of the orb."""
        x, y = self.stick
        x = 0.0 if abs(x) < STICK_DEAD_ZONE else x
        y = 0.0 if abs(y) < STICK_DEAD_ZONE else y
        if x == 0.0 and y == 0.0:
            return None
        worldToPhysical = np.linalg.inv(self.physicalToWorld())
        center = (worldToPhysical @ np.append(self.scene.center(), 1.0))[:3]
        rotation = aboutVertical(x * TURN_DEGREES_PER_S * seconds)
        scale = ZOOM_FACTOR_PER_S ** (y * seconds)
        return similarity(scale, rotation, center, center)

    # ------------------------------------------------------------------
    def onFrame(self, caller=None, event=None):
        """Before each frame of the headset: the grab, else the stick."""
        now = time.monotonic()
        seconds = min(now - self.lastTime, MAX_FRAME_S) if self.lastTime is not None else 0.0
        self.lastTime = now
        if self.renderWindow is None or not self.enabled:
            return
        try:
            if self.grabbing():
                if self.start is None:
                    self.beginGrab()
                motion = self.grabMotion()
                if motion is not None:
                    # world points follow the room's motion: P2W = P2W0 M^-1
                    self.setPhysicalToWorld(self.start["physicalToWorld"] @ np.linalg.inv(motion))
                return
            motion = self.stickMotion(seconds)
            if motion is not None:
                self.setPhysicalToWorld(self.physicalToWorld() @ np.linalg.inv(motion))
        except Exception:  # noqa: BLE001 - never break the loop of the headset
            import traceback
            traceback.print_exc()
