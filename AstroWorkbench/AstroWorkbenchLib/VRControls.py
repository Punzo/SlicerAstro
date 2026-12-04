"""The controls in the headset: shortcuts on the buttons of the controllers
and a panel on the left hand.

Buttons (Meta Quest Touch; the bindings of SlicerVirtualReality map the
controls of the other controllers onto the same actions):

    A (right)      volume rendering on/off
    B (right)      masks on/off
    X (left)       markups (measurements) on/off
    Y (left)       back to the start: the orb in front of you
    left stick     channel by channel (left/right; held: on and on)
    menu (left)    the panel on/off
    trigger (right, on the panel)  the item under the ray

The panel floats above the left controller: point at an item with the right
controller (the ray) and pull the trigger. It is a texture drawn with Qt (one
image, redrawn when an item or the pointed item changes) on a plane attached
to the left controller.
"""

import qt
import slicer
import vtk

# the panel in the frame of the left controller (m): x right, y up, z
# towards the user; above the hand, tilted towards the eyes
PANEL_WIDTH_M = 0.16
PANEL_HEIGHT_M = 0.22
PANEL_OFFSET_M = (0.0, 0.05, -0.05)
PANEL_TILT_DEGREES = -30.0
PANEL_PIXELS = (512, 704)
# the left stick: past this, a channel; held, one more every STEP_MS
STICK_THRESHOLD = 0.5
STEP_MS = 150

COLORS = {
    "card": qt.QColor(14, 18, 30, 235),
    "border": qt.QColor(140, 179, 255, 120),
    "text": qt.QColor(230, 233, 242),
    "muted": qt.QColor(150, 158, 178),
    "accent": qt.QColor(110, 168, 255),
    "hover": qt.QColor(110, 168, 255, 60),
    "off": qt.QColor(70, 78, 96),
}


def controllerEvent(name):
    """The event ID of a control (vtkVirtualRealityViewOpenXRInteractorStyle)."""
    return getattr(slicer.vtkVirtualRealityViewOpenXRInteractorStyle, name)


class Item:
    """A row of the panel: a switch (get/set) or an action (run)."""

    def __init__(self, key, label, shortcut="", get=None, set=None, run=None):
        """label: a text, or a function giving it (redrawn when it
        changes)."""
        self.key = key
        self.labelText = label
        self.shortcut = shortcut
        self.get = get
        self.set = set
        self.run = run

    @property
    def label(self):
        if callable(self.labelText):
            try:
                return str(self.labelText())
            except Exception:  # noqa: BLE001 - a node removed meanwhile
                return ""
        return self.labelText

    def isSwitch(self):
        return self.get is not None and self.set is not None

    def state(self):
        try:
            return bool(self.get()) if self.get is not None else None
        except Exception:  # noqa: BLE001 - a node removed meanwhile
            return None

    def activate(self):
        if self.isSwitch():
            self.set(not self.state())
        elif self.run is not None:
            self.run()


# ----------------------------------------------------------------------------
def viewNodeID(session):
    return session.viewNode.GetID() if session.viewNode is not None else None


def displayNodesInView(session, className):
    """The display nodes of a class shown in the 3D view of the session."""
    referenceID = viewNodeID(session)
    nodes = []
    for displayNode in slicer.util.getNodesByClass(className):
        if referenceID is None or displayNode.IsDisplayableInView(referenceID):
            nodes.append(displayNode)
    return nodes


def masksShown(session):
    nodes = displayNodesInView(session, "vtkMRMLSegmentationDisplayNode")
    return any(node.GetVisibility() for node in nodes)


def setMasksShown(session, shown):
    for node in displayNodesInView(session, "vtkMRMLSegmentationDisplayNode"):
        node.SetVisibility(shown)
        if shown:
            node.SetAllSegmentsVisibility(True)


def markupsShown(session):
    nodes = displayNodesInView(session, "vtkMRMLMarkupsDisplayNode")
    return any(node.GetVisibility() for node in nodes)


def setMarkupsShown(session, shown):
    for node in displayNodesInView(session, "vtkMRMLMarkupsDisplayNode"):
        node.SetVisibility(shown)


def renderingShown(session):
    nodes = displayNodesInView(session, "vtkMRMLVolumeRenderingDisplayNode")
    return any(node.GetVisibility() for node in nodes)


def setRenderingShown(session, shown):
    for node in displayNodesInView(session, "vtkMRMLVolumeRenderingDisplayNode"):
        node.SetVisibility(shown)


