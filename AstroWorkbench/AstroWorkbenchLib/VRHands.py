"""The hands in the headset: with the controllers put down, a Meta Quest
(or another OpenXR runtime with XR_EXT_hand_interaction) tracks the bare
hands, and the bindings of SlicerVirtualReality make them act as the
controllers:

    pinch (right)    the trigger: the item of the panel under the ray, or
                     the mask brush while held
    pinch (left)     the panel on/off (AstroVR, with the hand gestures on)
    fist             grab; both fists: move, turn and zoom the scene

The buttons of the controllers (A, B, X, Y, the sticks) have no gesture:
their items are on the panel.

While a hand is tracked AstroVR hides the controller model that VTK keeps
at it and draws a ring at it (amber while pinching). The ray of the right
hand, or of the right controller, is drawn in both cases: the pointer of
the panel (amber while pinching or pulling the trigger). The option: Settings > Virtual reality > Hand gestures, and
the panel in the headset (VRSetup.handGestures).
"""

import vtk

from . import VRSetup

LEFT, RIGHT = 0, 1
DEVICES = {LEFT: "LeftController", RIGHT: "RightController"}
# the interaction profile of the hands (XR_EXT_hand_interaction; the
# Microsoft one of Windows Mixed Reality too)
HAND_PROFILE = "hand_interaction"
# the ring at a hand and the ray of the right hand (m)
RING_RADII_M = (0.010, 0.014)
RAY_M = 1.5
COLORS = {"idle": (0.91, 0.92, 0.95), "pinch": (0.95, 0.70, 0.30)}


def device(hand):
    return getattr(vtk.vtkEventDataDevice, DEVICES[hand])


class VRHands:
    """The hands of a session (VRControls)."""

    def __init__(self):
        self.renderWindow = None
        self.renderer = None
        self.rings = {}
        self.ray = None
        self.rayLine = None
        self.pinching = {LEFT: False, RIGHT: False}
        self.hiddenModels = set()

    # ------------------------------------------------------------------
    def install(self, renderWindow):
        self.remove()
        self.renderWindow = renderWindow
        self.renderer = renderWindow.GetRenderers().GetFirstRenderer()
        for hand in (LEFT, RIGHT):
            ring = vtk.vtkDiskSource()
            ring.SetInnerRadius(RING_RADII_M[0])
            ring.SetOuterRadius(RING_RADII_M[1])
            ring.SetCircumferentialResolution(48)
            self.rings[hand] = self.makeActor(ring, f"AstroVRHand{'Left' if hand == LEFT else 'Right'}")
        self.rayLine = vtk.vtkLineSource()
        self.rayLine.SetPoint1(0.0, 0.0, 0.0)
        self.rayLine.SetPoint2(0.0, 0.0, -RAY_M)
        self.ray = self.makeActor(self.rayLine, "AstroVRHandRay")
        self.ray.GetProperty().SetLineWidth(2.0)
        self.ray.GetProperty().SetOpacity(0.7)

    def makeActor(self, source, name):
        mapper = vtk.vtkPolyDataMapper()
        mapper.SetInputConnection(source.GetOutputPort())
        actor = vtk.vtkActor()
        actor.SetMapper(mapper)
        actor.SetPickable(False)
        actor.SetObjectName(name)
        actor.GetProperty().SetLighting(False)
        actor.GetProperty().SetColor(*COLORS["idle"])
        actor.SetVisibility(False)
        self.renderer.AddActor(actor)
        return actor

    def remove(self):
        self.showModels()
        if self.renderer is not None:
            for actor in list(self.rings.values()) + ([self.ray] if self.ray is not None else []):
                self.renderer.RemoveActor(actor)
        self.rings = {}
        self.ray = None
        self.rayLine = None
        self.renderer = None
        self.renderWindow = None
        self.pinching = {LEFT: False, RIGHT: False}

    # ------------------------------------------------------------------
    def profile(self, hand):
        """The interaction profile of a hand ("" if unknown, e.g. SteamVR or
        a VTK without GetInteractionProfileOfHand)."""
        getter = getattr(self.renderWindow, "GetInteractionProfileOfHand", None)
        try:
            return getter(hand) if getter is not None else ""
        except Exception:  # noqa: BLE001
            return ""

    def tracked(self, hand):
        """The bare hand is in use (not a controller) and the gestures on."""
        return self.renderWindow is not None and HAND_PROFILE in self.profile(hand) and VRSetup.handGestures()

    def active(self):
        return self.tracked(LEFT) or self.tracked(RIGHT)

    def pose(self, hand):
        if self.renderWindow is None:
            return None
        matrix = vtk.vtkMatrix4x4()
        if not self.renderWindow.GetDeviceToWorldMatrixForDevice(device(hand), matrix):
            return None
        return matrix

    def setPinching(self, hand, pinching):
        self.pinching[hand] = bool(pinching)

    # ------------------------------------------------------------------
    def update(self, rayLength=None, rayVisible=True):
        """Before each frame: the rings and the ray at the hands, the models
        of the controllers hidden at a tracked hand. rayLength: where the
        ray meets the panel (m), or None; rayVisible: False while the tool
        of the brush points (off the panel)."""
        if self.renderWindow is None or not self.rings:
            return
        for hand in (LEFT, RIGHT):
            tracked = self.tracked(hand)
            self.setModelVisible(hand, not tracked)
            pose = self.pose(hand) if tracked else None
            ring = self.rings[hand]
            ring.SetVisibility(pose is not None)
            if pose is not None:
                ring.SetUserMatrix(pose)
                ring.GetProperty().SetColor(*COLORS["pinch" if self.pinching[hand] else "idle"])
            if hand == RIGHT:
                # the pointer: of the hand or of the controller
                pose = self.pose(hand) if rayVisible else None
                self.ray.SetVisibility(pose is not None)
                if pose is not None:
                    self.ray.SetUserMatrix(pose)
                    length = rayLength if rayLength is not None and 0.0 < rayLength < RAY_M else RAY_M
                    if abs(self.rayLine.GetPoint2()[2] + length) > 1e-6:
                        self.rayLine.SetPoint2(0.0, 0.0, -length)
                    self.ray.GetProperty().SetColor(*COLORS["pinch" if self.pinching[hand] else "idle"])

    def setModelVisible(self, hand, visible):
        """The model of the controller VTK draws at a hand (the Quest
        controller, or a box while no controller was seen)."""
        getter = getattr(self.renderWindow, "GetModelForDevice", None)
        model = getter(device(hand)) if getter is not None else None
        if model is None:
            return
        if visible and hand in self.hiddenModels:
            model.SetVisibility(True)
            self.hiddenModels.discard(hand)
        elif not visible and model.GetVisibility():
            model.SetVisibility(False)
            self.hiddenModels.add(hand)

    def showModels(self):
        if self.renderWindow is not None:
            for hand in list(self.hiddenModels):
                self.setModelVisible(hand, True)
        self.hiddenModels = set()
