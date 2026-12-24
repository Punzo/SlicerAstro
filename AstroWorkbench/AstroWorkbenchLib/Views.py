"""View bars of the Workbench: a slim bar on top of each view, on the dark
view background in both themes, replacing Slicer's view controllers.

Slice views: what the view shows (e.g. "XY · ch 59 · 132.45 km/s", "PV",
a map with its unit), orientation, layers (background, foreground and its
opacity), WCS axes, slice in 3D, fit and maximize; the slice offset slider of Slicer is shown
vertically along the right side of the view.
3D view: the volume and its rendering, look from an axis (astronomical axis
labels), reset the camera, show/hide the volume rendering, maximize."""

import time

import ctk
import qt

import slicer
import vtk

from . import Astro, VRSession

ACCENT = "#F2B24C"
# a volume rendering hidden with the eye of a 3D view bar: its view still
# shows the masks of the cube
HIDDEN_BY_EYE = "SlicerAstro.RenderingHiddenInView"


def alive(widget):
    """False for None and for a widget deleted on the C++ side (the
    workbench left: its docks are deleted, a headset session goes on)."""
    if widget is None:
        return False
    try:
        widget.objectName
    except ValueError:
        return False
    return True


def viewColor(token):
    """A view token of the theme (dark views in the dark theme, light views
    in the light theme): view, view-text, view-subtle, view-line,
    view-hover, view-groove, view-data."""
    return theme().color(token).name()


def barStyle():
    return f"""
QFrame#AstroViewBar {{ background: {viewColor("view")}; border: none;
  border-bottom: 1px solid {viewColor("view-line")}; }}
QLabel {{ background: transparent; color: {viewColor("view-text")}; font-family: "Atkinson Hyperlegible Next";
  font-size: 12px; }}
QLabel#AstroViewDetail {{ color: {viewColor("view-subtle")}; font-family: "Atkinson Hyperlegible Mono";
  font-size: 11px; }}
QToolButton {{ background: transparent; border: none; border-radius: 6px; padding: 2px; }}
QToolButton:hover {{ background: {viewColor("view-hover")}; }}
QToolButton:checked {{ background: rgba(242, 178, 76, 40); }}
QToolButton::menu-indicator {{ image: none; width: 0px; }}
"""


def sliderStyle():
    groove = viewColor("view-groove")
    return f"""
QSlider {{ background: {viewColor("view")}; }}
QSlider::groove:vertical {{ width: 4px; background: {groove}; border-radius: 2px; margin: 4px 0px; }}
QSlider::sub-page:vertical {{ background: {groove}; border-radius: 2px; }}
QSlider::add-page:vertical {{ background: {groove}; border-radius: 2px; }}
QSlider::handle:vertical {{ height: 22px; width: 10px; margin: 0px -3px; border-radius: 5px; background: {ACCENT}; }}
QSlider::handle:vertical:hover {{ background: #F6C26C; }}
"""


ONE_UP = {
    "Red": slicer.vtkMRMLLayoutNode.SlicerLayoutOneUpRedSliceView,
    "Yellow": slicer.vtkMRMLLayoutNode.SlicerLayoutOneUpYellowSliceView,
    "Green": slicer.vtkMRMLLayoutNode.SlicerLayoutOneUpGreenSliceView,
}


def theme():
    return slicer.app.property("SlicerAstroTheme")


def viewIcon(name):
    return theme().icon(name, "view-subtle")


class ElidedLabel(qt.QLabel):
    """A label of one line that never widens its view: drawn elided ("...")
    in the width it gets, or in shorter words given with setVersions(). Its
    tooltip is made from its own state: the full text when elided, then the
    explanation given with setExplanation(). The
    tooltip is never read back: the application rewrites plain tooltips as
    rich text (word wrap of CTK's tooltip trapper), so the widget's tooltip
    is not the string set."""

    def __init__(self, parent=None):
        qt.QLabel.__init__(self, parent)
        self.setSizePolicy(qt.QSizePolicy.Ignored, qt.QSizePolicy.Preferred)
        self.setMinimumWidth(0)
        self.explanation = ""
        self.elided = False
        self.shownToolTip = ""
        self.versions = []
        self.name = ""

    def setVersions(self, versions, name=""):
        """The text in several versions, from the full one to the shortest:
        the first that fits is shown. If none does, the name (the part of the
        text that is recognized when cut) is elided in the shortest version
        that has it, or the version without it is shown."""
        self.versions = list(versions)
        self.name = name
        self.text = self.versions[0]
        self.update()

    def elidedText(self):
        return self.textForWidth(max(0, self.contentsRect().width()))

    def textForWidth(self, width):
        """The text shown in a width (pixels)."""
        metrics = self.fontMetrics()

        def widthOf(text):
            return metrics.horizontalAdvance(text)
        if not self.versions or self.versions[0] != self.text:
            return metrics.elidedText(self.text, qt.Qt.ElideMiddle, width)
        named = [version for version in self.versions if self.name and self.name in version]
        for version in named or self.versions:
            if metrics.elidedText(version, qt.Qt.ElideRight, width) == version:
                return version
        if named:
            left = width - widthOf(named[-1].replace(self.name, "", 1))
            # (a few letters of the name at least)
            if left >= widthOf(self.name[:4] + "\u2026"):
                text = named[-1].replace(self.name, metrics.elidedText(self.name, qt.Qt.ElideRight, left), 1)
                if metrics.elidedText(text, qt.Qt.ElideRight, width) == text:
                    return text
        return metrics.elidedText(self.versions[-1], qt.Qt.ElideRight, width)

    def setExplanation(self, explanation):
        """Text shown in the tooltip under the full text ("" for none)."""
        self.explanation = explanation
        self.updateToolTip()

    def updateToolTip(self):
        lines = ([self.text] if self.elided or self.explanation else []) + \
            ([self.explanation] if self.explanation else [])
        toolTip = "\n".join(lines)
        if toolTip != self.shownToolTip:
            self.shownToolTip = toolTip
            self.toolTip = toolTip

    def paintEvent(self, event):
        text = self.elidedText()
        # the full text in the tooltip while elided (set only when changed)
        self.elided = text != self.text
        self.updateToolTip()
        painter = qt.QPainter(self)
        painter.setPen(self.palette.color(self.foregroundRole()))
        painter.setFont(self.font)
        painter.drawText(self.contentsRect(), qt.Qt.AlignVCenter | qt.Qt.AlignLeft, text)
        painter.end()


class RemainingTime:
    """The time left of a task from its progress (0 to 1): the rate since its
    start. None while it is too early to say (before 3% and 1 s: the first
    part of the bricks of a cube is not a fair sample of the rest). A
    progress lower than the last one starts a new task."""

    def __init__(self, clock=time.monotonic):
        self.clock = clock
        self.reset()

    def reset(self):
        self.start = None
        self.last = 0.

    def update(self, fraction):
        now = self.clock()
        if self.start is None or fraction < self.last:
            self.start, self.startFraction = now, fraction
        self.last = fraction
        elapsed = now - self.start
        done = fraction - self.startFraction
        if elapsed < 1. or done < 0.03:
            return None
        return elapsed / done * (1. - fraction)

    @staticmethod
    def text(seconds):
        """"about 1 min 20 s left" (steps of 5 s, 10 s from a minute, a minute
        from 10 minutes: the tooltip does not flicker)."""
        if seconds is None:
            return "estimating the time left"
        if seconds < 5:
            return "a few seconds left"
        if seconds < 60:
            return f"about {5 * round(seconds / 5):.0f} s left"
        if seconds < 600:
            seconds = 10 * round(seconds / 10)
            minutes, rest = divmod(seconds, 60)
            return f"about {minutes:.0f} min {rest:.0f} s left" if rest else f"about {minutes:.0f} min left"
        return f"about {round(seconds / 60):.0f} min left"


class ProgressRing(qt.QWidget):
    """A small ring filled clockwise from the top with the part done of a
    task (the bricks of a cube prepared in the background): the groove of
    the views and the accent of SlicerAstro, as the sliders of the views."""

    SIZE = 16

    def __init__(self, parent=None):
        qt.QWidget.__init__(self, parent)
        self.setFixedSize(self.SIZE, self.SIZE)
        self.fraction = 0.
        self.shownToolTip = ""

    def setFraction(self, fraction):
        fraction = min(1., max(0., float(fraction)))
        # redrawn when the arc changes by a degree at least
        if round(360 * fraction) != round(360 * self.fraction):
            self.fraction = fraction
            self.update()
        else:
            self.fraction = fraction

    def setRingToolTip(self, toolTip):
        # set only when changed (see ElidedLabel: never read back)
        if toolTip != self.shownToolTip:
            self.shownToolTip = toolTip
            self.toolTip = toolTip

    def paintEvent(self, event):
        painter = qt.QPainter(self)
        painter.setRenderHint(qt.QPainter.Antialiasing)
        width = 2.5
        rect = qt.QRectF(width / 2 + 0.5, width / 2 + 0.5, self.SIZE - width - 1, self.SIZE - width - 1)
        pen = qt.QPen(qt.QColor(viewColor("view-groove")))
        pen.setWidthF(width)
        painter.setPen(pen)
        painter.drawEllipse(rect)
        if self.fraction > 0:
            pen = qt.QPen(qt.QColor(ACCENT))
            pen.setWidthF(width)
            pen.setCapStyle(qt.Qt.RoundCap)
            painter.setPen(pen)
            # from 12 o'clock, clockwise (angles in 1/16 of a degree)
            painter.drawArc(rect, 90 * 16, -round(360 * 16 * self.fraction))
        painter.end()


