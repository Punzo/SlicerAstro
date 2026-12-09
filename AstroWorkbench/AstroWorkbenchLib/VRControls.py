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
    trigger (right, elsewhere) the tool on: the mask brush while held
                   (VRBrush), or a markups tool: place a point, drag one
                   (VRMarkups)
    right stick, grips  turn, zoom, take the data (VRNavigation)

The View tab has the background: the Milky Way, the room around (the
passthrough of the headset: VRSession) or nothing; the Measure tab the
markups (VRMarkups); the Session tab the hand gestures (VRHands), the
hints beside the hands (VRHints) and the music (VRMusic).

With the controllers put down the hands (VRHands; their gestures read from
their joints: VRGestures): the left palm turned to the eyes shows the
panel, both palms held go back to the start, the right index finger
touches its items (updatePoke), a pinch of
the right hand paints with the mask brush (or places or drags markup
points), fists move the scene; the other
buttons are on the panel (the channel: its arrows). Without the joints the
actions of the runtime: a pinch of the right hand is the trigger, of the
left hand the panel on/off.

The panel floats above the left controller (or hand): point at an item with
the right controller (the ray) and pull the trigger. Its items are in four
tabs (TABS): what is shown, the mask (shown, the brush, the segment
painted), the measurements (shown, the tool, the type, the markup), the
session. It is a texture drawn with Qt (one
image, redrawn when an item or the pointed item changes) on a plane attached
to the left controller.
"""

import time

import numpy as np
import qt
import slicer
import vtk

from . import VRBrush, VRGestures, VRHands, VRHints, VRMarkups, VRMusic, VRNavigation, VRSetup

# the panel: its layout in pixels, drawn PANEL_SCALE times finer (sharp
# up close; mipmaps far away); its size (m); its foot in the frame of the
# left controller (m: x right, y up, z towards the user), above the hand;
# it faces the eyes, upright in the room
PANEL_PIXELS = (512, 748)
PANEL_SCALE = 3
# the texture read from a finer mipmap than the GPU would choose (its
# levels: log2 of the texels per pixel of the headset); the default takes in
# a level coarser than the pixels of the headset, and the text blurs
PANEL_LOD_BIAS = -0.75
PANEL_TEXTURE_SHADER = f"""//VTK::TCoord::Impl
  gl_FragData[0] = gl_FragData[0] * texture(actortexture, tcoordVCVSOutput, {PANEL_LOD_BIAS});
