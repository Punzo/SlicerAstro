"""View bars of the Workbench: a slim bar on top of each view, on the dark
view background in both themes, replacing Slicer's view controllers.

Slice views: what the view shows (e.g. "XY · ch 59 · 132.45 km/s", "PV",
a map with its unit), orientation, layers (background, foreground and its
opacity), WCS axes, slice in 3D, fit and maximize; the slice offset slider of Slicer is shown
vertically along the right side of the view.
3D view: the volume and its rendering, look from an axis (astronomical axis
labels), reset the camera, show/hide the volume rendering, maximize."""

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
    in the width it gets, with the full text in its tooltip when elided (a
    tooltip of its own is kept)."""

    def __init__(self, parent=None):
        qt.QLabel.__init__(self, parent)
        self.setSizePolicy(qt.QSizePolicy.Ignored, qt.QSizePolicy.Preferred)
        self.setMinimumWidth(0)
        self.autoToolTip = ""

    def elidedText(self):
        return self.fontMetrics().elidedText(self.text, qt.Qt.ElideMiddle, max(0, self.contentsRect().width()))

    def paintEvent(self, event):
        text = self.elidedText()
        # the full text in the tooltip while elided
        if text != self.text and self.toolTip in ("", self.autoToolTip):
            self.autoToolTip = self.text
            self.toolTip = self.text
        elif text == self.text and self.autoToolTip and self.toolTip == self.autoToolTip:
            self.toolTip = ""
            self.autoToolTip = ""
        painter = qt.QPainter(self)
        painter.setPen(self.palette.color(self.foregroundRole()))
        painter.setFont(self.font)
        painter.drawText(self.contentsRect(), qt.Qt.AlignVCenter | qt.Qt.AlignLeft, text)
        painter.end()


def visibleBoundsIn3DView(viewNode):
    """RAS bounds of the data shown in a 3D view: the volumes rendered there,
    the masks and contours, the points (catalogues) and the models visible
    in it. None if it shows nothing."""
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
        self.barLayout.setSpacing(6)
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
        self.axesButton = self.button("wcsAxes", "Show the WCS axes (coordinates along the borders of the view)", True,
                                      f"ViewAxes_{self.viewName}")
        self.axesButton.connect("toggled(bool)", self.setAxesVisible)
        self.slice3DButton = self.button("sliceIn3D", "Show this slice in the 3D views", True,
                                         f"ViewSliceIn3D_{self.viewName}")
        self.slice3DButton.connect("toggled(bool)", self.setSliceVisibleIn3D)
        self.fitButton = self.button("viewFit", "Fit the data to the view", objectName=f"ViewFit_{self.viewName}")
        self.fitButton.connect("clicked()", self.fit)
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

    def updateOverlays(self, volume):
        """Compass and scale bar of a sky view (from the WCS)."""
        if self.frame is None:
            return
        geometry = Astro.skyGeometry(volume, self.sliceNode) if volume is not None else None
        if geometry is None:
            self.frame.setCompass(False, 0, -1, -1, 0)
            self.frame.setScaleBar(0, "")
            return
        arcsecPerPixel, north, east = geometry
        ratio = self.sliceWidget.sliceView().devicePixelRatioF()
        self.frame.setCompass(True, north[0], north[1], east[0], east[1])
        pixels, label = Astro.scaleBar(arcsecPerPixel * ratio)
        self.frame.setScaleBar(pixels, label)

    def refresh(self, caller=None, event=None):
        volume = self.volume()
        orientation = self.sliceNode.GetOrientation()
        self.refreshBeam()
        self.updateOverlays(volume)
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
                    self.detail.text = f"{volume.GetName()} · {self.detail.text}"
            else:
                self.detail.text = volume.GetName()
        elif Astro.dimensions(volume) >= 3:
            self.tag.text = "PV"
            self.detail.text = f"{orientation} · {volume.GetName()}"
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
        sliceLogic = slicer.app.applicationLogic().GetSliceLogic(self.sliceNode)
        if sliceLogic is not None:
            self.workbench.fittedViews.fit(sliceLogic)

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
        self.axesButton, self.axesMenu = self.menuButton("viewCamera", "Look at the data from an axis (north, south, east, west, along the velocity)",
                                                         "View3DAxes")
        self.axesMenu.connect("aboutToShow()", self.fillAxesMenu)
        self.resetButton = self.button("viewFit", "Fit the data to the view (camera reset to the data)",
                                       objectName="View3DReset")
        self.resetButton.connect("clicked()", self.resetCamera)
        # virtual reality: this view in the headset (SlicerVirtualReality;
        # on macOS, without it, a click tells that it is not available)
        self.vrButton = self.button("headset", VR_TOOLTIP, True, "View3DVirtualReality")
        self.vrButton.connect("toggled(bool)", self.setVirtualReality)
        VRSession.session().addListener(self.onVirtualRealityChanged)
        self.maximizeButton = self.button("viewMaximize", "Maximize this view / back to the previous layout",
                                          objectName="View3DMaximize")
        self.maximizeButton.connect("clicked()", self.toggleMaximized)
        self.refresh()

    def shownVolume(self):
        """The cube rendered in this view (e.g. a smoothed copy shown in
        place of the dataset), otherwise the active dataset."""
        rendered = self.workbench.visibility.renderedVolume(self.viewNode.GetID()) \
            if getattr(self.workbench, "visibility", None) is not None else None
        return rendered if rendered is not None else self.workbench.activeVolume()

    def renderingDisplayNode(self):
        volume = self.shownVolume()
        if volume is None:
            return None
        logic = slicer.modules.volumerendering.logic()
        return logic.GetFirstVolumeRenderingDisplayNode(volume)

    def refresh(self, caller=None, event=None):
        volume = self.shownVolume()
        displayNode = self.renderingDisplayNode()
        details = [volume.GetName()] if volume is not None else ["no data"]
        presetNode = volume.GetPresetNode() if volume is not None else None
        if displayNode is not None and presetNode is not None:
            details.append(presetNode.GetName())
        self.detail.text = " · ".join(details)
        self.visibilityButton.blockSignals(True)
        self.visibilityButton.checked = displayNode is not None and bool(displayNode.GetVisibility())
        self.visibilityButton.setIcon(viewIcon("eye" if self.visibilityButton.checked else "eyeOff"))
        self.visibilityButton.blockSignals(False)
        layoutNode = slicer.app.layoutManager().layoutLogic().GetLayoutNode()
        maximized = layoutNode.GetViewArrangement() == slicer.vtkMRMLLayoutNode.SlicerLayoutOneUp3DView
        self.maximizeButton.setIcon(viewIcon("viewRestore" if maximized else "viewMaximize"))
        self.updateVirtualRealityIcon()

    def setRenderingVisible(self, visible):
        """Only the volume rendering: the masks of the cube stay in the view
        (marked on the display node, see ViewVisibility.viewsShowing)."""
        displayNode = self.renderingDisplayNode()
        if displayNode is not None:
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
            action.connect("triggered()", lambda a=axis: view.lookFromViewAxis(a))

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
        self.workbench.toggleMaximized(slicer.vtkMRMLLayoutNode.SlicerLayoutOneUp3DView)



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

    - masks and contours (segmentations) are shown in the views that show
      their cube (as background or foreground of a slice view, or rendered
      in a 3D view), plus the views they were dropped on;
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
        views for a mask without cube."""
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

    def renderInView(self, volume, viewNodeID, centerCamera=True):
        """Volume rendering of a cube in one 3D view (the other volumes are
        no more rendered there); centerCamera: the camera is pointed at the
        cube, otherwise kept."""
        logic = slicer.modules.volumerendering.logic()
        viewIDs = [node.GetID() for node in slicer.util.getNodesByClass("vtkMRMLViewNode")]
        displayNode = logic.GetFirstVolumeRenderingDisplayNode(volume)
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
                    and list(displayNode.GetViewNodeIDs())]
            displayNode.SetShowInAllViewsByDefault(False)
            displayNode.SetViewNodeIDs(keep + [viewNodeID])
            displayNode.SetVisibility(True)
            # fitted and centred in the view (cameras of the views showing it)
            if volume.IsA("vtkMRMLAstroVolumeNode"):
                slicer.modules.astrovolume.logic().SetVolumeRenderingVisibility(volume, True, centerCamera)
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