def visibleBoundsIn3DView(viewNode):
    """RAS bounds of the data shown in a 3D view: the volumes rendered there,
    the masks, the points (catalogues) and the models visible in it. None if
    it shows nothing."""
    viewID = viewNode.GetID()
    bounds = [float("inf"), float("-inf")] * 3

    def add(node):
        nodeBounds = [0.0] * 6
        node.GetRASBounds(nodeBounds)
        if nodeBounds[0] > nodeBounds[1]:
            return
        for axis in range(3):
            bounds[2 * axis] = min(bounds[2 * axis], nodeBounds[2 * axis])
            bounds[2 * axis + 1] = max(bounds[2 * axis + 1], nodeBounds[2 * axis + 1])

    def shown(displayNode):
        return displayNode is not None and displayNode.GetVisibility() and displayNode.GetVisibility3D() and \
            displayNode.IsDisplayableInView(viewID)

    for displayNode in slicer.util.getNodesByClass("vtkMRMLVolumeRenderingDisplayNode"):
        volume = displayNode.GetDisplayableNode()
        if volume is not None and displayNode.GetVisibility() and displayNode.IsDisplayableInView(viewID):
            add(volume)
    for segmentation in slicer.util.getNodesByClass("vtkMRMLSegmentationNode"):
        displayNode = segmentation.GetDisplayNode()
        ids = segmentation.GetSegmentation().GetSegmentIDs() if segmentation.GetSegmentation() else []
        if shown(displayNode) and any(displayNode.GetSegmentVisibility(segmentID) for segmentID in ids):
            add(segmentation)
    for markups in slicer.util.getNodesByClass("vtkMRMLMarkupsNode"):
        if markups.GetNumberOfControlPoints() > 0 and shown(markups.GetDisplayNode()):
            add(markups)
    for model in slicer.util.getNodesByClass("vtkMRMLModelNode"):
        if not model.GetHideFromEditors() and shown(model.GetDisplayNode()):
            add(model)
    return bounds if bounds[0] <= bounds[1] else None


def fitThreeDView(threeDWidget):
    """The camera of a 3D view fitted to the data shown in it (not to the
    labels of the sky axes or other helpers of the view); Slicer's reset
    if it shows no data."""
    view = threeDWidget.threeDView()
    bounds = visibleBoundsIn3DView(threeDWidget.mrmlViewNode())
    renderer = view.renderWindow().GetRenderers().GetFirstRenderer()
    if bounds is None or renderer is None:
        view.resetFocalPoint()
        view.resetCamera()
        return
    renderer.ResetCamera(bounds)
    renderer.ResetCameraClippingRange()
    view.forceRender()


class ViewBar(qt.QFrame):
    """Base of the bars: tag, detail and tool buttons on the right."""

    def __init__(self, workbench, parent=None):
        qt.QFrame.__init__(self, parent)
        self.workbench = workbench
        self.setObjectName("AstroViewBar")
        self.setFixedHeight(28)
        self.setStyleSheet(barStyle())
        self.barLayout = qt.QHBoxLayout(self)
        self.barLayout.setContentsMargins(10, 0, 6, 0)
        self.barLayout.setSpacing(3)
        self.tag = qt.QLabel()
        self.tag.setObjectName("AstroViewTag")
        self.tag.setStyleSheet("font-weight: 700;")
        # elided: a long name never widens the view
        self.detail = ElidedLabel()
        self.detail.setObjectName("AstroViewDetail")
        self.barLayout.addWidget(self.tag)
        self.barLayout.addWidget(self.detail, 1)
        self.observers = []

    def button(self, iconName, toolTip, checkable=False, objectName=None):
        button = qt.QToolButton()
        button.setIcon(viewIcon(iconName))
        button.setIconSize(qt.QSize(15, 15))
        button.toolTip = toolTip
        button.checkable = checkable
        button.setAutoRaise(True)
        if objectName:
            button.setObjectName(objectName)
        self.barLayout.addWidget(button)
        return button

    def figureButton(self, view, objectName):
        """The camera button (C++ control of SlicerAstro, also in the view
        controllers of Slicer): the view saved as a figure."""
        button = slicer.qSlicerAstroFigureButton()
        button.setObjectName(objectName)
        button.iconColorToken = "view-subtle"
        button.setIconSize(qt.QSize(15, 15))
        button.setView(view)
        button.connect("message(QString)", lambda text: self.workbench.statusBar.showMessage(text, 15000))
        self.barLayout.addWidget(button)
        return button

    def colorBarButton(self, viewNode, objectName):
        """The toggle of the colour bar (C++ control of SlicerAstro, also in
        the view controllers of Slicer)."""
        button = slicer.qSlicerAstroColorBarButton()
        button.setObjectName(objectName)
        button.iconColorToken = "view-subtle"
        button.setIconSize(qt.QSize(15, 15))
        button.setMRMLViewNode(viewNode)
        self.barLayout.addWidget(button)
        return button

    def menuButton(self, iconName, toolTip, objectName):
        button = self.button(iconName, toolTip, objectName=objectName)
        menu = qt.QMenu(button)
        theme().applyTo(menu)
        button.setMenu(menu)
        button.setPopupMode(qt.QToolButton.InstantPopup)
        return button, menu

    def observe(self, node, event, callback):
        if node is not None:
            self.observers.append((node, node.AddObserver(event, callback)))

    def cleanup(self):
        for node, tag in self.observers:
            node.RemoveObserver(tag)
        self.observers = []


# tooltip of the beam button (as the one of Slicer's slice controller)
BEAM_TOOLTIP = "Show or hide the beam of the data (FWHM ellipse) in the bottom-left corner of the data shown"


