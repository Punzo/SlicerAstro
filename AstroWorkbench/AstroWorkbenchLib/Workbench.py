"""Workbench mode: Slicer's chrome (menus, toolbars, module panel, status bar)
is hidden and the Workbench is installed around the views:

    header bar (top)
    rail | Datasets drawer | views + axis scrubber | inspector
    WCS status bar (bottom)

Leaving the mode (the full Slicer button, Ctrl+Shift+W) restores everything."""

import os

import ctk
import qt
import vtk

import slicer

from . import Astro
from . import About
from . import Contours
from . import Sections
from .Inspector import Inspector
from .Views import ProgressRing, RemainingTime, ViewDecorator, ViewVisibility, fitThreeDView
from . import Scenes

ERROR_LOG_TOOLTIP = "Error log: messages, warnings and errors (Ctrl+0)"
ERROR_LOG_HEIGHT = 240

VIEW_COLOR = (7 / 255.0, 10 / 255.0, 18 / 255.0)
# Slicer's default gradient of the 3D views (vtkMRMLViewNode), in the light theme
LIGHT_VIEW_COLORS = ((0.7568627450980392, 0.7647058823529412, 0.9098039215686275),
                     (0.4549019607843137, 0.4705882352941176, 0.7450980392156863))


def theme():
    return slicer.app.property("SlicerAstroTheme")


def overline(text, parent=None):
    """Section title: small, bold, spaced capitals."""
    label = qt.QLabel(text.upper(), parent)
    label.setProperty("astroRole", "overline")
    font = label.font
    font.setLetterSpacing(qt.QFont.AbsoluteSpacing, 0.9)
    label.setFont(font)
    return label


def iconButton(iconName, toolTip, role="toolbar", checkable=False, parent=None, token="muted"):
    button = qt.QToolButton(parent)
    button.setProperty("astroRole", role)
    button.setIcon(theme().icon(iconName, token))
    button.setIconSize(qt.QSize(18, 18))
    button.toolTip = toolTip
    button.checkable = checkable
    button.setAutoRaise(True)
    return button


def showOpen():
    """Open data from the disk: a page in place of the views."""
    return slicer.app.property("SlicerAstroPageHost").showOpen(slicer.util.mainWindow())


class ColorFunctionDrag:
    """The colour-function tool in the 3D views: a left drag moves the 3D
    colour function of the rendered cube along the data values (left-right,
    the whole range of the data across the view) and shifts its opacities
    (up-down). The camera does not move meanwhile."""

    EVENTS = ("LeftButtonPressEvent", "MouseMoveEvent", "LeftButtonReleaseEvent")

    def __init__(self, workbench):
        self.workbench = workbench
        self.observers = []
        self.drag = None

    def setEnabled(self, enabled):
        self.remove()
        if not enabled:
            return
        layoutManager = slicer.app.layoutManager()
        for index in range(layoutManager.threeDViewCount):
            view = layoutManager.threeDWidget(index).threeDView()
            interactor = view.interactor()
            viewNodeID = view.mrmlViewNode().GetID()
            for event in self.EVENTS:
                # before the interactor style of the view (it would rotate)
                tag = interactor.AddObserver(event, lambda caller, eventName, v=view, i=viewNodeID:
                                             self.onEvent(caller, eventName, v, i), 10.0)
                self.observers.append((interactor, tag))

    def remove(self):
        for interactor, tag in self.observers:
            interactor.RemoveObserver(tag)
        self.observers = []
        self.drag = None

    def abort(self, interactor):
        for observed, tag in self.observers:
            if observed is interactor:
                command = interactor.GetCommand(tag)
                if command is not None:
                    command.SetAbortFlag(1)

    def onEvent(self, interactor, eventName, view, viewNodeID):
        if eventName == "LeftButtonPressEvent":
            volume = self.workbench.visibility.renderedVolume(viewNodeID)
            displayNode = volume.GetAstroVolumeDisplayNode() if volume is not None else None
            if displayNode is None:
                return
            maximum = Astro.floatAttribute(volume, "DATAMAX", 1.0)
            minimum = Astro.floatAttribute(volume, "DATAMIN", 0.0)
            width = maximum - minimum if maximum > minimum else 1.0
            self.drag = {"volume": volume, "position": interactor.GetEventPosition(), "width": width,
                         "shift": displayNode.GetPresetOffset(), "opacity": displayNode.GetOpacityShift(),
                         "size": view.renderWindow().GetSize()}
            self.abort(interactor)
        elif eventName == "MouseMoveEvent" and self.drag is not None:
            drag = self.drag
            x, y = interactor.GetEventPosition()
            dx = (x - drag["position"][0]) / max(1, drag["size"][0])
            dy = (y - drag["position"][1]) / max(1, drag["size"][1])
            logic = slicer.modules.astrovolume.logic()
            logic.SetColorFunctionShift(drag["volume"], drag["shift"] + dx * drag["width"])
            logic.SetColorFunctionOpacityShift(drag["volume"], max(-1.0, min(1.0, drag["opacity"] + dy)))
            self.abort(interactor)
        elif eventName == "LeftButtonReleaseEvent" and self.drag is not None:
            self.drag = None
            self.abort(interactor)


class FittedViews:
    """The slice views fitted by the Workbench stay fitted to their data
    while their size changes (the views laid out in place of the Home page,
    panels shown or hidden, the window resized), until they are zoomed or
    panned. A fit is made for the size the view has: Slicer keeps the
    height of the field of view on a resize, so a fit made before the
    layout settled (a slow computer) would leave the data unfitted."""

    def __init__(self):
        # slice node ID: (node, observer tag, state at the last fit or
        # resize: None once zoomed or panned)
        self.followed = {}
        self.fitting = False
        self.pending = set()
        self.timer = qt.QTimer()
        self.timer.setSingleShot(True)
        self.timer.setInterval(0)
        self.timer.connect("timeout()", self.refit)

    @staticmethod
    def state(sliceNode):
        """Size, zoom and centre in the plane of a slice view (a channel
        change moves the slice along its normal only)."""
        matrix = sliceNode.GetSliceToRAS()
        origin = sliceNode.GetXYZOrigin()
        centre = [sum(matrix.GetElement(i, axis) * matrix.GetElement(i, 3) for i in range(3)) + origin[axis]
                  for axis in range(2)]
        fieldOfView = sliceNode.GetFieldOfView()
        return tuple(sliceNode.GetDimensions()[:2]), (fieldOfView[0], fieldOfView[1]), centre

    def fit(self, sliceLogic, keepOffset=False):
        """Fits a slice view to its data and keeps it fitted."""
        sliceNode = sliceLogic.GetSliceNode() if sliceLogic is not None else None
        if sliceNode is None:
            return
        self.fitting = True
        try:
            offset = sliceLogic.GetSliceOffset()
            sliceLogic.FitSliceToAll()
            if keepOffset:
                sliceLogic.SetSliceOffset(offset)
        finally:
            self.fitting = False
        followed = self.followed.get(sliceNode.GetID())
        if followed is None or followed[0] is not sliceNode:
            if followed is not None:
                followed[0].RemoveObserver(followed[1])
            tag = sliceNode.AddObserver(vtk.vtkCommand.ModifiedEvent, self.onModified)
            followed = (sliceNode, tag)
        self.followed[sliceNode.GetID()] = (followed[0], followed[1], self.state(sliceNode))

    def isFollowed(self, sliceNode):
        followed = self.followed.get(sliceNode.GetID()) if sliceNode is not None else None
        return followed is not None and followed[0] is sliceNode and followed[2] is not None

    def onModified(self, sliceNode, event):
        if self.fitting:
            return
        followed = self.followed.get(sliceNode.GetID())
        if followed is None or followed[2] is None:
            return
        dimensions, fieldOfView, centre = followed[2]
        now = self.state(sliceNode)
        if now[0] != dimensions:
            # resized (its zoom and centre follow): fitted again at the new
            # size once the layout has settled
            self.followed[sliceNode.GetID()] = (followed[0], followed[1], now)
            self.pending.add(sliceNode.GetID())
            self.timer.start()
            return
        tolerance = 1e-6 * max(1.0, abs(fieldOfView[0]), abs(fieldOfView[1]))
        if any(abs(a - b) > tolerance for a, b in zip(now[1] + tuple(now[2]), fieldOfView + tuple(centre))):
            # zoomed or panned (by the user, a link or a script): kept
            self.followed[sliceNode.GetID()] = (followed[0], followed[1], None)
            self.pending.discard(sliceNode.GetID())

    def refit(self):
        pending, self.pending = self.pending, set()
        for nodeID in pending:
            followed = self.followed.get(nodeID)
            if followed is None or followed[2] is None:
                continue
            sliceLogic = slicer.app.applicationLogic().GetSliceLogic(followed[0])
            composite = sliceLogic.GetSliceCompositeNode() if sliceLogic is not None else None
            if composite is None or not composite.GetBackgroundVolumeID():
                continue
            # the channel kept
            self.fit(sliceLogic, keepOffset=True)

    def clear(self):
        self.timer.stop()
        self.pending = set()
        for sliceNode, tag, _ in self.followed.values():
            sliceNode.RemoveObserver(tag)
        self.followed = {}


class HeaderBar(qt.QFrame):
    """Title, context, tools, layout, theme and the way back to Slicer."""

    def __init__(self, workbench, parent=None):
        qt.QFrame.__init__(self, parent)
        self.workbench = workbench
        self.setProperty("astroRole", "bar")
        self.setObjectName("WorkbenchHeader")
        self.setFixedHeight(52)
        layout = qt.QHBoxLayout(self)
        layout.setContentsMargins(14, 0, 12, 0)
        layout.setSpacing(10)
        logo = qt.QLabel()
        logo.setObjectName("WorkbenchLogo")
        logo.setPixmap(qt.QIcon(":/AstroTheme/Logo/SlicerAstroLogo.svg").pixmap(32, 32))
        layout.addWidget(logo)
        title = qt.QLabel("AstroWorkbench")
        title.setProperty("astroRole", "title")
        layout.addWidget(title)
        self.contextLabel = qt.QLabel()
        self.contextLabel.setProperty("astroRole", "label")
        self.contextLabel.setObjectName("WorkbenchContext")
        layout.addWidget(self.contextLabel)
        layout.addSpacing(18)

        # layout of the views: toolbar buttons like the tools, one checked
        # (first: the views, then what is done in them)
        self.layoutButton = LayoutSwitch(self.workbench.setViewLayout)
        layout.addWidget(self.layoutButton)
        layout.addWidget(self.separator())

        # interaction tools
        self.toolGroup = qt.QButtonGroup(self)
        self.toolGroup.setExclusive(True)
        self.navigateButton = iconButton("pointer", "Navigate: pan, zoom, scroll through the channels", checkable=True)
        self.navigateButton.checked = True
        self.crosshairButton = iconButton("target", "Crosshair: the same position in all the views", checkable=True)
        # slice intersections: a tool as the crosshair (the lines of the
        # slices of the other views, shown while it is checked)
        self.intersectionsButton = iconButton(
            "sliceIntersections", "Slice intersections: the lines of the slices of the other views", checkable=True)
        self.intersectionsButton.setObjectName("WorkbenchSliceIntersections")
        self.colorFunctionButton = iconButton(
            "colormap", "<b>Colour function</b><br>"
                        "Click this button, then left-drag in a view:<br>"
                        "&bull; <b>2D view</b>: left-right changes the contrast (window), "
                        "up-down the brightness (level) of the 2D colour function;<br>"
                        "&bull; <b>3D view</b>: left-right moves the 3D colour function along the data values, "
                        "up-down makes it more or less opaque.<br>"
                        "2D Display and 3D Display show the new values. The pointer button returns to navigation. "
                        "All the shortcuts: About (F1).", checkable=True)
        self.colorFunctionButton.setObjectName("WorkbenchToolColorFunction")
        self.pointsButton = iconButton("point", "Points: sky positions and velocities (e.g. sources); click to "
                                                "place, several in a row (Esc to stop)", checkable=True)
        self.lineButton = iconButton("ruler", "Line: angular separation and velocity difference", checkable=True)
        self.curveButton = iconButton("curve", "Curve: length on the sky and velocity range along it", checkable=True)
        self.closedCurveButton = iconButton("closedCurve", "Closed curve: perimeter and area on the sky",
                                            checkable=True)
        self.angleButton = iconButton("angle", "Angle on the sky", checkable=True)
        self.roiButton = iconButton("roi", "ROI box", checkable=True)
        for name, button in (("WorkbenchToolPoints", self.pointsButton),
                             ("WorkbenchToolClosedCurve", self.closedCurveButton)):
            button.setObjectName(name)
        for button, separator in ((self.navigateButton, False), (self.crosshairButton, False),
                                  (self.intersectionsButton, False), (self.colorFunctionButton, True),
                                  (self.pointsButton, False), (self.lineButton, False), (self.curveButton, False),
                                  (self.closedCurveButton, False), (self.angleButton, False),
                                  (self.roiButton, False)):
            self.toolGroup.addButton(button)
            layout.addWidget(button)
            if separator:
                layout.addWidget(self.separator())
        self.navigateButton.connect("clicked()", lambda: self.workbench.setInteraction("navigate"))
        self.crosshairButton.connect("clicked()", lambda: self.workbench.setInteraction("crosshair"))
        self.intersectionsButton.connect("clicked()", lambda: self.workbench.setInteraction("intersections"))
        self.colorFunctionButton.connect("clicked()", lambda: self.workbench.setInteraction("colorFunction"))
        self.lineButton.connect("clicked()", lambda: self.workbench.setInteraction("line"))
        self.pointsButton.connect("clicked()", lambda: self.workbench.setInteraction("points"))
        self.curveButton.connect("clicked()", lambda: self.workbench.setInteraction("curve"))
        self.closedCurveButton.connect("clicked()", lambda: self.workbench.setInteraction("closedCurve"))
        self.angleButton.connect("clicked()", lambda: self.workbench.setInteraction("angle"))
        self.roiButton.connect("clicked()", lambda: self.workbench.setInteraction("roi"))
        # the checked tool: a background that slides from tool to tool
        theme().slideSelection(self.toolGroup, "toolbar")
        layout.addStretch(1)
        self.themeButton = iconButton("sun", "Light or dark theme")
        self.themeButton.setObjectName("WorkbenchThemeButton")
        self.themeButton.connect("clicked()", self.toggleTheme)
        layout.addWidget(self.themeButton)
        helpButton = iconButton("help", "About SlicerAstro: shortcuts, credits, documentation (F1)")
        helpButton.setObjectName("AboutButton")
        helpButton.connect("clicked()", lambda: About.showAbout())
        layout.addWidget(helpButton)
        settingsButton = iconButton("settings", "Settings of SlicerAstro: theme, saving, 3D views, loading")
        settingsButton.setObjectName("SettingsButton")
        settingsButton.connect("clicked()", self.showSettings)
        layout.addWidget(settingsButton)
        self.developerButton = iconButton("terminal", "Developer: Python console", checkable=True)
        self.developerButton.setObjectName("DeveloperButton")
        self.developerButton.connect("toggled(bool)", self.workbench.setPythonConsoleVisible)
        layout.addWidget(self.developerButton)
        self.errorLogButton = iconButton("errorLog", ERROR_LOG_TOOLTIP, checkable=True)
        self.errorLogButton.setObjectName("ErrorLogButton")
        self.errorLogButton.connect("toggled(bool)", self.workbench.setErrorLogVisible)
        layout.addWidget(self.errorLogButton)
        self.fullSlicerButton = iconButton("exitWorkbench", "Leave the Workbench: full Slicer interface (Ctrl+Shift+W)")
        self.fullSlicerButton.setObjectName("FullSlicerButton")
        # the header is deleted by exit(): called after the click is handled
        self.fullSlicerButton.connect("clicked()", lambda: qt.QTimer.singleShot(0, self.workbench.exit))
        layout.addWidget(self.fullSlicerButton)
        theme().connect("themeChanged()", self.updateThemeIcon)
        self.updateThemeIcon()

    def setViewToolsEnabled(self, enabled):
        """The layouts, tools and markups act on the views: disabled on the
        home page (no views); theme, help, settings, console and the way back
        to Slicer stay."""
        self.layoutButton.enabled = enabled
        for button in self.toolGroup.buttons():
            button.enabled = enabled

    def separator(self):
        line = qt.QFrame()
        line.setFixedSize(1, 22)
        line.setStyleSheet(f"background: {theme().color('line').name()};")
        return line

    def showSettings(self):
        """The settings of SlicerAstro: a page in place of the views."""
        return slicer.app.property("SlicerAstroPageHost").showSettings(slicer.util.mainWindow())

    def toggleTheme(self):
        theme().switchMode("light" if theme().dark else "dark")

    def updateThemeIcon(self):
        self.themeButton.setIcon(theme().icon("sun" if theme().dark else "moon"))

    def cleanup(self):
        theme().disconnect("themeChanged()", self.updateThemeIcon)



