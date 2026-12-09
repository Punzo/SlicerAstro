"""Hints in the headset: a small card beside each controller (or bare hand)
with what its buttons (or gestures) do, so the navigation is learnt in the
headset, without a manual. They follow what is in the hands:

- the controllers: their buttons (A, B, X, Y, the sticks, the grips, the
  menu button, the trigger);
- the bare hands, with their joints (VRGestures): the palm, both palms, the
  index on the panel, the pinch, the fists;
- the bare hands without their joints: the pinches of the runtime.

The line of the right trigger (or pinch) says what it does now: press the
panel, paint or erase with the brush, place or move markup points.

On at the start (the first sessions); off with Hints in the Session tab of
the panel or in the settings (Virtual reality card): VRSetup.hints. The
cards face the eyes, upright in the room, outside of each hand and below
the panel of the left hand.
"""

import qt
import slicer
import vtk

from . import VRHands, VRSetup

# the card: its width in pixels of the layout (drawn PANEL_SCALE times
# finer) and in metres; its rows (pixels); the gap between the hand and the
# inner edge of the card (m); its top above the hand (m)
CARD_PIXELS_WIDTH = 380
CARD_WIDTH_M = 0.115
TITLE_PX = 46
ROW_PX = 44
FOOTER_PX = 34
PADDING_PX = 14
KEY_WIDTH_PX = 112
GAP_M = 0.06
TOP_M = 0.015


def hintRows(hand, kind, trigger):
    """The title and the rows (key, text) of the card of a hand. kind:
    "controller", "joints" (bare hand, gestures from the joints) or "hand"
    (bare hand, the actions of the runtime); trigger: what the right
    trigger (or pinch) does now."""
    left = hand == VRHands.LEFT
    if kind == "controller":
        if left:
            return "Left controller", [
                ("Menu", "The panel on/off"),
                ("X", "Measurements on/off"),
                ("Y", "Back to the start"),
                ("Stick ↔", "Previous / next channel"),
                ("Grip", "Take the data"),
            ]
        return "Right controller", [
            ("Trigger", trigger),
            ("A", "Volume rendering on/off"),
            ("B", "Masks on/off"),
            ("Stick ↔", "Turn the data"),
            ("Stick ↕", "Zoom in / out"),
            ("Grip", "Take the data"),
            ("Both grips", "Move, turn, zoom"),
        ]
    if kind == "joints":
        if left:
            return "Left hand", [
                ("Palm", "Turn it to you: the panel"),
                ("Both palms", "Hold: back to the start"),
                ("Fist", "Take the data"),
            ]
        return "Right hand", [
            ("Index", "Touch the panel"),
            ("Pinch", trigger),
            ("Fist", "Take the data"),
            ("Both fists", "Move, turn, zoom"),
        ]
    if left:
        return "Left hand", [
            ("Pinch", "The panel on/off"),
            ("Fist", "Take the data"),
        ]
    return "Right hand", [
        ("Pinch", trigger),
        ("Fist", "Take the data"),
        ("Both fists", "Move, turn, zoom"),
    ]


def cardPixels(rows):
    """(width, height) of a card of `rows` rows (pixels of the layout)."""
    return CARD_PIXELS_WIDTH, TITLE_PX + len(rows) * ROW_PX + FOOTER_PX + PADDING_PX