class SliceViewBar(ViewBar):

    def __init__(self, workbench, sliceWidget, parent=None):
        ViewBar.__init__(self, workbench, parent)
        self.sliceWidget = sliceWidget
        self.sliceNode = sliceWidget.mrmlSliceNode()
        self.compositeNode = sliceWidget.mrmlSliceCompositeNode()
        self.viewName = self.sliceNode.GetLayoutName()
        self.setObjectName("AstroViewBar")
        self.setProperty("viewName", self.viewName)

        self.orientationButton, self.orientationMenu = self.menuButton(
            "viewOrientation", "Orientation of the slice: sky plane (XY) or position-velocity (XZ, ZY)",
            f"ViewOrientation_{self.viewName}")
        for orientation, text in (("XY", "XY · sky plane"), ("XZ", "XZ · position-velocity (RA)"),
                                  ("ZY", "ZY · position-velocity (Dec)")):
            action = self.orientationMenu.addAction(text)
            action.setData(orientation)
            action.connect("triggered()", lambda o=orientation: self.setOrientation(o))
        self.layersButton, self.layersMenu = self.menuButton(
            "layers", "Data shown in the view", f"ViewLayers_{self.viewName}")
        self.layersMenu.connect("aboutToShow()", self.fillLayersMenu)
        self.beamButton = self.button("beam", BEAM_TOOLTIP, True, f"ViewBeam_{self.viewName}")
        self.beamButton.connect("toggled(bool)", self.setBeamVisible)
        self.frame = None
        self.axesButton = self.button("wcsAxes", "Show the WCS axes (coordinates along the borders of the view) and the compass", True,
                                      f"ViewAxes_{self.viewName}")
        self.axesButton.connect("toggled(bool)", self.setAxesVisible)
        self.colorBar = self.colorBarButton(self.sliceNode, f"ViewColorBar_{self.viewName}")
        self.slice3DButton = self.button("sliceIn3D", "Show this slice in the 3D views", True,
                                         f"ViewSliceIn3D_{self.viewName}")
        self.slice3DButton.connect("toggled(bool)", self.setSliceVisibleIn3D)
        self.fitButton = self.button("viewFit", "Fit the data to the view (the channel is kept)", objectName=f"ViewFit_{self.viewName}")
        self.fitButton.connect("clicked()", self.fit)
        self.cameraButton = self.figureButton(sliceWidget.sliceView(), f"ViewFigure_{self.viewName}")
        self.maximizeButton = self.button("viewMaximize", "Maximize this view / back to the previous layout",
                                          objectName=f"ViewMaximize_{self.viewName}")
        self.maximizeButton.connect("clicked()", self.toggleMaximized)

        self.observe(self.sliceNode, "ModifiedEvent", self.refresh)
        self.observe(self.compositeNode, "ModifiedEvent", self.refresh)
        # the volumes shown: their beam keywords (e.g. a beam entered in the
        # Info section of data without one)
        self.beamVolumeObservers = []
        self.refresh()

    def cleanup(self):
        self.observeBeamVolumes([])
        ViewBar.cleanup(self)

    def shownVolumes(self):
        volumes = []
        for volumeID in (self.compositeNode.GetBackgroundVolumeID(), self.compositeNode.GetForegroundVolumeID()):
            volume = slicer.mrmlScene.GetNodeByID(volumeID) if volumeID else None
            if volume is not None and volume not in volumes:
                volumes.append(volume)
        return volumes

    def observeBeamVolumes(self, volumes):
        if [node for node, _ in self.beamVolumeObservers] == volumes:
            return
        for node, tag in self.beamVolumeObservers:
            node.RemoveObserver(tag)
        self.beamVolumeObservers = [(volume, volume.AddObserver(vtk.vtkCommand.ModifiedEvent, self.refreshBeam))
                                    for volume in volumes]

    def refreshBeam(self, caller=None, event=None):
        # the rule of the beam of Slicer's slice controller and of the beam
        # drawn in the view (vtkMRMLAstroVolumeNode): shown in the views of
        # the sky plane, enabled when the data shown have a beam
        self.observeBeamVolumes(self.shownVolumes())
        reason = slicer.vtkMRMLAstroVolumeNode.GetBeamUnavailableReason(self.sliceNode, self.compositeNode)
        self.beamButton.visible = self.sliceNode.GetOrientation() == "XY"
        self.beamButton.enabled = not reason
        self.beamButton.toolTip = reason or BEAM_TOOLTIP
        self.beamButton.blockSignals(True)
        self.beamButton.checked = self.sliceNode.GetAttribute("SlicerAstro.Beam") == "on"
        self.beamButton.blockSignals(False)

    def volume(self):
        volumeID = self.compositeNode.GetBackgroundVolumeID()
        return slicer.mrmlScene.GetNodeByID(volumeID) if volumeID else None

    def setBeamVisible(self, visible):
        self.sliceNode.SetAttribute("SlicerAstro.Beam", "on" if visible else "off")
        self.sliceNode.Modified()

    def updateCompass(self, volume):
        """Compass of a sky view (from the WCS), with the WCS axes."""
        if self.frame is None:
            return
        axes = self.sliceNode.GetRulerType() != slicer.vtkMRMLAbstractViewNode.RulerTypeNone
        directions = Astro.skyDirections(volume, self.sliceNode) if axes and volume is not None else None
        if directions is None:
            self.frame.setCompass(False, 0, -1, -1, 0)
            return
        north, east = directions
        self.frame.setCompass(True, north[0], north[1], east[0], east[1])

    def refresh(self, caller=None, event=None):
        volume = self.volume()
        orientation = self.sliceNode.GetOrientation()
        self.refreshBeam()
        self.updateCompass(volume)
        for button, checked in ((self.axesButton,
                                 self.sliceNode.GetRulerType() != slicer.vtkMRMLAbstractViewNode.RulerTypeNone),
                                (self.slice3DButton, bool(self.sliceNode.GetSliceVisible()))):
            button.blockSignals(True)
            button.checked = checked
            button.blockSignals(False)
        if volume is None:
            self.tag.text = orientation
            self.detail.text = "no data"
            return
        if Astro.dimensions(volume) >= 3 and orientation == "XY":
            channel = Astro.channelOfSlice(volume, self.sliceNode)
            velocities = Astro.channelVelocities(volume)
            self.tag.text = "XY"
            if 0 <= channel < len(velocities):
                self.detail.text = f"ch {channel} · {velocities[channel]:.2f} {Astro.spectralUnit(volume)}"
                # a product (e.g. a smoothed copy): its name, so that the
                # views can be told apart
                if volume is not self.workbench.activeVolume():
                    self.detail.setVersions([f"{volume.GetName()} · {self.detail.text}", self.detail.text],
                                            volume.GetName())
            else:
                self.detail.text = volume.GetName()
        elif Astro.dimensions(volume) >= 3:
            self.tag.text = "PV"
            self.detail.setVersions([f"{orientation} · {volume.GetName()}", orientation], volume.GetName())
        else:
            self.tag.text = volume.GetName()
            self.detail.text = Astro.displayUnit(Astro.attribute(volume, "BUNIT", ""))
        layoutNode = slicer.app.layoutManager().layoutLogic().GetLayoutNode()
        maximized = layoutNode.GetViewArrangement() == ONE_UP.get(self.viewName)
        self.maximizeButton.setIcon(viewIcon("viewRestore" if maximized else "viewMaximize"))

    def setOrientation(self, orientation):
        # another orientation first: the slice is recomputed for the data
        self.sliceNode.SetOrientation("XZ" if orientation == "XY" else "XY")
        self.sliceNode.SetOrientation(orientation)
        self.fit()

    def fillLayersMenu(self):
        self.layersMenu.clear()
        volumes = Astro.astroVolumes(slicer.mrmlScene)
        background = self.layersMenu.addMenu("Background")
        foreground = self.layersMenu.addMenu("Foreground")
        none = foreground.addAction("None")
        none.checkable = True
        none.checked = not self.compositeNode.GetForegroundVolumeID()
        none.connect("triggered()", lambda: self.compositeNode.SetForegroundVolumeID(None))
        for volume in volumes:
            # background: the view is kept for data on the same grid (fitted
            # otherwise); foreground: over the background, the view kept
            action = background.addAction(volume.GetName())
            action.checkable = True
            action.checked = self.compositeNode.GetBackgroundVolumeID() == volume.GetID()
            action.connect("triggered()", lambda v=volume: self.workbench.showInSliceView(
                self.sliceNode, self.compositeNode, v, clearForeground=False))
            action = foreground.addAction(volume.GetName())
            action.checkable = True
            action.checked = self.compositeNode.GetForegroundVolumeID() == volume.GetID()
            action.connect("triggered()", lambda v=volume: self.compositeNode.SetForegroundVolumeID(v.GetID()))
        self.layersMenu.addSeparator()
        opacity = qt.QWidgetAction(self.layersMenu)
        row = qt.QWidget()
        rowLayout = qt.QHBoxLayout(row)
        rowLayout.setContentsMargins(10, 4, 10, 4)
        label = qt.QLabel("Foreground opacity")
        label.setProperty("astroRole", "label")
        slider = qt.QSlider(qt.Qt.Horizontal)
        slider.setRange(0, 100)
        slider.value = int(round(self.compositeNode.GetForegroundOpacity() * 100))
        slider.connect("valueChanged(int)", lambda value: self.compositeNode.SetForegroundOpacity(value / 100.0))
        rowLayout.addWidget(label)
        rowLayout.addWidget(slider)
        opacity.setDefaultWidget(row)
        self.layersMenu.addAction(opacity)

    def setAxesVisible(self, visible):
        """WCS axes of the view (SlicerAstro draws them with the ruler type)."""
        self.sliceNode.SetRulerType(slicer.vtkMRMLAbstractViewNode.RulerTypeThin if visible
                                    else slicer.vtkMRMLAbstractViewNode.RulerTypeNone)

    def setSliceVisibleIn3D(self, visible):
        self.sliceNode.SetSliceVisible(visible)

    def fit(self):
        self.workbench.fitSliceView(self.sliceNode)

    def toggleMaximized(self):
        oneUp = ONE_UP.get(self.viewName)
        if oneUp is not None:
            self.workbench.toggleMaximized(oneUp)


VR_TOOLTIP = ("Virtual reality: this 3D view in the headset, the data in a crystal ball under the Milky Way "
              "(backend and test of the headset in the settings)")


def warningIcon(name, size=15):
    """An icon of the view bars with a warning badge (the theme's warn
    colour) on its lower right corner."""
    scale = 3
    pixmap = qt.QPixmap(size * scale, size * scale)
    pixmap.fill(qt.Qt.transparent)
    painter = qt.QPainter(pixmap)
    painter.setRenderHint(qt.QPainter.Antialiasing)
    painter.drawPixmap(0, 0, viewIcon(name).pixmap(size * scale, size * scale))
    badge = int(size * scale * 0.62)
    left = size * scale - badge
    # a disc of the bar colour under the badge: it reads on the icon
    painter.setPen(qt.Qt.NoPen)
    painter.setBrush(theme().color("view"))
    painter.drawEllipse(qt.QRectF(left - 1, left - 1, badge + 2, badge + 2))
    painter.drawPixmap(left, left, theme().icon("warning", "warn").pixmap(badge, badge))
    painter.end()
    pixmap.setDevicePixelRatio(scale)
    return qt.QIcon(pixmap)