# ----------------------------------------------------------------------------
class VRControls:
    """The shortcuts and the panel of a session (VRSession)."""

    def __init__(self, session):
        self.session = session
        self.interactor = None
        self.renderer = None
        self.renderWindow = None
        self.observers = []
        self.panel = None
        self.panelImage = vtk.vtkImageData()
        self.texture = None
        self.panelVisible = True
        self.hovered = -1
        self.drawnState = None
        self.renderingControl = None
        self.channelControl = None
        self.stick = 0
        self.stepTimer = qt.QTimer()
        self.stepTimer.setInterval(STEP_MS)
        self.stepTimer.connect("timeout()", self.stepChannel)
        self.items = self.makeItems()

    def makeItems(self):
        session = self.session

        def rendering():
            return self.renderingControl or (lambda: renderingShown(session),
                                             lambda shown: setRenderingShown(session, shown))
        return [
            Item("rendering", "Volume rendering", "A",
                 get=lambda: rendering()[0](), set=lambda shown: rendering()[1](shown)),
            Item("masks", "Masks", "B",
                 get=lambda: masksShown(session), set=lambda shown: setMasksShown(session, shown)),
            Item("markups", "Measurements", "X",
                 get=lambda: markupsShown(session), set=lambda shown: setMarkupsShown(session, shown)),
            Item("channel", self.channelText, "stick",
                 get=lambda: self.channelControl[2]() if self.channelControl else None,
                 set=lambda shown: self.channelControl[3](shown) if self.channelControl else None),
            Item("sky", "Milky Way",
                 get=lambda: session.scene.skyVisible, set=session.scene.setSkyVisible),
            Item("orb", "Orb",
                 get=lambda: session.scene.orbVisible, set=session.scene.setOrbVisible),
            Item("reset", "Back to the start", "Y", run=session.resetView),
            # stopping inside an event of the headset: after the event
            Item("leave", "Leave virtual reality", run=lambda: qt.QTimer.singleShot(0, session.stop)),
        ]

    def item(self, key):
        for item in self.items:
            if item.key == key:
                return item
        return None

    def setRenderingControl(self, get, set):
        """The volume rendering switch of the 3D view (its eye button) in
        place of the plain visibility of the display nodes."""
        self.renderingControl = (get, set) if get is not None and set is not None else None

    def setChannelControl(self, step, text, get, set):
        """The channel map of the Workbench: step(delta) moves it by channels,
        text() says where it is, get/set its plane in the 3D views (and so
        in the headset)."""
        self.channelControl = (step, text, get, set) if step is not None else None

    def channelText(self):
        text = self.channelControl[1]() if self.channelControl else ""
        return f"Channel map · {text}" if text else "Channel map"

    def onStick(self, x):
        """The left stick across: a channel when pushed, more while held."""
        direction = 1 if x > STICK_THRESHOLD else -1 if x < -STICK_THRESHOLD else 0
        if direction == self.stick:
            return
        self.stick = direction
        if direction == 0:
            self.stepTimer.stop()
            return
        self.stepChannel()
        self.stepTimer.start()

    def stepChannel(self):
        if self.stick == 0 or self.channelControl is None:
            self.stepTimer.stop()
            return
        self.channelControl[0](self.stick)
        self.redraw()

    # ------------------------------------------------------------------
    def install(self, renderWindow):
        self.remove()
        self.renderWindow = renderWindow
        self.renderer = renderWindow.GetRenderers().GetFirstRenderer()
        self.interactor = renderWindow.GetInteractor()
        self.panel = self.makePanel()
        self.renderer.AddActor(self.panel)
        self.panel.SetVisibility(self.panelVisible)
        self.redraw(force=True)
        shortcuts = {
            "RightButton1ClickEvent": "rendering",
            "RightButton2ClickEvent": "masks",
            "LeftButton1ClickEvent": "markups",
            "LeftButton2ClickEvent": "reset",
        }
        if self.interactor is not None:
            for eventName, key in shortcuts.items():
                self.observe(eventName, lambda key=key: self.item(key).activate())
            self.observe("LeftMenuClickEvent", self.togglePanel)
            self.observe("RightTriggerClickEvent", self.click)

            @vtk.calldata_type(vtk.VTK_OBJECT)
            def onLeftStick(caller, event, callData):
                device = callData.GetAsEventDataDevice3D() if callData is not None else None
                if device is not None:
                    self.onStick(device.GetTrackPadPosition()[0])
            tag = self.interactor.AddObserver(controllerEvent("LeftThumbstickEvent"), onLeftStick)
            self.observers.append((self.interactor, tag))
        # the panel follows the hand: placed before each frame
        tag = self.renderer.AddObserver(vtk.vtkCommand.StartEvent, self.onStartRender)
        self.observers.append((self.renderer, tag))

    def observe(self, eventName, onPress):
        """onPress() when the control is pressed (not when released)."""
        @vtk.calldata_type(vtk.VTK_OBJECT)
        def callback(caller, event, callData):
            device = callData.GetAsEventDataDevice3D() if callData is not None else None
            if device is not None and device.GetAction() != vtk.vtkEventDataAction.Press:
                return
            try:
                onPress()
            except Exception:  # noqa: BLE001 - never break the loop of the headset
                import traceback
                traceback.print_exc()
            self.redraw()
        tag = self.interactor.AddObserver(controllerEvent(eventName), callback)
        self.observers.append((self.interactor, tag))

    def remove(self):
        self.stepTimer.stop()
        self.stick = 0
        for obj, tag in self.observers:
            obj.RemoveObserver(tag)
        self.observers = []
        if self.renderer is not None and self.panel is not None:
            self.renderer.RemoveActor(self.panel)
        self.panel = None
        self.renderer = None
        self.interactor = None
        self.renderWindow = None
        self.hovered = -1
        self.drawnState = None

    def installed(self):
        return self.panel is not None

    # ------------------------------------------------------------------
    def makePanel(self):
        plane = vtk.vtkPlaneSource()
        plane.SetOrigin(-PANEL_WIDTH_M / 2, 0.0, 0.0)
        plane.SetPoint1(PANEL_WIDTH_M / 2, 0.0, 0.0)
        plane.SetPoint2(-PANEL_WIDTH_M / 2, PANEL_HEIGHT_M, 0.0)
        mapper = vtk.vtkPolyDataMapper()
        mapper.SetInputConnection(plane.GetOutputPort())
        texture = vtk.vtkTexture()
        texture.SetInputData(self.panelImage)
        texture.InterpolateOn()
        texture.SetColorModeToDirectScalars()
        self.texture = texture
        actor = vtk.vtkActor()
        actor.SetMapper(mapper)
        actor.SetTexture(texture)
        actor.SetPickable(False)
        actor.SetObjectName("AstroVRPanel")
        prop = actor.GetProperty()
        prop.SetLighting(False)
        prop.SetOpacity(0.999)  # translucent pass: the alpha of the card
        # where the panel is with respect to the controller (m)
        offset = vtk.vtkTransform()
        offset.Translate(*PANEL_OFFSET_M)
        offset.RotateX(PANEL_TILT_DEGREES)
        self.offset = vtk.vtkMatrix4x4()
        self.offset.DeepCopy(offset.GetMatrix())
        return actor

    def panelMatrix(self):
        """Panel (m) to world, or None when the left controller is not
        tracked."""
        if self.renderWindow is None:
            return None
        deviceToWorld = vtk.vtkMatrix4x4()
        if not self.renderWindow.GetDeviceToWorldMatrixForDevice(vtk.vtkEventDataDevice.LeftController,
                                                                 deviceToWorld):
            return None
        matrix = vtk.vtkMatrix4x4()
        vtk.vtkMatrix4x4.Multiply4x4(deviceToWorld, self.offset, matrix)
        return matrix

    def rayInPanel(self, panelToWorld):
        """Where the ray of the right controller meets the panel: (x, y) in
        the panel (m), or None."""
        deviceToWorld = vtk.vtkMatrix4x4()
        if not self.renderWindow.GetDeviceToWorldMatrixForDevice(vtk.vtkEventDataDevice.RightController,
                                                                 deviceToWorld):
            return None
        worldToPanel = vtk.vtkMatrix4x4()
        vtk.vtkMatrix4x4.Invert(panelToWorld, worldToPanel)
        origin = worldToPanel.MultiplyPoint([deviceToWorld.GetElement(i, 3) for i in range(3)] + [1.0])
        # the ray: -z of the controller
        direction = worldToPanel.MultiplyPoint([-deviceToWorld.GetElement(i, 2) for i in range(3)] + [0.0])
        return intersect(origin, direction)

    def onStartRender(self, caller=None, event=None):
        if self.panel is None:
            return
        matrix = self.panelMatrix() if self.panelVisible else None
        self.panel.SetVisibility(matrix is not None)
        if matrix is None:
            self.setHovered(-1)
            return
        self.panel.SetUserMatrix(matrix)
        point = self.rayInPanel(matrix)
        self.setHovered(self.rowAt(point) if point is not None else -1)

    def setHovered(self, row):
        """The pointed item (-1: none); the panel is redrawn when it
        changes (the switches: redraw(), from the timer of the session)."""
        if row != self.hovered:
            self.hovered = row
            self.redraw()

    def click(self):
        if self.panelVisible and 0 <= self.hovered < len(self.items):
            self.items[self.hovered].activate()

    def togglePanel(self):
        self.panelVisible = not self.panelVisible
        if self.panel is not None:
            self.panel.SetVisibility(self.panelVisible)

    # ------------------------------------------------------------------
    # the layout of the panel (pixels of the image, y down)
    HEADER = 96
    ROW = 64
    MARGIN = 24

    def rowAt(self, point):
        """The item at (x, y) of the panel (m), or -1."""
        x, y = point
        if not (-PANEL_WIDTH_M / 2 <= x <= PANEL_WIDTH_M / 2 and 0.0 <= y <= PANEL_HEIGHT_M):
            return -1
        pixelY = (1.0 - y / PANEL_HEIGHT_M) * PANEL_PIXELS[1]
        row = int((pixelY - self.HEADER) // self.ROW)
        return row if 0 <= row < len(self.items) else -1

    def state(self):
        return (self.hovered, self.panelVisible, tuple((item.state(), item.label) for item in self.items))

    def redraw(self, force=False):
        state = self.state()
        if not force and state == self.drawnState:
            return
        self.drawnState = state
        image = self.paint()
        slicer.qMRMLUtils().qImageToVtkImageData(image, self.panelImage)
        self.panelImage.Modified()
        if self.texture is not None:
            self.texture.Modified()

    def paint(self):
        width, height = PANEL_PIXELS
        image = qt.QImage(width, height, qt.QImage.Format_ARGB32)
        image.fill(qt.QColor(0, 0, 0, 0))
        painter = qt.QPainter(image)
        painter.setRenderHint(qt.QPainter.Antialiasing)
        painter.setPen(qt.QPen(COLORS["border"], 3))
        painter.setBrush(COLORS["card"])
        painter.drawRoundedRect(qt.QRectF(2, 2, width - 4, height - 4), 28, 28)

        font = qt.QFont()
        font.setPixelSize(34)
        font.setBold(True)
        painter.setFont(font)
        painter.setPen(COLORS["text"])
        painter.drawText(qt.QRect(self.MARGIN, 20, width - 2 * self.MARGIN, 44),
                         qt.Qt.AlignLeft | qt.Qt.AlignVCenter, "AstroVR")
        font.setPixelSize(20)
        font.setBold(False)
        painter.setFont(font)
        painter.setPen(COLORS["muted"])
        painter.drawText(qt.QRect(self.MARGIN, 60, width - 2 * self.MARGIN, 28),
                         qt.Qt.AlignLeft | qt.Qt.AlignVCenter, "Point with the right ray, pull the trigger")

        for index, item in enumerate(self.items):
            top = self.HEADER + index * self.ROW
            rect = qt.QRect(self.MARGIN // 2, top + 4, width - self.MARGIN, self.ROW - 8)
            if index == self.hovered:
                painter.setPen(qt.Qt.NoPen)
                painter.setBrush(COLORS["hover"])
                painter.drawRoundedRect(qt.QRectF(rect), 16, 16)
            font.setPixelSize(28)
            painter.setFont(font)
            painter.setPen(COLORS["text"])
            painter.drawText(rect.adjusted(self.MARGIN, 0, -150, 0), qt.Qt.AlignLeft | qt.Qt.AlignVCenter,
                             item.label)
            if item.shortcut:
                font.setPixelSize(20)
                painter.setFont(font)
                painter.setPen(COLORS["muted"])
                painter.drawText(rect.adjusted(0, 0, -112, 0), qt.Qt.AlignRight | qt.Qt.AlignVCenter,
                                 item.shortcut)
            if item.isSwitch():
                self.paintSwitch(painter, rect, bool(item.state()))
        font.setPixelSize(18)
        painter.setFont(font)
        painter.setPen(COLORS["muted"])
        painter.drawText(qt.QRect(self.MARGIN, height - 44, width - 2 * self.MARGIN, 28),
                         qt.Qt.AlignLeft | qt.Qt.AlignVCenter, "Menu button (left): this panel on/off")
        painter.end()
        return image

    def paintSwitch(self, painter, rect, on):
        track = qt.QRectF(rect.right() - 92, rect.center().y() - 16, 64, 32)
        painter.setPen(qt.Qt.NoPen)
        painter.setBrush(COLORS["accent"] if on else COLORS["off"])
        painter.drawRoundedRect(track, 16, 16)
        painter.setBrush(COLORS["text"])
        knobX = track.right() - 30 if on else track.left() + 2
        painter.drawEllipse(qt.QRectF(knobX, track.top() + 2, 28, 28))


def intersect(origin, direction):
    """A ray (panel coordinates, 4-vectors) and the plane z = 0 of the panel:
    (x, y), or None (parallel, or behind the controller)."""
    if abs(direction[2]) < 1e-9:
        return None
    t = -origin[2] / direction[2]
    if t <= 0:
        return None
    return (origin[0] + t * direction[0], origin[1] + t * direction[1])
