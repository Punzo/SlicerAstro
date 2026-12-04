"""Virtual reality from a 3D view: the scene of the view in the headset, the
data in the palantir under the Milky Way (VRScene), about 1.2 m across in
the room.

One session at a time (SlicerVirtualReality has one headset view). The 3D
view that starts it is the reference: the headset starts from its camera and
shows what it shows.
"""

import qt
import slicer

from . import VRControls, VRScene, VRSetup

# the size of the palantir in the room (m)
DEFAULT_SIZE_METERS = 1.2
# where the palantir is in the room: its centre in front of the place of
# the user (m) and above the floor (m)
PALANTIR_DISTANCE_M = 1.0
PALANTIR_HEIGHT_M = 1.1
# how often the headset view follows the data shown in its 3D view (ms)
MIRROR_INTERVAL_MS = 300


class VRSession(qt.QObject):

    def __init__(self, parent=None):
        qt.QObject.__init__(self, parent)
        self.scene = VRScene.VRScene()
        self.viewNode = None
        self.bounds = None
        self.sizeMeters = DEFAULT_SIZE_METERS
        self.lastMessage = ""
        self.listeners = []
        self.vrViewNodeID = None
        self.controls = VRControls.VRControls(self)
        self.mirrorTimer = qt.QTimer()
        self.mirrorTimer.setInterval(MIRROR_INTERVAL_MS)
        self.mirrorTimer.connect("timeout()", self.follow)

    # ------------------------------------------------------------------
    def logic(self):
        return slicer.modules.virtualreality.logic() if VRSetup.moduleAvailable() else None

    def isRunning(self):
        logic = self.logic()
        return bool(logic is not None and logic.GetVirtualRealityConnected() and self.scene.installed())

    def addListener(self, callback):
        """callback(running, message) after every start and stop."""
        if callback not in self.listeners:
            self.listeners.append(callback)

    def removeListener(self, callback):
        if callback in self.listeners:
            self.listeners.remove(callback)

    def notify(self):
        for callback in list(self.listeners):
            try:
                callback(self.isRunning(), self.lastMessage)
            except Exception:  # noqa: BLE001 - a closed bar must not stop the others
                import traceback
                traceback.print_exc()

    # ------------------------------------------------------------------
    @staticmethod
    def referenceBounds(viewNode):
        """The bounds of what the 3D view shows (its renderer, before the
        decoration)."""
        layoutManager = slicer.app.layoutManager()
        for index in range(layoutManager.threeDViewCount):
            widget = layoutManager.threeDWidget(index)
            if widget.mrmlViewNode() is viewNode:
                renderer = widget.threeDView().renderWindow().GetRenderers().GetFirstRenderer()
                bounds = [0.0] * 6
                renderer.ComputeVisiblePropBounds(bounds)
                return bounds
        return None

    def magnification(self, bounds):
        """Magnification of SlicerVirtualReality (PhysicalScale = 1000 /
        Magnification, world mm per physical m) for a palantir of
        sizeMeters across."""
        if bounds is None or bounds[0] > bounds[1]:
            return 10.0
        diagonal = sum((bounds[2 * i + 1] - bounds[2 * i]) ** 2 for i in range(3)) ** 0.5
        diameter = max(diagonal * 1.05, 1e-3)
        return 1000.0 * self.sizeMeters / diameter

    def follow(self):
        """While in the headset: the data of the 3D view, the switches of
        the panel."""
        self.mirrorViews()
        if self.controls.installed():
            self.controls.redraw()

    def mirrorViews(self, remove=False):
        """The headset shows what its 3D view shows. The Workbench gives the
        display nodes the IDs of their views (a cube rendered in one 3D view
        only): the headset view is added to the nodes of its 3D view and
        removed from the others (remove: from all of them)."""
        vrID = self.vrViewNodeID
        referenceID = self.viewNode.GetID() if self.viewNode is not None else None
        if not vrID:
            return
        for displayNode in slicer.util.getNodesByClass("vtkMRMLDisplayNode"):
            ids = list(displayNode.GetViewNodeIDs())
            if not ids:
                # shown in all the views, or in none: the same in the headset
                continue
            has = vrID in ids
            wanted = not remove and referenceID in ids
            if wanted and not has:
                displayNode.AddViewNodeID(vrID)
            elif has and not wanted:
                displayNode.RemoveViewNodeID(vrID)

    def place(self, renderWindow):
        """The room in the scene: the palantir sizeMeters across, its centre
        PALANTIR_DISTANCE_M in front of the user and PALANTIR_HEIGHT_M above
        the floor, seen from the direction of the 3D view; the horizon of the
        sky level with the floor.

        VTK: world = (X px + Y py - D pz) scale - T (D the physical view
        direction, Y the physical up), so the physical point (0, H, -d) is
        the centre C when T = (Y H + D d) scale - C."""
        scale = 1000.0 / self.magnification(self.bounds)
        center = self.scene.center()
        up = renderWindow.GetPhysicalViewUp()
        direction = renderWindow.GetPhysicalViewDirection()
        translation = [(up[i] * PALANTIR_HEIGHT_M + direction[i] * PALANTIR_DISTANCE_M) * scale - center[i]
                       for i in range(3)]
        renderWindow.SetPhysicalScale(scale)
        renderWindow.SetPhysicalTranslation(translation)
        self.scene.setUp(up, direction)
        renderer = renderWindow.GetRenderers().GetFirstRenderer()
        if renderer is not None:
            renderer.ResetCameraClippingRange()

    def resetView(self):
        """Back to the start: the palantir in front of the user."""
        if not self.isRunning():
            return
        view = slicer.modules.virtualreality.viewWidget()
        view.updateViewFromReferenceViewCamera()
        self.place(view.renderWindow())

    def start(self, viewNode=None, bounds=None):
        """The headset shows the 3D view: True, or False with the reason in
        lastMessage."""
        result = VRSetup.check()
        if not result["ok"]:
            self.lastMessage = f"{result['message']} {result['hint']}".strip()
            self.notify()
            return False
        logic = self.logic()
        if viewNode is None:
            layoutManager = slicer.app.layoutManager()
            viewNode = layoutManager.threeDWidget(0).mrmlViewNode() if layoutManager.threeDViewCount else None
        self.viewNode = viewNode
        self.bounds = bounds if bounds is not None else self.referenceBounds(viewNode)

        logic.SetVirtualRealityXRBackend(VRSetup.logicBackendId(result["backend"]))
        vrViewNode = logic.GetVirtualRealityViewNode() or logic.AddVirtualRealityViewNode()
        if viewNode is not None:
            vrViewNode.SetAndObserveReferenceViewNode(viewNode)
        vrViewNode.SetMagnification(self.magnification(self.bounds))
        vrViewNode.ClearError()
        self.vrViewNodeID = vrViewNode.GetID()
        self.mirrorViews()

        logic.SetVirtualRealityConnected(True)
        view = slicer.modules.virtualreality.viewWidget()
        renderWindow = view.renderWindow() if view is not None else None
        if vrViewNode.HasError() or renderWindow is None or not renderWindow.GetVRInitialized():
            error = vrViewNode.GetError() if vrViewNode.HasError() else "Connection failed"
            logic.SetVirtualRealityConnected(False)
            self.mirrorViews(remove=True)
            self.lastMessage = f"No connection to the headset ({error}). {VRSetup.hint(result['backend'])}"
            self.notify()
            return False
        logic.SetVirtualRealityActive(True)
        self.scene.install(renderWindow.GetRenderers().GetFirstRenderer(), self.bounds)
        view.updateViewFromReferenceViewCamera()
        self.place(renderWindow)
        self.controls.install(renderWindow)
        self.mirrorTimer.start()
        self.lastMessage = f"In the headset · {result['runtime']}"
        self.notify()
        return True

    def stop(self):
        logic = self.logic()
        self.mirrorTimer.stop()
        self.mirrorViews(remove=True)
        self.controls.remove()
        self.scene.remove()
        if logic is not None and logic.GetVirtualRealityConnected():
            logic.SetVirtualRealityActive(False)
            logic.SetVirtualRealityConnected(False)
        self.lastMessage = ""
        self.notify()

    def toggle(self, viewNode=None, bounds=None):
        if self.isRunning():
            self.stop()
            return False
        return self.start(viewNode, bounds)


_session = None


def session():
    """The session of the application."""
    global _session
    if _session is None:
        _session = VRSession()
    return _session