class ThreeDViewBar(ViewBar):

    def __init__(self, workbench, threeDWidget, parent=None):
        ViewBar.__init__(self, workbench, parent)
        self.threeDWidget = threeDWidget
        self.viewNode = threeDWidget.mrmlViewNode()
        self.tag.text = "3D"
        self.visibilityButton = self.button("eye", "Show or hide the volume rendering (the masks stay shown)", True,
                                            "View3DVisibility")
        self.visibilityButton.connect("toggled(bool)", self.setRenderingVisible)
        # the 3D resolution element (beam x spectral resolution): the C++
        # control of SlicerAstro, also in the 3D view controllers of Slicer
        self.beam3DButton = slicer.qSlicerAstroBeam3DButton()
        self.beam3DButton.setObjectName("View3DBeam")
        self.beam3DButton.iconColorToken = "view-subtle"
        self.beam3DButton.setIconSize(qt.QSize(15, 15))
        self.beam3DButton.setMRMLViewNode(self.viewNode)
        self.barLayout.addWidget(self.beam3DButton)
        # the coordinate axes around the data (WCS), also a C++ control
        self.wcsAxesButton = slicer.qSlicerAstroAxes3DButton()
        self.wcsAxesButton.setObjectName("View3DWcsAxes")
        self.wcsAxesButton.iconColorToken = "view-subtle"
        self.wcsAxesButton.setIconSize(qt.QSize(15, 15))
        self.wcsAxesButton.setMRMLViewNode(self.viewNode)
        self.barLayout.insertWidget(self.barLayout.indexOf(self.beam3DButton), self.wcsAxesButton)
        self.colorBar = self.colorBarButton(self.viewNode, "View3DColorBar")
        self.axesButton, self.axesMenu = self.menuButton(
            "viewOrientation", "Look from: the camera turned to a side of the data (north, south, east, west, "
            "along the spectral axis)", "View3DAxes")
        self.axesMenu.connect("aboutToShow()", self.fillAxesMenu)
        self.resetButton = self.button("viewFit", "Fit the data to the view (camera reset to the data)",
                                       objectName="View3DReset")
        self.resetButton.connect("clicked()", self.resetCamera)
        self.cameraButton = self.figureButton(threeDWidget.threeDView(), "View3DFigure")
        # virtual reality: this view in the headset (SlicerVirtualReality;
        # on macOS, without it, a click tells that it is not available)
        self.vrButton = self.button("headset", VR_TOOLTIP, True, "View3DVirtualReality")
        self.vrButton.connect("toggled(bool)", self.setVirtualReality)
        VRSession.session().addListener(self.onVirtualRealityChanged)
        self.maximizeButton = self.button("viewMaximize", "Maximize this view / back to the previous layout",
                                          objectName="View3DMaximize")
        self.maximizeButton.connect("clicked()", self.toggleMaximized)
        # cubes larger than the graphics card memory are rendered from bricks
        # in memory: their state after the name, read after each render (every
        # 100 ms while the bricks are prepared, see the volume rendering
        # displayable manager)
        self.renderingState = ("", "")
        # the part of the bricks prepared, in a ring after the tag (None: no
        # bricks being prepared); the time left in its tooltip
        self.buildProgress = None
        self.remainingTime = RemainingTime()
        self.progressRing = ProgressRing()
        self.progressRing.setObjectName("View3DBuildProgress")
        self.progressRing.hide()
        self.barLayout.insertWidget(1, self.progressRing)
        self.observe(threeDWidget.threeDView().renderWindow(), vtk.vtkCommand.EndEvent, self.updateRenderingState)
        self.refresh()

    def volumeMapper(self):
        """The GPU ray casting mapper of the cube in this view, if any."""
        volume = self.shownVolume()
        image = volume.GetImageData() if volume is not None else None
        if image is None or not self.isRenderedHere():
            return None
        # what is drawn now: the displayable manager may not know yet a cube
        # just shown (it reports an error for the volumes that it does not draw)
        props = self.threeDWidget.threeDView().renderWindow().GetRenderers().GetFirstRenderer().GetVolumes()
        for index in range(props.GetNumberOfItems()):
            prop = props.GetItemAsObject(index)
            mapper = prop.GetMapper()
            if prop.GetVisibility() and hasattr(mapper, "GetOutOfCoreActive") and mapper.GetInput() is image:
                return mapper
        return None

    def renderingStateOf(self, mapper):
        """(text, tooltip) of a cube rendered out of core, empty otherwise."""
        if mapper is None or not mapper.GetOutOfCoreActive():
            return "", ""
        memory = mapper.GetGPUMemoryInBytes()
        setting = int(qt.QSettings().value("SlicerAstro/GPUMemoryMegabytes", 0) or 0)
        card = (f"{memory / 2**30:.1f} GB" if memory > 0 else "not reported by the driver") + \
            (" (set in the settings)" if setting > 0 else "")
        toolTip = ("Cube larger than the graphics card: rendered from bricks kept in memory, at the "
                   f"resolution of the screen; finer bricks follow in the next frames.\nGraphics card memory: {card}.")
        resolution = self.resolutionText(mapper.GetOutOfCoreFinestDrawnLevel(),
                                         mapper.GetOutOfCoreCoarsestDrawnLevel())
        if getattr(mapper, "GetOutOfCoreBuildFailed", lambda: False)():
            if resolution:
                # drawn from the levels made for another blend mode
                return f"bricks, {resolution}", (
                    "The coarser levels of the cube for this kind of 3D rendering (e.g. maximum intensity) do not fit "
                    "in the free memory (RAM) of this computer: the cube is drawn from those of the previous kind, less "
                    "exact until you zoom in. Close other data or applications and choose the rendering again.\n"
                    f"Graphics card memory: {card}.")
            return "not enough RAM for 3D", (
                "The coarser levels of the cube, needed to draw it in 3D, do not fit in the free memory (RAM) of this "
                "computer. Close other data or applications and show the cube again, or open a part of it. "
                "The slice views and the measurements are not affected.")
        if mapper.GetOutOfCoreBuilding():
            return f"preparing bricks {100 * mapper.GetOutOfCoreBuildProgress():.0f}%", toolTip
        state = "refining" if mapper.GetOutOfCoreRefinementPending() else "bricks"
        if resolution:
            state += f", {resolution}"
            toolTip += ("\nResolution shown: the fraction of the resolution of the cube (1/4: a voxel drawn for "
                        "4 along the axes reduced); zoom in for finer bricks.")
        return state, toolTip

    @staticmethod
    def resolutionText(finest, coarsest):
        """"full resolution", "1/4 resolution", "full to 1/8 resolution" for the
        levels of the bricks drawn (0: full resolution); "" for none."""
        if finest < 0:
            return ""

        def fraction(level):
            return "full" if level == 0 else f"1/{2 ** level}"
        if coarsest <= finest:
            return f"{fraction(finest)} resolution"
        return f"{fraction(finest)} to {fraction(coarsest)} resolution"

    def updateRenderingState(self, caller=None, event=None):
        mapper = self.volumeMapper()
        state = self.renderingStateOf(mapper)
        building = state[0].startswith("preparing bricks")
        progress = mapper.GetOutOfCoreBuildProgress() if building else None
        if progress is None:
            self.remainingTime.reset()
        self.buildProgress = progress
        if state != self.renderingState:
            self.renderingState = state
            self.refresh()
        else:
            self.updateProgressRing()

    def updateProgressRing(self):
        """The ring while the bricks of the shown cube are prepared (the
        rendering shown), with the time left in its tooltip."""
        displayNode = self.renderingDisplayNode()
        shown = self.buildProgress is not None and displayNode is not None and bool(displayNode.GetVisibility())
        self.progressRing.setVisible(shown)
        if not shown:
            return
        self.progressRing.setFraction(self.buildProgress)
        left = RemainingTime.text(self.remainingTime.update(self.buildProgress))
        self.progressRing.setRingToolTip(
            f"Preparing the bricks of the cube in the background: {100 * self.buildProgress:.0f}%, {left}.\n"
            "The cube is drawn in the 3D view when they are ready; SlicerAstro can be used meanwhile.")

    def shownVolume(self):
        """The cube rendered in this view (e.g. a smoothed copy shown in
        place of the dataset), otherwise the active dataset."""
        visibility = getattr(self.workbench, "visibility", None)
        shown = None
        if visibility is not None:
            shown = visibility.renderedVolume(self.viewNode.GetID())
            if shown is None:
                # hidden here with the eye: the eye shows it again
                shown = visibility.hiddenVolume(self.viewNode.GetID())
        return shown if shown is not None else self.workbench.activeVolume()

    def renderingDisplayNode(self):
        volume = self.shownVolume()
        if volume is None:
            return None
        logic = slicer.modules.volumerendering.logic()
        return logic.GetFirstVolumeRenderingDisplayNode(volume)

    def isRenderedHere(self):
        """True if the cube of the bar is drawn in this view: with several 3D
        views, a cube can be shown in some of them only."""
        displayNode = self.renderingDisplayNode()
        return displayNode is not None and bool(displayNode.GetVisibility()) and \
            displayNode.IsDisplayableInView(self.viewNode.GetID())

    def refresh(self, caller=None, event=None):
        volume = self.shownVolume()
        displayNode = self.renderingDisplayNode()
        rendered = self.isRenderedHere()
        name = volume.GetName() if volume is not None else "no data"
        presetNode = volume.GetPresetNode() if volume is not None else None
        preset = presetNode.GetName() if displayNode is not None and presetNode is not None else ""
        state, stateToolTip = self.renderingState
        if not state or not rendered:
            state, stateToolTip = "", ""
        # in a narrow view: without the preset, then the state in fewer words,
        # then the name elided; the state (e.g. the resolution drawn) is
        # always readable
        versions = [[name, preset, state], [name, state]]
        if state:
            shortState = state.replace(" resolution", "").replace("preparing bricks", "bricks")
            versions += [[name, shortState], [shortState]]
        self.detail.setVersions([" · ".join(part for part in version if part) for version in versions], name)
        # the state explained in the tooltip, under the full text
        self.detail.setExplanation(stateToolTip)
        self.updateProgressRing()
        self.visibilityButton.blockSignals(True)
        self.visibilityButton.checked = rendered
        self.visibilityButton.setIcon(viewIcon("eye" if self.visibilityButton.checked else "eyeOff"))
        self.visibilityButton.blockSignals(False)
        layoutNode = slicer.app.layoutManager().layoutLogic().GetLayoutNode()
        maximized = layoutNode.GetViewArrangement() == \
            self.workbench.oneUpThreeDLayout(self.viewNode.GetLayoutName())
        self.maximizeButton.setIcon(viewIcon("viewRestore" if maximized else "viewMaximize"))
        self.updateVirtualRealityIcon()

    def setRenderingVisible(self, visible):
        """Only the volume rendering, in this view: the masks of the cube
        stay in the view (marked on the display node, see
        ViewVisibility.viewsShowing), another 3D view of the layout showing
        the cube keeps it."""
        displayNode = self.renderingDisplayNode()
        if displayNode is not None:
            volume, visibility = self.shownVolume(), self.workbench.visibility
            otherViews = self.workbench.otherThreeDViews(self.viewNode.GetID())
            others = [viewID for viewID in otherViews if displayNode.IsDisplayableInView(viewID)]
            if visible and not displayNode.GetVisibility() and displayNode.GetAttribute(HIDDEN_BY_EYE):
                # hidden with the eye of the other views too: it stays so
                for viewID in others:
                    visibility.hideInView(volume, viewID)
            elif not visible and others and displayNode.GetVisibility():
                visibility.hideInView(volume, self.viewNode.GetID())
                self.refresh()
                return
            elif not visible and otherViews:
                # one of several 3D views, the only one showing the cube: the
                # eye shows it again (not the active dataset)
                visibility.hidden[self.viewNode.GetID()] = volume.GetID()
            if visible and not displayNode.IsDisplayableInView(self.viewNode.GetID()):
                # shown only in other 3D views until now (hidden here with
                # the eye: the camera is kept)
                visibility.renderInView(volume, self.viewNode.GetID(),
                                        centerCamera=visibility.hiddenVolume(self.viewNode.GetID()) is None)
            if visible:
                displayNode.RemoveAttribute(HIDDEN_BY_EYE)
            else:
                displayNode.SetAttribute(HIDDEN_BY_EYE, "1")
            displayNode.SetVisibility(visible)
        self.refresh()

    def fillAxesMenu(self):
        self.axesMenu.clear()
        # axis labels of the view (astronomical labels set by SlicerAstro);
        # label order of the view node: -x +x -y +y -z +z
        axes = ((ctk.ctkAxesWidget.Right, 1), (ctk.ctkAxesWidget.Left, 0), (ctk.ctkAxesWidget.Anterior, 3),
                (ctk.ctkAxesWidget.Posterior, 2), (ctk.ctkAxesWidget.Superior, 5), (ctk.ctkAxesWidget.Inferior, 4))
        view = self.threeDWidget.threeDView()
        for axis, labelIndex in axes:
            label = self.viewNode.GetAxisLabel(labelIndex)
            action = self.axesMenu.addAction(f"From {label}")
            action.connect("triggered()", lambda a=axis: view.lookFromAxis(a))

    def setVirtualReality(self, on):
        """This view in the headset (the shown cube in the orb), or
        back from the headset. The reason in the status bar when it cannot
        start."""
        session = VRSession.session()
        if bool(on) == session.isRunning() and (not on or session.viewNode is self.viewNode):
            return
        if not on:
            session.stop()
            return
        if session.isRunning():
            session.stop()
        volume = self.shownVolume()
        bounds = None
        if volume is not None:
            bounds = [0.0] * 6
            volume.GetRASBounds(bounds)

        # A in the headset: the eye of this bar (the masks of the cube stay)
        def renderingVisible():
            displayNode = self.renderingDisplayNode()
            return displayNode is not None and bool(displayNode.GetVisibility())
        session.controls.setRenderingControl(renderingVisible, self.setRenderingVisible)

        # the left stick in the headset: the channel of the scrubber, its
        # map (the XY view) as a plane in the 3D views
        def scrubberBar():
            bar = getattr(self.workbench, "scrubberBar", None)
            if not alive(bar) or not alive(getattr(bar, "scrubber", None)):
                return None
            return bar if bar.volume is not None and bar.scrubber.count() > 0 else None

        def stepChannel(delta):
            bar = scrubberBar()
            if bar is not None:
                scrubber = bar.scrubber
                scrubber.setCurrentIndex(max(0, min(scrubber.count() - 1, scrubber.currentIndex + delta)))

        def channelText():
            bar = scrubberBar()
            if bar is None:
                return ""
            channel = bar.scrubber.currentIndex
            velocities = Astro.channelVelocities(bar.volume)
            if 0 <= channel < len(velocities):
                return f"ch {channel} · {velocities[channel]:.1f} {Astro.spectralUnit(bar.volume)}"
            return f"ch {channel}"

        def channelPlaneShown():
            bar = scrubberBar()
            return bar is not None and bar.sliceNode is not None and bool(bar.sliceNode.GetSliceVisible())

        def setChannelPlaneShown(shown):
            bar = scrubberBar()
            if bar is not None and bar.sliceNode is not None:
                bar.sliceNode.SetSliceVisible(shown)
        session.controls.setChannelControl(stepChannel, channelText, channelPlaneShown, setChannelPlaneShown)

        session.controls.setMaskControl(self.maskEditor)
        session.controls.setSegmentControl(self.maskSegments, self.selectMaskSegment, self.addMaskSegment)
        session.controls.setMeasureControl(self.selectMeasure)
        # the start blocks the application (the connection above all): its
        # steps in a dialog with Cancel, closed when in the headset; a
        # failure in a box of its own
        box = self.virtualRealityBox()
        self.vrCancelled = False
        # Cancel, Escape or the close button of the dialog: the start stops
        # at its next step (a click during the connection, which blocks the
        # application, counts when the runtime answers)
        box.connect("finished(int)", lambda result: setattr(self, "vrCancelled", True))

        def progress(step, text):
            if alive(box) and alive(self.vrProgressBar):
                self.vrProgressBar.setValue(step)
                self.vrProgressLabel.setText(text)
            # painted before the next step; the dialog is modal: only its
            # Cancel is clicked meanwhile
            for _ in range(2):
                slicer.app.processEvents()
            return not self.vrCancelled

        started = session.start(self.viewNode, bounds, progress)
        if alive(box):
            box.close()
        if started:
            return
        statusBar = getattr(self.workbench, "statusBar", None)
        if alive(statusBar):
            statusBar.showMessage(session.lastMessage, 15000)
        if session.lastError is not None:
            self.showVirtualRealityError(session.lastError)

    def virtualRealityMessageBox(self, modality):
        """A message box of virtual reality (the start, its failure): the
        one shown before is closed."""
        old = getattr(self, "vrErrorBox", None)
        if alive(old):
            old.close()
        box = ctk.ctkMessageBox(slicer.util.mainWindow())
        box.setObjectName("VirtualRealityErrorBox")
        theme().applyToDialog(box)
        box.setAttribute(qt.Qt.WA_DeleteOnClose)
        box.setWindowTitle("Virtual reality")
        box.setWindowModality(modality)
        self.vrErrorBox = box
        return box

    def virtualRealityBox(self):
        """The dialog of the start of the headset (the user asked for it,
        2026-12-09): a progress bar and Cancel while it starts. Modal for
        the application: the start blocks it anyway, and nothing else is
        clicked meanwhile (a second start)."""
        box = self.virtualRealityMessageBox(qt.Qt.ApplicationModal)
        # the icon and both texts before the progress: setting them lays the
        # box out again (the box keeps its size after: the step is in a
        # label of its own, one line)
        box.setIcon(qt.QMessageBox.Information)
        box.setText("Starting virtual reality")
        box.setInformativeText("Connecting to the headset can take a few seconds.")
        progress = qt.QWidget()
        progress.setObjectName("VirtualRealityProgress")
        column = qt.QVBoxLayout(progress)
        column.setContentsMargins(0, 6, 0, 0)
        label = qt.QLabel("Checking the virtual reality runtime…")
        label.setObjectName("VirtualRealityProgressLabel")
        bar = qt.QProgressBar()
        bar.setObjectName("VirtualRealityProgressBar")
        bar.setRange(0, VRSession.START_STEPS)
        bar.setValue(0)
        bar.setTextVisible(False)
        column.addWidget(label)
        column.addWidget(bar)
        progress.setMinimumWidth(420)
        layout = box.layout()
        layout.addWidget(progress, layout.rowCount(), 0, 1, layout.columnCount())
        box.setStandardButtons(qt.QMessageBox.Cancel)
        theme().applyToDialog(box)
        self.vrProgress = progress
        self.vrProgressLabel = label
        self.vrProgressBar = bar
        box.show()
        for _ in range(2):
            slicer.app.processEvents(qt.QEventLoop.ExcludeUserInputEvents)
        return box

    def showVirtualRealityError(self, error):
        """Why the headset could not start: a few words, what to do, and
        everything known in the details. A new box, everything set before
        it is shown: on Wayland a box shown a moment before (the progress)
        and resized gets its first size back from the compositor, which
        cut the text. Not modal for the application."""
        box = self.virtualRealityMessageBox(qt.Qt.NonModal)
        box.setIcon(qt.QMessageBox.Warning)
        box.setText(error["text"])
        box.setInformativeText(error["informative"])
        box.setDetailedText(error["details"])
        box.setStandardButtons(qt.QMessageBox.Ok)
        theme().applyToDialog(box)
        box.show()
        return box

    def masksSection(self):
        """The Masks section of the Mask tab, or None (the workbench left)."""
        inspector = getattr(self.workbench, "inspector", None)
        masks = getattr(inspector, "masksWidget", None)
        return masks if alive(masks) else None

    def maskSegments(self):
        """The segments of the mask of the data shown, [(segmentID, name,
        (r, g, b))], and the one painted: the one of the Segment Editor when
        editing, else the one selected in the Mask tab, else the first. Read
        only: the editing is not started."""
        masks = self.masksSection()
        mask = masks.maskNode() if masks is not None else None
        segmentation = mask.GetSegmentation() if mask is not None else None
        if segmentation is None:
            return [], None
        segments = []
        for segmentID in segmentation.GetSegmentIDs():
            segment = segmentation.GetSegment(segmentID)
            if segment is not None:
                segments.append((segmentID, segment.GetName(), tuple(segment.GetColor())))
        ids = [segment[0] for segment in segments]
        current = None
        if masks.isEditing() and masks.segmentEditor() is not None:
            current = masks.segmentEditor().currentSegmentID()
        if current not in ids:
            selected = [segmentID for segmentID in masks.selectedSegmentIDs() if segmentID in ids]
            current = selected[0] if selected else (ids[0] if ids else None)
        return segments, current

    def selectMeasure(self, node):
        """The markup chosen in the headset: selected in the Measure tab
        (its values shown), if the workbench is there."""
        inspector = getattr(self.workbench, "inspector", None)
        measureList = getattr(inspector, "measureList", None)
        if alive(measureList) and node is not None and measureList.selectedNode() is not node:
            measureList.refresh()
            measureList.select(node)

    def selectMaskSegment(self, segmentID):
        """The segment painted in the headset: the one of the Segment Editor
        of the Mask tab (editing started; the table selects it too)."""
        editor = self.maskEditor()
        if editor is not None and segmentID:
            editor.setCurrentSegmentID(segmentID)

    def addMaskSegment(self):
        """A new segment in the mask of the data shown (the mask made if it
        has none; a colour of the theme), painted from now on."""
        masks = self.masksSection()
        if masks is None:
            return None
        if not masks.isEditing():
            masks.setEditing(True)
        segmentID = masks.addSegment()
        if segmentID:
            self.selectMaskSegment(segmentID)
        return segmentID or None

    def maskEditor(self):
        """The mask brush in the headset: the Segment Editor of the Mask tab
        on the mask of the data shown (editing started; a segment selected,
        added if the mask has none), or None."""
        masks = self.masksSection()
        if masks is None:
            return None
        if not masks.isEditing():
            masks.setEditing(True)
        editor = masks.segmentEditor()
        if editor is None or editor.segmentationNode() is None:
            return None
        if not editor.currentSegmentID():
            segmentIDs = list(masks.selectedSegmentIDs())
            if not segmentIDs:
                segmentIDs = list(editor.segmentationNode().GetSegmentation().GetSegmentIDs())
            if not segmentIDs:
                segmentIDs = [masks.addSegment()]
            editor.setCurrentSegmentID(segmentIDs[0])
        return editor

    def virtualRealityFailed(self):
        """The last try of this view to reach the headset failed: the
        failure (VRSession.lastError), or None."""
        session = VRSession.session()
        error = session.lastError
        if session.isRunning() or error is None or error.get("viewNodeID") != self.viewNode.GetID():
            return None
        return error

    def updateVirtualRealityIcon(self):
        failed = self.virtualRealityFailed()
        self.vrButton.setIcon(warningIcon("headset") if failed is not None else viewIcon("headset"))

    def onVirtualRealityChanged(self, running, message):
        mine = running and VRSession.session().viewNode is self.viewNode
        self.vrButton.blockSignals(True)
        self.vrButton.checked = mine
        self.vrButton.blockSignals(False)
        failed = self.virtualRealityFailed()
        if mine:
            toolTip = f"{message} · click to leave virtual reality"
        elif failed is not None:
            toolTip = f"{VR_TOOLTIP}\n\u26a0 {failed['text']} {failed['informative']}\nClick to try again."
        else:
            toolTip = f"{VR_TOOLTIP}\n{message}" if message and not running else VR_TOOLTIP
        self.vrButton.toolTip = toolTip
        self.updateVirtualRealityIcon()

    def cleanup(self):
        VRSession.session().removeListener(self.onVirtualRealityChanged)
        ViewBar.cleanup(self)

    def resetCamera(self):
        fitThreeDView(self.threeDWidget)

    def toggleMaximized(self):
        self.workbench.toggleMaximized(self.workbench.oneUpThreeDLayout(self.viewNode.GetLayoutName()))