class LayoutSwitch(qt.QWidget):
    """Layouts of the views as checkable toolbar buttons (one checked):
    one view, three views, four views, views and a plot. currentIndex /
    setCurrentIndex as a segmented control; onChanged(index) is called when
    the layout changes."""

    LAYOUTS = (("layout1", "One view: the channel map"),
               ("layout3", "Three views: channel map, position-velocity along declination and 3D"),
               ("layout4", "Four views: channel map, 3D and the two position-velocity views"),
               ("layoutPlot", "Views and a plot: channel map and 3D above, the spectrum of the data below "
                              "(or the profiles made in Process)"),
               ("layout3DAbove", "3D above three views: the channel map and the two position-velocity "
                                 "views below the 3D view"),
               ("layoutDual3D", "Two 3D views above three views: compare two cubes (drag another one onto the "
                                "second 3D view), or one cube from two sides"))

    def __init__(self, onChanged, parent=None):
        qt.QWidget.__init__(self, parent)
        self.setObjectName("WorkbenchLayoutButton")
        self.toolTip = "Layout of the views."
        self.onChanged = onChanged
        self.index = -1
        layout = qt.QHBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(2)
        self.group = qt.QButtonGroup(self)
        self.group.setExclusive(True)
        self.buttons = []
        for index, (icon, toolTip) in enumerate(self.LAYOUTS):
            button = iconButton(icon, toolTip, checkable=True)
            button.setObjectName(f"WorkbenchLayout_{icon}")
            self.group.addButton(button, index)
            layout.addWidget(button)
            self.buttons.append(button)
        self.group.connect("idClicked(int)", self.setCurrentIndex)
        theme().slideSelection(self.group, "toolbar")

    def count(self):
        return len(self.buttons)

    def button(self, index):
        return self.buttons[index]

    @property
    def currentIndex(self):
        return self.index

    def setCurrentIndex(self, index, notify=True):
        if index < 0 or index >= len(self.buttons):
            return
        button = self.buttons[index]
        if not button.checked:
            button.blockSignals(True)
            button.checked = True
            button.blockSignals(False)
        if index == self.index:
            return
        self.index = index
        if notify and self.onChanged is not None:
            self.onChanged(index)

    def clear(self):
        """No button checked: a layout of Slicer that is not in the switch
        (e.g. a maximized view)."""
        self.group.setExclusive(False)
        for button in self.buttons:
            button.blockSignals(True)
            button.checked = False
            button.blockSignals(False)
        self.group.setExclusive(True)
        self.index = -1

class Rail(qt.QFrame):
    """Activities: home, scenes, data, sky search (VO)."""

    def __init__(self, workbench, parent=None):
        qt.QFrame.__init__(self, parent)
        self.workbench = workbench
        self.setProperty("astroRole", "rail")
        self.setFixedWidth(60)
        layout = qt.QVBoxLayout(self)
        layout.setContentsMargins(6, 10, 6, 10)
        layout.setSpacing(6)
        self.group = qt.QButtonGroup(self)
        self.buttons = {}
        # the home page (welcome dashboard) in place of the views and panels
        self.homeButton = qt.QToolButton()
        self.homeButton.setProperty("astroRole", "rail")
        self.homeButton.setObjectName("Rail_home")
        self.homeButton.setToolButtonStyle(qt.Qt.ToolButtonTextUnderIcon)
        self.homeButton.setIcon(theme().icon("module-sample-data", "muted"))
        self.homeButton.setIconSize(qt.QSize(20, 20))
        self.homeButton.text = "Home"
        self.homeButton.checkable = True
        self.homeButton.toolTip = ("Home: open data, recent files and scenes, sample data. "
                                   "Data or Scenes: back to the views.")
        self.group.addButton(self.homeButton)
        self.homeButton.connect("clicked()", lambda: self.workbench.setHomeVisible(True))
        layout.addWidget(self.homeButton, 0, qt.Qt.AlignHCenter)
        self.buttons["home"] = self.homeButton
        for name, icon, text, enabled in (("scenes", "archive", "Scenes", True),
                                          ("data", "layers", "Data", True)):
            button = qt.QToolButton()
            button.setProperty("astroRole", "rail")
            button.setObjectName(f"Rail_{name}")
            button.setToolButtonStyle(qt.Qt.ToolButtonTextUnderIcon)
            button.setIcon(theme().icon(icon, "muted"))
            button.setIconSize(qt.QSize(20, 20))
            button.text = text
            button.checkable = True
            button.enabled = enabled
            button.toolTip = {
                "data": "Datasets: the loaded data with their previews and derived products.",
                "scenes": "Scenes: save the scene with a screenshot of the views; open a saved one.",
            }.get(name, f"{text}: coming with the next steps of SlicerAstro 2.0")
            self.group.addButton(button)
            layout.addWidget(button, 0, qt.Qt.AlignHCenter)
            self.buttons[name] = button
            button.connect("clicked()", lambda n=name: self.workbench.showDrawerPage(n))
        # the sky browser (Virtual Observatory): a page in place of the views,
        # as the home page
        self.skyButton = qt.QToolButton()
        self.skyButton.setProperty("astroRole", "rail")
        self.skyButton.setObjectName("Rail_sky")
        self.skyButton.setToolButtonStyle(qt.Qt.ToolButtonTextUnderIcon)
        self.skyButton.setIcon(theme().icon("globe", "muted"))
        self.skyButton.setIconSize(qt.QSize(20, 20))
        self.skyButton.text = "Sky"
        self.skyButton.toolTip = ("Sky search: data of the Virtual Observatory archives (CADC, CASDA, ALMA, ESO, "
                                  "survey cubes of the CDS, ...) by object or position. Data or Scenes: back to "
                                  "the views.")
        self.skyButton.checkable = True
        self.skyButton.enabled = hasattr(slicer.modules, "astrovo")
        self.group.addButton(self.skyButton)
        self.skyButton.connect("clicked()", lambda: self.workbench.setPage("sky"))
        layout.addWidget(self.skyButton, 0, qt.Qt.AlignHCenter)
        self.buttons["sky"] = self.skyButton
        self.buttons["data"].checked = True
        # the activity chosen: its background and accent bar slide along the rail
        theme().slideSelection(self.group, "rail")
        layout.addStretch(1)


class ElidedLabel(qt.QLabel):
    """A label elided to its width (full text in the tooltip); it never
    widens its parent."""

    def __init__(self, text="", mode=qt.Qt.ElideRight, parent=None):
        qt.QLabel.__init__(self, parent)
        self.fullText = text
        self.mode = mode
        self.setSizePolicy(qt.QSizePolicy.Ignored, qt.QSizePolicy.Preferred)
        self.setMinimumWidth(24)
        self.setText(text)

    def resizeEvent(self, event):
        qt.QLabel.resizeEvent(self, event)
        metrics = qt.QFontMetrics(self.font)
        elided = metrics.elidedText(self.fullText, self.mode, max(10, self.width))
        if elided != self.text:
            self.setText(elided)
        self.toolTip = self.fullText if elided != self.fullText else ""


class LoadingCard(qt.QFrame):
    """A file being loaded or saved in the background (qSlicerAstroFileLoader):
    its name, a progress ring, the time left and Cancel; the error and Close
    when it failed."""

    def __init__(self, loader, jobId, parent=None):
        qt.QFrame.__init__(self, parent)
        self.jobId = jobId
        self.state = ""
        self.remaining = RemainingTime()
        self.setObjectName(f"LoadingCard_{jobId}")
        self.setProperty("astroRole", "datasetCard")
        layout = qt.QVBoxLayout(self)
        layout.setContentsMargins(12, 10, 8, 10)
        layout.setSpacing(4)
        row = qt.QHBoxLayout()
        row.setSpacing(8)
        self.ring = ProgressRing()
        row.addWidget(self.ring)
        self.nameLabel = ElidedLabel("", qt.Qt.ElideMiddle)
        row.addWidget(self.nameLabel, 1)
        self.button = qt.QPushButton("Cancel")
        self.button.setObjectName("LoadingCancelButton")
        self.button.setProperty("astroRole", "ghost")
        self.button.connect("clicked()", lambda: loader.cancel(self.jobId))
        row.addWidget(self.button)
        layout.addLayout(row)
        self.stateLabel = qt.QLabel()
        self.stateLabel.setProperty("astroRole", "label")
        self.stateLabel.wordWrap = True
        layout.addWidget(self.stateLabel)

    def setJob(self, job):
        """A job of the loader (qSlicerAstroFileLoader::jobs)."""
        self.state = job["state"]
        self.nameLabel.fullText = job["name"]
        self.nameLabel.setText(job["name"])
        failed = self.state == "failed"
        self.ring.visible = not failed
        self.button.text = "Close" if failed else "Cancel"
        self.button.toolTip = "Remove this message" if failed else \
            ("Stop saving this file: an existing file is not changed" if job["save"] else "Stop loading this file")
        self.button.enabled = self.state not in ("cancelling", "adding")
        if failed:
            self.stateLabel.text = job["error"]
        elif self.state in ("reading", "writing"):
            self.setProgress(job["progress"])
        else:
            self.stateLabel.text = {"waiting": "Waiting to be saved" if job["save"] else "Waiting", "cancelling": "Cancelling",
                                    "adding": "Adding to the scene"}.get(self.state, "")

    def setProgress(self, fraction):
        self.ring.setFraction(fraction)
        seconds = self.remaining.update(fraction)
        if self.state in ("reading", "writing"):
            text = f"{'Saving' if self.state == 'writing' else 'Loading'} {100 * fraction:.0f}%"
            self.stateLabel.text = text if seconds is None else f"{text}, {RemainingTime.text(seconds)}"


class DatasetDrawer(qt.QFrame):
    """Datasets with previews computed from the data, and the sample data."""

    def __init__(self, workbench, parent=None):
        qt.QFrame.__init__(self, parent)
        self.workbench = workbench
        self.setProperty("astroRole", "drawer")
        self.setObjectName("DatasetDrawer")
        # wider if the contents need it (e.g. with the vertical scroll bar)
        self.setMinimumWidth(300)
        self.cards = []
        layout = qt.QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(0)
        self.stack = qt.QStackedWidget()
        layout.addWidget(self.stack)
        # (datasets, scenes: the page shown fades in)
        theme().fadePages(self.stack)

        # datasets
        page = qt.QWidget()
        pageLayout = qt.QVBoxLayout(page)
        pageLayout.setContentsMargins(14, 14, 14, 10)
        pageLayout.setSpacing(10)
        titleRow = qt.QHBoxLayout()
        title = qt.QLabel("Datasets")
        title.setProperty("astroRole", "title")
        titleRow.addWidget(title)
        titleRow.addStretch(1)
        openButton = qt.QPushButton("Open")
        openButton.setObjectName("OpenDataButton")
        openButton.toolTip = ("Open data: FITS cubes and images (all of it, or a part: an extension and pixel and "
                              "channel ranges), masks, SoFiA catalogues, packages, scenes.")
        openButton.setIcon(theme().icon("folder", "text"))
        openButton.connect("clicked()", showOpen)
        titleRow.addWidget(openButton)
        pageLayout.addLayout(titleRow)
        self.filterEdit = qt.QLineEdit()
        self.filterEdit.setObjectName("DatasetFilter")
        self.filterEdit.toolTip = "Show only the datasets whose name, object or line contains this text."
        self.filterEdit.placeholderText = "Filter by name, object, line"
        self.filterEdit.addAction(theme().icon("search", "subtle"), qt.QLineEdit.LeadingPosition)
        self.filterEdit.connect("textChanged(QString)", lambda text: self.applyFilter())
        pageLayout.addWidget(self.filterEdit)
        # the files being loaded in the background
        self.loadingWidget = qt.QWidget()
        self.loadingWidget.setObjectName("LoadingFiles")
        self.loadingLayout = qt.QVBoxLayout(self.loadingWidget)
        self.loadingLayout.setContentsMargins(0, 0, 4, 0)
        self.loadingLayout.setSpacing(8)
        self.loadingWidget.hide()
        self.loadingCards = {}
        pageLayout.addWidget(self.loadingWidget)
        scroll = qt.QScrollArea()
        scroll.setWidgetResizable(True)
        scroll.setFrameShape(qt.QFrame.NoFrame)
        scroll.setHorizontalScrollBarPolicy(qt.Qt.ScrollBarAlwaysOff)
        slicer.qSlicerAstroScrollAreaFitter(scroll)
        self.cardsWidget = qt.QWidget()
        self.cardsLayout = qt.QVBoxLayout(self.cardsWidget)
        self.cardsLayout.setContentsMargins(0, 0, 4, 0)
        self.cardsLayout.setSpacing(8)
        self.emptyLabel = qt.QLabel("No data yet: open a FITS file, or a sample from Home.")
        self.emptyLabel.setProperty("astroRole", "label")
        self.emptyLabel.wordWrap = True
        self.cardsLayout.addWidget(self.emptyLabel)
        self.cardsLayout.addStretch(1)
        scroll.setWidget(self.cardsWidget)
        pageLayout.addWidget(scroll, 1)
        self.stack.addWidget(page)

        # scenes
        self.scenesPage = Scenes.ScenesPage(workbench)
        self.scenesPage.setObjectName("ScenesPage")
        self.stack.addWidget(self.scenesPage)

        self.loader = slicer.app.property("SlicerAstroFileLoader")
        if self.loader is not None:
            self.loader.connect("jobsChanged()", self.refreshLoading)
            self.loader.connect("progressChanged(int,double)", self.onLoadingProgress)
            self.refreshLoading()

    def cleanup(self):
        """The drawer is deleted: the loader lives with the application."""
        if self.loader is not None:
            self.loader.disconnect("jobsChanged()", self.refreshLoading)
            self.loader.disconnect("progressChanged(int,double)", self.onLoadingProgress)
            self.loader = None

    def refreshLoading(self):
        """One card for each file being loaded, waiting or failed."""
        jobs = self.loader.jobs()
        ids = [job["id"] for job in jobs]
        for jobId in [jobId for jobId in self.loadingCards if jobId not in ids]:
            card = self.loadingCards.pop(jobId)
            self.loadingLayout.removeWidget(card)
            card.hide()
            card.deleteLater()
        added = False
        for job in jobs:
            if job["id"] not in self.loadingCards:
                self.loadingCards[job["id"]] = LoadingCard(self.loader, job["id"])
                self.loadingLayout.addWidget(self.loadingCards[job["id"]])
                added = True
            self.loadingCards[job["id"]].setJob(job)
        self.loadingWidget.visible = bool(jobs)
        self.emptyLabel.visible = not jobs and not self.cards
        if added:
            # (after the page the file was opened from has closed)
            qt.QTimer.singleShot(0, self.workbench.showLoading)

    def onLoadingProgress(self, jobId, fraction):
        if jobId in self.loadingCards:
            self.loadingCards[jobId].setProgress(fraction)

    def showPage(self, name):
        if name == "scenes":
            self.scenesPage.refresh()
            self.stack.setCurrentIndex(1)
        else:
            self.stack.setCurrentIndex(0)

    def refresh(self):
        for card in self.cards:
            self.cardsLayout.removeWidget(card)
            # hidden at once: deleteLater waits for the main event loop (not
            # run by a refresh within a nested loop, e.g. a progress wait)
            card.hide()
            card.deleteLater()
        self.cards = []
        self.cardProducts = []
        activeID = self.workbench.activeVolumeID()
        datasets = Astro.rootDatasets(slicer.mrmlScene)
        # the products shown or hidden with the arrow of a card (by default:
        # those of the active card); the datasets removed forgotten
        if not hasattr(self, "productsExpanded"):
            self.productsExpanded = {}
        ids = {volume.GetID() for volume in datasets}
        self.productsExpanded = {key: value for key, value in self.productsExpanded.items() if key in ids}
        # a dataset made active, or no longer active: its default again
        lastActiveID = getattr(self, "lastActiveID", None)
        if activeID != lastActiveID:
            self.productsExpanded.pop(activeID, None)
            self.productsExpanded.pop(lastActiveID, None)
        self.lastActiveID = activeID
        self.emptyLabel.visible = not datasets and not self.loadingCards
        for volume in datasets:
            card = slicer.qSlicerAstroDatasetCard()
            card.setObjectName(f"DatasetCard_{volume.GetID()}")
            card.setVolume(volume)
            card.kind = Astro.kindOf(volume)
            card.chips = Astro.chips(volume)
            # the products, products of products (e.g. the moment maps of a
            # smoothed cube) indented under theirs, and the profiles
            productIDs = []
            for (productID, name, detail, icon, node), depth, parent in Astro.productTree(volume, slicer.mrmlScene):
                # the name of the parent the product is named after (e.g. the
                # one it was made with, if renamed since)
                parentName = next((other for other in Astro.namesOf(parent) if name.startswith(other + "_")),
                                  parent.GetName() or "")
                card.addProduct(productID, name, detail, icon, parentName, depth)
                productIDs.append(productID)
            # the contours drawn over the dataset, one product per source data
            for productID, name, detail in Contours.products(volume):
                card.addProduct(productID, name, detail, "contour", "", 0)
                productIDs.append(productID)
            self.cardProducts.append((card, productIDs))
            card.setActive(volume.GetID() == activeID)
            if volume.GetID() in self.productsExpanded:
                card.setProductsExpanded(self.productsExpanded[volume.GetID()])
            card.connect("productsToggled(bool)",
                         lambda expanded, v=volume: self.productsExpanded.__setitem__(v.GetID(), expanded))
            card.connect("clicked()", lambda v=volume: self.workbench.onDatasetClicked(v))
            card.connect("productClicked(QString)", self.workbench.showProduct)
            card.connect("productRenameRequested(QString,QString)", self.workbench.renameProduct)
            card.connect("productDeleteRequested(QString)", self.workbench.deleteProduct)
            card.connect("deleteRequested()", lambda v=volume: self.deleteDataset(v))
            self.cardsLayout.insertWidget(len(self.cards), card)
            self.cards.append(card)
        self.applyFilter()
        self.workbench.updateShownProducts()

    def deleteDataset(self, volume, ask=True, withProducts=None):
        """Remove a dataset from the scene; its products (moment maps, masks,
        catalogues...) too if chosen. Returns True if removed."""
        # the listed products and everything else made from the dataset
        # (source points, profiles, masks and contours of the modules)
        products = Astro.derivedNodes(volume, slicer.mrmlScene)
        if ask:
            box = qt.QMessageBox(slicer.util.mainWindow())
            theme().applyToDialog(box)
            box.setWindowTitle("Delete dataset")
            box.setIcon(qt.QMessageBox.Question)
            box.setText(f"Delete {volume.GetName()} from the scene?")
            allButton = None
            if products:
                listed = len(Astro.productTree(volume, slicer.mrmlScene))
                box.setInformativeText(f"It has {listed} product{'s' if listed != 1 else ''} "
                                       "(and their masks, contours and catalogue points).")
                allButton = box.addButton("Dataset and products", qt.QMessageBox.DestructiveRole)
            onlyButton = box.addButton("Dataset only" if products else "Delete", qt.QMessageBox.AcceptRole)
            box.addButton(qt.QMessageBox.Cancel)
            box.exec_()
            if box.clickedButton() not in (allButton, onlyButton) or box.clickedButton() is None:
                return False
            withProducts = allButton is not None and box.clickedButton() == allButton
        if withProducts:
            nodes = products
        else:
            # its own contours go with it (they have its grid)
            contours = slicer.modules.astrovolume.logic().GetContoursSegmentationForVolume(volume, False)
            nodes = [contours] if contours is not None else []
        # the products first, the dataset last: the panels showing the
        # dataset change their input once
        for node in nodes + [volume]:
            if node.GetScene() is not None:
                slicer.mrmlScene.RemoveNode(node)
        self.refresh()
        return True

    def openPart(self, path):
        """The page to open data with a FITS file chosen: its extension and
        the pixel and channel ranges are chosen next to the files; only
        those voxels are read. Returns the page (None: no main window)."""
        page = showOpen()
        if page is not None:
            page.setDirectory(os.path.dirname(os.path.abspath(path)))
            page.setSelectedFiles([os.path.abspath(path)])
        return page

    def applyFilter(self):
        text = self.filterEdit.text.strip().lower()
        for card in self.cards:
            volume = card.volume()
            haystack = " ".join([volume.GetName() or "", Astro.attribute(volume, "OBJECT", ""),
                                 " ".join(card.chips)]).lower() if volume else ""
            card.visible = not text or text in haystack