class Card:
    """The card of one hand: a texture drawn with Qt on a plane."""

    def __init__(self, renderer, name):
        from . import VRControls
        self.renderer = renderer
        self.image = vtk.vtkImageData()
        self.plane = vtk.vtkPlaneSource()
        mapper = vtk.vtkPolyDataMapper()
        mapper.SetInputConnection(self.plane.GetOutputPort())
        texture = vtk.vtkTexture()
        texture.SetInputData(self.image)
        texture.InterpolateOn()
        texture.MipmapOn()
        texture.SetMaximumAnisotropicFiltering(8.0)
        texture.SetColorModeToDirectScalars()
        self.texture = texture
        actor = vtk.vtkActor()
        actor.SetMapper(mapper)
        actor.SetTexture(texture)
        actor.SetPickable(False)
        actor.SetObjectName(name)
        prop = actor.GetProperty()
        prop.SetLighting(False)
        prop.SetOpacity(0.999)  # the translucent pass: the alpha of the card
        actor.GetShaderProperty().AddFragmentShaderReplacement("//VTK::TCoord::Impl", True,
                                                               VRControls.PANEL_TEXTURE_SHADER, False)
        actor.SetVisibility(False)
        self.actor = actor
        self.content = None
        self.heightM = 0.0
        renderer.AddActor(actor)

    def setContent(self, title, rows):
        content = (title, tuple(rows))
        if content == self.content:
            return
        self.content = content
        width, height = cardPixels(rows)
        self.heightM = CARD_WIDTH_M * height / width
        # centred on its origin (m)
        self.plane.SetOrigin(-CARD_WIDTH_M / 2, -self.heightM / 2, 0.0)
        self.plane.SetPoint1(CARD_WIDTH_M / 2, -self.heightM / 2, 0.0)
        self.plane.SetPoint2(-CARD_WIDTH_M / 2, self.heightM / 2, 0.0)
        image = paintCard(title, rows)
        slicer.qMRMLUtils().qImageToVtkImageData(image, self.image)
        self.image.Modified()
        self.texture.Modified()

    def remove(self):
        self.renderer.RemoveActor(self.actor)


def paintCard(title, rows):
    """The image of a card (QImage, PANEL_SCALE times the pixels of the
    layout): the title, a row per control (its key in a badge, what it
    does), how to turn the hints off."""
    from . import VRControls
    colors = VRControls.COLORS
    scale = VRControls.PANEL_SCALE
    width, height = cardPixels(rows)
    image = qt.QImage(width * scale, height * scale, qt.QImage.Format_ARGB32)
    image.fill(qt.QColor(0, 0, 0, 0))
    painter = qt.QPainter(image)
    painter.scale(scale, scale)
    painter.setRenderHint(qt.QPainter.Antialiasing)
    painter.setRenderHint(qt.QPainter.TextAntialiasing)
    painter.setPen(qt.QPen(colors["border"], 2))
    painter.setBrush(colors["card"])
    painter.drawRoundedRect(qt.QRectF(1, 1, width - 2, height - 2), 18, 18)
    font = qt.QFont()
    font.setPixelSize(24)
    font.setBold(True)
    painter.setFont(font)
    painter.setPen(colors["accent"])
    painter.drawText(qt.QRect(PADDING_PX + 4, 6, width - 2 * PADDING_PX, TITLE_PX - 6),
                     qt.Qt.AlignLeft | qt.Qt.AlignVCenter, title)
    for index, (key, text) in enumerate(rows):
        top = TITLE_PX + index * ROW_PX
        badge = qt.QRectF(PADDING_PX, top + 5, KEY_WIDTH_PX, ROW_PX - 10)
        painter.setPen(qt.Qt.NoPen)
        painter.setBrush(colors["off"])
        painter.drawRoundedRect(badge, 10, 10)
        font.setBold(True)
        size = 19
        font.setPixelSize(size)
        while size > 13 and qt.QFontMetrics(font).horizontalAdvance(key) > KEY_WIDTH_PX - 10:
            size -= 1
            font.setPixelSize(size)
        painter.setFont(font)
        painter.setPen(colors["text"])
        painter.drawText(badge, qt.Qt.AlignCenter, key)
        font.setBold(False)
        size = 20
        font.setPixelSize(size)
        textRect = qt.QRect(PADDING_PX + KEY_WIDTH_PX + 12, top, width - KEY_WIDTH_PX - 2 * PADDING_PX - 14, ROW_PX)
        while size > 14 and qt.QFontMetrics(font).horizontalAdvance(text) > textRect.width():
            size -= 1
            font.setPixelSize(size)
        painter.setFont(font)
        painter.drawText(textRect, qt.Qt.AlignLeft | qt.Qt.AlignVCenter,
                         qt.QFontMetrics(font).elidedText(text, qt.Qt.ElideRight, textRect.width()))
    font.setPixelSize(16)
    painter.setFont(font)
    painter.setPen(colors["muted"])
    painter.drawText(qt.QRect(PADDING_PX + 4, height - FOOTER_PX - 6, width - 2 * PADDING_PX, FOOTER_PX),
                     qt.Qt.AlignLeft | qt.Qt.AlignVCenter, "Hints off: panel, Session tab")
    painter.end()
    return image