def _rgb(hexColor):
    color = qt.QColor(hexColor)
    return color.red(), color.green(), color.blue()


class PlotViewBar(ViewBar):
    """Plot view: the chart shown (spectrum of the cube or profiles), fit
    and maximize. The chart is drawn on the view background with the text
    and lines of the view bars (dark or light, as the theme)."""

    def __init__(self, workbench, plotWidget, parent=None):
        ViewBar.__init__(self, workbench, parent)
        self.plotWidget = plotWidget
        self.viewNode = plotWidget.mrmlPlotViewNode()
        self.tag.text = "PLOT"
        self.fitButton = self.button("viewFit", "Fit the plot to its data", objectName="ViewPlotFit")
        self.fitButton.connect("clicked()", lambda: self.plotWidget.plotView().fitToContent())
        self.maximizeButton = self.button("viewMaximize", "Maximize this view / back to the views with a plot",
                                          objectName="ViewPlotMaximize")
        self.maximizeButton.connect("clicked()", self.toggleMaximized)
        self.observe(self.viewNode, vtk.vtkCommand.ModifiedEvent, self.refresh)
        self.saved = None
        self.applyChartStyle()
        self.refresh()

    def chart(self):
        view = self.plotWidget.plotView()
        return view.chart() if view is not None else None

    def renderer(self, chart):
        scene = chart.GetScene() if chart is not None else None
        return scene.GetRenderer() if scene is not None else None

    def chartParts(self, chart):
        axes = [chart.GetAxis(index) for index in range(4)]
        return [axis for axis in axes if axis is not None]

    def applyChartStyle(self):
        """The view colours of the theme: background, text, dim grid (Slicer's
        values kept to be restored when leaving the Workbench)."""
        chart = self.chart()
        if chart is None:
            return
        view = _rgb(viewColor("view"))
        text = [value / 255.0 for value in _rgb(viewColor("view-text"))]
        subtle = [value / 255.0 for value in _rgb(viewColor("view-subtle"))]
        line = _rgb(viewColor("view-line"))
        grid = _rgb(viewColor("view-hover"))
        if self.saved is None:
            background = chart.GetBackgroundBrush().GetColorObject()
            self.saved = {
                "background": (background.GetRed(), background.GetGreen(), background.GetBlue(),
                               background.GetAlpha()),
                "title": chart.GetTitleProperties().GetColor(),
                "legend": chart.GetLegend().GetLabelProperties().GetColor(),
                "renderer": self.renderer(chart).GetBackground() if self.renderer(chart) is not None else None,
                "axes": [],
            }
            for axis in self.chartParts(chart):
                pen = axis.GetPen().GetColorObject()
                gridPen = axis.GetGridPen().GetColorObject()
                self.saved["axes"].append({
                    "title": axis.GetTitleProperties().GetColor(),
                    "label": axis.GetLabelProperties().GetColor(),
                    "pen": (pen.GetRed(), pen.GetGreen(), pen.GetBlue(), pen.GetAlpha()),
                    "grid": (gridPen.GetRed(), gridPen.GetGreen(), gridPen.GetBlue(), gridPen.GetAlpha()),
                })
        chart.GetBackgroundBrush().SetColor(*view, 255)
        # the renderer too: an empty plot (no chart) shows only the renderer
        renderer = self.renderer(chart)
        if renderer is not None:
            renderer.SetBackground(*[value / 255.0 for value in view])
        chart.GetTitleProperties().SetColor(*text)
        chart.GetLegend().GetLabelProperties().SetColor(*text)
        chart.GetLegend().GetBrush().SetColor(*view, 220)
        chart.GetLegend().GetPen().SetColor(*line, 255)
        for axis in self.chartParts(chart):
            axis.GetTitleProperties().SetColor(*subtle)
            axis.GetLabelProperties().SetColor(*subtle)
            axis.GetPen().SetColor(*line, 255)
            axis.GetGridPen().SetColor(*grid, 255)
        self.renderPlot(chart)

    def restoreChartStyle(self):
        chart = self.chart()
        if chart is None or self.saved is None:
            return
        chart.GetBackgroundBrush().SetColor(*self.saved["background"])
        renderer = self.renderer(chart)
        if renderer is not None and self.saved.get("renderer") is not None:
            renderer.SetBackground(*self.saved["renderer"])
        chart.GetTitleProperties().SetColor(*self.saved["title"])
        chart.GetLegend().GetLabelProperties().SetColor(*self.saved["legend"])
        chart.GetLegend().GetBrush().SetColor(255, 255, 255, 255)
        chart.GetLegend().GetPen().SetColor(0, 0, 0, 255)
        for axis, saved in zip(self.chartParts(chart), self.saved["axes"]):
            axis.GetTitleProperties().SetColor(*saved["title"])
            axis.GetLabelProperties().SetColor(*saved["label"])
            axis.GetPen().SetColor(*saved["pen"])
            axis.GetGridPen().SetColor(*saved["grid"])
        self.saved = None
        self.renderPlot(chart)

    def renderPlot(self, chart):
        if chart.GetScene() is not None:
            chart.GetScene().SetDirty(True)
        self.plotWidget.plotView().update()

    def refresh(self, caller=None, event=None):
        chartID = self.viewNode.GetPlotChartNodeID() if self.viewNode is not None else None
        chart = slicer.mrmlScene.GetNodeByID(chartID) if chartID else None
        title = chart.GetTitle() if chart is not None else ""
        self.detail.text = title or (chart.GetName() if chart is not None else
                                     "no profile yet · compute one in Process › Profiles")
        layoutNode = slicer.app.layoutManager().layoutLogic().GetLayoutNode()
        maximized = layoutNode.GetViewArrangement() == slicer.vtkMRMLLayoutNode.SlicerLayoutOneUpPlotView
        self.maximizeButton.setIcon(viewIcon("viewRestore" if maximized else "viewMaximize"))

    def toggleMaximized(self):
        self.workbench.toggleMaximized(slicer.vtkMRMLLayoutNode.SlicerLayoutOneUpPlotView)

    def cleanup(self):
        self.restoreChartStyle()
        ViewBar.cleanup(self)