"""
PANEL_WIDTH_M = 0.18
PANEL_HEIGHT_M = PANEL_WIDTH_M * PANEL_PIXELS[1] / PANEL_PIXELS[0]
PANEL_OFFSET_M = (0.0, 0.05, -0.05)
# the qualities of the volume rendering (vtkMRMLViewNode: 0, 1, 2)
RENDERING_QUALITIES = ("Adaptive", "Normal", "Maximum")
# the left stick: past this, a channel; held, one more every STEP_MS
STICK_THRESHOLD = 0.5
STEP_MS = 150
# the right index finger on the panel (its distance in front of it, m):
# pointed within POKE_HOVER_M, pressed nearer than POKE_PRESS_M (coming from
# the front), released past POKE_RELEASE_M; up to POKE_BEHIND_M behind it
POKE_HOVER_M = 0.06
POKE_PRESS_M = 0.008
POKE_RELEASE_M = 0.02
POKE_BEHIND_M = 0.04
# the left palm to the eyes: the panel shows after PALM_SHOW_S, hides
# PALM_HIDE_S after it turns away (not while the finger is on it); both
# palms to the eyes held RESET_HOLD_S: back to the start (once, until they
# turn away)
PALM_SHOW_S = 0.6
PALM_HIDE_S = 0.5
RESET_HOLD_S = 1.0

# the dark colours of the Workbench theme (the headset is always dark: the
# sky around), amber accent
COLORS = {
    "card": qt.QColor(17, 23, 38, 238),     # panel
    "border": qt.QColor(242, 178, 76, 110),  # accent, faint
    "text": qt.QColor(231, 235, 243),
    "muted": qt.QColor(169, 179, 200),
    "accent": qt.QColor(242, 178, 76),
    "onAccent": qt.QColor(11, 15, 26),       # bg
    "hover": qt.QColor(32, 42, 66),
    "off": qt.QColor(38, 48, 74),            # line
}
ICON_PIXELS = 32

# the tabs of the panel: (key, label, icon, the keys of their items)
TABS = (
    ("view", "View", "eye", ("rendering", "quality", "channel", "background", "orb")),
    ("paint", "Mask", "lasso", ("masks", "maskOpacity", "brush", "segment", "brushSize", "undo")),
    ("measure", "Measure", "ruler", ("markups", "tool", "type", "markup", "deletePoint", "deleteMarkup")),
    ("session", "Session", "headset", ("reset", "hands", "hints", "music", "leave")),
)


def iconPixmap(name, color, size=ICON_PIXELS, scale=PANEL_SCALE):
    """An icon of the theme of SlicerAstro in a colour (None without the
    theme): `size` pixels of the layout, drawn `scale` times finer."""
    theme = slicer.app.property("SlicerAstroTheme")
    if theme is None or not name:
        return None
    pixmap = theme.icon(name, "text").pixmap(size * scale, size * scale)
    if pixmap.isNull():
        return None
    painter = qt.QPainter(pixmap)
    painter.setCompositionMode(qt.QPainter.CompositionMode_SourceIn)
    painter.fillRect(pixmap.rect(), color)
    painter.end()
    pixmap.setDevicePixelRatio(scale)
    return pixmap


def controllerEvent(name):
    """The event ID of a control (vtkVirtualRealityViewOpenXRInteractorStyle)."""
    return getattr(slicer.vtkVirtualRealityViewOpenXRInteractorStyle, name)


class Item:
    """A row of the panel: a switch (get/set), an action (run), or a few
    buttons on its right (segments: (text, run, isActive[, icon]) each)."""

    def __init__(self, key, label, shortcut="", get=None, set=None, run=None, segments=None, icon="",
                 segmentWidth=None, swatch=None, detail=None):
        """label: a text, or a function giving it (redrawn when it
        changes); detail: the same, a smaller second line under it;
        icon: of the theme of SlicerAstro; segmentWidth: of its buttons
        (pixels; None: VRControls.SEGMENT_WIDTH, for a symbol);
        swatch(): a colour (r, g, b, 0-1) drawn in place of the icon, or
        None."""
        self.key = key
        self.swatch = swatch
        self.segmentWidth = segmentWidth
        self.icon = icon
        self.labelText = label
        self.detailText = detail
        self.shortcut = shortcut
        self.get = get
        self.set = set
        self.run = run
        self.segments = segments or []

    @staticmethod
    def text(value):
        if callable(value):
            try:
                return str(value())
            except Exception:  # noqa: BLE001 - a node removed meanwhile
                return ""
        return value or ""

    @property
    def label(self):
        return self.text(self.labelText)

    @property
    def detail(self):
        return self.text(self.detailText)

    def swatchColor(self):
        try:
            color = self.swatch() if self.swatch is not None else None
        except Exception:  # noqa: BLE001 - a node removed meanwhile
            return None
        return tuple(color) if color is not None else None

    def isSwitch(self):
        return self.get is not None and self.set is not None

    def state(self):
        try:
            return bool(self.get()) if self.get is not None else None
        except Exception:  # noqa: BLE001 - a node removed meanwhile
            return None

    def segmentStates(self):
        states = []
        for segment in self.segments:
            isActive = segment[2]
            try:
                states.append(bool(isActive()) if isActive is not None else False)
            except Exception:  # noqa: BLE001
                states.append(False)
        return tuple(states)

    def activate(self, segment=-1):
        """The row clicked (segment: the button of the row under the ray, -1
        none)."""
        if 0 <= segment < len(self.segments):
            self.segments[segment][1]()
            return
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


# the opacity of the masks in 3D (the 3D opacity of their display nodes):
# steps of the - and + of the panel, and the lowest one (0 hides: the Masks row)
MASK_OPACITY_STEP = 0.1
MASK_OPACITY_MIN = 0.1


def maskOpacity(session):
    """The 3D opacity of the masks shown (the first one), or None."""
    nodes = displayNodesInView(session, "vtkMRMLSegmentationDisplayNode")
    shown = [node for node in nodes if node.GetVisibility()] or nodes
    return shown[0].GetOpacity3D() if shown else None


def setMaskOpacity(session, opacity):
    """The 3D opacity of every mask of the view (as the 3D opacity of the
    Segmentations module: the desktop 3D view the same)."""
    opacity = min(1.0, max(MASK_OPACITY_MIN, opacity))
    for node in displayNodesInView(session, "vtkMRMLSegmentationDisplayNode"):
        node.SetOpacity3D(opacity)


def stepMaskOpacity(session, delta):
    opacity = maskOpacity(session)
    if opacity is None:
        return
    # on the grid of the steps
    setMaskOpacity(session, round((opacity + delta) / MASK_OPACITY_STEP) * MASK_OPACITY_STEP)


def maskOpacityText(session):
    opacity = maskOpacity(session)
    return "Opacity · no mask" if opacity is None else f"Opacity · {round(opacity * 100)} %"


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
        self.hoveredSegment = -1
        self.hoveredTab = -1
        self.tab = 0
        self.drawnState = None
        self.brush = VRBrush.VRBrush()
        self.markups = VRMarkups.VRMarkups(session)
        self.hands = VRHands.VRHands()
        self.hints = VRHints.VRHints(self)
        self.navigation = VRNavigation.VRNavigation(session.scene)
        self.rayLength = None
        self.gestures = {hand: VRGestures.HandGestures(hand) for hand in (VRHands.LEFT, VRHands.RIGHT)}
        self.resetGestures()
        self.renderingControl = None
        self.channelControl = None
        self.segmentControl = None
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
            Item("rendering", "Volume rendering", "A", icon="volume",
                 get=lambda: rendering()[0](), set=lambda shown: rendering()[1](shown)),
            # the quality of the volume rendering: the one of the desktop
            # (the headset in step with it)
            Item("quality", "Quality", icon="chip", segmentWidth=96,
                 segments=[(name, lambda quality=quality: session.setRenderingQuality(quality),
                            lambda quality=quality: session.renderingQuality() == quality)
                           for quality, name in enumerate(RENDERING_QUALITIES)]),
            Item("masks", "Masks", "B", icon="lasso",
                 get=lambda: masksShown(session), set=lambda shown: setMasksShown(session, shown)),
            # the opacity of the masks in 3D
            Item("maskOpacity", lambda: maskOpacityText(session), icon="layers",
                 segments=[("\u2212", lambda: stepMaskOpacity(session, -MASK_OPACITY_STEP), None),
                           ("+", lambda: stepMaskOpacity(session, MASK_OPACITY_STEP), None)]),
            Item("markups", "Measurements", "X", icon="ruler",
                 get=lambda: markupsShown(session), set=lambda shown: setMarkupsShown(session, shown)),
            # the channel: back, forward (the left stick), the map on/off
            Item("channel", self.channelText, "stick", icon="channel",
                 get=lambda: self.channelControl[2]() if self.channelControl else None,
                 set=lambda shown: self.channelControl[3](shown) if self.channelControl else None,
                 segments=[("\u2039", lambda: self.stepBy(-1), None, "chevronLeft"),
                           ("\u203a", lambda: self.stepBy(1), None, "chevronRight"),
                           ("", lambda: self.item("channel").set(not self.item("channel").state()),
                            lambda: self.item("channel").state(), "eye")]),
            # the effects of the Segment Editor, with their icons
            Item("brush", self.brush.label, "trigger", icon="brush",
                 segments=[(name, lambda mode=mode: self.setBrushMode(mode),
                            lambda mode=mode: self.brush.mode == mode, icon)
                           for mode, name, icon in (("off", "Off", "pointer"), ("paint", "Paint", "effectPaint"),
                                                    ("erase", "Erase", "effectErase"))]),
            # the segment painted: the one of the Mask tab (in step with it)
            Item("segment", self.segmentText, icon="lasso", swatch=self.segmentColor,
                 segments=[("\u2039", lambda: self.stepSegment(-1), None, "chevronLeft"),
                           ("\u203a", lambda: self.stepSegment(1), None, "chevronRight"),
                           ("+", self.addSegment, None)]),
            Item("brushSize", lambda: f"Brush size · {self.brush.radiusPx} px", icon="target",
                 segments=[("\u2212", self.brush.smaller, None), ("+", self.brush.bigger, None)]),
            Item("undo", "Undo the last stroke", icon="undo", run=self.brush.undo),
            # the measurements: placed and moved at the tip of the right
            # hand; the markup chosen is the active one of the desktop
            Item("tool", self.markups.toolLabel, "trigger", icon="ruler",
                 segments=[(name, lambda tool=tool: self.setMarkupsTool(tool),
                            lambda tool=tool: self.markups.tool == tool, icon)
                           for tool, name, icon in (("off", "Off", "pointer"), ("place", "Place", "target"),
                                                    ("edit", "Move", "hand"))]),
            Item("type", lambda: f"Type: {VRMarkups.typeInfo(self.markups.type)[1]}",
                 icon=VRMarkups.typeInfo("line")[3],
                 segments=[(name, lambda key=key: self.markups.setType(key),
                            lambda key=key: self.markups.type == key, icon)
                           for key, name, _, icon in VRMarkups.TYPES]),
            Item("markup", self.markups.markupText, icon="ruler", swatch=self.markups.markupColor,
                 segments=[("‹", lambda: self.markups.step(-1), None, "chevronLeft"),
                           ("›", lambda: self.markups.step(1), None, "chevronRight"),
                           ("+", self.newMarkup, None)]),
            Item("deletePoint", "Delete the last point", icon="undo", run=self.markups.deleteLastPoint),
            Item("deleteMarkup", "Delete the markup", icon="trash", run=self.markups.deleteMarkup),
            # around the data: the Milky Way, the room (passthrough), nothing
            Item("background", session.backgroundText, icon="telescope",
                 segments=[(name, lambda key=key: session.setBackground(key),
                            lambda key=key: session.background() == key, icon)
                           for key, name, icon in (("sky", "Sky", "telescope"), ("room", "Room", "room"),
                                                   ("none", "None", "eyeOff"))]),
            Item("orb", "Orb", icon="globe",
                 get=lambda: session.scene.orbVisible, set=session.scene.setOrbVisible),
            Item("reset", "Back to the start", "Y", icon="home", run=session.resetView),
            Item("hands", "Hand gestures", icon="hand", get=VRSetup.handGestures, set=VRSetup.setHandGestures),
            # the cards beside the hands: what each button or gesture does
            Item("hints", "Hints beside the hands", icon="help", get=VRSetup.hints, set=VRSetup.setHints),
            # the music in the headset (VRMusic; none without Qt Multimedia)
            Item("music", "Music", icon="music", get=VRSetup.music, set=self.setMusic,
                 detail=lambda: VRMusic.TITLE if VRMusic.available() else "Not in this build"),
            # stopping inside an event of the headset: after the event
            Item("leave", "Leave virtual reality", icon="headset",
                 run=lambda: qt.QTimer.singleShot(0, session.stop)),
        ]

    def item(self, key):
        for item in self.items:
            if item.key == key:
                return item
        return None

    def rows(self):
        """The items of the tab shown."""
        return [self.item(key) for key in TABS[self.tab][3]]

    def setTab(self, index):
        if 0 <= index < len(TABS) and index != self.tab:
            self.tab = index
            self.hovered = -1
            self.hoveredSegment = -1
            self.redraw()

    def showTab(self, key):
        self.setTab([tab[0] for tab in TABS].index(key))

    def setBrushMode(self, mode):
        """The brush on turns the markups tool off (they share the
        trigger)."""
        self.brush.setMode(mode)
        if self.brush.mode != "off":
            self.markups.setTool("off")

    def setMarkupsTool(self, tool):
        """A markups tool on turns the brush off (they share the trigger)
        and shows the markups (a hidden point cannot be reached)."""
        self.markups.setTool(tool)
        if self.markups.tool != "off":
            self.brush.setMode("off")
            if not markupsShown(self.session):
                setMarkupsShown(self.session, True)

    def setMusic(self, on):
        """The music row: the setting, and the music at once."""
        VRSetup.setMusic(on)
        self.session.music.sync(self.session.isRunning())

    def newMarkup(self):
        """+ of the markup row: the next point starts a new markup (Place on)."""
        if self.markups.tool != "place":
            self.setMarkupsTool("place")
        self.markups.newMarkup()

    def setMeasureControl(self, select):
        """select(node): the markup chosen in the headset selected in the
        Measure tab of the desktop, or None."""
        self.markups.setSelectCallback(select)

    def toolPress(self):
        """The trigger (or the right pinch) off the panel: the tool on."""
        if self.markups.tool != "off":
            self.markups.press()
        else:
            self.brush.startStroke()

    def toolRelease(self):
        self.brush.endStroke()
        self.markups.release()

    def setRenderingControl(self, get, set):
        """The volume rendering switch of the 3D view (its eye button) in
        place of the plain visibility of the display nodes."""
        self.renderingControl = (get, set) if get is not None and set is not None else None

    def setMaskControl(self, editor):
        """editor(): the Segment Editor of the mask of the data shown (see
        VRBrush), or None."""
        self.brush.setEditorControl(editor)

    def setSegmentControl(self, segments, select, add):
        """The segments of the mask of the data shown: segments() gives
        [(segmentID, name, (r, g, b))] and the ID of the one painted (reading
        it changes nothing); select(segmentID) paints that one, add() adds
        one and paints it (both in the Mask tab of the desktop too)."""
        self.segmentControl = (segments, select, add) if segments is not None else None

    def maskSegments(self):
        if self.segmentControl is None:
            return [], None
        try:
            return self.segmentControl[0]()
        except Exception:  # noqa: BLE001 - the workbench left, a node removed
            return [], None

    def segmentText(self):
        segments, current = self.maskSegments()
        if not segments:
            return "No segment: + adds one"
        ids = [segment[0] for segment in segments]
        index = ids.index(current) if current in ids else 0
        return f"{segments[index][1]} \u00b7 {index + 1}/{len(segments)}"

    def segmentColor(self):
        segments, current = self.maskSegments()
        for segmentID, _, color in segments:
            if segmentID == current:
                return color
        return None

    def stepSegment(self, delta):
        """The previous or next segment of the mask (around)."""
        segments, current = self.maskSegments()
        if not segments:
            return
        ids = [segment[0] for segment in segments]
        index = ids.index(current) if current in ids else 0
        self.segmentControl[1](ids[(index + delta) % len(ids)])

    def addSegment(self):
        if self.segmentControl is not None:
            self.segmentControl[2]()

    def setChannelControl(self, step, text, get, set):
        """The channel map of the Workbench: step(delta) moves it by channels,
        text() says where it is, get/set its plane in the 3D views (and so
        in the headset)."""
        self.channelControl = (step, text, get, set) if step is not None else None

    def channelText(self):
        text = self.channelControl[1]() if self.channelControl else ""
        # the icon of the row says it is the channel map
        return text if text else "Channel map"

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

    def stepBy(self, delta):
        """The channel map by `delta` channels (the arrows of the panel)."""
        if self.channelControl is not None:
            self.channelControl[0](delta)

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

            @vtk.calldata_type(vtk.VTK_OBJECT)
            def onTrigger(caller, event, callData=None):
                device = callData.GetAsEventDataDevice3D() if callData is not None else None
                action = device.GetAction() if device is not None else vtk.vtkEventDataAction.Press
                if self.gesturesOn(VRHands.RIGHT):
                    # the pinch of the joints instead (updateGestures)
                    return
                try:
                    self.hands.setPinching(VRHands.RIGHT, action == vtk.vtkEventDataAction.Press)
                    self.onTrigger(action == vtk.vtkEventDataAction.Press)
                except Exception:  # noqa: BLE001 - never break the loop of the headset
                    import traceback
                    traceback.print_exc()
                self.redraw()
            tag = self.interactor.AddObserver(controllerEvent("RightTriggerClickEvent"), onTrigger)
            self.observers.append((self.interactor, tag))

            @vtk.calldata_type(vtk.VTK_OBJECT)
            def onLeftTrigger(caller, event, callData=None):
                device = callData.GetAsEventDataDevice3D() if callData is not None else None
                action = device.GetAction() if device is not None else vtk.vtkEventDataAction.Press
                if self.gesturesOn(VRHands.LEFT):
                    # the panel: the palm (updateGestures)
                    return
                try:
                    self.onLeftTrigger(action == vtk.vtkEventDataAction.Press)
                except Exception:  # noqa: BLE001 - never break the loop of the headset
                    import traceback
                    traceback.print_exc()
                self.redraw()
            tag = self.interactor.AddObserver(controllerEvent("LeftTriggerClickEvent"), onLeftTrigger)
            self.observers.append((self.interactor, tag))

            @vtk.calldata_type(vtk.VTK_OBJECT)
            def onLeftStick(caller, event, callData=None):
                device = callData.GetAsEventDataDevice3D() if callData is not None else None
                if device is not None:
                    self.onStick(device.GetTrackPadPosition()[0])
            tag = self.interactor.AddObserver(controllerEvent("LeftThumbstickEvent"), onLeftStick)
            self.observers.append((self.interactor, tag))
        self.brush.install(renderWindow)
        self.markups.install(renderWindow)
        self.hands.install(renderWindow)
        self.hints.install(renderWindow)
        view = slicer.modules.virtualreality.viewWidget() if VRSetup.moduleAvailable() else None
        self.navigation.install(renderWindow, controllerEvent, view)
        self.navigation.deviceGripIgnored = self.gesturesOn
        # the panel follows the hand: placed before each frame
        tag = self.renderer.AddObserver(vtk.vtkCommand.StartEvent, self.onStartRender)
        self.observers.append((self.renderer, tag))

    def observe(self, eventName, onPress):
        """onPress() when the control is pressed (not when released)."""
        @vtk.calldata_type(vtk.VTK_OBJECT)
        def callback(caller, event, callData=None):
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
        self.resetGestures()
        self.brush.remove()
        self.markups.remove()
        self.hands.remove()
        self.hints.remove()
        self.navigation.remove()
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
        self.hoveredSegment = -1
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
        # far away (the arm stretched) the text stays readable
        texture.MipmapOn()
        texture.SetMaximumAnisotropicFiltering(8.0)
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
        actor.GetShaderProperty().AddFragmentShaderReplacement("//VTK::TCoord::Impl", True,
                                                               PANEL_TEXTURE_SHADER, False)
        return actor

    def panelMatrix(self):
        """Panel (m) to world, or None when the left controller is not
        tracked: its foot above the hand, its face towards the eyes, upright
        in the room."""
        if self.renderWindow is None:
            return None
        deviceToWorld = vtk.vtkMatrix4x4()
        if not self.renderWindow.GetDeviceToWorldMatrixForDevice(vtk.vtkEventDataDevice.LeftController,
                                                                 deviceToWorld):
            return None
        foot = deviceToWorld.MultiplyPoint(list(PANEL_OFFSET_M) + [1.0])[:3]
        # the scale of the world (world units per metre)
        scale = vtk.vtkMath.Norm([deviceToWorld.GetElement(i, 0) for i in range(3)])
        up = list(self.renderWindow.GetPhysicalViewUp())
        headToWorld = vtk.vtkMatrix4x4()
        if self.renderWindow.GetDeviceToWorldMatrixForDevice(vtk.vtkEventDataDevice.HeadMountedDisplay,
                                                             headToWorld):
            toEyes = [headToWorld.GetElement(i, 3) - foot[i] for i in range(3)]
        else:
            toEyes = [deviceToWorld.GetElement(i, 2) for i in range(3)]
        # upright: the face turns about the vertical only, then leans back
        # towards the eyes
        x = [0.0, 0.0, 0.0]
        vtk.vtkMath.Cross(up, toEyes, x)
        if vtk.vtkMath.Normalize(x) < 1e-9:
            return None
        z = list(toEyes)
        vtk.vtkMath.Normalize(z)
        y = [0.0, 0.0, 0.0]
        vtk.vtkMath.Cross(z, x, y)
        matrix = vtk.vtkMatrix4x4()
        for i in range(3):
            matrix.SetElement(i, 0, x[i] * scale)
            matrix.SetElement(i, 1, y[i] * scale)
            matrix.SetElement(i, 2, z[i] * scale)
            matrix.SetElement(i, 3, foot[i])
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
        # the ray: -z of the controller (a metre: the scale of the world is
        # in both matrices)
        direction = worldToPanel.MultiplyPoint([-deviceToWorld.GetElement(i, 2) for i in range(3)] + [0.0])
        point = intersect(origin, direction)
        if point is not None and abs(direction[2]) > 1e-9:
            self.rayLength = -origin[2] / direction[2]
        return point

    def onStartRender(self, caller=None, event=None):
        if self.panel is None:
            return
        try:
            self.updateGestures()
        except Exception:  # noqa: BLE001 - never break the loop of the headset
            import traceback
            traceback.print_exc()
        self.brush.updateActor()
        try:
            self.markups.update()
            self.hints.update()
        except Exception:  # noqa: BLE001 - never break the loop of the headset
            import traceback
            traceback.print_exc()
        self.rayLength = None
        touch = self.gesturesOn(VRHands.RIGHT)
        matrix = self.panelMatrix() if self.panelShown() else None
        self.panel.SetVisibility(matrix is not None)
        if matrix is None:
            self.setHovered(-1)
            self.updatePoke(None)
        else:
            self.panel.SetUserMatrix(matrix)
            point = self.fingerInPanel(matrix) if touch else self.rayInPanel(matrix)
            if touch:
                point = self.updatePoke(point)
            if point is None:
                self.setHovered(-1)
            else:
                row = self.rowAt(point)
                tab = self.tabAt(point)
                self.setHovered(row, self.segmentAt(row, point), tab)
                if row < 0 and tab < 0 and not self.onPanel(point):
                    self.rayLength = None
        # with the brush or a markups tool on, off the panel the tool is
        # the pointer; the finger touches the panel (no ray)
        toolOn = self.brush.mode != "off" or self.markups.tool != "off"
        rayVisible = not touch and (not toolOn or self.rayLength is not None)
        self.hands.update(self.rayLength, rayVisible=rayVisible)

    # ------------------------------------------------------------------
    # the gestures of the bare hands (VRGestures)
    def resetGestures(self):
        for gestures in self.gestures.values():
            if gestures.pinch:
                self.toolRelease()
            gestures.reset()
        self.palmSince = None
        self.palmLostAt = None
        self.palmShown = False
        self.bothPalmsSince = None
        self.bothPalmsDone = False
        self.pokeDepth = None
        self.poked = False

    def gesturesOn(self, hand):
        """The hand is bare, with its joints: its gestures are read from
        them (not from the actions of the runtime)."""
        return self.gestures[hand].tracked and self.hands.tracked(hand)

    def eyes(self):
        """The head (world), or None."""
        if self.renderWindow is None:
            return None
        headToWorld = vtk.vtkMatrix4x4()
        if not self.renderWindow.GetDeviceToWorldMatrixForDevice(vtk.vtkEventDataDevice.HeadMountedDisplay,
                                                                 headToWorld):
            return None
        return [headToWorld.GetElement(i, 3) for i in range(3)]

    def updateGestures(self, now=None):
        """Before each frame: the gestures of the joints of the last frame;
        a fist grips (VRNavigation), the right pinch is the tool on (the
        brush, the markups), the left palm shows the panel, both palms held
        go back to the start."""
        now = time.monotonic() if now is None else now
        eyes = self.eyes()
        for hand, gestures in self.gestures.items():
            points = self.hands.joints.get(hand) if self.hands.tracked(hand) else None
            changes = gestures.update(points, eyes, now)
            if "fist" in changes:
                self.navigation.setGrip(hand, gestures.fist)
            if "pinch" in changes:
                self.hands.setPinching(hand, gestures.pinch)
                if hand == VRHands.RIGHT:
                    if gestures.pinch:
                        self.toolPress()
                    else:
                        self.toolRelease()
                    self.redraw()
        left = self.gestures[VRHands.LEFT]
        right = self.gestures[VRHands.RIGHT]
        # both palms: back to the start (the panel does not show meanwhile)
        if left.palmFacing and right.palmFacing:
            if self.bothPalmsSince is None:
                self.bothPalmsSince = now
            if not self.bothPalmsDone and now - self.bothPalmsSince >= RESET_HOLD_S:
                self.bothPalmsDone = True
                self.session.resetView()
            self.palmSince = None
            return
        self.bothPalmsSince = None
        self.bothPalmsDone = False
        if left.palmFacing:
            self.palmLostAt = None
            if self.palmSince is None:
                self.palmSince = now
            if now - self.palmSince >= PALM_SHOW_S:
                self.palmShown = True
        else:
            self.palmSince = None
            if self.palmShown:
                if self.palmLostAt is None:
                    self.palmLostAt = now
                # the finger on the panel keeps it
                if self.pokeDepth is not None:
                    self.palmLostAt = now
                if now - self.palmLostAt >= PALM_HIDE_S:
                    self.palmShown = False

    def panelShown(self):
        """With the left hand bare (its joints): while its palm is turned
        to the eyes; else as the menu button (or the left pinch) left it."""
        if self.gesturesOn(VRHands.LEFT):
            return self.palmShown
        return self.panelVisible

    def fingerInPanel(self, panelToWorld):
        """The right index tip in the panel: (x, y, z) (m; z in front of
        it), or None."""
        tip = self.gestures[VRHands.RIGHT].indexTip
        if tip is None:
            return None
        worldToPanel = vtk.vtkMatrix4x4()
        vtk.vtkMatrix4x4.Invert(panelToWorld, worldToPanel)
        return tuple(worldToPanel.MultiplyPoint(list(np.asarray(tip, dtype=float)) + [1.0])[:3])

    def updatePoke(self, point):
        """The finger at (x, y, z) of the panel (or None): it points within
        POKE_HOVER_M in front of an item, clicks it pushed nearer than
        POKE_PRESS_M (once, from the front), again only once back past
        POKE_RELEASE_M. The point pointed (x, y), or None."""
        inside = point is not None and self.onPanel(point) and -POKE_BEHIND_M < point[2] < POKE_HOVER_M
        if not inside:
            self.pokeDepth = None
            self.poked = False
            return None
        depth = point[2]
        if self.poked:
            if depth > POKE_RELEASE_M:
                self.poked = False
        elif depth < POKE_PRESS_M and self.pokeDepth is not None and self.pokeDepth >= POKE_PRESS_M:
            self.poked = True
            # the item under the finger: hovered first
            row = self.rowAt(point)
            self.setHovered(row, self.segmentAt(row, point), self.tabAt(point))
            self.click()
            self.redraw()
        self.pokeDepth = depth
        return point[:2]

    def setHovered(self, row, segment=-1, tab=-1):
        """The pointed item of the tab shown (-1: none) and its button, or
        the pointed tab; the panel is redrawn when they change (the
        switches: redraw(), from the timer of the session)."""
        if (row, segment, tab) != (self.hovered, self.hoveredSegment, self.hoveredTab):
            self.hovered = row
            self.hoveredSegment = segment
            self.hoveredTab = tab
            self.redraw()

    def click(self):
        """The tab or the item under the ray (or the finger): True if there
        was one."""
        if not self.panelShown():
            return False
        if 0 <= self.hoveredTab < len(TABS):
            self.setTab(self.hoveredTab)
            return True
        rows = self.rows()
        if 0 <= self.hovered < len(rows):
            rows[self.hovered].activate(self.hoveredSegment)
            return True
        return False

    def onTrigger(self, pressed):
        """The right trigger: on the panel a click, elsewhere the tool on
        (the brush while held, a markups tool)."""
        if pressed:
            if not self.click():
                self.toolPress()
        else:
            self.toolRelease()

    def onLeftTrigger(self, pressed):
        """The left trigger: with a bare left hand (a pinch) the panel on/off."""
        self.hands.setPinching(VRHands.LEFT, pressed)
        if pressed and self.hands.tracked(VRHands.LEFT):
            self.togglePanel()

    def togglePanel(self):
        self.panelVisible = not self.panelVisible
        if self.panel is not None:
            self.panel.SetVisibility(self.panelVisible)

    # ------------------------------------------------------------------
    # the layout of the panel (pixels of the image, y down)
    HEADER = 96      # the title
    TAB_TOP = 100    # the tabs
    TAB_HEIGHT = 60
    TAB_GAP = 8
    ROWS_TOP = 178   # the items of the tab
    ROW = 72
    MARGIN = 24
    SEGMENT_WIDTH = 64
    SEGMENT_GAP = 6

    @staticmethod
    def pixels(point):
        """(x, y) of the panel (m) in pixels of its image (y down)."""
        return ((point[0] / PANEL_WIDTH_M + 0.5) * PANEL_PIXELS[0],
                (1.0 - point[1] / PANEL_HEIGHT_M) * PANEL_PIXELS[1])

    @staticmethod
    def onPanel(point):
        return -PANEL_WIDTH_M / 2 <= point[0] <= PANEL_WIDTH_M / 2 and 0.0 <= point[1] <= PANEL_HEIGHT_M

    def tabRects(self):
        left = self.MARGIN // 2
        width = (PANEL_PIXELS[0] - self.MARGIN - (len(TABS) - 1) * self.TAB_GAP) / len(TABS)
        return [qt.QRect(int(left + index * (width + self.TAB_GAP)), self.TAB_TOP, int(width), self.TAB_HEIGHT)
                for index in range(len(TABS))]

    def tabAt(self, point):
        """The tab at (x, y) of the panel (m), or -1."""
        if point is None or not self.onPanel(point):
            return -1
        pixelX, pixelY = self.pixels(point)
        for index, rect in enumerate(self.tabRects()):
            if rect.left() - self.TAB_GAP / 2 <= pixelX <= rect.right() + self.TAB_GAP / 2 and \
                    rect.top() <= pixelY <= rect.bottom():
                return index
        return -1

    def rowAt(self, point):
        """The item of the tab shown at (x, y) of the panel (m), or -1."""
        if point is None or not self.onPanel(point):
            return -1
        pixelY = self.pixels(point)[1]
        if pixelY < self.ROWS_TOP:
            return -1
        row = int((pixelY - self.ROWS_TOP) // self.ROW)
        return row if 0 <= row < len(self.rows()) else -1

    def rowRect(self, index):
        top = self.ROWS_TOP + index * self.ROW
        return qt.QRect(self.MARGIN // 2, top + 4, PANEL_PIXELS[0] - self.MARGIN, self.ROW - 8)

    def segmentRects(self, rect, count, width=None):
        """The buttons on the right of a row (pixels)."""
        width = width or self.SEGMENT_WIDTH
        rects = []
        right = rect.right() - 12
        for index in range(count):
            left = right - (count - index) * width - (count - index - 1) * self.SEGMENT_GAP
            rects.append(qt.QRect(left, rect.top() + 6, width, rect.height() - 12))
        return rects

    def segmentAt(self, row, point):
        """The button of a row at (x, y) of the panel (m), or -1."""
        rows = self.rows()
        if not 0 <= row < len(rows) or not rows[row].segments:
            return -1
        pixelX = self.pixels(point)[0]
        for index, rect in enumerate(self.segmentRects(self.rowRect(row), len(rows[row].segments),
                                                       rows[row].segmentWidth)):
            if rect.left() - self.SEGMENT_GAP / 2 <= pixelX <= rect.right() + self.SEGMENT_GAP / 2:
                return index
        return -1

    def state(self):
        return (self.tab, self.hoveredTab, self.hovered, self.hoveredSegment, self.panelVisible, self.handsActive(),
                self.touchActive(),
                tuple((item.state(), item.label, item.detail, item.segmentStates(), item.swatchColor()) for item in self.items))

    def touchActive(self):
        try:
            return self.gesturesOn(VRHands.LEFT) or self.gesturesOn(VRHands.RIGHT)
        except Exception:  # noqa: BLE001
            return False

    def handsActive(self):
        try:
            return self.hands.active()
        except Exception:  # noqa: BLE001
            return False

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
        hands = self.handsActive()
        touch = self.touchActive()
        image = qt.QImage(width * PANEL_SCALE, height * PANEL_SCALE, qt.QImage.Format_ARGB32)
        image.fill(qt.QColor(0, 0, 0, 0))
        painter = qt.QPainter(image)
        # the layout in pixels of PANEL_PIXELS, drawn finer
        painter.scale(PANEL_SCALE, PANEL_SCALE)
        painter.setRenderHint(qt.QPainter.Antialiasing)
        painter.setRenderHint(qt.QPainter.TextAntialiasing)
        painter.setRenderHint(qt.QPainter.SmoothPixmapTransform)
        painter.setPen(qt.QPen(COLORS["border"], 3))
        painter.setBrush(COLORS["card"])
        painter.drawRoundedRect(qt.QRectF(2, 2, width - 4, height - 4), 28, 28)

        font = qt.QFont()
        font.setPixelSize(34)
        font.setBold(True)
        painter.setFont(font)
        painter.setPen(COLORS["text"])
        logo = iconPixmap("headset", COLORS["accent"], 36)
        titleLeft = self.MARGIN
        if logo is not None:
            painter.drawPixmap(self.MARGIN, 24, logo)
            titleLeft += 46
        painter.drawText(qt.QRect(titleLeft, 20, width - titleLeft - self.MARGIN, 44),
                         qt.Qt.AlignLeft | qt.Qt.AlignVCenter, "AstroVR")
        font.setPixelSize(20)
        font.setBold(False)
        painter.setFont(font)
        painter.setPen(COLORS["muted"])
        painter.drawText(qt.QRect(self.MARGIN, 60, width - 2 * self.MARGIN, 28),
                         qt.Qt.AlignLeft | qt.Qt.AlignVCenter,
                         "Touch an item with the right index finger" if touch else
                         "Point with the right hand, pinch" if hands else "Point with the right ray, pull the trigger")

        self.paintTabs(painter)
        for index, item in enumerate(self.rows()):
            rect = self.rowRect(index)
            if index == self.hovered and not item.segments:
                painter.setPen(qt.Qt.NoPen)
                painter.setBrush(COLORS["hover"])
                painter.drawRoundedRect(qt.QRectF(rect), 16, 16)
            # the buttons of a row take its right side: the label before them
            reserved = 150
            if item.segments:
                count = len(item.segments)
                reserved = 12 + count * (item.segmentWidth or self.SEGMENT_WIDTH) + (count - 1) * self.SEGMENT_GAP + 8
            font.setPixelSize(24 if item.segments else 28)
            painter.setFont(font)
            painter.setPen(COLORS["text"])
            labelRect = rect.adjusted(self.MARGIN, 0, -reserved, 0)
            swatch = item.swatchColor()
            pixmap = None if swatch is not None else iconPixmap(item.icon, COLORS["accent"] if item.state()
                                                               else COLORS["muted"])
            if swatch is not None:
                # the colour of the segment: a dot in place of the icon
                painter.setPen(qt.QPen(COLORS["text"], 2))
                painter.setBrush(qt.QColor.fromRgbF(*swatch))
                size = ICON_PIXELS - 6
                painter.drawEllipse(qt.QRectF(labelRect.left() + 3, labelRect.center().y() - size / 2 + 1,
                                              size, size))
                labelRect.setLeft(labelRect.left() + ICON_PIXELS + 12)
            if pixmap is not None:
                painter.drawPixmap(labelRect.left(), labelRect.center().y() - ICON_PIXELS // 2 + 1, pixmap)
                labelRect.setLeft(labelRect.left() + ICON_PIXELS + 12)
            text = qt.QFontMetrics(font).elidedText(item.label, qt.Qt.ElideRight, labelRect.width())
            detail = item.detail
            if detail:
                # two lines: the label, and under it the detail, smaller
                center = labelRect.center().y()
                painter.drawText(qt.QRect(labelRect.left(), center - 32, labelRect.width(), 36),
                                 qt.Qt.AlignLeft | qt.Qt.AlignBottom, text)
                detailFont = qt.QFont(font)
                detailFont.setPixelSize(19)
                painter.setFont(detailFont)
                painter.setPen(COLORS["muted"])
                painter.drawText(qt.QRect(labelRect.left(), center + 4, labelRect.width(), 26),
                                 qt.Qt.AlignLeft | qt.Qt.AlignTop,
                                 qt.QFontMetrics(detailFont).elidedText(detail, qt.Qt.ElideRight, labelRect.width()))
                painter.setFont(font)
            else:
                painter.drawText(labelRect, qt.Qt.AlignLeft | qt.Qt.AlignVCenter, text)
            # the buttons of the controllers (not with the hands)
            if item.shortcut and not item.segments and not hands:
                font.setPixelSize(20)
                painter.setFont(font)
                painter.setPen(COLORS["muted"])
                painter.drawText(rect.adjusted(0, 0, -112, 0), qt.Qt.AlignRight | qt.Qt.AlignVCenter,
                                 item.shortcut)
            if item.isSwitch() and not item.segments:
                self.paintSwitch(painter, rect, bool(item.state()))
            if item.segments:
                self.paintSegments(painter, rect, item, index == self.hovered)
        font.setPixelSize(18)
        painter.setFont(font)
        painter.setPen(COLORS["muted"])
        painter.drawText(qt.QRect(self.MARGIN, height - 44, width - 2 * self.MARGIN, 28),
                         qt.Qt.AlignLeft | qt.Qt.AlignVCenter,
                         "Left palm towards you: this panel" if touch else
                         "Pinch (left hand): this panel on/off" if hands else "Menu button (left): this panel on/off")
        painter.end()
        return image

    def paintTabs(self, painter):
        font = qt.QFont()
        font.setPixelSize(24)
        font.setBold(True)
        painter.setFont(font)
        for index, (rect, (key, label, icon, _)) in enumerate(zip(self.tabRects(), TABS)):
            active = index == self.tab
            pointed = index == self.hoveredTab
            painter.setPen(qt.QPen(COLORS["accent"], 2) if pointed and not active else qt.Qt.NoPen)
            painter.setBrush(COLORS["accent"] if active else COLORS["hover"] if pointed else COLORS["off"])
            painter.drawRoundedRect(qt.QRectF(rect), 16, 16)
            color = COLORS["onAccent"] if active else COLORS["text"]
            pixmap = iconPixmap(icon, color, 24)
            iconWidth = 30 if pixmap is not None else 0
            # the label and its icon in the tab: the font smaller if needed
            size = 24
            font.setPixelSize(size)
            while size > 16 and qt.QFontMetrics(font).horizontalAdvance(label) + iconWidth > rect.width() - 12:
                size -= 1
                font.setPixelSize(size)
            painter.setFont(font)
            textWidth = qt.QFontMetrics(font).horizontalAdvance(label)
            left = rect.center().x() - (textWidth + iconWidth) // 2
            if pixmap is not None:
                painter.drawPixmap(left, rect.center().y() - 12, pixmap)
                left += iconWidth
            painter.setPen(color)
            painter.drawText(qt.QRect(left, rect.top(), rect.right() - left, rect.height()),
                             qt.Qt.AlignLeft | qt.Qt.AlignVCenter, label)

    def paintSegments(self, painter, rect, item, hovered):
        font = qt.QFont()
        font.setPixelSize(22)
        painter.setFont(font)
        states = item.segmentStates()
        for index, (segmentRect, segment) in enumerate(zip(self.segmentRects(rect, len(item.segments), item.segmentWidth),
                                                           item.segments)):
            text = segment[0]
            icon = segment[3] if len(segment) > 3 else ""
            active = states[index]
            pointed = hovered and index == self.hoveredSegment
            painter.setPen(qt.QPen(COLORS["accent"], 2) if pointed and not active else qt.Qt.NoPen)
            painter.setBrush(COLORS["accent"] if active else COLORS["hover"] if pointed else COLORS["off"])
            painter.drawRoundedRect(qt.QRectF(segmentRect), 12, 12)
            color = COLORS["onAccent"] if active else COLORS["text"]
            pixmap = iconPixmap(icon, color, 30)
            if pixmap is not None:
                # the icon of the effect (the name: in the label of the row)
                painter.drawPixmap(segmentRect.center().x() - 15, segmentRect.center().y() - 15, pixmap)
            else:
                # a word: smaller when it does not fit the button
                size = 22
                while size > 14 and qt.QFontMetrics(font).horizontalAdvance(text) > segmentRect.width() - 12:
                    size -= 1
                    font.setPixelSize(size)
                painter.setFont(font)
                painter.setPen(color)
                painter.drawText(segmentRect, qt.Qt.AlignCenter, text)
                font.setPixelSize(22)
                painter.setFont(font)

    def paintSwitch(self, painter, rect, on):
        track = qt.QRectF(rect.right() - 92, rect.center().y() - 16, 64, 32)
        painter.setPen(qt.Qt.NoPen)
        painter.setBrush(COLORS["accent"] if on else COLORS["off"])
        painter.drawRoundedRect(track, 16, 16)
        painter.setBrush(COLORS["onAccent"] if on else COLORS["text"])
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