class VRHints:
    """The hint cards of a session (VRControls)."""

    def __init__(self, controls):
        self.controls = controls
        self.renderWindow = None
        self.renderer = None
        self.cards = {}

    def install(self, renderWindow):
        self.remove()
        self.renderWindow = renderWindow
        self.renderer = renderWindow.GetRenderers().GetFirstRenderer()
        for hand in (VRHands.LEFT, VRHands.RIGHT):
            self.cards[hand] = Card(self.renderer, f"AstroVRHints{VRHands.side(hand)}")

    def remove(self):
        for card in self.cards.values():
            card.remove()
        self.cards = {}
        self.renderer = None
        self.renderWindow = None

    def kind(self, hand):
        controls = self.controls
        if controls.gesturesOn(hand):
            return "joints"
        if controls.hands.tracked(hand):
            return "hand"
        return "controller"

    def triggerText(self, kind):
        """What the right trigger (or pinch) does now."""
        controls = self.controls
        brush, markups = controls.brush, controls.markups
        if brush.mode != "off":
            return f"{brush.mode.capitalize()} the mask"
        if markups.tool == "place":
            return "Place a point"
        if markups.tool == "edit":
            return "Drag a point"
        if kind == "joints":
            return "Brush, measure: see the panel"
        return "Press the panel" if kind == "controller" else "Press the item under the ray"

    def content(self, hand):
        kind = self.kind(hand)
        return hintRows(hand, kind, self.triggerText(kind))

    def update(self):
        """Before each frame: the cards beside the hands (hidden with the
        hints off, or a hand not tracked)."""
        if not self.cards:
            return
        shown = VRSetup.hints()
        for hand, card in self.cards.items():
            matrix = None
            if shown:
                # (redrawn only when it changes)
                card.setContent(*self.content(hand))
                matrix = self.cardMatrix(hand, card)
            card.actor.SetVisibility(matrix is not None)
            if matrix is not None:
                card.actor.SetUserMatrix(matrix)

    def cardMatrix(self, hand, card):
        """Card (m) to world, or None: outside of the hand (seen from the
        eyes), its top TOP_M above it, facing the eyes, upright."""
        if self.renderWindow is None:
            return None
        deviceToWorld = vtk.vtkMatrix4x4()
        if not self.renderWindow.GetDeviceToWorldMatrixForDevice(VRHands.device(hand), deviceToWorld):
            return None
        position = [deviceToWorld.GetElement(i, 3) for i in range(3)]
        scale = vtk.vtkMath.Norm([deviceToWorld.GetElement(i, 0) for i in range(3)])
        headToWorld = vtk.vtkMatrix4x4()
        if not self.renderWindow.GetDeviceToWorldMatrixForDevice(vtk.vtkEventDataDevice.HeadMountedDisplay,
                                                                 headToWorld):
            return None
        up = list(self.renderWindow.GetPhysicalViewUp())
        vtk.vtkMath.Normalize(up)
        toEyes = [headToWorld.GetElement(i, 3) - position[i] for i in range(3)]
        # the right of the eyes: x; the face to the eyes: z; upright: y
        x = [0.0, 0.0, 0.0]
        vtk.vtkMath.Cross(up, toEyes, x)
        if vtk.vtkMath.Normalize(x) < 1e-9:
            return None
        z = list(toEyes)
        vtk.vtkMath.Normalize(z)
        y = [0.0, 0.0, 0.0]
        vtk.vtkMath.Cross(z, x, y)
        side = -1.0 if hand == VRHands.LEFT else 1.0
        across = (GAP_M + CARD_WIDTH_M / 2) * scale * side
        down = (TOP_M - card.heightM / 2) * scale
        center = [position[i] + across * x[i] + down * y[i] for i in range(3)]
        matrix = vtk.vtkMatrix4x4()
        for i in range(3):
            matrix.SetElement(i, 0, x[i] * scale)
            matrix.SetElement(i, 1, y[i] * scale)
            matrix.SetElement(i, 2, z[i] * scale)
            matrix.SetElement(i, 3, center[i])
        return matrix