class ViewDecorator:
    """Installs the view bars and the vertical slice sliders on the views
    (also on views created later by a change of layout) and removes them."""

    def __init__(self, workbench):
        self.workbench = workbench
        self.bars = {}
        self.frames = {}
        self.saved = {}
        self.viewport = None

    def rekey(self, prefix, count, widgetAt):
        """The bars and frames of the 3D (or plot) views keyed by the index of
        their view now: a view added by a module (e.g. a 3D view of a panel)
        shifts the indices of the others. Bars of views gone are dropped."""
        owned = []
        for key in [key for key in self.bars if key.startswith(prefix)]:
            owned.append((key, self.bars.pop(key), self.frames.pop(key, None), self.saved.pop(key, None)))
        renamed = {}
        for index in range(count):
            widget = widgetAt(index)
            for entry in owned:
                key, bar, frame, saved = entry
                try:
                    mine = widget is not None and bar.parentWidget() is widget
                except ValueError:
                    mine = False
                if not mine:
                    continue
                newKey = f"{prefix}{index}"
                self.bars[newKey] = bar
                if frame is not None:
                    self.frames[newKey] = frame
                if saved is not None:
                    self.saved[newKey] = saved
                renamed[key] = newKey
                owned.remove(entry)
                break
        for key, bar, frame, saved in owned:
            try:
                bar.cleanup()
            except (AttributeError, ValueError):
                pass
        if self.workbench.activeViewKey in renamed:
            self.workbench.activeViewKey = renamed[self.workbench.activeViewKey]

    def keyOfFrame(self, frame):
        for key, other in self.frames.items():
            if other is frame:
                return key
        return None

    def install(self):
        layoutManager = slicer.app.layoutManager()
        self.rekey("3D", layoutManager.threeDViewCount, layoutManager.threeDWidget)
        self.rekey("Plot", layoutManager.plotViewCount, layoutManager.plotWidget)
        for name in layoutManager.sliceViewNames():
            widget = layoutManager.sliceWidget(name)
            if widget is None or name in self.bars:
                continue
            self.saved[name] = widget.sliceOffsetSliderOrientation
            # the beam of the data in the slice views
            sliceNode = widget.mrmlSliceNode()
            self.saved[f"beam:{name}"] = sliceNode.GetAttribute("SlicerAstro.Beam")
            sliceNode.SetAttribute("SlicerAstro.Beam", "on")
            widget.sliceController().visible = False
            widget.setSliceOffsetSliderOrientation(qt.Qt.Vertical)
            # Slicer's background of the slice view (outside the data)
            color = widget.sliceView().backgroundColor
            self.saved[f"background:{name}"] = qt.QColor(color.red(), color.green(), color.blue())
            bar = SliceViewBar(self.workbench, widget)
            widget.layout().insertWidget(0, bar)
            self.bars[name] = bar
            self.addFrame(name, widget, widget.sliceView())
        for index in range(layoutManager.threeDViewCount):
            widget = layoutManager.threeDWidget(index)
            key = f"3D{index}"
            if widget is None or key in self.bars:
                continue
            widget.threeDController().visible = False
            viewNode = widget.mrmlViewNode()
            self.saved[key] = viewNode.GetBoxVisible()
            viewNode.SetBoxVisible(False)
            bar = ThreeDViewBar(self.workbench, widget)
            widget.layout().insertWidget(0, bar)
            self.bars[key] = bar
            self.addFrame(key, widget, widget.threeDView())
        for index in range(layoutManager.plotViewCount):
            widget = layoutManager.plotWidget(index)
            key = f"Plot{index}"
            if widget is None or key in self.bars:
                continue
            widget.plotController().visible = False
            bar = PlotViewBar(self.workbench, widget)
            widget.layout().insertWidget(0, bar)
            self.bars[key] = bar
            self.addFrame(key, widget, widget.plotView())
        for bar in self.bars.values():
            bar.refresh()
        self.styleViewport()
        self.setActive(self.workbench.activeViewKey)

    def styleViews(self):
        """Bars, slice sliders, slice backgrounds and plots in the view colours
        of the theme (again when the theme changes)."""
        layoutManager = slicer.app.layoutManager()
        background = qt.QColor(viewColor("view"))
        for key, bar in self.bars.items():
            bar.setStyleSheet(barStyle())
            if isinstance(bar, PlotViewBar):
                bar.applyChartStyle()
            elif not key.startswith("3D"):
                widget = layoutManager.sliceWidget(key)
                if widget is None:
                    continue
                controller = widget.sliceVerticalController()
                controller.setStyleSheet(f"background: {viewColor('view')};")
                for slider in controller.findChildren("QSlider"):
                    slider.setStyleSheet(sliderStyle())
                widget.sliceView().setBackgroundColor(background)
                widget.sliceView().scheduleRender()

    def addFrame(self, key, container, view):
        """Rounded corners, active border and drop target of a view."""
        frame = slicer.qSlicerAstroViewFrame()
        frame.attach(container, view)
        frame.setObjectName(f"AstroViewFrame_{key}")
        # the key of the frame when it is used (keys of 3D and plot views
        # change with the views of the layout: rekey)
        frame.connect("activated()", lambda f=frame: self.workbench.setActiveView(self.keyOfFrame(f) or key))
        frame.connect("nodeDropped(QString)",
                      lambda nodeID, f=frame: self.workbench.dropNode(self.keyOfFrame(f) or key, nodeID))
        self.frames[key] = frame
        bar = self.bars.get(key)
        if bar is not None and hasattr(bar, "frame"):
            bar.frame = frame
            bar.refresh()

    def setActive(self, key):
        for name, frame in self.frames.items():
            frame.active = name == key

    def styleViewport(self, caller=None):
        """The area around the views in the colour of the corners."""
        viewport = slicer.app.layoutManager().viewport()
        if self.viewport is None:
            self.viewport = (viewport.objectName, viewport.styleSheet)
            if not viewport.objectName:
                viewport.setObjectName("AstroWorkbenchViewport")
            theme().connect("themeChanged()", self.styleViewport)
        bg = theme().color("bg").name()
        viewport.setStyleSheet(f"QWidget#{viewport.objectName} {{ background: {bg}; }}"
                               f"QWidget#{viewport.objectName} QSplitter::handle {{ background: {bg}; }}")
        self.styleViews()

    def refresh(self):
        for bar in self.bars.values():
            bar.refresh()

    def remove(self):
        layoutManager = slicer.app.layoutManager()
        for key, bar in self.bars.items():
            # the view of the bar (kept by the bar: the indices of the views
            # change with the layout)
            viewWidget = getattr(bar, "threeDWidget", None) or getattr(bar, "plotWidget", None)
            bar.cleanup()
            # deleted now (not at the exit of the application, after Python)
            if bar.parentWidget() is not None and bar.parentWidget().layout() is not None:
                bar.parentWidget().layout().removeWidget(bar)
            bar.delete()
            if key.startswith("3D"):
                widget = viewWidget
                if widget is not None:
                    widget.threeDController().visible = True
                    widget.mrmlViewNode().SetBoxVisible(self.saved.get(key, True))
            elif key.startswith("Plot"):
                widget = viewWidget
                if widget is not None:
                    widget.plotController().visible = True
            else:
                widget = layoutManager.sliceWidget(key)
                if widget is not None:
                    widget.sliceController().visible = True
                    controller = widget.sliceVerticalController()
                    controller.setStyleSheet("")
                    for slider in controller.findChildren("QSlider"):
                        slider.setStyleSheet("")
                    background = self.saved.get(f"background:{key}")
                    if background is not None:
                        widget.sliceView().setBackgroundColor(background)
                        widget.sliceView().scheduleRender()
                    widget.setSliceOffsetSliderOrientation(self.saved.get(key, qt.Qt.Horizontal))
                    beam = self.saved.get(f"beam:{key}")
                    sliceNode = widget.mrmlSliceNode()
                    if beam is None:
                        sliceNode.RemoveAttribute("SlicerAstro.Beam")
                    else:
                        sliceNode.SetAttribute("SlicerAstro.Beam", beam)
                    sliceNode.Modified()
        for frame in self.frames.values():
            frame.delete()
        self.frames = {}
        if self.viewport is not None:
            theme().disconnect("themeChanged()", self.styleViewport)
            viewport = layoutManager.viewport()
            viewport.setStyleSheet(self.viewport[1])
            viewport.setObjectName(self.viewport[0])
            self.viewport = None
        self.bars = {}
        self.saved = {}


