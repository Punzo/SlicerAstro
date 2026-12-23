"""Virtual reality from a 3D view: the scene of the view in the headset, the
data in the orb under the Milky Way (VRScene), about 1.2 m across in
the room.

One session at a time (SlicerVirtualReality has one headset view). The 3D
view that starts it is the reference: the headset starts from its camera and
shows what it shows.

Passthrough (VRSetup.passthrough: the settings and the panel): the room seen
through the cameras of the headset in place of the Milky Way (OpenXR, alpha
blend or XR_FB_passthrough). SlicerVirtualReality makes a new connection to
switch it: the session puts the scene and the panel on the new one, where the
user was.

Music (VRSetup.music: the settings and the panel): Holst's "Venus" while
in the headset (VRMusic).
"""

import os
import sys

import qt
import slicer

from . import VRControls, VRMusic, VRScene, VRSetup

# the size of the orb in the room (m)
DEFAULT_SIZE_METERS = 1.2
# where the orb is in the room: its centre in front of the place of
# the user (m) and above the floor (m)
ORB_DISTANCE_M = 1.0
ORB_HEIGHT_M = 1.1
# how often the headset view follows the data shown in its 3D view (ms)
MIRROR_INTERVAL_MS = 300
# a new connection (passthrough on/off): how often and how long to wait
# for it (ms); after how long the passthrough should run (ms)
RECONNECT_POLL_MS = 100
RECONNECT_TIMEOUT_MS = 8000
PASSTHROUGH_CHECK_MS = 1500
# the masks of the headset built again after a new connection (rebuildMasks):
# after its first frames, hidden for a moment
MASK_REBUILD_MS = 1000
MASK_REBUILD_GAP_MS = 100


# vtkMRMLAbstractViewNode::InteractionNodeReferenceRole
INTERACTION_ROLE = "InteractionNodeRef"

def qtPlatform():
    """The platform of Qt (xcb, wayland, windows, cocoa), or what is known."""
    for getter in (lambda: slicer.app.platformName(), lambda: qt.QGuiApplication.platformName(),
                   lambda: slicer.app.platformName):
        try:
            value = getter()
        except Exception:  # noqa: BLE001 - not wrapped by PythonQt
            continue
        if isinstance(value, str) and value:
            return value
    return os.environ.get("QT_QPA_PLATFORM", "unknown")


def systemLines():
    """The system, for the details of a failure: what matters on each
    platform (where the OpenXR loader looks for the runtime)."""
    platform = VRSetup.system()
    lines = [f"System: {platform} ({sys.platform}), Qt platform {qtPlatform()}"]
    if platform == "linux":
        lines[0] += f", session {os.environ.get('XDG_SESSION_TYPE', 'unknown')}"
    if platform == "macos":
        return lines
    lines.append(f"XR_RUNTIME_JSON: {os.environ.get('XR_RUNTIME_JSON', 'not set')}")
    if platform == "windows":
        registry = [p for p, source in VRSetup.openXRManifestCandidates() if source == "registry"]
        lines.append("Active OpenXR runtime (registry HKLM\\SOFTWARE\\Khronos\\OpenXR\\1, ActiveRuntime): "
                     f"{registry[0] if registry else 'not set'}")
    else:
        sources = [f"{path} ({source}{', found' if os.path.exists(path) else ''})"
                   for path, source in VRSetup.openXRManifestCandidates()]
        lines.append("Where the OpenXR loader looks: " + "; ".join(sources))
    return lines


# what went wrong, in a few words, by the stage of the checks (VRSetup.check)
# the steps of start(): the checks, the connection, the scene
START_STEPS = 3

FAILURE_TEXTS = {
    "module": "Virtual reality is not available on this computer.",
    "runtime": "No virtual reality runtime is running.",
    "connection": "The headset did not answer.",
    "reconnection": "The headset did not reconnect.",
}