class ScrubberBar(qt.QFrame):
    """The axis scrubber under the views: the spectral axis of the active
    cube with its integrated spectrum; it moves the XY view."""

    def __init__(self, workbench, parent=None):
        qt.QFrame.__init__(self, parent)
        self.workbench = workbench
        self.setProperty("astroRole", "scrubber")
        self.setFixedHeight(92)
        layout = qt.QVBoxLayout(self)
        layout.setContentsMargins(0, 4, 0, 4)
        self.scrubber = slicer.qSlicerAstroAxisScrubber()
        self.scrubber.setObjectName("AxisScrubber")
        self.scrubber.toolTip = ("Channel of the active view over the integrated spectrum: drag or click to move, "
                                 "Space to play.")
        layout.addWidget(self.scrubber)
        self.volume = None
        self.sliceNode = None
        self.sliceObserver = None
        self.updating = False
        self.scrubber.connect("currentIndexChanged(int)", self.onIndexChanged)

    def setVolume(self, volume, sliceNode=None):
        """The spectral axis of a cube, moving a slice view (by default the
        red one)."""
        sliceNode = sliceNode if sliceNode is not None else slicer.mrmlScene.GetNodeByID("vtkMRMLSliceNodeRed")
        if volume is self.volume and sliceNode is self.sliceNode and self.scrubber.count() > 0:
            self.onSliceModified()
            return
        self.volume = volume
        if volume is None or Astro.dimensions(volume) < 3:
            self.scrubber.clear()
            return
        velocities = Astro.channelVelocities(volume)
        self.scrubber.setAxis("channel", Astro.spectralUnit(volume), Astro.spectralLabel(volume), velocities)
        self.scrubber.setProfile(slicer.qSlicerAstroThumbnails().integratedSpectrum(volume))
        self.followSlice(sliceNode)
        self.onSliceModified()

    def followSlice(self, sliceNode):
        if self.sliceNode is not None and self.sliceObserver is not None:
            self.sliceNode.RemoveObserver(self.sliceObserver)
        self.sliceNode = sliceNode
        self.sliceObserver = sliceNode.AddObserver(vtk.vtkCommand.ModifiedEvent,
                                                   lambda caller, event: self.onSliceModified()) if sliceNode else None

    def shownCube(self):
        """The cube shown by the slice view of the scrubber, on the voxels of
        its cube (the cube or a smoothed, blanked... copy), or None (e.g. a
        moment map dropped on the view)."""
        layoutManager = slicer.app.layoutManager()
        widget = layoutManager.sliceWidget(self.sliceNode.GetLayoutName()) \
            if layoutManager is not None and self.sliceNode is not None else None
        if widget is None or self.volume is None:
            return None
        backgroundID = widget.mrmlSliceCompositeNode().GetBackgroundVolumeID()
        background = slicer.mrmlScene.GetNodeByID(backgroundID) if backgroundID else None
        if background is None or Astro.dimensions(background) < 3 or not Astro.sameGrid(background, self.volume):
            return None
        return background

    def onSliceModified(self):
        if self.updating or self.volume is None or self.sliceNode is None or self.scrubber.count() == 0:
            return
        if self.sliceNode.GetOrientation() != "XY":
            return
        # the view shows a map now: the channel is kept (no jump to the
        # plane of the map)
        if self.shownCube() is None:
            return
        self.updating = True
        try:
            channel = Astro.channelOfSlice(self.volume, self.sliceNode)
            self.scrubber.setCurrentIndex(channel)
            self.syncChannel(channel)
        finally:
            self.updating = False

    def onIndexChanged(self, index):
        if self.updating or self.volume is None or self.sliceNode is None:
            return
        self.updating = True
        try:
            # the view of the scrubber shows a map: the other channel maps
            # follow
            if self.shownCube() is not None:
                if self.sliceNode.GetOrientation() != "XY":
                    self.sliceNode.SetOrientation("XY")
                Astro.setSliceToChannel(self.volume, self.sliceNode, index)
            self.syncChannel(index)
        finally:
            self.updating = False

    def syncChannel(self, channel):
        """The other channel maps (XY views) showing data on the same voxels
        (the cube, its smoothed, blanked... copies) follow the channel: the
        views stay linked."""
        layoutManager = slicer.app.layoutManager()
        if layoutManager is None or self.volume is None:
            return
        for name in layoutManager.sliceViewNames():
            widget = layoutManager.sliceWidget(name)
            sliceNode = widget.mrmlSliceNode() if widget is not None else None
            if sliceNode is None or sliceNode is self.sliceNode or sliceNode.GetOrientation() != "XY":
                continue
            backgroundID = widget.mrmlSliceCompositeNode().GetBackgroundVolumeID()
            background = slicer.mrmlScene.GetNodeByID(backgroundID) if backgroundID else None
            if background is None or Astro.dimensions(background) < 3 or not Astro.sameGrid(background, self.volume):
                continue
            if Astro.channelOfSlice(background, sliceNode) != channel:
                Astro.setSliceToChannel(background, sliceNode, channel)

    def cleanup(self):
        self.scrubber.setPlaying(False)
        self.followSlice(None)


class StatusBar(qt.QFrame):
    """Readout under the cursor: the data of the view (the dataset or a
    product shown in its place), RA, Dec, velocity, value, the segment of a
    mask shown there, beam."""

    def __init__(self, workbench, parent=None):
        qt.QFrame.__init__(self, parent)
        self.workbench = workbench
        self.setProperty("astroRole", "statusBar")
        self.setObjectName("WorkbenchStatusBar")
        self.setFixedHeight(28)
        layout = qt.QHBoxLayout(self)
        layout.setContentsMargins(14, 0, 14, 0)
        layout.setSpacing(22)
        self.labels = {}
        for name in ("volume", "ra", "dec", "velocity", "value", "mask", "beam"):
            label = qt.QLabel()
            label.setProperty("astroRole", "monoLabel")
            label.setObjectName(f"Status_{name}")
            layout.addWidget(label)
            self.labels[name] = label
        layout.addStretch(1)
        # messages of the Workbench (empty otherwise)
        self.hint = qt.QLabel("")
        self.hint.setProperty("astroRole", "label")
        layout.addWidget(self.hint)
        self.crosshair = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLCrosshairNode")
        self.observer = self.crosshair.AddObserver(slicer.vtkMRMLCrosshairNode.CursorPositionModifiedEvent,
                                                   self.onCursor) if self.crosshair else None
        self.clear()

    def showMessage(self, text, milliseconds=8000):
        """A message in the status bar, for a few seconds."""
        self.hint.text = text
        qt.QTimer.singleShot(milliseconds, lambda: self.clearMessage(text))

    def clearMessage(self, text):
        try:
            if self.hint.text == text:
                self.hint.text = ""
        except ValueError:
            # the status bar was deleted (Workbench left)
            pass

    def subtle(self, text):
        return f"<span style='color:{theme().color('subtle').name()}'>{text}</span>"

    def clear(self):
        volume = self.workbench.activeVolume()
        for name in ("volume", "ra", "dec", "velocity", "value", "mask"):
            self.labels[name].text = ""
        self.labels["ra"].text = self.subtle("Move the cursor over the data")
        beam = Astro.chips(volume)[0] if volume is not None and Astro.chips(volume) and \
            Astro.chips(volume)[0].endswith("beam") else ""
        self.labels["beam"].text = f"{self.subtle('beam')} {beam[:-5]}" if beam else ""

    def onCursor(self, caller=None, event=None):
        if self.crosshair is None:
            return
        ras = [0.0, 0.0, 0.0]
        if not self.crosshair.GetCursorPositionRAS(ras):
            return
        # the data of the slice view under the cursor (e.g. a blanked copy
        # shown in place of the dataset); the active dataset otherwise
        xyz = [0.0, 0.0, 0.0]
        sliceNode = self.crosshair.GetCursorPositionXYZ(xyz)
        volume = self.shownVolume(sliceNode) if sliceNode is not None else None
        if volume is None:
            volume = self.workbench.selectedVolume()
        result = Astro.readout(volume, ras)
        if result is None:
            self.clear()
            return
        data = theme().color("data").name()
        self.labels["volume"].text = volume.GetName()
        segment = self.maskSegmentAt(ras, sliceNode)
        self.labels["mask"].text = f"{self.subtle('mask')} {segment}" if segment else ""
        self.labels["ra"].text = f"{self.subtle(result['longitudeName'])} {result['ra']}"
        self.labels["dec"].text = f"{self.subtle(result['latitudeName'])} {result['dec']}" if result["dec"] else ""
        # the letter of the spectral axis shown, as on the axes of the views: v,
        # f (frequency) or w (wavelength)
        # (a PV diagram: of its cube)
        spectralVolume = volume.GetPVDiagramCube() or volume
        symbol = {"frequency": "f", "wavelength": "w"}.get(Astro.spectralQuantity(spectralVolume), "v")
        self.labels["velocity"].text = f"{self.subtle(symbol)} {result['velocity']}" if result["velocity"] else ""
        unit = Astro.displayUnit(result["unit"])
        self.labels["value"].text = f"<span style='color:{data}'>{result['value']:.4g} {unit}</span>"

    @staticmethod
    def shownVolume(sliceNode):
        """The data of a slice view: its foreground if shown over the
        background, else its background."""
        layoutManager = slicer.app.layoutManager()
        widget = layoutManager.sliceWidget(sliceNode.GetLayoutName()) if layoutManager is not None else None
        if widget is None:
            return None
        composite = widget.mrmlSliceCompositeNode()
        volumeIDs = [composite.GetBackgroundVolumeID()]
        if composite.GetForegroundOpacity() > 0.5:
            volumeIDs.insert(0, composite.GetForegroundVolumeID())
        for volumeID in volumeIDs:
            volume = slicer.mrmlScene.GetNodeByID(volumeID) if volumeID else None
            if Astro.isAstroVolume(volume):
                return volume
        return None

    @staticmethod
    def maskSegmentAt(ras, sliceNode):
        """The masks shown (in the view under the cursor) with a segment at
        a position: "<segment> (<mask>)", or ""."""
        logic = slicer.vtkSlicerAstroVolumeLogic
        found = []
        for segmentation in slicer.util.getNodesByClass("vtkMRMLSegmentationNode"):
            if not logic.IsMaskSegmentation(segmentation):
                continue
            displayNode = segmentation.GetDisplayNode()
            if displayNode is None or not displayNode.GetVisibility():
                continue
            if sliceNode is not None and not displayNode.IsDisplayableInView(sliceNode.GetID()):
                continue
            hit = Astro.segmentAt(segmentation, ras)
            if hit is None or not displayNode.GetSegmentVisibility(hit[0]):
                continue
            segmentID, segment = hit
            name = segment.GetName() or segmentID
            label = name if name == segmentID else f"{name} \u00B7 ID {segmentID}"
            found.append(f"{label} ({segmentation.GetName()})")
        return ", ".join(found)

    def cleanup(self):
        if self.crosshair is not None and self.observer is not None:
            self.crosshair.RemoveObserver(self.observer)
        self.observer = None