class ViewVisibility:
    """Which data each view shows, with the view node IDs of the display
    nodes (ShowInAllViewsByDefault off: a display node without views is
    shown nowhere, not everywhere):

    - masks (segmentations) are shown in the views that show their cube (as
      background or foreground of a slice view, or rendered in a 3D view),
      plus the views they were dropped on; contours in the slice views only;
    - a cube dropped on a 3D view is rendered there only.

    Leaving the Workbench restores the display nodes (shown in all views)."""

    SEGMENTATION_DISPLAY = "vtkMRMLSegmentationDisplayNode"

    def __init__(self):
        self.active = False
        self.saved = {}
        self.extra = {}
        # masks dragged onto a view: shown there only (segmentation ID: view
        # node IDs)
        self.only = {}
        # layouts with several 3D views: the cube hidden with the eye of the
        # bar of a view (view node ID: volume ID)
        self.hidden = {}
        self.defaultNode = None
        self.observers = []
        self.observedRenderings = set()
        self.timer = qt.QTimer()
        self.timer.setSingleShot(True)
        self.timer.setInterval(50)
        self.timer.connect("timeout()", self.update)
        # called after each update (e.g. the 3D view bars follow the
        # renderings shown or hidden anywhere: Inspect, panels, logic)
        self.onUpdated = None

    def enter(self):
        scene = slicer.mrmlScene
        self.defaultNode = scene.GetDefaultNodeByClass(self.SEGMENTATION_DISPLAY)
        default = slicer.vtkMRMLSegmentationDisplayNode()
        default.SetShowInAllViewsByDefault(False)
        scene.AddDefaultNode(default)
        for displayNode in slicer.util.getNodesByClass(self.SEGMENTATION_DISPLAY):
            self.saved[displayNode.GetID()] = (displayNode.GetShowInAllViewsByDefault(),
                                               list(displayNode.GetViewNodeIDs()))
        for composite in slicer.util.getNodesByClass("vtkMRMLSliceCompositeNode"):
            self.observers.append((composite, composite.AddObserver("ModifiedEvent", self.schedule)))
        self.observers.append((scene, scene.AddObserver(scene.NodeAddedEvent, self.schedule)))
        self.active = True
        self.update()

    def schedule(self, caller=None, event=None):
        if self.active:
            self.timer.start()

    def viewsShowing(self):
        """View node IDs showing each volume (ID)."""
        showing = {}
        for composite in slicer.util.getNodesByClass("vtkMRMLSliceCompositeNode"):
            sliceNode = slicer.mrmlScene.GetSingletonNode(composite.GetLayoutName(), "vtkMRMLSliceNode")
            if sliceNode is None:
                continue
            for volumeID in (composite.GetBackgroundVolumeID(), composite.GetForegroundVolumeID()):
                if volumeID:
                    showing.setdefault(volumeID, set()).add(sliceNode.GetID())
        viewNodes = slicer.util.getNodesByClass("vtkMRMLViewNode")
        activeID = slicer.app.applicationLogic().GetSelectionNode().GetActiveVolumeID()
        for displayNode in slicer.util.getNodesByClass("vtkMRMLVolumeRenderingDisplayNode"):
            volume = displayNode.GetDisplayableNode()
            if volume is None:
                continue
            if displayNode.GetVisibility():
                if displayNode.GetAttribute(HIDDEN_BY_EYE):
                    displayNode.RemoveAttribute(HIDDEN_BY_EYE)
            elif not displayNode.GetAttribute(HIDDEN_BY_EYE) or \
                    activeID not in (volume.GetID(), volume.GetAttribute("SlicerAstro.ShownInPlaceOf")):
                # hidden (not with the eye of the view bar, or no more the
                # active dataset): its masks leave the view
                continue
            for viewNode in viewNodes:
                if displayNode.IsDisplayableInView(viewNode.GetID()):
                    showing.setdefault(volume.GetID(), set()).add(viewNode.GetID())
        # hidden with the eye in one of two 3D views: the masks stay there
        for viewNode in viewNodes:
            volume = self.hiddenVolume(viewNode.GetID())
            if volume is not None:
                showing.setdefault(volume.GetID(), set()).add(viewNode.GetID())
        # a product shown in place of its dataset (smoothed cube, map...):
        # the masks of the dataset stay in its views
        for volume in slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode"):
            datasetID = volume.GetAttribute("SlicerAstro.ShownInPlaceOf")
            if datasetID and volume.GetID() in showing:
                showing.setdefault(datasetID, set()).update(showing[volume.GetID()])
        return showing

    def allViews(self):
        return [node.GetID() for node in slicer.util.getNodesByClass("vtkMRMLSliceNode")] + \
               [node.GetID() for node in slicer.util.getNodesByClass("vtkMRMLViewNode")]

    def observeRenderings(self):
        """3D renderings shown or hidden (e.g. the automatic 3D display of the
        active cube): the masks of the cube follow it into the 3D views."""
        for displayNode in slicer.util.getNodesByClass("vtkMRMLVolumeRenderingDisplayNode"):
            if displayNode.GetID() in self.observedRenderings:
                continue
            self.observedRenderings.add(displayNode.GetID())
            self.observers.append((displayNode, displayNode.AddObserver("ModifiedEvent", self.schedule)))

    def update(self):
        if not self.active:
            return
        self.observeRenderings()
        showing = self.viewsShowing()
        role = slicer.vtkMRMLSegmentationNode.GetReferenceImageGeometryReferenceRole()
        for segmentation in slicer.util.getNodesByClass("vtkMRMLSegmentationNode"):
            displayNode = segmentation.GetDisplayNode()
            if displayNode is None:
                continue
            if displayNode.GetID() not in self.saved:
                self.saved[displayNode.GetID()] = (True, [])
            views = self.allowedViews(segmentation, showing)
            views |= self.extra.get(segmentation.GetID(), set())
            if segmentation.GetID() in self.only:
                views &= self.only[segmentation.GetID()]
            displayNode.SetShowInAllViewsByDefault(False)
            if set(displayNode.GetViewNodeIDs()) != views:
                displayNode.SetViewNodeIDs(sorted(views))
        if self.onUpdated is not None:
            self.onUpdated()

    def allowedViews(self, segmentation, showing=None):
        """The views a mask can be shown in: those showing its cube or data
        of the same dataset on its grid (e.g. its smoothed copy); all the
        views for a mask without cube. Contours: slice views only (only the
        masks are shown in 3D)."""
        views = self.viewsOfItsData(segmentation, showing)
        if slicer.vtkSlicerAstroVolumeLogic.IsContoursSegmentation(segmentation):
            views -= {node.GetID() for node in slicer.util.getNodesByClass("vtkMRMLViewNode")}
        return views

    def viewsOfItsData(self, segmentation, showing=None):
        """The views showing the cube of a segmentation, or data of the same
        dataset on its grid (all the views without cube)."""
        showing = self.viewsShowing() if showing is None else showing
        reference = segmentation.GetNodeReference(
            slicer.vtkMRMLSegmentationNode.GetReferenceImageGeometryReferenceRole())
        if reference is None:
            return set(self.allViews())
        views = set(showing.get(reference.GetID(), set()))
        if not Astro.isAstroVolume(reference):
            return views
        dataset = Astro.sourceOf(reference)
        for volumeID, viewIDs in showing.items():
            volume = slicer.mrmlScene.GetNodeByID(volumeID)
            if volume is None or volume is reference or viewIDs <= views or not Astro.isAstroVolume(volume):
                continue
            if Astro.sourceOf(volume) is dataset and Astro.sameGrid(volume, reference):
                views |= viewIDs
        return views

    def showOnlyIn(self, segmentation, viewNodeID, add=False):
        """A mask dragged onto a view: shown in that view only (add: in that
        view too, if it is shown only in some views), if the view shows its
        cube (or data on its grid). Returns False otherwise."""
        if viewNodeID not in self.allowedViews(segmentation):
            return False
        views = self.only.get(segmentation.GetID(), set()) if add else set()
        self.only[segmentation.GetID()] = views | {viewNodeID}
        self.update()
        return True

    def isAllowedIn(self, segmentation, viewNodeID):
        """True if the mask can be shown in the view (it shows its cube or
        data on its grid)."""
        return viewNodeID in self.allowedViews(segmentation)

    def showEverywhere(self, segmentation):
        """The mask in all the views showing its cube again."""
        if self.only.pop(segmentation.GetID(), None) is not None:
            self.update()

    def addToView(self, segmentation, viewNodeID):
        self.extra.setdefault(segmentation.GetID(), set()).add(viewNodeID)
        displayNode = segmentation.GetDisplayNode()
        if displayNode is not None:
            displayNode.SetVisibility(True)
        self.update()

    def renderedVolume(self, viewNodeID):
        """The astronomical volume rendered in a 3D view (None if none)."""
        for displayNode in slicer.util.getNodesByClass("vtkMRMLVolumeRenderingDisplayNode"):
            volume = displayNode.GetDisplayableNode()
            if (volume is not None and volume.IsA("vtkMRMLAstroVolumeNode") and displayNode.GetVisibility()
                    and displayNode.IsDisplayableInView(viewNodeID)):
                return volume
        return None

    def hiddenVolume(self, viewNodeID):
        """The cube hidden with the eye in one of several 3D views (None if
        none, or if one is rendered there since)."""
        volumeID = self.hidden.get(viewNodeID)
        volume = slicer.mrmlScene.GetNodeByID(volumeID) if volumeID else None
        if volume is None or self.renderedVolume(viewNodeID) is not None:
            self.hidden.pop(viewNodeID, None)
            return None
        return volume

    def hideInView(self, volume, viewNodeID):
        """The rendering of a cube hidden in one 3D view, kept in the others."""
        displayNode = slicer.modules.volumerendering.logic().GetFirstVolumeRenderingDisplayNode(volume)
        if displayNode is None:
            return
        views = [node.GetID() for node in slicer.util.getNodesByClass("vtkMRMLViewNode")]
        views = [viewID for viewID in views if viewID != viewNodeID and displayNode.IsDisplayableInView(viewID)]
        displayNode.SetShowInAllViewsByDefault(False)
        displayNode.SetViewNodeIDs(views)
        self.hidden[viewNodeID] = volume.GetID()
        self.update()

    def renderInView(self, volume, viewNodeID, centerCamera=True):
        """Volume rendering of a cube in one 3D view (the other volumes are
        no more rendered there); centerCamera: the camera of the view is
        pointed at the cube, otherwise kept."""
        logic = slicer.modules.volumerendering.logic()
        viewIDs = [node.GetID() for node in slicer.util.getNodesByClass("vtkMRMLViewNode")]
        displayNode = logic.GetFirstVolumeRenderingDisplayNode(volume)
        # the other views of a cube not rendered until now are not kept:
        # Slicer gives all the 3D views to a new rendering (the cube would be
        # drawn over the one of another view)
        keepViews = displayNode is not None and (displayNode.GetVisibility() or displayNode.GetAttribute(HIDDEN_BY_EYE))
        if displayNode is None:
            displayNode = logic.CreateDefaultVolumeRenderingNodes(volume)
        for other in slicer.util.getNodesByClass("vtkMRMLVolumeRenderingDisplayNode"):
            if other is displayNode or not other.IsDisplayableInView(viewNodeID):
                continue
            keep = [viewID for viewID in viewIDs if viewID != viewNodeID and other.IsDisplayableInView(viewID)]
            other.SetShowInAllViewsByDefault(False)
            other.SetViewNodeIDs(keep)
        if displayNode is not None:
            keep = [viewID for viewID in viewIDs if viewID != viewNodeID and displayNode.IsDisplayableInView(viewID)
                    and list(displayNode.GetViewNodeIDs())] if keepViews else []
            displayNode.SetShowInAllViewsByDefault(False)
            displayNode.SetViewNodeIDs(keep + [viewNodeID])
            displayNode.SetVisibility(True)
            self.hidden.pop(viewNodeID, None)
            if volume.IsA("vtkMRMLAstroVolumeNode"):
                slicer.modules.astrovolume.logic().SetVolumeRenderingVisibility(volume, True, False)
                # fitted and centred in this view, looking along the velocity
                # axis, north up (another 3D view showing it keeps its camera)
                camera = slicer.vtkSlicerAstroVolumeLogic.GetThreeDViewCameraNode(slicer.mrmlScene, viewNodeID) \
                    if centerCamera else None
                if camera is not None:
                    slicer.vtkSlicerAstroVolumeLogic.CenterCameraOnVolume(camera, volume, (0., -1., 0.), (0., 0., 1.))
        self.update()

    def exit(self):
        self.active = False
        self.timer.stop()
        for node, tag in self.observers:
            node.RemoveObserver(tag)
        self.observers = []
        self.observedRenderings = set()
        scene = slicer.mrmlScene
        if self.defaultNode is not None:
            scene.AddDefaultNode(self.defaultNode)
        else:
            scene.AddDefaultNode(slicer.vtkMRMLSegmentationDisplayNode())
        self.defaultNode = None
        for displayNodeID, (showAll, viewIDs) in self.saved.items():
            displayNode = scene.GetNodeByID(displayNodeID)
            if displayNode is not None:
                displayNode.SetViewNodeIDs(viewIDs)
                displayNode.SetShowInAllViewsByDefault(showAll)
        self.saved = {}
        self.extra = {}
        self.only = {}
        self.hidden = {}