class VRSession:
    """The session of the headset. A plain Python object, not a QObject:
    with PythonQt 4.2 a QTimer connected to a method of a Python subclass of
    QObject crashes the application at exit (PythonQt::cleanup sends an event
    to the subclass after Python has finished)."""

    def __init__(self):
        self.scene = VRScene.VRScene()
        self.viewNode = None
        self.bounds = None
        self.sizeMeters = DEFAULT_SIZE_METERS
        self.lastMessage = ""
        # the last failure to start (or to reconnect), None after a start:
        # text, informative, details, viewNodeID (see setFailure)
        self.lastError = None
        self.listeners = []
        self.vrViewNodeID = None
        self.controls = VRControls.VRControls(self)
        self.music = VRMusic.VRMusic()
        # passthrough asked of the connection, running, being switched
        self.passthroughWanted = False
        self.passthroughActive = False
        self.passthroughChecked = False
        self.reconnecting = False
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
        Magnification, world mm per physical m) for an orb of
        sizeMeters across."""
        if bounds is None or bounds[0] > bounds[1]:
            return 10.0
        diagonal = sum((bounds[2 * i + 1] - bounds[2 * i]) ** 2 for i in range(3)) ** 0.5
        diameter = max(diagonal * 1.05, 1e-3)
        return 1000.0 * self.sizeMeters / diameter

    def follow(self):
        """While in the headset: the data of the 3D view, the switches of
        the panel, the passthrough and the music of the settings."""
        self.mirrorViews()
        if self.reconnecting:
            return
        self.music.sync(self.isRunning())
        if self.isRunning() and self.passthroughRequested() != self.passthroughWanted:
            self.switchPassthrough()
            return
        if self.controls.installed():
            self.controls.redraw()
        self.syncRendering()

    def renderedVolumes(self):
        """The astro volumes rendered in the 3D view of the session."""
        if self.viewNode is None:
            return []
        viewID = self.viewNode.GetID()
        volumes = []
        for displayNode in slicer.util.getNodesByClass("vtkMRMLVolumeRenderingDisplayNode"):
            volume = displayNode.GetVolumeNode()
            if volume is not None and volume.IsA("vtkMRMLAstroVolumeNode") \
                    and displayNode.IsDisplayableInView(viewID) and volume not in volumes:
                volumes.append(volume)
        return volumes

    def renderingQuality(self):
        """The quality of the volume rendering, as on the desktop (the 3D
        view of the session; the headset follows it): 0 adaptive, 1
        normal, 2 maximum; None without a view."""
        return self.viewNode.GetVolumeRenderingQuality() if self.viewNode is not None else None

    def setRenderingQuality(self, quality):
        """As the 3D rendering section of the desktop does
        (vtkSlicerAstroVolumeLogic::SetVolumeRenderingQuality: every view of
        the rendered volumes, the headset among them), then the headset in
        step with its 3D view."""
        logic = getattr(slicer.modules, "astrovolume", None)
        logic = logic.logic() if logic is not None else None
        if logic is not None:
            for volume in self.renderedVolumes():
                logic.SetVolumeRenderingQuality(volume, quality)
        if self.viewNode is not None and self.viewNode.GetVolumeRenderingQuality() != quality:
            self.viewNode.SetVolumeRenderingQuality(quality)
        self.syncRendering()

    def syncRendering(self):
        """The headset view renders as its 3D view: the volumes (quality,
        projection, surface smoothing, oversampling; not the frame rate: the
        headset has its own), the markups (the screen scale factor: the size of the
        control points and of the text). (The sample distance of
        Slicer comes from the first view of a volume, the desktop one: with
        different qualities the headset would not get the samples of
        Maximum.)"""
        logic = self.logic()
        vrViewNode = logic.GetVirtualRealityViewNode() if logic is not None else None
        if vrViewNode is None or self.viewNode is None:
            return
        for name in ("VolumeRenderingQuality", "RaycastTechnique", "VolumeRenderingSurfaceSmoothing",
                     "VolumeRenderingOversamplingFactor", "ScreenScaleFactor"):
            value = getattr(self.viewNode, "Get" + name)()
            if getattr(vrViewNode, "Get" + name)() != value:
                getattr(vrViewNode, "Set" + name)(value)

    # ------------------------------------------------------------------
    @staticmethod
    def passthroughRequested():
        """Passthrough on in the settings, with OpenXR (SteamVR has none)."""
        return VRSetup.passthrough() and VRSetup.backend() == "OpenXR"

    def setPassthrough(self, on):
        """The setting (from the panel), then the connection: after the
        event of the headset that asked for it."""
        VRSetup.setPassthrough(on)
        if self.isRunning() and not self.reconnecting:
            qt.QTimer.singleShot(0, self.follow)

    def background(self):
        """What is around the data: "room" (passthrough asked), "sky" or
        "none"."""
        if self.passthroughRequested():
            return "room"
        return "sky" if self.scene.skyVisible else "none"

    def setBackground(self, name):
        if name == "room":
            self.setPassthrough(True)
            return
        self.scene.setSkyVisible(name == "sky")
        if self.passthroughRequested():
            self.setPassthrough(False)

    def backgroundText(self):
        name = self.background()
        # short: the row has three buttons
        if name == "room":
            if not self.isRunning() and not self.reconnecting:
                return "Passthrough"
            if self.reconnecting or not self.passthroughWanted or not self.passthroughChecked:
                return "Passthrough\u2026"
            return "Passthrough" if self.passthroughActive else "No passthrough"
        return "Milky Way" if name == "sky" else "No background"

    @staticmethod
    def renderWindowPassthrough(renderWindow, active=False):
        """The passthrough of a render window: asked (active False) or
        running (True); False for SteamVR."""
        getter = getattr(renderWindow, "IsPassthroughActive" if active else "GetUsePassthrough", None)
        try:
            return bool(getter()) if getter is not None else False
        except Exception:  # noqa: BLE001
            return False

    def checkPassthrough(self):
        """Is the passthrough running? Without it the sky comes back."""
        view = slicer.modules.virtualreality.viewWidget() if self.isRunning() else None
        renderWindow = view.renderWindow() if view is not None else None
        active = bool(self.passthroughWanted and renderWindow is not None
                      and self.renderWindowPassthrough(renderWindow, active=True))
        self.passthroughActive = active
        self.passthroughChecked = True
        self.scene.setPassthrough(active)
        if self.controls.installed():
            self.controls.redraw()

    def switchPassthrough(self):
        """A new connection with the passthrough of the settings: the scene
        and the panel move to it, the user where they were."""
        logic = self.logic()
        view = slicer.modules.virtualreality.viewWidget()
        old = view.renderWindow() if view is not None else None
        vrViewNode = logic.GetVirtualRealityViewNode() if logic is not None else None
        if old is None or vrViewNode is None:
            return
        room = (old.GetPhysicalScale(), list(old.GetPhysicalTranslation()),
                list(old.GetPhysicalViewDirection()), list(old.GetPhysicalViewUp()))
        # SlicerVirtualReality lets the old connection go with its last
        # reference: none may be left here (one OpenXR instance at a time)
        del old, view
        self.reconnecting = True
        self.passthroughWanted = self.passthroughRequested()
        self.passthroughActive = False
        self.passthroughChecked = False
        self.controls.remove()
        self.scene.remove()
        vrViewNode.ClearError()
        vrViewNode.SetPassthrough(self.passthroughWanted)
        self.waitForConnection(room, RECONNECT_TIMEOUT_MS)

    def waitForConnection(self, room, remainingMs):
        logic = self.logic()
        view = slicer.modules.virtualreality.viewWidget()
        vrViewNode = logic.GetVirtualRealityViewNode() if logic is not None else None
        renderWindow = view.renderWindow() if view is not None else None
        ready = (vrViewNode is not None and not vrViewNode.HasError() and renderWindow is not None
                 and renderWindow.GetVRInitialized()
                 and self.renderWindowPassthrough(renderWindow) == self.passthroughWanted)
        if not ready:
            failed = remainingMs <= 0 or vrViewNode is None or vrViewNode.HasError() \
                or not logic.GetVirtualRealityConnected()
            if not failed:
                qt.QTimer.singleShot(RECONNECT_POLL_MS,
                                     lambda: self.waitForConnection(room, remainingMs - RECONNECT_POLL_MS))
                return
            error = vrViewNode.GetError() if vrViewNode is not None and vrViewNode.HasError() else ""
            self.reconnecting = False
            viewNodeID = self.viewNode.GetID() if self.viewNode is not None else None
            self.stop()
            self.lastMessage = f"The headset did not reconnect{': ' + error if error else '.'}"
            self.setFailure("reconnection", VRSetup.check(), error or "No answer in "
                            f"{RECONNECT_TIMEOUT_MS // 1000} s after switching the passthrough.", viewNodeID)
            self.notify()
            return
        self.reconnecting = False
        logic.SetVirtualRealityActive(True)
        self.scene.install(renderWindow.GetRenderers().GetFirstRenderer(), self.bounds)
        scale, translation, direction, up = room
        renderWindow.SetPhysicalScale(scale)
        renderWindow.SetPhysicalTranslation(translation)
        renderWindow.SetPhysicalViewDirection(direction)
        renderWindow.SetPhysicalViewUp(up)
        self.scene.setUp(up, direction)
        # the room at once; the sky back if the passthrough does not run
        self.scene.setPassthrough(self.passthroughWanted)
        self.controls.install(renderWindow)
        if self.passthroughWanted:
            qt.QTimer.singleShot(PASSTHROUGH_CHECK_MS, self.checkPassthrough)
        else:
            self.checkPassthrough()
        qt.QTimer.singleShot(MASK_REBUILD_MS, self.rebuildMasks)
        self.notify()

    def rebuildMasks(self):
        """The masks of the headset drawn anew after a new connection: the
        displayable manager of the new connection draws the labelmap
        surfaces in one eye only until they are built again (as hiding and
        showing the mask does). Only the headset view where the display
        node lists its views; otherwise the 3D display of the mask."""
        vrID = self.vrViewNodeID
        if not self.isRunning() or self.reconnecting or not vrID:
            return
        again = []
        for displayNode in slicer.util.getNodesByClass("vtkMRMLSegmentationDisplayNode"):
            if not displayNode.GetVisibility() or not displayNode.GetVisibility3D() \
                    or not displayNode.IsDisplayableInView(vrID):
                continue
            if vrID in list(displayNode.GetViewNodeIDs()):
                displayNode.RemoveViewNodeID(vrID)
                again.append(lambda node=displayNode: node.AddViewNodeID(vrID))
            else:
                displayNode.SetVisibility3D(False)
                again.append(lambda node=displayNode: node.SetVisibility3D(True))
        if again:
            qt.QTimer.singleShot(MASK_REBUILD_GAP_MS, lambda: [show() for show in again])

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

    def separateInteraction(self, vrViewNode, separate=True):
        """The headset view gets an interaction node of its own, always in
        view transform: placing markups on the desktop (the interaction node
        of the application) leaves the hands and the controllers out, or
        the preview point jumps to them and they take the active point
        (separate False: the one of the application again)."""
        if vrViewNode is None:
            return
        role = INTERACTION_ROLE
        own = vrViewNode.GetNodeReference(role)
        if separate and own is None:
            own = slicer.vtkMRMLInteractionNode()
            own.SetSingletonTag("AstroVR")
            own.SetName("AstroVRInteraction")
            own.SetSaveWithScene(False)
            own = slicer.mrmlScene.AddNode(own)
            own.SetCurrentInteractionMode(slicer.vtkMRMLInteractionNode.ViewTransform)
            vrViewNode.SetInteractionNodeID(own.GetID())
        elif not separate and own is not None:
            vrViewNode.RemoveNodeReferenceIDs(role)
            if own.GetSingletonTag() == "AstroVR":
                slicer.mrmlScene.RemoveNode(own)

    def place(self, renderWindow):
        """The room in the scene: the orb sizeMeters across, its centre
        ORB_DISTANCE_M in front of the user and ORB_HEIGHT_M above
        the floor, seen from the direction of the 3D view; the horizon of the
        sky level with the floor.

        VTK: world = (X px + Y py - D pz) scale - T (D the physical view
        direction, Y the physical up), so the physical point (0, H, -d) is
        the centre C when T = (Y H + D d) scale - C."""
        scale = 1000.0 / self.magnification(self.bounds)
        center = self.scene.center()
        up = renderWindow.GetPhysicalViewUp()
        direction = renderWindow.GetPhysicalViewDirection()
        translation = [(up[i] * ORB_HEIGHT_M + direction[i] * ORB_DISTANCE_M) * scale - center[i]
                       for i in range(3)]
        renderWindow.SetPhysicalScale(scale)
        renderWindow.SetPhysicalTranslation(translation)
        self.scene.setUp(up, direction)
        renderer = renderWindow.GetRenderers().GetFirstRenderer()
        if renderer is not None:
            renderer.ResetCameraClippingRange()

    def resetView(self):
        """Back to the start: the orb in front of the user."""
        if not self.isRunning():
            return
        view = slicer.modules.virtualreality.viewWidget()
        view.updateViewFromReferenceViewCamera()
        self.place(view.renderWindow())

    def start(self, viewNode=None, bounds=None, progress=None):
        """The headset shows the 3D view: True, or False with the reason in
        lastMessage. progress(step, text): before each step (of START_STEPS),
        e.g. for a progress bar: the connection blocks the application; it
        returns False to cancel the start (False, no lastError: what was
        done is undone, the connection too)."""

        def report(step, text):
            return progress is None or progress(step, text) is not False

        def cancel(vrViewNode=None):
            if vrViewNode is not None:
                logic.SetVirtualRealityConnected(False)
                self.mirrorViews(remove=True)
                self.separateInteraction(vrViewNode, False)
            self.lastMessage = "Virtual reality: the start was cancelled."
            self.lastError = None
            self.notify()
            return False

        if not report(0, "Checking the virtual reality runtime…"):
            return cancel()
        result = VRSetup.check()
        if not result["ok"]:
            self.lastMessage = f"{result['message']} {result['hint']}".strip()
            self.setFailure(result.get("stage", "runtime"), result, "", viewNode.GetID() if viewNode else None)
            self.notify()
            return False
        # a runtime that does not answer would block the application in the
        # connection: asked first, in a process of its own (Cancel works)
        if result["backend"] == "OpenXR":
            probe = VRSetup.probeOpenXR(
                waiting=lambda: report(0, f"Asking {result.get('runtime') or 'the OpenXR runtime'} for the headset…"))
            if probe["stage"] == "cancelled":
                return cancel()
            if not probe["ok"]:
                self.lastMessage = (f"{probe['message']} "
                                    f"{VRSetup.hint(result['backend'], 'connection', result)}")
                self.setFailure("connection", dict(result, message=probe["message"]), probe.get("error", ""),
                                viewNode.GetID() if viewNode else None)
                self.notify()
                return False
        logic = self.logic()
        if viewNode is None:
            layoutManager = slicer.app.layoutManager()
            # the first 3D view of the layout (not the view of the session)
            # by name: Slicer has no fixed order for the 3D widgets
            candidates = []
            for index in range(layoutManager.threeDViewCount):
                widget = layoutManager.threeDWidget(index)
                candidate = widget.mrmlViewNode() if widget is not None else None
                if candidate is not None and candidate.IsMappedInLayout():
                    candidates.append(candidate)
            viewNode = min(candidates, key=lambda node: node.GetLayoutName() or "", default=None)
            if viewNode is None and layoutManager.threeDViewCount:
                viewNode = layoutManager.threeDWidget(0).mrmlViewNode()
        self.viewNode = viewNode
        self.bounds = bounds if bounds is not None else self.referenceBounds(viewNode)

        logic.SetVirtualRealityXRBackend(VRSetup.logicBackendId(result["backend"]))
        vrViewNode = logic.GetVirtualRealityViewNode() or logic.AddVirtualRealityViewNode()
        if viewNode is not None:
            vrViewNode.SetAndObserveReferenceViewNode(viewNode)
        vrViewNode.SetMagnification(self.magnification(self.bounds))
        self.syncRendering()
        # passthrough: asked of the connection
        self.passthroughWanted = self.passthroughRequested()
        self.passthroughActive = False
        self.passthroughChecked = False
        vrViewNode.SetPassthrough(self.passthroughWanted)
        vrViewNode.ClearError()
        self.vrViewNodeID = vrViewNode.GetID()
        self.mirrorViews()
        self.separateInteraction(vrViewNode)

        if not report(1, f"Connecting to the headset · {result.get('runtime') or result['backend']}…"):
            return cancel(vrViewNode)
        logic.SetVirtualRealityConnected(True)
        view = slicer.modules.virtualreality.viewWidget()
        renderWindow = view.renderWindow() if view is not None else None
        if vrViewNode.HasError() or renderWindow is None or not renderWindow.GetVRInitialized():
            error = vrViewNode.GetError() if vrViewNode.HasError() else "Connection failed"
            logic.SetVirtualRealityConnected(False)
            self.mirrorViews(remove=True)
            self.separateInteraction(vrViewNode, False)
            self.lastMessage = (f"No connection to the headset ({error}). "
                                f"{VRSetup.hint(result['backend'], 'connection', result)}")
            self.setFailure("connection", result, error, viewNode.GetID() if viewNode is not None else None)
            self.notify()
            return False
        # a Cancel clicked during the connection counts here
        if not report(2, "Preparing the data in the headset…"):
            return cancel(vrViewNode)
        logic.SetVirtualRealityActive(True)
        self.scene.install(renderWindow.GetRenderers().GetFirstRenderer(), self.bounds)
        self.scene.setPassthrough(self.passthroughWanted)
        view.updateViewFromReferenceViewCamera()
        self.place(renderWindow)
        self.controls.install(renderWindow)
        self.mirrorTimer.start()
        if self.passthroughWanted:
            qt.QTimer.singleShot(PASSTHROUGH_CHECK_MS, self.checkPassthrough)
        else:
            self.passthroughChecked = True
        self.lastMessage = f"In the headset · {result['runtime']}"
        self.lastError = None
        self.notify()
        self.music.sync(True)
        report(START_STEPS, "In the headset")
        return True

    def setFailure(self, stage, result, error="", viewNodeID=None):
        """lastError: what went wrong in a few words (text), what to do
        (informative) and everything known (details: the checks, the
        runtime, the error of SlicerVirtualReality, the system), for the
        3D view that tried (viewNodeID)."""
        result = result or {}
        backend = result.get("backend") or VRSetup.backend()
        hint = result.get("hint") or VRSetup.hint(
            backend, "connection" if stage in ("connection", "reconnection") else stage, result)
        lines = [
            f"What happened: {result.get('message') or FAILURE_TEXTS.get(stage, '')}".strip(),
            f"What to do: {hint}",
            "",
            f"Stage of the checks: {stage}",
            f"Backend: {backend} (Settings > Virtual reality)",
            f"Runtime: {result.get('runtime') or 'none found'}",
        ]
        if result.get("manifest"):
            lines.append(f"Runtime manifest: {result['manifest']}")
        if result.get("library"):
            lines.append(f"Runtime library: {result['library']}")
        lines.append(f"Error of SlicerVirtualReality: {error or 'none'}")
        lines += ["", *systemLines()]
        lines += ["", "Settings > Virtual reality > Test the setup checks the runtime and the headset again."]
        self.lastError = {
            "stage": stage,
            "text": FAILURE_TEXTS.get(stage, "Virtual reality could not start."),
            "informative": hint,
            "details": "\n".join(lines),
            "viewNodeID": viewNodeID,
        }

    def stop(self):
        logic = self.logic()
        self.reconnecting = False
        self.mirrorTimer.stop()
        self.music.stop()
        self.mirrorViews(remove=True)
        self.controls.remove()
        self.scene.remove()
        self.separateInteraction(logic.GetVirtualRealityViewNode() if logic is not None else None, False)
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