class Workbench:
    """Enters and leaves the workbench mode of the main window."""

    def __init__(self):
        self.active = False
        self.saved = {}
        self.widgets = []
        self.sceneObservers = []
        self.observedSegmentations = {}
        self.refreshTimer = qt.QTimer()
        self.refreshTimer.setSingleShot(True)
        self.refreshTimer.setInterval(200)
        self.refreshTimer.connect("timeout()", self.refresh)
        # the views fitted again once they have their size (fitViewsLater)
        self.fitLaterTimer = qt.QTimer()
        self.fitLaterTimer.setSingleShot(True)
        self.fitLaterTimer.setInterval(250)
        self.fitLaterTimer.connect("timeout()", self.onFitLater)
        self.shownObservers = {}
        self.shownTimer = qt.QTimer()
        self.shownTimer.setSingleShot(True)
        self.shownTimer.setInterval(100)
        self.shownTimer.connect("timeout()", self.updateShownProducts)
        self.inspector = None
        self.scrubberBar = None
        self.shortcuts = []
        self.errorLogAlert = None
        self.views = ViewDecorator(self)
        self.visibility = ViewVisibility()
        self.visibility.onUpdated = self.onViewsUpdated
        self.colorFunctionDrag = ColorFunctionDrag(self)
        self.fittedViews = FittedViews()
        self.activeViewKey = "Red"
        self.home = None
        self.sky = None
        # the page in place of the views: home, sky or None (the views); ""
        # before the first one
        self.page = ""
        self.datasetCount = 0

    # ------------------------------------------------------------------
    def activeVolumeID(self):
        volume = self.activeVolume()
        return volume.GetID() if volume is not None else None

    def activeVolume(self):
        """The active dataset: the active volume of Slicer, or the dataset it
        is a product of (the panels make their input the active volume, e.g.
        a smoothed cube whose moment maps are computed)."""
        selection = slicer.app.applicationLogic().GetSelectionNode()
        volumeID = selection.GetActiveVolumeID() if selection else None
        volume = slicer.mrmlScene.GetNodeByID(volumeID) if volumeID else None
        return Astro.sourceOf(volume) if Astro.isAstroVolume(volume) else None

    def selectedVolume(self):
        """The active volume of Slicer (the dataset or one of its products)."""
        selection = slicer.app.applicationLogic().GetSelectionNode()
        volumeID = selection.GetActiveVolumeID() if selection else None
        volume = slicer.mrmlScene.GetNodeByID(volumeID) if volumeID else None
        return volume if Astro.isAstroVolume(volume) else None

    def onViewsUpdated(self):
        """Data shown or hidden in the views (by the cards, a drop, the
        panels or the logic)."""
        # a product shown in place of the dataset and then replaced in each
        # view (e.g. the dataset dragged back onto them): no more shown (its
        # Show button and its card follow)
        slicer.modules.astrovolume.logic().ReleaseProductsNotInViews()
        self.refresh3DViewBars()
        self.syncScrubber()
        self.updateShownProducts()
        self.updateShowButtons()

    def updateShowButtons(self):
        """The Show and Hide buttons of the results of the panels (e.g. the
        moment maps) follow the views, as the dots of the cards: a result
        dragged onto a view or shown there by the Workbench is shown too."""
        if self.inspector is None:
            return
        for card in slicer.util.findChildren(self.inspector, className="qSlicerAstroResultCard"):
            card.updateShowButton()

    def shownViews(self):
        """Where the data are shown in the views of the layout: {node ID: set
        of view keys ("Red", "3D0", "Plot0"...)}. Volumes in slice views or
        rendered in 3D views, masks shown, profiles in the plot, catalogues
        with their points shown."""
        shown = {}
        layoutManager = slicer.app.layoutManager()
        if layoutManager is None:
            return shown
        sliceViews, threeDViews = {}, {}
        for name in layoutManager.sliceViewNames():
            widget = layoutManager.sliceWidget(name)
            sliceNode = widget.mrmlSliceNode() if widget is not None else None
            if sliceNode is None or not sliceNode.IsMappedInLayout():
                continue
            sliceViews[sliceNode.GetID()] = name
            composite = widget.mrmlSliceCompositeNode()
            for volumeID in (composite.GetBackgroundVolumeID(), composite.GetForegroundVolumeID()):
                if volumeID:
                    shown.setdefault(volumeID, set()).add(name)
        for index in range(layoutManager.threeDViewCount):
            widget = layoutManager.threeDWidget(index)
            viewNode = widget.mrmlViewNode() if widget is not None else None
            if viewNode is not None and viewNode.IsMappedInLayout():
                threeDViews[viewNode.GetID()] = f"3D{index}"

        def addDisplayed(nodeID, displayNode, slices=True, threeD=True):
            if displayNode is None or not displayNode.GetVisibility():
                return
            views = (list(sliceViews.items()) if slices else []) + (list(threeDViews.items()) if threeD else [])
            for viewID, key in views:
                if displayNode.IsDisplayableInView(viewID):
                    shown.setdefault(nodeID, set()).add(key)

        for displayNode in slicer.util.getNodesByClass("vtkMRMLVolumeRenderingDisplayNode"):
            volume = displayNode.GetDisplayableNode()
            if volume is not None:
                addDisplayed(volume.GetID(), displayNode, slices=False)
        for segmentation in slicer.util.getNodesByClass("vtkMRMLSegmentationNode"):
            displayNode = segmentation.GetDisplayNode()
            if displayNode is not None and self.isMaskShown(segmentation):
                addDisplayed(segmentation.GetID(), displayNode, displayNode.GetVisibility2D(),
                             displayNode.GetVisibility3D())
        # the contours of each source data over a dataset (its products):
        # where its contours segmentation is shown, if they are shown
        logic = slicer.modules.astrovolume.logic()
        for volume in Astro.rootDatasets(slicer.mrmlScene):
            contours = logic.GetContoursSegmentationForVolume(volume, False)
            if contours is None or contours.GetID() not in shown:
                continue
            for sourceID in Contours.contourSources(contours):
                if slicer.vtkSlicerAstroVolumeLogic.GetContourSourceVisibility(contours, sourceID):
                    shown[Contours.productID(volume, sourceID)] = set(shown[contours.GetID()])
        for index in range(layoutManager.plotViewCount):
            widget = layoutManager.plotWidget(index)
            viewNode = widget.mrmlPlotViewNode() if widget is not None else None
            chartID = viewNode.GetPlotChartNodeID() if viewNode is not None and viewNode.IsMappedInLayout() else None
            chart = slicer.mrmlScene.GetNodeByID(chartID) if chartID else None
            if chart is None:
                continue
            for volume in slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode"):
                if Astro.attribute(volume, "DATAMODEL", "") == "PROFILE" and \
                        any(chart.HasPlotSeriesNodeID(series.GetID()) for series in Astro.profileSeries(volume)):
                    shown.setdefault(volume.GetID(), set()).add(f"Plot{index}")
        for table in slicer.util.getNodesByClass("vtkMRMLTableNode"):
            points = slicer.vtkSlicerAstroVolumeLogic.GetSourceCataloguePoints(table)
            displayNode = points.GetDisplayNode() if points is not None else None
            if displayNode is not None:
                # the catalogue (its row on the card) where its points are
                addDisplayed(table.GetID(), displayNode, displayNode.GetVisibility2D(),
                             displayNode.GetVisibility3D())
        return shown

    def shownNodeIDs(self):
        """IDs of the data shown in the views of the layout (shownViews)."""
        return set(self.shownViews())

    # where a dataset or a product is shown (the dot of its row on the card)
    SHOWN_NOWHERE, SHOWN_IN_A_VIEW, SHOWN_IN_ACTIVE_VIEW = 0, 1, 2

    def shownState(self, nodeID, shown=None):
        """SHOWN_IN_ACTIVE_VIEW, SHOWN_IN_A_VIEW or SHOWN_NOWHERE."""
        keys = (self.shownViews() if shown is None else shown).get(nodeID)
        if not keys:
            return self.SHOWN_NOWHERE
        return self.SHOWN_IN_ACTIVE_VIEW if self.activeViewKey in keys else self.SHOWN_IN_A_VIEW

    def updateShownProducts(self):
        """The datasets and products shown in a view marked on the dataset
        cards: amber dot in the active view, green dot in another view."""
        if getattr(self, "drawer", None) is None:
            return
        self.observeShown()
        shown = self.shownViews()
        for card, productIDs in getattr(self.drawer, "cardProducts", []):
            try:
                card.setShown(self.shownState(card.volumeID(), shown))
                for productID in productIDs:
                    card.setProductShown(productID, self.shownState(productID, shown))
            except ValueError:
                # a card deleted meanwhile
                pass

    SHOWN_OBSERVED_CLASSES = ("vtkMRMLSegmentationDisplayNode", "vtkMRMLMarkupsDisplayNode",
                              "vtkMRMLVolumeRenderingDisplayNode", "vtkMRMLPlotChartNode",
                              "vtkMRMLPlotViewNode")

    def observeShown(self):
        """The display nodes, charts and plot views whose changes show or
        hide data (e.g. a mask hidden, the points of a catalogue shown): the
        dots of the cards follow."""
        if not self.active:
            return
        nodes = {}
        for className in self.SHOWN_OBSERVED_CLASSES:
            for node in slicer.util.getNodesByClass(className):
                nodes[node.GetID()] = node
        for nodeID in list(self.shownObservers):
            node, tag = self.shownObservers[nodeID]
            if nodes.get(nodeID) is not node:
                node.RemoveObserver(tag)
                del self.shownObservers[nodeID]
        for nodeID, node in nodes.items():
            if nodeID not in self.shownObservers:
                self.shownObservers[nodeID] = (node, node.AddObserver(
                    vtk.vtkCommand.ModifiedEvent, lambda caller, event: self.shownTimer.start()))

    def unobserveShown(self):
        self.shownTimer.stop()
        for node, tag in self.shownObservers.values():
            node.RemoveObserver(tag)
        self.shownObservers = {}

    def viewCube(self, key):
        """The cube shown by a slice view as channel map (XY): (volume,
        slice node), or (None, None)."""
        if not key or key.startswith("3D") or key.startswith("Plot"):
            return None, None
        layoutManager = slicer.app.layoutManager()
        widget = layoutManager.sliceWidget(key) if layoutManager is not None else None
        if widget is None:
            return None, None
        sliceNode = widget.mrmlSliceNode()
        volumeID = widget.mrmlSliceCompositeNode().GetBackgroundVolumeID()
        volume = slicer.mrmlScene.GetNodeByID(volumeID) if volumeID else None
        if Astro.isAstroVolume(volume) and Astro.dimensions(volume) >= 3 and sliceNode.GetOrientation() == "XY":
            return volume, sliceNode
        return None, None

    def syncScrubber(self):
        """The scrubber on the cube shown in the active view (the dataset or
        a product shown in its place, e.g. a smoothed or blanked copy). The
        active view shows no channel map (a map, the 3D view, a plot): the
        scrubber keeps its cube while it is of the active dataset, or takes
        a channel map of the dataset (or of a product)."""
        if self.scrubberBar is None:
            return
        volume, sliceNode = self.viewCube(self.activeViewKey)
        dataset = self.activeVolume()
        if volume is None:
            # the channel maps of the dataset (or of its products): the view
            # of the scrubber first
            maps = []
            for key in slicer.app.layoutManager().sliceViewNames():
                cube, node = self.viewCube(key)
                if cube is not None and dataset is not None and Astro.sourceOf(cube) is dataset:
                    maps.insert(0 if node is self.scrubberBar.sliceNode else len(maps), (cube, node))
            current = self.scrubberBar.volume
            if maps:
                volume, sliceNode = maps[0]
            elif current is not None and current.GetScene() is not None and dataset is not None and \
                    Astro.sourceOf(current) is dataset and self.scrubberBar.sliceNode is not None:
                # none: the scrubber keeps its cube and its channel
                volume, sliceNode = current, self.scrubberBar.sliceNode
            else:
                volume, sliceNode = dataset, None
        self.scrubberBar.setVolume(volume, sliceNode)

    def refresh3DViewBars(self):
        """The eye and the data named in the bars of the 3D views (a
        rendering shown or hidden in Inspect, a panel or the logic)."""
        for key, bar in self.views.bars.items():
            if key.startswith("3D"):
                bar.refresh()

    def onDatasetClicked(self, volume):
        """A dataset card clicked: another dataset opens in the views; the
        active one gets its views back (its products shown in its place go
        away). The views are fitted to the data (the channel is kept)."""
        self.setHomeVisible(False)
        if volume is self.activeVolume():
            # the dataset back in every view: products shown in its place and
            # data dropped on single views are replaced
            slicer.modules.astrovolume.logic().HideProductsInViews(volume)
            self.visibility.extra = {}
            self.visibility.only = {}
            self.arrangeViews(everywhere=True)
        else:
            self.activate(volume)
        self.fitAllViews()
        self.views.refresh()

    def fitAllViews(self):
        """The slice views of the layout fitted to their data (each keeps its
        orientation and channel) and the cameras of the 3D views fitted to
        the data they show."""
        layoutManager = slicer.app.layoutManager()
        if layoutManager is None:
            return
        for name in layoutManager.sliceViewNames():
            widget = layoutManager.sliceWidget(name)
            sliceNode = widget.mrmlSliceNode() if widget is not None else None
            if sliceNode is None or not sliceNode.IsMappedInLayout():
                continue
            sliceLogic = widget.sliceLogic()
            if sliceLogic is None or not widget.mrmlSliceCompositeNode().GetBackgroundVolumeID():
                continue
            self.fittedViews.fit(sliceLogic, keepOffset=True)
        for index in range(layoutManager.threeDViewCount):
            widget = layoutManager.threeDWidget(index)
            viewNode = widget.mrmlViewNode() if widget is not None else None
            if viewNode is None or not viewNode.IsMappedInLayout() or \
                    self.visibility.renderedVolume(viewNode.GetID()) is None:
                continue
            fitThreeDView(widget)

    def activate(self, volume):
        """Opens a dataset: active volume, in the views (channel map, moment
        0, position-velocity, 3D)."""
        selection = slicer.app.applicationLogic().GetSelectionNode()
        selection.SetActiveVolumeID(volume.GetID())
        slicer.app.applicationLogic().PropagateVolumeSelection(0)
        self.setShownDataset(volume)
        self.refresh()
        self.arrangeViews()
        self.fitViewsLater()

    def setShownDataset(self, volume):
        """The dataset arranged in the views, by a weak reference (a node
        ID is not enough: a dataset deleted and loaded again can get the same
        ID, and its views would not be arranged)."""
        self.shownDataset = vtk.vtkWeakReference()
        if volume is not None:
            self.shownDataset.Set(volume)

    def isShownDataset(self, volume):
        reference = getattr(self, "shownDataset", None)
        return reference is not None and volume is not None and reference.Get() is volume

    def fitViewsLater(self):
        """The views fitted to the data once they have their size (the first
        data opened: the views replace the Home page, their sizes change
        after the fit of arrangeViews)."""
        self.fitLaterTimer.start()

    def onFitLater(self):
        if self.active and not self.page:
            self.fitAllViews()

    def isSettled(self):
        """True when no refresh, fit or refit of the views and no update of
        the dots of the cards is waiting: the views and the cards show their
        final state (for scripts and tests, whatever the speed of the
        computer)."""
        return not (self.refreshTimer.isActive() or self.fitLaterTimer.isActive() or
                    self.shownTimer.isActive() or
                    self.fittedViews.timer.isActive() or self.fittedViews.pending)

    # ------------------------------------------------------------------
    def viewNodeID(self, key):
        layoutManager = slicer.app.layoutManager()
        if key.startswith("3D"):
            widget = layoutManager.threeDWidget(int(key[2:]))
            return widget.mrmlViewNode().GetID() if widget is not None else None
        if key.startswith("Plot"):
            widget = layoutManager.plotWidget(int(key[4:]))
            return widget.mrmlPlotViewNode().GetID() if widget is not None else None
        widget = layoutManager.sliceWidget(key)
        return widget.mrmlSliceNode().GetID() if widget is not None else None

    def setActiveView(self, key):
        """The view clicked last (amber border): the scrubber moves it when
        it shows a cube."""
        self.activeViewKey = key
        self.views.setActive(key)
        if self.inspector is not None:
            self.inspector.exportPanel.onActiveViewChanged(key)
        self.syncScrubber()
        self.updateShownProducts()

    def dropNode(self, key, nodeID):
        """Data dragged from the Datasets drawer onto a view: shown in that
        view only."""
        self.setHomeVisible(False)
        if Contours.isProductID(nodeID):
            self.dropContours(key, nodeID)
            return
        node = slicer.mrmlScene.GetNodeByID(nodeID)
        viewNodeID = self.viewNodeID(key)
        if node is None or viewNodeID is None:
            return
        if key.startswith("Plot"):
            # a cube dropped on the plot: its spectrum
            if Astro.isAstroVolume(node) and Astro.dimensions(node) >= 3:
                self.showSpectrumPlot(node)
            self.setActiveView(key)
            return
        if node.IsA("vtkMRMLSegmentationNode"):
            # a mask: also in that view, over its cube (or its smoothed copy);
            # hidden: in that view only; shown in all the views: as it is
            if not self.visibility.isAllowedIn(node, viewNodeID):
                reference = node.GetNodeReference(
                    slicer.vtkMRMLSegmentationNode.GetReferenceImageGeometryReferenceRole())
                cube = reference.GetName() if reference is not None else "its data"
                self.statusBar.showMessage(f"{node.GetName()}: drop it on a view showing {cube} "
                                           "(or a copy on its grid, e.g. smoothed).")
                return
            shown = self.isMaskShown(node)
            if not shown or node.GetID() in self.visibility.only:
                self.visibility.showOnlyIn(node, viewNodeID, add=shown)
                # dragged onto every view it can be shown in: in all of them
                # (a click hides it then)
                mapped = {self.viewNodeID(key) for key in self.mappedViewKeys()}
                if self.visibility.only.get(node.GetID(), set()) >= self.visibility.allowedViews(node) & mapped:
                    self.visibility.showEverywhere(node)
            self.setMaskShown(node, True)
            self.visibility.update()
            self.setActiveView(key)
            return
        if node.IsA("vtkMRMLTableNode"):
            # a catalogue: its points also in that view (hidden: in that view
            # only; shown in all the views: as they are)
            if self.addCatalogueToView(node, viewNodeID):
                self.setActiveView(key)
            return
        if not Astro.isAstroVolume(node):
            return
        if key.startswith("3D"):
            if Astro.dimensions(node) < 3:
                return
            # data on the sky grid of what the view renders (e.g. a smoothed
            # copy of the cube): the camera is kept
            rendered = self.visibility.renderedVolume(viewNodeID)
            self.visibility.renderInView(node, viewNodeID,
                                         centerCamera=rendered is None or not Astro.sameSkyGrid(rendered, node))
        else:
            sliceNode = slicer.mrmlScene.GetNodeByID(viewNodeID)
            composite = slicer.app.layoutManager().sliceWidget(key).mrmlSliceCompositeNode()
            orientation = sliceNode.GetOrientation() if Astro.dimensions(node) >= 3 else "XY"
            self.showInSliceView(sliceNode, composite, node, orientation)
        # data of another dataset (an image or a cube): shown in that view
        # only, the active dataset stays (the scrubber follows the cube of
        # the active view); the first data dropped become the active ones
        if self.activeVolume() is None:
            slicer.app.applicationLogic().GetSelectionNode().SetActiveVolumeID(Astro.sourceOf(node).GetID())
        self.visibility.update()
        self.setActiveView(key)

    def showComputedMaps(self, volumeIDs):
        """Moment maps computed in the Moments panel: more than one, each in a
        2D view of the four views (three maps: red, yellow and green; two:
        yellow and green, the channel map stays in the red view); one map: in
        place of a view of its cube, as a click on it."""
        maps = [node for node in (slicer.mrmlScene.GetNodeByID(volumeID) for volumeID in volumeIDs)
                if node is not None]
        if not maps or slicer.app.layoutManager() is None:
            return
        self.setHomeVisible(False)
        if len(maps) == 1:
            slicer.modules.astrovolume.logic().ShowResultInViews(maps[0], Astro.sourceOf(maps[0]))
            self.visibility.update()
            self.views.refresh()
            self.updateShownProducts()
            self.updateShowButtons()
            return
        if not self.fourViews():
            self.setViewLayout(self.layouts().index(slicer.vtkMRMLLayoutNode.SlicerLayoutFourUpView))
        logic = slicer.modules.astrovolume.logic()
        for key, node in zip(("Red", "Yellow", "Green")[-len(maps):], maps):
            # (no more shown in place of the dataset elsewhere)
            if logic.IsProductShownInViews(node):
                logic.HideProductInViews(node)
            sliceNode = slicer.mrmlScene.GetNodeByID(f"vtkMRMLSliceNode{key}")
            composite = slicer.mrmlScene.GetNodeByID(f"vtkMRMLSliceCompositeNode{key}")
            if sliceNode is not None and composite is not None:
                self.showInSliceView(sliceNode, composite, node, "XY")
        self.visibility.update()
        self.views.refresh()
        self.updateShownProducts()
        self.updateShowButtons()

    def dropContours(self, key, productID):
        """Contours (a product of a card) dragged onto a view: as a mask,
        also in that view if it is a slice view showing their dataset; the
        contours of the dataset hidden: in that view only; shown in all the
        views: as they are. The contours of a dataset share their views."""
        volume, contours, sourceID = Contours.fromProductID(productID)
        viewNodeID = self.viewNodeID(key)
        if contours is None or viewNodeID is None or key.startswith("Plot"):
            return
        if not self.visibility.isAllowedIn(contours, viewNodeID):
            self.statusBar.showMessage(f"Contours over {volume.GetName()}: drop them on a slice view showing "
                                       f"{volume.GetName()}.")
            return
        shown = self.isMaskShown(contours)
        if not shown or contours.GetID() in self.visibility.only:
            self.visibility.showOnlyIn(contours, viewNodeID, add=shown)
            # dragged onto every view they can be shown in: in all of them
            mapped = {self.viewNodeID(key) for key in self.mappedViewKeys()}
            if self.visibility.only.get(contours.GetID(), set()) >= self.visibility.allowedViews(contours) & mapped:
                self.visibility.showEverywhere(contours)
        slicer.vtkSlicerAstroVolumeLogic.SetContourSourceVisibility(contours, sourceID, True)
        self.visibility.update()
        self.updateContoursPanel(volume)
        self.setActiveView(key)

    def toggleContours(self, productID):
        """Contours (a product of a card) shown in all the views showing their
        dataset, or hidden if they are shown (shown only in some views,
        dragged there: in all of them)."""
        volume, contours, sourceID = Contours.fromProductID(productID)
        if contours is None:
            return
        onlyInSomeViews = contours.GetID() in self.visibility.only
        self.visibility.showEverywhere(contours)
        visible = onlyInSomeViews or not slicer.vtkSlicerAstroVolumeLogic.GetContourSourceVisibility(contours, sourceID)
        slicer.vtkSlicerAstroVolumeLogic.SetContourSourceVisibility(contours, sourceID, visible)
        self.visibility.update()
        self.updateContoursPanel(volume)
        self.updateShownProducts()

    def updateContoursPanel(self, volume):
        """The Contours tab shows the contours of the dataset: its eyes follow."""
        if self.inspector is not None and self.inspector.volume is volume:
            self.inspector.contoursWidget.updateSources()

    def showInSliceView(self, sliceNode, composite, node, orientation=None, clearForeground=True):
        """Data shown in a slice view. Data on the sky grid of what the view
        shows (the dataset and its products) keep the view (zoom, pan and
        channel; a 2D map moves the view to its plane only); other data: the
        orientation is set and the view fitted."""
        previousID = composite.GetBackgroundVolumeID()
        previous = slicer.mrmlScene.GetNodeByID(previousID) if previousID else None
        if Astro.dimensions(node) < 3:
            # (for the cube shown there after the map)
            slicer.vtkSlicerAstroVolumeLogic.KeepCubeOrientation(sliceNode, previous)
        composite.SetBackgroundVolumeID(node.GetID())
        if clearForeground:
            composite.SetForegroundVolumeID(None)
        sliceLogic = slicer.app.applicationLogic().GetSliceLogic(sliceNode)
        orientation = orientation or sliceNode.GetOrientation()
        if previous is node and sliceNode.GetOrientation() == orientation:
            # already shown so: the view is kept
            return
        if (previous is not None and previous is not node and sliceNode.GetOrientation() == orientation
                and Astro.sameSkyGrid(previous, node)):
            if Astro.sameGrid(previous, node) or sliceLogic is None:
                return
            if Astro.dimensions(node) >= 3 and orientation == "XY":
                # back to a cube: the channel of the scrubber
                scrubber = self.scrubberBar
                channel = scrubber.scrubber.currentIndex if scrubber is not None and scrubber.scrubber.count() > 0 else None
                if channel is not None and channel >= 0:
                    Astro.setSliceToChannel(node, sliceNode, channel)
                    return
            # a map: its plane (zoom and pan kept)
            bounds = [0.0] * 6
            sliceLogic.GetVolumeSliceBounds(node, bounds)
            sliceLogic.SetSliceOffset(0.5 * (bounds[4] + bounds[5]))
            return
        # another orientation first: the slice is recomputed for the new data
        sliceNode.SetOrientation("XZ" if orientation == "XY" else "XY")
        sliceNode.SetOrientation(orientation)
        if sliceLogic is not None:
            self.fittedViews.fit(sliceLogic)

    def onConsoleVisibilityChanged(self, visible):
        """The console closed with its own button: the developer button
        unchecked."""
        button = self.header.developerButton
        if button.checked != visible:
            button.blockSignals(True)
            button.checked = visible
            button.blockSignals(False)

    def errorLogDock(self):
        return slicer.util.mainWindow().findChild("QDockWidget", "ErrorLogDockWidget")

    def onErrorLogVisibilityChanged(self, visible):
        """The error log closed with its own button: the error log button
        unchecked. Shown: its new warnings and errors seen."""
        button = self.header.errorLogButton
        if button.checked != visible:
            button.blockSignals(True)
            button.checked = visible
            button.blockSignals(False)
        if visible:
            self.setErrorLogAlert(None)

    def onErrorLogEntryAdded(self, level):
        """A new warning or error while the error log is hidden: the icon of
        its button in the colour of the worst one (as the error log icon of
        Slicer's status bar)."""
        dock = self.errorLogDock()
        if dock is None or dock.visible:
            return
        if level >= ctk.ctkErrorLogLevel.Error:
            self.setErrorLogAlert("err")
        elif level >= ctk.ctkErrorLogLevel.Warning and self.errorLogAlert != "err":
            self.setErrorLogAlert("warn")

    def setErrorLogAlert(self, token):
        """None: no new warnings or errors; "warn" or "err": the colour of the
        icon of the error log button, and its tooltip."""
        self.errorLogAlert = token
        if self.header is None:
            return
        button = self.header.errorLogButton
        button.setIcon(theme().icon("errorLog", token or "muted"))
        news = {"warn": "New warnings", "err": "New errors"}.get(token)
        button.toolTip = f"{ERROR_LOG_TOOLTIP}. {news} since it was last shown." if news else ERROR_LOG_TOOLTIP

    def setErrorLogVisible(self, visible):
        """The error log of Slicer below the views (its place in Slicer kept,
        restored when leaving the Workbench)."""
        mainWindow = slicer.util.mainWindow()
        dock = self.errorLogDock()
        if dock is None:
            return
        if visible and not dock.floating and mainWindow.dockWidgetArea(dock) != qt.Qt.BottomDockWidgetArea:
            self.saved.setdefault("errorLogArea", mainWindow.dockWidgetArea(dock))
            # in a row of its own below the channel scrubber (the width of
            # the views), not beside it
            scrubber = mainWindow.findChild("QDockWidget", "WorkbenchScrubber")
            if scrubber is not None and scrubber.visible:
                mainWindow.splitDockWidget(scrubber, dock, qt.Qt.Vertical)
            else:
                mainWindow.addDockWidget(qt.Qt.BottomDockWidgetArea, dock)
            dock.visible = True
            mainWindow.resizeDocks([dock], [ERROR_LOG_HEIGHT], qt.Qt.Vertical)
        dock.visible = visible
        if visible:
            dock.raise_()

    def setPythonConsoleVisible(self, visible):
        mainWindow = slicer.util.mainWindow()
        console = mainWindow.findChild("QDockWidget", "PythonConsoleDockWidget")
        if console is None:
            return
        if visible and mainWindow.dockWidgetArea(console) == qt.Qt.NoDockWidgetArea:
            mainWindow.addDockWidget(qt.Qt.BottomDockWidgetArea, console)
        console.visible = visible
        if visible:
            console.raise_()

    def showProduct(self, nodeID):
        if Contours.isProductID(nodeID):
            self.toggleContours(nodeID)
            return
        node = slicer.mrmlScene.GetNodeByID(nodeID)
        if node is None:
            return
        if node.IsA("vtkMRMLSegmentationNode"):
            # shown in every view of its cube (also when its segments were
            # hidden, e.g. the eye of the Mask tab, or when it was dragged
            # onto one view), or hidden if it is shown there
            onlyInOneView = node.GetID() in self.visibility.only
            self.visibility.showEverywhere(node)
            self.setMaskShown(node, onlyInOneView or not self.isMaskShown(node))
            return
        if node.IsA("vtkMRMLTableNode"):
            # a catalogue: its points shown in all the views (or hidden)
            self.toggleCatalogue(node)
            return
        if not Astro.isAstroVolume(node):
            return
        if Astro.attribute(node, "DATAMODEL", "") == "PROFILE":
            self.toggleProfile(node)
            return
        # data: in place of the dataset in its views, or back (the same as
        # the Show buttons of the panels; vtkSlicerAstroVolumeLogic)
        dataset = self.activeVolume()
        logic = slicer.modules.astrovolume.logic()
        if dataset is not None and not logic.IsProductShownInViews(node):
            # dragged onto the views until the dataset is in none of them:
            # the dataset back (as a click on its card)
            shown = self.shownViews()
            if shown.get(node.GetID()) and not shown.get(dataset.GetID()):
                self.onDatasetClicked(dataset)
                return
        source = Astro.sourceOf(node)
        if dataset is None or (source is not dataset and source is not node):
            dataset = source
        logic.ToggleProductInViews(node, dataset)
        self.visibility.update()
        self.views.refresh()

    def toggleCatalogue(self, table):
        """The points of a catalogue (SoFiA, celestial catalogues) in all the
        views, with their names, or hidden if they are shown. Shown only in
        one view (dragged onto it): in all the views. The points stay locked
        (Move of the Sources tab moves them)."""
        points = slicer.vtkSlicerAstroVolumeLogic.GetSourceCataloguePoints(table)
        displayNode = points.GetDisplayNode() if points is not None else None
        if displayNode is None:
            return False
        onlyInOneView = displayNode.GetNumberOfViewNodeIDs() > 0
        show = onlyInOneView or not self.shownViews().get(table.GetID())
        self.showCatalogueIn(table, None if show else [])
        return True

    def addCatalogueToView(self, table, viewNodeID):
        """The points of a catalogue also in a view (a catalogue dragged onto
        it). Returns False if it has no points."""
        points = slicer.vtkSlicerAstroVolumeLogic.GetSourceCataloguePoints(table)
        displayNode = points.GetDisplayNode() if points is not None else None
        if displayNode is None:
            return False
        everywhere = displayNode.GetVisibility() and displayNode.GetNumberOfViewNodeIDs() == 0 and \
            displayNode.GetVisibility2D() and displayNode.GetVisibility3D()
        if everywhere:
            return True
        keys = set(self.shownViews().get(table.GetID(), set()))
        viewNodeIDs = {self.viewNodeID(key) for key in keys} | {viewNodeID}
        viewNodeIDs.discard(None)
        # dragged onto every view: in all the views (a click hides them then)
        if {self.viewNodeID(key) for key in self.mappedViewKeys()} <= viewNodeIDs:
            return self.showCatalogueIn(table, None)
        return self.showCatalogueIn(table, sorted(viewNodeIDs))

    def threeDKeys(self):
        """The keys of the 3D views of the layout, in the order of their names
        ("1", "2"...). Not the order of the 3D widgets: Slicer keeps them by
        address (any order, another one when a view is made), and a view node
        of another module (e.g. the view of SlicerVirtualReality) can have a
        widget out of the layout."""
        layoutManager = slicer.app.layoutManager()
        views = []
        for index in range(layoutManager.threeDViewCount if layoutManager is not None else 0):
            widget = layoutManager.threeDWidget(index)
            viewNode = widget.mrmlViewNode() if widget is not None else None
            if viewNode is not None and viewNode.IsMappedInLayout():
                name = viewNode.GetLayoutName() or ""
                views.append((not name.isdigit(), int(name) if name.isdigit() else 0, name, f"3D{index}"))
        return [view[-1] for view in sorted(views)]

    def threeDKey(self):
        """The key of the first 3D view of the layout ("3D0" without one)."""
        return next(iter(self.threeDKeys()), "3D0")

    def otherThreeDViews(self, viewNodeID):
        """The IDs of the other 3D views of the layout."""
        return [other for other in (self.viewNodeID(key) for key in self.threeDKeys()) if other != viewNodeID]

    def mappedViewKeys(self):
        """The keys of the slice and 3D views of the layout ("Red", "3D0")."""
        layoutManager = slicer.app.layoutManager()
        keys = set()
        if layoutManager is None:
            return keys
        for name in layoutManager.sliceViewNames():
            widget = layoutManager.sliceWidget(name)
            sliceNode = widget.mrmlSliceNode() if widget is not None else None
            if sliceNode is not None and sliceNode.IsMappedInLayout():
                keys.add(name)
        for index in range(layoutManager.threeDViewCount):
            widget = layoutManager.threeDWidget(index)
            viewNode = widget.mrmlViewNode() if widget is not None else None
            if viewNode is not None and viewNode.IsMappedInLayout():
                keys.add(f"3D{index}")
        return keys

    def showCatalogueIn(self, table, viewNodeIDs=None):
        """The points of a catalogue in the views (viewNodeIDs None: all of
        them; empty: none), with their names; locked (Move off)."""
        points = slicer.vtkSlicerAstroVolumeLogic.GetSourceCataloguePoints(table)
        displayNode = points.GetDisplayNode() if points is not None else None
        if displayNode is None:
            return False
        slices = viewNodeIDs is None or any(
            isinstance(slicer.mrmlScene.GetNodeByID(viewID), slicer.vtkMRMLSliceNode) for viewID in viewNodeIDs)
        threeD = viewNodeIDs is None or any(
            isinstance(slicer.mrmlScene.GetNodeByID(viewID), slicer.vtkMRMLViewNode) for viewID in viewNodeIDs)
        wasModifying = displayNode.StartModify()
        displayNode.RemoveAllViewNodeIDs()
        for viewID in viewNodeIDs or []:
            displayNode.AddViewNodeID(viewID)
        displayNode.SetVisibility(True)
        displayNode.SetVisibility2D(slices)
        displayNode.SetVisibility3D(threeD)
        displayNode.SliceProjectionOff()
        if slices or threeD:
            displayNode.SetPointLabelsVisibility(True)
        displayNode.EndModify(wasModifying)
        slicer.vtkSlicerAstroVolumeLogic.SetSourcePointsLocked(table, True)
        self.views.refresh()
        self.updateShownProducts()
        return True

    def toggleProfile(self, profile):
        """A profile (Profiles panel) in the plot of the views, or out of it
        if it is shown: its series added to or removed from the chart of the
        profiles. Shown: the views with the plot."""
        series = Astro.profileSeries(profile)
        chart = slicer.util.getFirstNodeByClassByName("vtkMRMLPlotChartNode", Astro.PROFILE_CHART_NAME)
        if self.shownViews().get(profile.GetID()):
            for node in series:
                if chart is not None and chart.HasPlotSeriesNodeID(node.GetID()):
                    chart.RemovePlotSeriesNodeID(node.GetID())
        else:
            if chart is None and series:
                chart = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLPlotChartNode", Astro.PROFILE_CHART_NAME)
                chart.SetXAxisTitle("Velocity (km/s)")
            for node in series:
                if not chart.HasPlotSeriesNodeID(node.GetID()):
                    chart.AddAndObservePlotSeriesNodeID(node.GetID())
                # each profile of the chart in its colour
                slicer.vtkSlicerAstroVolumeLogic.SetFreeProfileColor(chart, node)
            arrangement = slicer.app.layoutManager().layoutLogic().GetLayoutNode().GetViewArrangement()
            if arrangement not in (self.PLOT_VIEWS, slicer.vtkMRMLLayoutNode.SlicerLayoutOneUpPlotView):
                self.setViewLayout(self.layouts().index(self.PLOT_VIEWS))
            self.showSpectrumPlot(Astro.sourceOf(profile))
        self.views.refresh()
        self.updateShownProducts()

    def renameProduct(self, nodeID, name):
        """A product renamed from its row on the card (Astro.renameProduct:
        still a product of its data for the Workbench and the panels)."""
        node = slicer.mrmlScene.GetNodeByID(nodeID) if not Contours.isProductID(nodeID) else None
        if node is None or not Astro.renameProduct(node, name):
            return False
        self.refresh()
        self.views.refresh()
        return True

    def deleteProduct(self, nodeID):
        """A product deleted from its row on the card (confirmed there), with
        everything made from it (its maps, profiles, masks...). Products
        shown in place of their dataset: the dataset back first. Contours:
        those of their source data over the dataset."""
        if Contours.isProductID(nodeID):
            volume, contours, sourceID = Contours.fromProductID(nodeID)
            if contours is None:
                return False
            Contours.removeSource(contours, sourceID)
            self.updateContoursPanel(volume)
            self.refresh()
            self.views.refresh()
            return True
        node = slicer.mrmlScene.GetNodeByID(nodeID)
        if node is None:
            return False
        nodes = []
        if Astro.isAstroVolume(node):
            nodes = Astro.derivedNodes(node, slicer.mrmlScene)
        elif node.IsA("vtkMRMLTableNode"):
            points = slicer.vtkSlicerAstroVolumeLogic.GetSourceCataloguePoints(node)
            nodes = [points] if points is not None else []
        logic = slicer.modules.astrovolume.logic()
        for volume in [node] + nodes:
            if volume.IsA("vtkMRMLAstroVolumeNode") and logic.IsProductShownInViews(volume):
                logic.HideProductInViews(volume)
        if Astro.isAstroVolume(node) and Astro.attribute(node, "DATAMODEL", "") == "PROFILE":
            nodes = Astro.profileSeries(node) + [node.GetNodeReference(Astro.PROFILE_TABLE_ROLE)] + nodes
        for other in nodes + [node]:
            if other is not None and other.GetScene() is not None:
                slicer.mrmlScene.RemoveNode(other)
        self.refresh()
        self.views.refresh()
        return True

    @staticmethod
    def isMaskShown(segmentation):
        """The mask is shown: its display and at least one of its segments."""
        displayNode = segmentation.GetDisplayNode()
        if displayNode is None or not displayNode.GetVisibility():
            return False
        ids = segmentation.GetSegmentation().GetSegmentIDs() if segmentation.GetSegmentation() else []
        return any(displayNode.GetSegmentVisibility(segmentID) for segmentID in ids)

    @staticmethod
    def setMaskShown(segmentation, shown):
        displayNode = segmentation.GetDisplayNode()
        if displayNode is None:
            segmentation.CreateDefaultDisplayNodes()
            displayNode = segmentation.GetDisplayNode()
        if displayNode is None:
            return
        if shown:
            displayNode.SetVisibility(True)
            displayNode.SetAllSegmentsVisibility(True)
        else:
            displayNode.SetVisibility(False)

    def fitSliceView(self, sliceNode):
        """Fit one view to its data, keeping its orientation (the fit of the
        application logic resets the orientations of all the views) and its
        channel, unless the slice is outside the data."""
        sliceLogic = slicer.app.applicationLogic().GetSliceLogic(sliceNode) if sliceNode is not None else None
        if sliceLogic is not None:
            bounds = [0.0] * 6
            sliceLogic.GetSliceBounds(bounds)
            self.fittedViews.fit(sliceLogic, keepOffset=bounds[4] <= sliceLogic.GetSliceOffset() <= bounds[5])

    # ------------------------------------------------------------------
    THREE_VIEWS = 3501
    THREE_VIEWS_LAYOUT = """
<layout type="horizontal" split="true">
 <item splitSize="600">
  <view class="vtkMRMLSliceNode" singletontag="Red">
   <property name="viewlabel" action="default">R</property>
   <property name="viewcolor" action="default">#F34A33</property>
  </view>
 </item>
 <item splitSize="400">
  <layout type="vertical" split="true">
   <item>
    <view class="vtkMRMLSliceNode" singletontag="Yellow">
     <property name="viewlabel" action="default">Y</property>
     <property name="viewcolor" action="default">#EDD54C</property>
    </view>
   </item>
   <item>
    <view class="vtkMRMLViewNode" singletontag="1">
     <property name="viewlabel" action="default">1</property>
    </view>
   </item>
  </layout>
 </item>
</layout>"""

    # the layout with a plot of SlicerAstro (vtkSlicerAstroVolumeLogic):
    # channel map and 3D view above, plot view below
    PLOT_VIEWS = 3502

    # the layouts with the 3D view "2", "3"... alone (oneUpThreeDLayout)
    ONE_UP_THREE_D = 3510

    def layouts(self):
        """Layouts of the switch: one view, three views (channel map,
        position-velocity along declination, 3D), four views, views with a
        plot, the 3D view above three slice views (the layout of the
        Moment maps module), and two 3D views above three slice views."""
        layoutNode = slicer.app.layoutManager().layoutLogic().GetLayoutNode()
        if not layoutNode.IsLayoutDescription(self.THREE_VIEWS):
            layoutNode.AddLayoutDescription(self.THREE_VIEWS, self.THREE_VIEWS_LAYOUT)
        slicer.vtkSlicerAstroVolumeLogic.AddPlotLayout(layoutNode)
        # (known also for the scenes saved with it)
        self.oneUpThreeDLayout("2")
        return (slicer.vtkMRMLLayoutNode.SlicerLayoutOneUpRedSliceView, self.THREE_VIEWS,
                slicer.vtkMRMLLayoutNode.SlicerLayoutFourUpView, self.PLOT_VIEWS,
                slicer.vtkMRMLLayoutNode.SlicerLayoutConventionalView,
                slicer.vtkMRMLLayoutNode.SlicerLayoutDual3DView)

    def oneUpThreeDLayout(self, name):
        """The layout with one 3D view alone, by the name of the view ("1",
        "2"...): Slicer has it only for the first one."""
        if not name or name == "1" or not name.isdigit():
            return slicer.vtkMRMLLayoutNode.SlicerLayoutOneUp3DView
        layoutNode = slicer.app.layoutManager().layoutLogic().GetLayoutNode()
        layoutID = self.ONE_UP_THREE_D + int(name)
        if not layoutNode.IsLayoutDescription(layoutID):
            layoutNode.AddLayoutDescription(layoutID, f"""
<layout type="horizontal">
 <item>
  <view class="vtkMRMLViewNode" singletontag="{name}">
   <property name="viewlabel" action="default">{name}</property>
  </view>
 </item>
</layout>""")
        return layoutID

    def fourViews(self):
        """A layout with the three slice views (red, yellow, green) and 3D:
        four views, or one or two 3D views above three slice views."""
        layoutNode = slicer.app.layoutManager().layoutLogic().GetLayoutNode()
        return layoutNode.GetViewArrangement() in (slicer.vtkMRMLLayoutNode.SlicerLayoutFourUpView,
                                                   slicer.vtkMRMLLayoutNode.SlicerLayoutConventionalView,
                                                   slicer.vtkMRMLLayoutNode.SlicerLayoutDual3DView)

    def layoutIndex(self):
        arrangement = slicer.app.layoutManager().layoutLogic().GetLayoutNode().GetViewArrangement()
        layouts = self.layouts()
        return layouts.index(arrangement) if arrangement in layouts else 2

    def setViewLayout(self, index):
        slicer.app.layoutManager().setLayout(self.layouts()[index])
        self.styleViews()
        self.arrangeViews()

    def toggleMaximized(self, oneUp):
        """Maximize button of a view: the view alone; clicked again, back to
        the layout before."""
        layoutManager = slicer.app.layoutManager()
        arrangement = layoutManager.layoutLogic().GetLayoutNode().GetViewArrangement()
        if arrangement == oneUp:
            previous = getattr(self, "layoutBeforeMaximize", None)
            layoutManager.setLayout(previous if previous is not None
                                    else slicer.vtkMRMLLayoutNode.SlicerLayoutFourUpView)
        else:
            self.layoutBeforeMaximize = arrangement
            layoutManager.setLayout(oneUp)
        self.styleViews()

    def onLayoutChanged(self, arrangement=None):
        """Layout changed elsewhere (maximize buttons of the views, "Open in
        plot view" of Profiles): view bars on the new views, the layout
        switch follows."""
        if not self.active:
            return
        self.styleViews()
        # the colour-function tool on the 3D views of the new layout
        if getattr(self, "tool", None) == "colorFunction":
            self.colorFunctionDrag.setEnabled(True)
        layouts = self.layouts()
        arrangement = slicer.app.layoutManager().layoutLogic().GetLayoutNode().GetViewArrangement()
        switch = self.header.layoutButton
        if arrangement in layouts:
            switch.setCurrentIndex(layouts.index(arrangement), notify=False)
        else:
            switch.clear()
        # the active view no more in the layout (e.g. the second 3D view):
        # the first one shown, so that the frame and the dots of the cards
        # tell the active view again
        mapped = self.mappedViewKeys()
        if mapped and self.activeViewKey not in mapped and not str(self.activeViewKey).startswith("Plot"):
            self.setActiveView("Red" if "Red" in mapped else sorted(mapped)[0])
        self.inspector.exportPanel.refresh()
        self.updateShownProducts()

    def showSpectrumPlot(self, volume):
        """The plot view of the layout with a plot: the profiles of the cube
        computed in Process (Profiles); empty until one is computed."""
        layoutManager = slicer.app.layoutManager()
        arrangement = layoutManager.layoutLogic().GetLayoutNode().GetViewArrangement()
        if arrangement not in (self.PLOT_VIEWS, slicer.vtkMRMLLayoutNode.SlicerLayoutOneUpPlotView):
            return None
        plotWidget = layoutManager.plotWidget(0) if layoutManager.plotViewCount > 0 else None
        if plotWidget is None:
            return None
        chart = None
        profiles = slicer.util.getFirstNodeByClassByName("vtkMRMLPlotChartNode", Astro.PROFILE_CHART_NAME)
        if volume is not None and profiles is not None:
            # the profiles of the cube or of its products (e.g. of its
            # smoothed copy): <name of the cube>_Profile_<n>
            dataset = Astro.sourceOf(volume)
            for (productID, name, detail, icon, node), depth, parent in \
                    Astro.productTree(dataset, slicer.mrmlScene, profiles=True):
                if Astro.attribute(node, "DATAMODEL", "") == "PROFILE" and \
                        any(profiles.HasPlotSeriesNodeID(series.GetID()) for series in Astro.profileSeries(node)):
                    chart = profiles
                    break
        viewNode = plotWidget.mrmlPlotViewNode()
        chartID = chart.GetID() if chart is not None else None
        # another chart shown in the view (e.g. the rings of Modeling) stays:
        # only an empty view or the profiles are replaced
        currentID = viewNode.GetPlotChartNodeID()
        current = slicer.mrmlScene.GetNodeByID(currentID) if currentID else None
        if current is not None and current is not profiles:
            return current
        if currentID != chartID:
            viewNode.SetPlotChartNodeID(chartID)
        return chart

    def arrangeViews(self, everywhere=False):
        """The active dataset in the views. A cube: red the channel map
        (XY), yellow position-velocity along declination (ZY), green
        position-velocity along right ascension (XZ), and the 3D view. An
        image: the sky plane in each view. Its products (moment maps, ...)
        go in a view when clicked, dragged there or computed. Two 3D views
        keep the cubes put there (e.g. to compare two), if one of them shows
        the dataset; everywhere: the dataset in all of them."""
        volume = self.activeVolume()
        if volume is None:
            return
        cube = Astro.dimensions(volume) >= 3
        views = (("Red", volume, "XY"),
                 ("Yellow", volume, "ZY" if cube else "XY"),
                 ("Green", volume, "XZ" if cube else "XY"))
        for name, node, orientation in views:
            composite = slicer.mrmlScene.GetNodeByID(f"vtkMRMLSliceCompositeNode{name}")
            sliceNode = slicer.mrmlScene.GetNodeByID(f"vtkMRMLSliceNode{name}")
            if composite is None or sliceNode is None:
                continue
            # views already on the grid of the data keep zoom, pan and
            # channel; the others are oriented and fitted
            self.showInSliceView(sliceNode, composite, node, orientation)
        if cube:
            # (without a 3D view in the layout: ready for when there is one)
            views = [self.viewNodeID(key) for key in self.threeDKeys() or [self.threeDKey()]]
            views = [view for view in views if view is not None]
            shown = [self.visibility.renderedVolume(view) or self.visibility.hiddenVolume(view) for view in views]
            for index, view in enumerate(views):
                first = index == 0 and (len(views) == 1 or volume not in shown)
                if not everywhere and not first and shown[index] is not None:
                    continue
                self.visibility.renderInView(
                    volume, view, centerCamera=shown[index] is None or not Astro.sameSkyGrid(shown[index], volume))
        self.visibility.update()
        if cube:
            self.showSpectrumPlot(volume)
        if cube and self.scrubberBar is not None:
            self.setActiveView("Red")
            self.scrubberBar.onIndexChanged(self.scrubberBar.scrubber.currentIndex)

    PLACE_CLASSES = {"points": "vtkMRMLMarkupsFiducialNode", "line": "vtkMRMLMarkupsLineNode",
                     "curve": "vtkMRMLMarkupsCurveNode", "closedCurve": "vtkMRMLMarkupsClosedCurveNode",
                     "angle": "vtkMRMLMarkupsAngleNode", "roi": "vtkMRMLMarkupsROINode"}

    def toolButtons(self):
        header = self.header
        return {"navigate": header.navigateButton, "crosshair": header.crosshairButton,
                "intersections": header.intersectionsButton,
                "colorFunction": header.colorFunctionButton,
                "points": header.pointsButton, "line": header.lineButton, "curve": header.curveButton,
                "closedCurve": header.closedCurveButton, "angle": header.angleButton, "roi": header.roiButton}

    def checkTool(self, mode):
        button = self.toolButtons().get(mode)
        if button is not None and not button.checked:
            button.blockSignals(True)
            button.checked = True
            button.blockSignals(False)

    def onInteractionModeChanged(self, caller=None, event=None):
        """Placement ended outside the header (right click, Esc, last point):
        the placement button is unchecked (navigation again)."""
        interaction = slicer.app.applicationLogic().GetInteractionNode()
        if self.tool in self.PLACE_CLASSES and interaction.GetCurrentInteractionMode() != interaction.Place:
            self.tool = "navigate"
            self.checkTool("navigate")
        elif self.tool == "colorFunction" and interaction.GetCurrentInteractionMode() != interaction.AdjustWindowLevel:
            # window/level ended elsewhere (e.g. a placement started)
            self.colorFunctionDrag.setEnabled(False)
            self.tool = "navigate"
            self.checkTool("navigate")

    def setInteraction(self, mode):
        interaction = slicer.app.applicationLogic().GetInteractionNode()
        # the placement button clicked again: placement ended
        if mode == getattr(self, "tool", None) and mode in self.PLACE_CLASSES and \
                interaction.GetCurrentInteractionMode() == interaction.Place:
            mode = "navigate"
        self.tool = mode
        self.checkTool(mode)
        crosshair = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLCrosshairNode")
        if crosshair is not None:
            crosshair.SetCrosshairMode(slicer.vtkMRMLCrosshairNode.ShowSmallBasic if mode == "crosshair"
                                       else slicer.vtkMRMLCrosshairNode.NoCrosshair)
        self.setSliceIntersections(mode == "intersections")
        placeClasses = self.PLACE_CLASSES
        if mode in placeClasses:
            selection = slicer.app.applicationLogic().GetSelectionNode()
            selection.SetReferenceActivePlaceNodeClassName(placeClasses[mode])
            # points: several in a row (one list); the others: one markup
            interaction.SetPlaceModePersistence(1 if mode == "points" else 0)
            interaction.SetCurrentInteractionMode(slicer.vtkMRMLInteractionNode.Place)
        elif mode == "colorFunction":
            # 2D views: window/level of Slicer; 3D views: the drag below
            interaction.SetCurrentInteractionMode(slicer.vtkMRMLInteractionNode.AdjustWindowLevel)
        else:
            interaction.SetCurrentInteractionMode(slicer.vtkMRMLInteractionNode.ViewTransform)
        self.colorFunctionDrag.setEnabled(mode == "colorFunction")

    INTERSECTION_OPERATIONS = ("IntersectingSlicesVisibility", "IntersectingSlicesInteractive")

    def setSliceIntersections(self, shown):
        """The slice intersections in the views (the intersections tool), not
        interactive: the lines only, no handles to move or rotate the slices."""
        logic = slicer.app.applicationLogic()
        logic.SetIntersectingSlicesEnabled(slicer.vtkMRMLApplicationLogic.IntersectingSlicesInteractive, False)
        logic.SetIntersectingSlicesEnabled(slicer.vtkMRMLApplicationLogic.IntersectingSlicesVisibility, bool(shown))

    def styleViews(self):
        """Views on the ink background, with the view bars of the Workbench
        instead of Slicer's view controllers and vertical slice sliders."""
        self.style3DViews()
        self.views.install()

    def style3DViews(self):
        """3D views: the dark sky in the dark theme, Slicer's gradient in the
        light theme, and no bounding box. The default view node of the scene
        has the same values, so the views keep them when a scene is closed or
        loaded (the view nodes are reset to the default node). Only these
        values: the others of the current default node are kept (the surface
        smoothing applied by the Volume rendering settings at startup was lost
        at the next scene close, and with it the smoothing of the views)."""
        color, color2 = (VIEW_COLOR, VIEW_COLOR) if theme().dark else LIGHT_VIEW_COLORS
        scene = slicer.mrmlScene
        current = scene.GetDefaultNodeByClass("vtkMRMLViewNode")
        if "defaultViewStyle" not in self.saved:
            reference = current if current is not None else slicer.vtkMRMLViewNode()
            self.saved["defaultViewStyle"] = (tuple(reference.GetBackgroundColor()),
                                              tuple(reference.GetBackgroundColor2()), reference.GetBoxVisible())
        default = slicer.vtkMRMLViewNode()
        if current is not None:
            default.Copy(current)
        default.SetBackgroundColor(*color)
        default.SetBackgroundColor2(*color2)
        default.SetBoxVisible(False)
        scene.AddDefaultNode(default)
        for viewNode in slicer.util.getNodesByClass("vtkMRMLViewNode"):
            if tuple(viewNode.GetBackgroundColor()) != color:
                viewNode.SetBackgroundColor(*color)
            if tuple(viewNode.GetBackgroundColor2()) != color2:
                viewNode.SetBackgroundColor2(*color2)
            if viewNode.GetBoxVisible():
                viewNode.SetBoxVisible(False)

    # ------------------------------------------------------------------
    def dock(self, widget, area, name):
        dock = qt.QDockWidget()
        dock.setObjectName(name)
        dock.setTitleBarWidget(qt.QWidget())
        dock.setFeatures(qt.QDockWidget.NoDockWidgetFeatures)
        dock.setWidget(widget)
        slicer.util.mainWindow().addDockWidget(area, dock)
        self.widgets.append(dock)
        return dock

    def toolbar(self, widget, area, name):
        bar = qt.QToolBar()
        bar.setObjectName(name)
        bar.setMovable(False)
        bar.setFloatable(False)
        bar.setStyleSheet("QToolBar { border: none; padding: 0px; spacing: 0px; }")
        bar.setContextMenuPolicy(qt.Qt.PreventContextMenu)
        bar.addWidget(widget)
        slicer.util.mainWindow().addToolBar(area, bar)
        self.widgets.append(bar)
        return bar

    @staticmethod
    def discardRestoredLayoutState(mainWindow):
        """Slicer restores the window state while the main window is still
        hidden. For a window shown maximized (or full screen) whose state does
        not fit its normal size, Qt 6 (QMainWindowLayout) keeps that state and
        puts it back in place of the layout at each layout of the window until
        the window has the maximized size: at startup, after the Workbench has
        added its panels, so that they are dropped from the layout and stay at
        (0, 0) with their default size over the views.
        QMainWindow.splitDockWidget() applies and discards the kept state
        first (QMainWindowLayout::applyRestoredState): a dock split next to
        the module panel and removed at once, before the panels are added (no
        paint in between)."""
        state = int(mainWindow.windowState())
        if not state & (int(qt.Qt.WindowMaximized) | int(qt.Qt.WindowFullScreen)):
            return
        panel = mainWindow.findChild("QDockWidget", "PanelDockWidget")
        if panel is None:
            return
        temporary = qt.QDockWidget()
        temporary.setObjectName("WorkbenchRestoredStateDiscard")
        mainWindow.splitDockWidget(panel, temporary, qt.Qt.Vertical)
        mainWindow.removeDockWidget(temporary)
        temporary.setParent(None)
        temporary.deleteLater()

    def enter(self):
        if self.active:
            return
        mainWindow = slicer.util.mainWindow()
        layoutManager = slicer.app.layoutManager()
        self.discardRestoredLayoutState(mainWindow)
        self.saved = {
            "state": mainWindow.saveState(),
            "menuBar": mainWindow.menuBar().visible,
            "statusBar": mainWindow.statusBar().visible,
            "toolbars": [(bar, bar.visible) for bar in mainWindow.findChildren("QToolBar")],
            "docks": [(dock, dock.visible) for dock in mainWindow.findChildren("QDockWidget")],
            "corners": [mainWindow.corner(corner) for corner in (qt.Qt.BottomLeftCorner, qt.Qt.BottomRightCorner)],
            "layout": layoutManager.layout,
            "views": [(node.GetID(), node.GetBackgroundColor(), node.GetBackgroundColor2(), node.GetBoxVisible())
                      for node in slicer.util.getNodesByClass("vtkMRMLViewNode")],
            # Slicer's slice intersections (the Workbench has its own button)
            "intersections": [(operation, slicer.app.applicationLogic().GetIntersectingSlicesEnabled(
                getattr(slicer.vtkMRMLApplicationLogic, operation))) for operation in self.INTERSECTION_OPERATIONS],
        }
        mainWindow.menuBar().visible = False
        mainWindow.statusBar().visible = False
        for bar, visible in self.saved["toolbars"]:
            bar.visible = False
        for dock, visible in self.saved["docks"]:
            dock.visible = False
        mainWindow.setCorner(qt.Qt.BottomLeftCorner, qt.Qt.LeftDockWidgetArea)
        mainWindow.setCorner(qt.Qt.BottomRightCorner, qt.Qt.RightDockWidgetArea)

        self.header = HeaderBar(self)
        self.toolbar(self.header, qt.Qt.TopToolBarArea, "WorkbenchHeaderBar")
        left = qt.QWidget()
        left.setMinimumWidth(360)
        self.leftPanel = left
        leftLayout = qt.QHBoxLayout(left)
        leftLayout.setContentsMargins(0, 0, 0, 0)
        leftLayout.setSpacing(0)
        self.rail = Rail(self)
        self.drawer = DatasetDrawer(self)
        leftLayout.addWidget(self.rail)
        leftLayout.addWidget(self.drawer)
        self.dock(left, qt.Qt.LeftDockWidgetArea, "WorkbenchDatasets")
        self.inspector = Inspector(self)
        self.dock(self.inspector, qt.Qt.RightDockWidgetArea, "WorkbenchInspector")
        self.scrubberBar = ScrubberBar(self)
        self.dock(self.scrubberBar, qt.Qt.BottomDockWidgetArea, "WorkbenchScrubber")
        # a line set in Info (wavelengths to velocities): the axis of the
        # scrubber, the view bars and the chips again
        self.inspector.infoWidget.connect("spectralAxisChanged()", self.onSpectralAxisChanged)
        self.statusBar = StatusBar(self)
        self.toolbar(self.statusBar, qt.Qt.BottomToolBarArea, "WorkbenchStatusBar")
        for widget in (self.header, left, self.inspector, self.scrubberBar, self.statusBar):
            theme().applyTo(widget)

        # the home page: the welcome dashboard over the views (at start
        # without data, and from the rail)
        self.home = slicer.qSlicerAstroWelcomeWidget()
        self.home.setObjectName("WorkbenchHome")
        self.home.wide = True
        self.home.workbenchMode = True
        self.home.setOverlayTarget(mainWindow.centralWidget())
        self.home.connect("dataLoaded()", lambda: self.setHomeVisible(False))
        self.home.connect("scenesRequested()", self.openScenes)
        # the pages of SlicerAstro (settings, a part of a large file, ...)
        # in the same place: shown by the Workbench without its panels
        host = slicer.app.property("SlicerAstroPageHost")
        if host is not None:
            host.active = True
            host.connect("pageShown(qSlicerAstroPage*)", self.onAstroPageShown)
            host.connect("pageClosed(qSlicerAstroPage*)", self.onAstroPageClosed)
        # the sky browser (AstroVO) in the same place: a page of the rail
        if hasattr(slicer.modules, "astrovo"):
            self.sky = slicer.modules.astrovo.browser()
            self.sky.setOverlayTarget(mainWindow.centralWidget())
            # (slicer.modules.astrovo.showBrowser(), the Sky card of the home
            # page) shows the page
            self.sky.connect("showRequested()", self.onSkyRequested)
        self.datasetCount = len(slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode"))
        self.setHomeVisible(self.datasetCount == 0)

        self.header.layoutButton.setCurrentIndex(self.layoutIndex())
        self.visibility.enter()
        self.saved["styleSheet"] = mainWindow.styleSheet
        self.styleMainWindow()
        theme().connect("themeChanged()", self.styleMainWindow)
        theme().connect("themeChanged()", self.style3DViews)
        self.styleViews()
        mainWindow.resizeDocks([mainWindow.findChild("QDockWidget", "WorkbenchDatasets")], [360], qt.Qt.Horizontal)
        for event in (slicer.mrmlScene.NodeAddedEvent, slicer.mrmlScene.NodeRemovedEvent,
                      slicer.mrmlScene.EndImportEvent, slicer.mrmlScene.EndCloseEvent):
            self.sceneObservers.append(slicer.mrmlScene.AddObserver(event, self.scheduleRefresh))
        selection = slicer.app.applicationLogic().GetSelectionNode()
        self.selectionObserver = selection.AddObserver(vtk.vtkCommand.ModifiedEvent, self.scheduleRefresh)
        # the Workbench arranges the views: the active volume of Slicer is not
        # put in all the views by the logic (the panels make their input the
        # active volume, e.g. the smoothed cube of the dataset whose moments
        # are computed: the dataset stays in the views, its products are
        # shown in its place by the cards and the Show buttons)
        logic = slicer.modules.astrovolume.logic()
        self.saved["autoShowActiveVolume"] = logic.GetAutoShowActiveVolume()
        logic.SetAutoShowActiveVolume(False)
        volume = self.activeVolume()
        self.setShownDataset(volume)
        # the tool buttons follow the interaction mode (placement ended by a
        # right click), the developer button the Python console
        self.tool = "navigate"
        # slice intersections off at the start (their tool shows them)
        self.setSliceIntersections(False)
        interaction = slicer.app.applicationLogic().GetInteractionNode()
        self.interactionObserver = interaction.AddObserver(interaction.InteractionModeChangedEvent,
                                                           self.onInteractionModeChanged)
        slicer.app.layoutManager().connect("layoutChanged(int)", self.onLayoutChanged)
        console = mainWindow.findChild("QDockWidget", "PythonConsoleDockWidget")
        if console is not None:
            console.connect("visibilityChanged(bool)", self.onConsoleVisibilityChanged)
            self.onConsoleVisibilityChanged(console.visible)
        # the error log button: the error log of Slicer, and its new warnings
        # and errors
        self.errorLogAlert = None
        errorLog = self.errorLogDock()
        if errorLog is not None:
            errorLog.connect("visibilityChanged(bool)", self.onErrorLogVisibilityChanged)
            self.onErrorLogVisibilityChanged(errorLog.visible)
            slicer.app.errorLogModel().connect("entryAdded(ctkErrorLogLevel::LogLevel)", self.onErrorLogEntryAdded)
        # the menus (e.g. the right-click menus of the views) and the dialogs
        # (e.g. Add data, file dialogs) in the theme; the Python console too
        theme().setPopupsThemed(True)
        self.styleConsole()
        theme().connect("themeChanged()", self.styleConsole)
        # no menu of the toolbars and docks of Slicer on a right click
        self.saved["contextMenuPolicy"] = mainWindow.contextMenuPolicy
        mainWindow.setContextMenuPolicy(qt.Qt.PreventContextMenu)
        # shortcuts of the Workbench (removed when leaving it)
        self.shortcuts = []
        # (keys listed in About › Shortcuts from the same constants)
        for keys, callback in ((About.KEY_ABOUT, lambda: About.showAbout()),
                               (About.KEY_THEME, self.header.toggleTheme),
                               (About.KEY_PLAY, self.scrubberBar.scrubber.togglePlaying)):
            shortcut = qt.QShortcut(qt.QKeySequence(keys), mainWindow)
            shortcut.setObjectName(f"WorkbenchShortcut_{keys}")
            shortcut.connect("activated()", callback)
            self.shortcuts.append(shortcut)
        self.active = True
        self.refresh()
        self.arrangeViews()

    def setPage(self, page):
        """A page in place of the views: "home" (the welcome dashboard) or
        "sky" (the sky browser), without the Datasets drawer, the inspector
        and the scrubber (the rail stays); None: the views and the panels
        back."""
        if (page == "home" and self.home is None) or (page == "sky" and self.sky is None) or self.page == page:
            return
        previous = self.page
        self.page = page
        if previous == "astro" and getattr(self, "astroPage", None) is not None:
            # another page or the views: the page of SlicerAstro closes
            astroPage, self.astroPage = self.astroPage, None
            astroPage.closePage()
        shown = page is not None
        mainWindow = slicer.util.mainWindow()
        self.drawer.visible = not shown
        self.leftPanel.setMinimumWidth(60 if shown else 360)
        for name in ("WorkbenchInspector", "WorkbenchScrubber"):
            dock = mainWindow.findChild("QDockWidget", name)
            if dock is not None:
                dock.visible = not shown
        left = mainWindow.findChild("QDockWidget", "WorkbenchDatasets")
        if left is not None:
            # only the rail on a page (the dock keeps its width otherwise)
            left.setMaximumWidth(60 if shown else 16777215)
            self.leftPanel.setMaximumWidth(60 if shown else 16777215)
            # the dock geometry is applied again (it may keep its width)
            left.hide()
            left.show()
            mainWindow.layout().invalidate()
            mainWindow.resizeDocks([left], [60 if shown else 360], qt.Qt.Horizontal)
        # shown over the views (raised by the widgets)
        if self.home is not None:
            self.home.visible = page == "home"
        if self.sky is not None:
            if page == "sky":
                self.sky.showBrowser()
            else:
                self.sky.hide()
        if shown and (getattr(self, "tool", None) in self.PLACE_CLASSES or
                      getattr(self, "tool", None) == "colorFunction"):
            # no placement or colour-function drag left active on the views
            self.setInteraction("navigate")
        self.header.setViewToolsEnabled(not shown)
        if page == "astro":
            # no entry of the rail for it
            checked = self.rail.group.checkedButton()
            if checked is not None:
                self.rail.group.setExclusive(False)
                checked.checked = False
                self.rail.group.setExclusive(True)
            return
        button = self.rail.buttons[page or "data"]
        if shown or self.rail.homeButton.checked or self.rail.skyButton.checked or previous == "astro":
            button.checked = True
        if not shown:
            self.drawer.showPage("scenes" if self.rail.buttons["scenes"].checked else "data")

    def setHomeVisible(self, visible):
        """The home page in place of the views; hidden: the views."""
        self.setPage("home" if visible else None)

    def onAstroPageShown(self, page):
        """A page of SlicerAstro (e.g. the settings) shown over the views:
        the panels hidden as for the home page; the page before it comes back
        when it is closed."""
        if self.page != "astro":
            self.pageBeforeAstroPage = self.page or None
        self.astroPage = page
        self.setPage("astro")
        page.raise_()

    def onAstroPageClosed(self, page):
        if self.page == "astro":
            self.astroPage = None
            self.setPage(getattr(self, "pageBeforeAstroPage", None))

    def onSkyRequested(self):
        self.setPage("sky")

    def showDrawerPage(self, name):
        """A page of the Datasets drawer (Data, Scenes), with the views."""
        self.setPage(None)
        self.rail.buttons[name].checked = True
        self.drawer.showPage(name)

    def showLoading(self):
        """The cards of the files being loaded are in the Datasets drawer,
        hidden by the pages of the Workbench."""
        if self.active and self.page and self.drawer is not None and self.drawer.loadingCards:
            self.showDrawerPage("data")

    def isHomeVisible(self):
        return self.home is not None and self.page == "home"

    def openScenes(self):
        self.showDrawerPage("scenes")

    def styleMainWindow(self):
        """Separators between the views and the panels (dock separators of
        the main window, and the gaps next to the docks of fixed size, which
        show the main window) in the background colour of the Workbench,
        instead of Slicer's light grey."""
        mainWindow = slicer.util.mainWindow()
        if theme().isAppliedToApplication():
            # rules of the sheet of the application (astroWorkbench): the
            # main window is not polished again at a switch of the theme
            if not mainWindow.property("astroWorkbench"):
                mainWindow.setProperty("astroWorkbench", True)
                mainWindow.setStyleSheet("")
            return
        bg = theme().color("bg").name()
        hover = theme().color("line-strong").name()
        mainWindow.setStyleSheet(
            f"QMainWindow {{ background: {bg}; }}"
            f"QMainWindow::separator {{ background: {bg}; width: 6px; height: 6px; }}"
            f"QMainWindow::separator:hover {{ background: {hover}; }}")

    def observeSegmentations(self):
        """Segments added or removed (e.g. in the base mask of a cube): the
        products of the datasets change."""
        for segmentation in slicer.util.getNodesByClass("vtkMRMLSegmentationNode"):
            if segmentation.GetID() in self.observedSegmentations:
                continue
            tags = [segmentation.AddObserver(event, self.scheduleRefresh)
                    for event in (slicer.vtkSegmentation.SegmentAdded, slicer.vtkSegmentation.SegmentRemoved)]
            self.observedSegmentations[segmentation.GetID()] = (segmentation, tags)

    def unobserveSegmentations(self):
        for segmentation, tags in self.observedSegmentations.values():
            for tag in tags:
                segmentation.RemoveObserver(tag)
        self.observedSegmentations = {}

    def onSpectralAxisChanged(self):
        self.scrubberBar.volume = None
        self.scheduleRefresh()

    def scheduleRefresh(self, caller=None, event=None):
        if event in ("EndCloseEvent", "EndImportEvent"):
            self.style3DViews()
        if event == "EndCloseEvent":
            self.unobserveSegmentations()
            # (the IDs of the nodes are used again)
            self.visibility.hidden = {}
        if self.active:
            self.observeSegmentations()
        self.refreshTimer.start()

    def refresh(self):
        if not self.active:
            return
        # new data (loaded, imported from the sky browser or made by a script)
        # while a page is shown: the views
        count = len(slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode"))
        if count > self.datasetCount and self.page:
            self.setPage(None)
        self.datasetCount = count
        volume = self.activeVolume()
        # another dataset made active (by a panel or a script): in the views
        # (a product made active leaves the views to the dataset)
        if volume is not None and not self.isShownDataset(volume):
            self.setShownDataset(volume)
            self.arrangeViews()
            self.fitViewsLater()
        self.drawer.refresh()
        self.setActiveView(self.activeViewKey)
        self.statusBar.clear()
        self.inspector.setVolume(volume)
        # a profile computed meanwhile: in the plot view
        self.showSpectrumPlot(volume)
        self.views.refresh()
        self.visibility.update()
        if volume is not None:
            # the active dataset (its object and telescope in the tooltip:
            # OBJECT is often a survey field name, unclear on its own)
            self.header.contextLabel.text = volume.GetName()
            details = [("Object", Astro.attribute(volume, "OBJECT", "").strip()),
                       ("Telescope", Astro.attribute(volume, "TELESCOP", "").strip())]
            self.header.contextLabel.toolTip = "\n".join(
                [f"Active dataset: {volume.GetName()}"] + [f"{key}: {value}" for key, value in details if value])
        else:
            self.header.contextLabel.text = ""
            self.header.contextLabel.toolTip = "Active dataset"

    CONSOLE_COLORS = {"backgroundColor": "panel", "outputTextColor": "text", "errorTextColor": "err",
                      "promptColor": "accent", "stdinTextColor": "data", "commandTextColor": "data",
                      "welcomeTextColor": "subtle"}

    def styleConsole(self):
        """The Python console (and its dock) and the error log in the colours
        of the theme; Slicer's colours are kept to be restored
        (restoreConsole)."""
        console = slicer.app.pythonConsole() if hasattr(slicer.app, "pythonConsole") else None
        dock = slicer.util.mainWindow().findChild("QDockWidget", "PythonConsoleDockWidget")
        self.styleErrorLog()
        if console is None:
            return
        if "console" not in self.saved:
            self.saved["console"] = {name: getattr(console, name) for name in self.CONSOLE_COLORS}
        for name, token in self.CONSOLE_COLORS.items():
            setattr(console, name, theme().color(token))
        if dock is not None:
            theme().applyTo(dock)

    def restoreConsole(self):
        console = slicer.app.pythonConsole() if hasattr(slicer.app, "pythonConsole") else None
        saved = self.saved.pop("console", None)
        if console is not None and saved:
            for name, color in saved.items():
                setattr(console, name, color)
        dock = slicer.util.mainWindow().findChild("QDockWidget", "PythonConsoleDockWidget")
        if dock is not None:
            theme().removeFrom(dock)
        self.restoreErrorLog()

    # the filter and clear buttons of Slicer's error log, as chips of the
    # theme: (object name, text, icon, colour of the icon)
    ERROR_LOG_BUTTONS = (("ShowAllEntryButton", "All", "list", "muted"),
                         ("ShowErrorEntryButton", "Errors", "close", "err"),
                         ("ShowWarningEntryButton", "Warnings", "warning", "warn"),
                         ("ShowInfoEntryButton", "Messages", "info", "muted"),
                         ("ClearButton", "Clear", "clearList", "muted"))

    def styleErrorLog(self):
        """The error log (its table, the details of a message) in the theme;
        its buttons as chips with the icons of the theme (and no mnemonic
        underlines). Slicer's texts and icons are kept to be restored."""
        dock = self.errorLogDock()
        if dock is None:
            return
        saved = self.saved.setdefault("errorLogButtons", {})
        for name, text, icon, token in self.ERROR_LOG_BUTTONS:
            button = dock.findChild("QPushButton", name)
            if button is None:
                continue
            if name not in saved:
                saved[name] = (button.text, button.icon, button.property("astroRole"))
            button.text = text
            button.setIcon(theme().icon(icon, token))
            button.setIconSize(qt.QSize(16, 16))
            button.setProperty("astroRole", "actionChip")
        theme().applyTo(dock)
        # the new role restyled (a sheet set on the application does not
        # restyle a polished widget by itself)
        for name, text, icon, token in self.ERROR_LOG_BUTTONS:
            button = dock.findChild("QPushButton", name)
            if button is not None:
                button.style().unpolish(button)
                button.style().polish(button)

    def restoreErrorLog(self):
        dock = self.errorLogDock()
        saved = self.saved.pop("errorLogButtons", {})
        if dock is None:
            return
        theme().removeFrom(dock)
        for name, (text, icon, role) in saved.items():
            button = dock.findChild("QPushButton", name)
            if button is not None:
                button.text = text
                button.setIcon(icon)
                button.setProperty("astroRole", role)
                button.style().unpolish(button)
                button.style().polish(button)

    def exit(self):
        if not self.active:
            return
        self.active = False
        self.refreshTimer.stop()
        self.fitLaterTimer.stop()
        self.colorFunctionDrag.remove()
        self.fittedViews.clear()
        if getattr(self, "tool", None) == "colorFunction":
            # Slicer's own window/level mode is not left on
            slicer.app.applicationLogic().GetInteractionNode().SetCurrentInteractionMode(
                slicer.vtkMRMLInteractionNode.ViewTransform)
            self.tool = "navigate"
            self.checkTool("navigate")
        for observer in self.sceneObservers:
            slicer.mrmlScene.RemoveObserver(observer)
        self.sceneObservers = []
        self.unobserveSegmentations()
        self.unobserveShown()
        slicer.app.applicationLogic().GetSelectionNode().RemoveObserver(self.selectionObserver)
        slicer.app.applicationLogic().GetInteractionNode().RemoveObserver(self.interactionObserver)
        if "autoShowActiveVolume" in self.saved:
            slicer.modules.astrovolume.logic().SetAutoShowActiveVolume(self.saved.pop("autoShowActiveVolume"))
        mainWindow = slicer.util.mainWindow()
        slicer.app.layoutManager().disconnect("layoutChanged(int)", self.onLayoutChanged)
        console = mainWindow.findChild("QDockWidget", "PythonConsoleDockWidget")
        if console is not None:
            console.disconnect("visibilityChanged(bool)", self.onConsoleVisibilityChanged)
        errorLog = self.errorLogDock()
        if errorLog is not None:
            errorLog.disconnect("visibilityChanged(bool)", self.onErrorLogVisibilityChanged)
            slicer.app.errorLogModel().disconnect("entryAdded(ctkErrorLogLevel::LogLevel)",
                                                  self.onErrorLogEntryAdded)
            # back in its place of Slicer
            area = self.saved.pop("errorLogArea", None)
            if area is not None and not errorLog.floating:
                mainWindow.addDockWidget(area, errorLog)
        mainWindow.setContextMenuPolicy(self.saved.get("contextMenuPolicy", qt.Qt.DefaultContextMenu))
        theme().setPopupsThemed(False)
        theme().disconnect("themeChanged()", self.styleConsole)
        self.restoreConsole()
        for shortcut in self.shortcuts:
            shortcut.delete()
        self.shortcuts = []
        if self.home is not None:
            self.home.setOverlayTarget(None)
            self.home.hide()
            self.home.setParent(None)
            self.home.delete()
            self.home = None
        host = slicer.app.property("SlicerAstroPageHost")
        if host is not None:
            host.active = False
            host.disconnect("pageShown(qSlicerAstroPage*)", self.onAstroPageShown)
            host.disconnect("pageClosed(qSlicerAstroPage*)", self.onAstroPageClosed)
            current = host.currentPage()
            if current is not None:
                current.closePage()
        self.astroPage = None
        if self.sky is not None:
            # a window of its own again
            self.sky.disconnect("showRequested()", self.onSkyRequested)
            self.sky.setOverlayTarget(None)
            self.sky = None
        self.page = ""
        self.header.cleanup()
        self.drawer.cleanup()
        self.scrubberBar.cleanup()
        self.statusBar.cleanup()
        self.inspector.cleanup()
        mainWindow = slicer.util.mainWindow()
        for widget in self.widgets:
            if isinstance(widget, qt.QDockWidget):
                mainWindow.removeDockWidget(widget)
            else:
                mainWindow.removeToolBar(widget)
            # deleted now: exit() is never called from a child of these
            # widgets (the Classic Slicer button defers it to the event loop)
            widget.delete()
        self.widgets = []
        corners = self.saved["corners"]
        mainWindow.setCorner(qt.Qt.BottomLeftCorner, corners[0])
        mainWindow.setCorner(qt.Qt.BottomRightCorner, corners[1])
        mainWindow.menuBar().visible = self.saved["menuBar"]
        mainWindow.statusBar().visible = self.saved["statusBar"]
        for bar, visible in self.saved["toolbars"]:
            bar.visible = visible
        for dock, visible in self.saved["docks"]:
            dock.visible = visible
        theme().disconnect("themeChanged()", self.styleMainWindow)
        theme().disconnect("themeChanged()", self.style3DViews)
        mainWindow.setProperty("astroWorkbench", False)
        mainWindow.setStyleSheet(self.saved.get("styleSheet", ""))
        mainWindow.restoreState(self.saved["state"])
        self.views.remove()
        self.visibility.exit()
        # the colours and the box of the default view node of the scene as they
        # were (its other values as they are now)
        style = self.saved.pop("defaultViewStyle", None)
        current = slicer.mrmlScene.GetDefaultNodeByClass("vtkMRMLViewNode")
        default = slicer.vtkMRMLViewNode()
        if current is not None:
            default.Copy(current)
        if style is not None:
            default.SetBackgroundColor(*style[0])
            default.SetBackgroundColor2(*style[1])
            default.SetBoxVisible(style[2])
        slicer.mrmlScene.AddDefaultNode(default)
        # Slicer's slice intersections as they were
        for operation, enabled in self.saved.get("intersections", []):
            slicer.app.applicationLogic().SetIntersectingSlicesEnabled(
                getattr(slicer.vtkMRMLApplicationLogic, operation), enabled)
        # backgrounds and boxes of the 3D views (after the view decorator)
        for nodeID, color, color2, boxVisible in self.saved["views"]:
            node = slicer.mrmlScene.GetNodeByID(nodeID)
            if node is not None:
                node.SetBackgroundColor(*color)
                node.SetBackgroundColor2(*color2)
                node.SetBoxVisible(boxVisible)

    def toggle(self):
        if self.active:
            self.exit()
        else:
            self.enter()
