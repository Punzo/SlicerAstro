"""Inspector of the Workbench: Inspect (facts of the active dataset),
Mask, Sources, Measure (the markups of the views and their measurements on
the sky), Process (pipeline strip of the processing steps, each step with
its panel) and Model (3DBarolo)."""

import qt

import slicer

from . import Astro
from . import Measure
from . import Sections


def theme():
    return slicer.app.property("SlicerAstroTheme")


def overline(text):
    label = qt.QLabel(text.upper())
    label.setProperty("astroRole", "overline")
    font = label.font
    font.setLetterSpacing(qt.QFont.AbsoluteSpacing, 0.9)
    label.setFont(font)
    return label


def panelHolder():
    """Hidden widget of the main window keeping the panels of the steps
    while the Workbench is closed (not top-level windows)."""
    holder = slicer.util.mainWindow().findChild("QWidget", "AstroWorkbenchPanelHolder")
    if holder is None:
        holder = qt.QWidget(slicer.util.mainWindow())
        holder.setObjectName("AstroWorkbenchPanelHolder")
        holder.hide()
    return holder


class PipelineStep:
    """A processing step of the pipeline strip. New steps (e.g. the
    "Observe" step of simulations) register by subclassing:

    - isAvailable(volume): the step applies to the dataset
    - state(volume): "done", "ready" or a reason it is not available
    - widget(): the panel of the step (created once)
    """

    def __init__(self, name, icon, moduleName):
        self.name = name
        self.icon = icon
        self.moduleName = moduleName
        self.panel = None

    def isAvailable(self, volume):
        return volume is not None and Astro.dimensions(volume) >= 3

    def isDone(self, volume):
        return False

    def state(self, volume):
        if volume is None:
            return "no data"
        if not self.isAvailable(volume):
            return "needs a cube"
        return "done" if self.isDone(volume) else "ready"

    def widget(self):
        if self.panel is None:
            module = slicer.util.getModule(self.moduleName)
            self.panel = module.createNewWidgetRepresentation() if module is not None else None
            if self.panel is not None:
                self.panel.setObjectName(f"PipelinePanel_{self.moduleName}")
                # embedded: the panel does not rearrange the views
                self.panel.setProperty("astroEmbedded", True)
        return self.panel


class ProductStep(PipelineStep):
    """Done when the dataset has a product of one of the data models, a
    product named after the step (e.g. <cube>_Crop_..., <cube>_Blank_...),
    or a 3D product (e.g. a smoothed cube). A mask is not a product of a
    step: loaded with the cube, it does not mark one done."""

    def __init__(self, name, icon, moduleName, datamodels=(), cubeProduct=False, nameTokens=()):
        PipelineStep.__init__(self, name, icon, moduleName)
        self.datamodels = datamodels
        self.cubeProduct = cubeProduct
        self.nameTokens = nameTokens

    def isDone(self, volume):
        for productID, name, detail, icon, node in Astro.productsOf(volume, slicer.mrmlScene):
            if node.IsA("vtkMRMLAstroVolumeNode"):
                if Astro.attribute(node, "DATAMODEL", "") in self.datamodels:
                    return True
                if any((node.GetName() or "").startswith(f"{volume.GetName()}_{token}_")
                       for token in self.nameTokens):
                    return True
                if (self.cubeProduct and Astro.dimensions(node) >= 3 and
                        not node.GetAttribute(REPROJECT_INPUTS_ATTRIBUTE) and
                        not any((node.GetName() or "").startswith(f"{volume.GetName()}_{token}_")
                                for token in ("Crop", "Blank"))):
                    return True
        return False


REPROJECT_INPUTS_ATTRIBUTE = "SlicerAstro.ReprojectInputs"


class ReprojectStep(PipelineStep):
    """Images and cubes; done when data reprojected from the dataset exist."""

    def isAvailable(self, volume):
        return volume is not None and Astro.dimensions(volume) >= 2

    def isDone(self, volume):
        if volume is None:
            return False
        for node in slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode"):
            inputs = node.GetAttribute(REPROJECT_INPUTS_ATTRIBUTE)
            if inputs and volume.GetID() in inputs.split(";"):
                return True
        return False


STEPS = [
    ProductStep("Smooth", "module-smoothing", "AstroSmoothing", cubeProduct=True),
    ProductStep("Crop / blank", "module-masking", "AstroMasking", nameTokens=("Crop", "Blank")),
    ProductStep("Moments", "module-moment-maps", "AstroMomentMaps",
                datamodels=("ZEROMOMENTMAP", "FIRSTMOMENTMAP", "SECONDMOMENTMAP")),
    ProductStep("Profiles", "module-profiles", "AstroProfiles"),
    ProductStep("PV slice", "module-pv-slice", "AstroPVSlice"),
    ProductStep("PV diagram", "module-pv-diagram", "AstroPVDiagram", datamodels=("PVDIAGRAM",)),
    ReprojectStep("Reproject", "module-reproject", "AstroReproject"),
]

STEP_TOOLTIPS = {
    "Smooth": "Smooth the cube (box, Gaussian or intensity-driven gradient filter) to bring out faint emission.",
    "Crop / blank": "Crop the cube to a box or a mask, or blank the voxels inside or outside it.",
    "Moments": "Moment maps: integrated intensity, velocity field and dispersion.",
    "Profiles": "Integrated spectrum (global profile) with W50, W20, systemic velocity and flux.",
    "PV slice": "Position-velocity slice through the cube along a straight line on the sky.",
    "PV diagram": "Position-velocity diagram along a curve on the sky (e.g. a spiral arm or a tidal tail).",
    "Reproject": "Reproject on another grid, mosaic, regrid the spectral axis or match the beams.",
}


class StepButton(qt.QToolButton):
    """A node of the pipeline strip: status dot, icon, name, state."""

    def __init__(self, step, parent=None):
        qt.QToolButton.__init__(self, parent)
        self.step = step
        self.toolTip = STEP_TOOLTIPS.get(step.name, step.name)
        self.setProperty("astroRole", "step")
        self.setObjectName(f"Step_{step.name}")
        self.checkable = True
        self.setSizePolicy(qt.QSizePolicy.Expanding, qt.QSizePolicy.Fixed)
        self.setMinimumHeight(38)
        layout = qt.QHBoxLayout(self)
        layout.setContentsMargins(10, 0, 10, 0)
        layout.setSpacing(10)
        self.dot = qt.QLabel()
        self.dot.setFixedSize(10, 10)
        self.iconLabel = qt.QLabel()
        self.iconLabel.setPixmap(theme().icon(step.icon, "text").pixmap(18, 18))
        self.nameLabel = qt.QLabel(step.name)
        self.nameLabel.setStyleSheet("font-weight: 600;")
        self.stateLabel = qt.QLabel()
        self.stateLabel.setObjectName(f"StepState_{step.name}")
        self.stateLabel.setProperty("astroRole", "monoLabel")
        for label in (self.dot, self.iconLabel, self.nameLabel, self.stateLabel):
            label.setAttribute(qt.Qt.WA_TransparentForMouseEvents)
        layout.addWidget(self.dot)
        layout.addWidget(self.iconLabel)
        layout.addWidget(self.nameLabel, 1)
        layout.addWidget(self.stateLabel)

    def setState(self, state):
        self.stateLabel.text = state
        color = {"done": "ok", "ready": "accent"}.get(state, "line-strong")
        self.dot.setStyleSheet(f"background: {theme().color(color).name()}; border-radius: 5px;")


class InspectorTabBar(qt.QFrame):
    """The bar of the tabs of the Inspector: fits its tabs to its width
    (fit, called when it is resized)."""

    def __init__(self, fit, parent=None):
        qt.QFrame.__init__(self, parent)
        self.fit = fit
        # its width given by the Inspector, not by its tabs (which fit it)
        self.setSizePolicy(qt.QSizePolicy.Ignored, qt.QSizePolicy.Preferred)

    def resizeEvent(self, event):
        qt.QFrame.resizeEvent(self, event)
        self.fit()


class Inspector(qt.QFrame):

    # theme icons of the tabs (two colours: the amber part stays amber)
    TAB_ICONS = {"Inspect": "tabInspect", "Mask": "tabMask", "Sources": "tabSources", "Measure": "tabMeasure",
                 "Process": "tabProcess", "Model": "tabModel"}

    def __init__(self, workbench, parent=None):
        qt.QFrame.__init__(self, parent)
        self.workbench = workbench
        self.volume = None
        self.shownPanel = None
        self.setProperty("astroRole", "inspector")
        self.setObjectName("WorkbenchInspector")
        # the six tabs fit (Inspect, Mask, Sources, Measure, Process, Model):
        # with their icons when it is wide enough, else the icons only, but
        # the open tab (fitTabs)
        self.setMinimumWidth(432)
        self.setMaximumWidth(640)
        layout = qt.QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(0)

        self.tabs = {}
        tabs = InspectorTabBar(self.fitTabs)
        self.tabBar = tabs
        tabs.setProperty("astroRole", "bar")
        tabsLayout = qt.QHBoxLayout(tabs)
        tabsLayout.setContentsMargins(8, 10, 8, 10)
        tabsLayout.setSpacing(2)
        self.tabGroup = qt.QButtonGroup(self)
        self.stack = qt.QStackedWidget()
        # the Mask (stack page 3) and Sources (4) tabs after Inspect
        for index, name in ((0, "Inspect"), (3, "Mask"), (4, "Sources"), (5, "Measure"), (1, "Process"),
                            (2, "Model")):
            button = qt.QToolButton()
            button.setProperty("astroRole", "tab")
            button.setObjectName(f"InspectorTab_{name}")
            description = {
                "Inspect": "Facts of the active dataset, its colours, contours, 3D and header.",
                "Process": "Processing steps of the active dataset: smoothing, masking, moments, profiles, "
                           "position-velocity, reprojection.",
                "Model": "Tilted-ring model of a galaxy with 3DBarolo.",
                "Sources": "Catalogues of sources of the dataset (e.g. SoFiA): table, positions in the views, "
                           "labels; click a source to go to it.",
                "Mask": "Mask of the dataset: its segments (sources, regions), shown or hidden, edited with the "
                        "Segment Editor (draw, erase, threshold), exported as a FITS mask.",
                "Measure": "Measurements on the sky: distances (angular separation, velocity difference), angles, "
                           "points, paths, regions (perimeter, area) and boxes, with their values.",
            }[name]
            # the name first: the tab may show its icon only (fitTabs)
            button.toolTip = f"{name}: {description}"
            button.text = name
            button.checkable = True
            button.setIconSize(qt.QSize(20, 20))
            # (auto-raise: the icon of the tab under the mouse in its Active mode)
            button.autoRaise = True
            button.toolButtonStyle = qt.Qt.ToolButtonTextBesideIcon
            button.connect("toggled(bool)", lambda checked: self.fitTabs())
            self.tabGroup.addButton(button, index)
            tabsLayout.addWidget(button)
            self.tabs[name] = button
        tabsLayout.addStretch(1)
        self.updateTabIcons()
        theme().connect("themeChanged()", self.updateTabIcons)
        layout.addWidget(tabs)
        layout.addWidget(self.stack, 1)
        self.tabGroup.connect("idClicked(int)", self.showTab)

        self.stack.addWidget(self.buildInspect())
        self.stack.addWidget(self.buildProcess())
        self.stack.addWidget(self.buildModel())
        self.stack.addWidget(self.buildMask())
        self.stack.addWidget(self.buildSources())
        self.stack.addWidget(self.buildMeasure())
        # Inspect first: what the data are; Process opens on its first step
        self.tabs["Inspect"].checked = True
        self.stack.setCurrentIndex(0)

    # ------------------------------------------------------------------
    def scrollPage(self):
        scroll = qt.QScrollArea()
        scroll.setWidgetResizable(True)
        scroll.setFrameShape(qt.QFrame.NoFrame)
        scroll.setHorizontalScrollBarPolicy(qt.Qt.ScrollBarAlwaysOff)
        # wide enough for the contents and the vertical scroll bar
        slicer.qSlicerAstroScrollAreaFitter(scroll)
        page = qt.QWidget()
        layout = qt.QVBoxLayout(page)
        layout.setContentsMargins(12, 12, 12, 12)
        layout.setSpacing(12)
        scroll.setWidget(page)
        return scroll, layout

    def buildInspect(self):
        scroll, layout = self.scrollPage()
        # what Inspect shows: the active dataset or one of its products
        self.inspectSelector = slicer.qSlicerAstroDatasetSelector()
        self.inspectSelector.setObjectName("InspectDataset")
        self.inspectSelector.nodeTypes = ["vtkMRMLAstroVolumeNode"]
        self.inspectSelector.toolTip = ("Data shown in Inspect: the active dataset or one of its products "
                                        "(moment maps, smoothed or blanked cubes, models...).")
        self.inspectSelector.setMRMLScene(slicer.mrmlScene)
        self.inspectSelector.connect("currentNodeChanged(vtkMRMLNode*)", self.onInspectedChanged)
        layout.addWidget(self.inspectSelector)
        self.inspected = None
        # the reusable C++ sections of AstroVolume (the same widgets as the
        # AstroVolume panel), in fold sections
        self.infoWidget = slicer.qSlicerAstroInfoSection()
        self.infoFold = Sections.foldSection("Info", "facts, beam, FITS header", "Info")
        self.infoFold.toolTip = self.infoWidget.toolTip
        self.infoFold.contentLayout().addWidget(self.infoWidget)
        layout.addWidget(self.infoFold)
        self.displayWidget = slicer.qSlicerAstroDisplaySection()
        self.displayFold = Sections.foldSection("Display", "2D colours, window, noise", "Display", collapsed=False)
        self.displayFold.toolTip = self.displayWidget.toolTip
        self.displayFold.contentLayout().addWidget(self.displayWidget)
        # the 3D rendering of a cube: an advanced part of Display (folded)
        self.renderingWidget = slicer.qSlicerAstroRenderingSection()
        self.renderingFold = Sections.foldSection("3D rendering", "colour function, box, quality", "ThreeD",
                                                  collapsed=True)
        self.renderingFold.toolTip = self.renderingWidget.toolTip
        self.renderingFold.contentLayout().addWidget(self.renderingWidget)
        self.displayFold.contentLayout().addWidget(self.renderingFold)
        layout.addWidget(self.displayFold)
        self.contoursWidget = slicer.qSlicerAstroContoursSection()
        self.contoursFold = Sections.foldSection("Contours", "levels over the data", "Contours", collapsed=True)
        self.contoursFold.toolTip = self.contoursWidget.toolTip
        self.contoursFold.contentLayout().addWidget(self.contoursWidget)
        layout.addWidget(self.contoursFold)
        # one section open at a time (Display at the start)
        Sections.accordion([self.displayFold, self.infoFold, self.contoursFold])
        # the mask of the data has its own tab (buildMask)
        self.masksWidget = slicer.qSlicerAstroMasksSection()
        # the catalogues of sources have their own tab (buildSources)
        self.sourcesWidget = slicer.qSlicerAstroSourcesSection()
        layout.addStretch(1)
        return scroll

    # ------------------------------------------------------------------
    def buildProcess(self):
        scroll, layout = self.scrollPage()
        header = qt.QHBoxLayout()
        self.pipelineTitle = overline("Pipeline")
        header.addWidget(self.pipelineTitle)
        header.addStretch(1)
        self.pipelineSummary = qt.QLabel()
        self.pipelineSummary.setProperty("astroRole", "label")
        header.addWidget(self.pipelineSummary)
        layout.addLayout(header)
        strip = qt.QWidget()
        stripLayout = qt.QVBoxLayout(strip)
        stripLayout.setContentsMargins(0, 0, 0, 0)
        stripLayout.setSpacing(2)
        self.stepGroup = qt.QButtonGroup(self)
        self.stepButtons = []
        for index, step in enumerate(STEPS):
            button = StepButton(step)
            self.stepGroup.addButton(button, index)
            stripLayout.addWidget(button)
            self.stepButtons.append(button)
        self.stepGroup.connect("idClicked(int)", self.showStep)
        layout.addWidget(strip)
        self.stepContainer = qt.QFrame()
        self.stepContainer.setProperty("astroRole", "card")
        self.stepLayout = qt.QVBoxLayout(self.stepContainer)
        self.stepLayout.setContentsMargins(0, 0, 0, 0)
        layout.addWidget(self.stepContainer)
        layout.addStretch(1)
        return scroll

    def buildModel(self):
        scroll, layout = self.scrollPage()
        layout.addWidget(overline("3DBarolo · tilted rings"))
        self.modelContainer = qt.QVBoxLayout()
        layout.addLayout(self.modelContainer)
        layout.addStretch(1)
        self.modelStep = PipelineStep("Model", "module-modelling", "AstroModeling")
        return scroll

    def buildMask(self):
        """The Mask tab: the mask of the data shown in Inspect (Masks section:
        mask, segments, show, Edit with the Segment Editor, export). Leaving
        the tab ends the editing; the panel widens while an effect needs more
        room for its options."""
        scroll, layout = self.scrollPage()
        layout.addWidget(self.masksWidget)
        self.maskEmpty = Sections.label("No data: load or choose a dataset.")
        self.maskEmpty.setObjectName("MaskEmpty")
        layout.addWidget(self.maskEmpty)
        layout.addStretch(1)
        self.masksWidget.connect("activeEffectChanged(QString)", self.onMaskEffectChanged)
        self.widthBeforeEffect = None
        self.widthForEffect = None
        return scroll

    def buildSources(self):
        """The Sources tab: the catalogues of sources of the data shown in
        Inspect (SoFiA or other catalogues: import, table, points, labels)."""
        scroll, layout = self.scrollPage()
        layout.addWidget(self.sourcesWidget)
        self.sourcesEmpty = Sections.label("No data: load or choose a dataset.")
        self.sourcesEmpty.setObjectName("SourcesEmpty")
        layout.addWidget(self.sourcesEmpty)
        layout.addStretch(1)
        return scroll

    # the placement tools of the Measure tab: (Workbench tool, markups class,
    # icon, name, tooltip)
    MEASURE_TOOLS = (
        ("line", "vtkMRMLMarkupsLineNode", "ruler", "Distance",
         "Angular separation and velocity difference between two points: click the two points in a view."),
        ("angle", "vtkMRMLMarkupsAngleNode", "angle", "Angle",
         "Angle on the sky between three points: click the three points in a view."),
        ("points", "vtkMRMLMarkupsFiducialNode", "point", "Points",
         "Sky positions and velocities: click to place, several in a row (Esc or right click to stop)."),
        ("curve", "vtkMRMLMarkupsCurveNode", "curve", "Path",
         "Length on the sky and velocity range along a path: click its points, right click to end."),
        ("closedCurve", "vtkMRMLMarkupsClosedCurveNode", "closedCurve", "Region",
         "Perimeter and area on the sky of a region: click around it, right click to close it."),
        ("roi", "vtkMRMLMarkupsROINode", "roi", "Box",
         "A box on the sky and in velocity (e.g. to crop or mask): click its centre, then a corner."),
    )

    def buildMeasure(self):
        """The Measure tab: Slicer's measurements panel of the Markups module
        (the list of the markups, their values, what is measured) in the
        theme, with the placement tools as Astro buttons; the markups of the
        catalogues (Sources tab) are not listed."""
        scroll, layout = self.scrollPage()
        layout.addWidget(overline("Measure on the sky"))
        tools = qt.QFrame()
        tools.setObjectName("MeasureTools")
        tools.setProperty("astroRole", "card")
        toolsLayout = qt.QVBoxLayout(tools)
        toolsLayout.setContentsMargins(10, 10, 10, 10)
        toolsLayout.setSpacing(8)
        grid = qt.QGridLayout()
        grid.setSpacing(6)
        self.measureToolButtons = {}
        for index, (mode, className, icon, name, toolTip) in enumerate(self.MEASURE_TOOLS):
            button = qt.QToolButton()
            button.setObjectName(f"MeasureTool_{mode}")
            button.setProperty("astroRole", "measureTool")
            button.setProperty("astroIcon", icon)
            button.text = name
            button.toolTip = toolTip
            button.setIcon(theme().icon(icon, "text"))
            button.setIconSize(qt.QSize(20, 20))
            button.toolButtonStyle = qt.Qt.ToolButtonTextUnderIcon
            button.setSizePolicy(qt.QSizePolicy.Expanding, qt.QSizePolicy.Fixed)
            button.setMinimumHeight(58)
            button.connect("clicked()", lambda mode=mode, className=className: self.startMeasure(mode, className))
            grid.addWidget(button, index // 3, index % 3)
            self.measureToolButtons[mode] = button
        toolsLayout.addLayout(grid)
        hint = Sections.label("Choose a tool, then click in a view. Esc or a right click stops.")
        hint.wordWrap = True
        toolsLayout.addWidget(hint)
        layout.addWidget(tools)

        # the markups of the views, then the values of the chosen one and what
        # is measured (Slicer's measurements panel, without its list)
        layout.addWidget(overline("Measurements"))
        self.measureList = Measure.MeasureList(self.onMeasureSelected, self.updateMeasureValues)
        layout.addWidget(self.measureList)
        # the values of the chosen markup (also a velocity difference of zero)
        self.measureValuesTitle = overline("Values")
        layout.addWidget(self.measureValuesTitle)
        self.measureValues = qt.QLabel()
        self.measureValues.setObjectName("MeasureValues")
        self.measureValues.setProperty("astroRole", "measureValue")
        self.measureValues.wordWrap = True
        self.measureValues.setTextInteractionFlags(qt.Qt.TextSelectableByMouse)
        layout.addWidget(self.measureValues)
        # (what is measured: the measurements panel of the Markups module of
        # recent versions of 3D Slicer; without it, the tools, the list and the
        # values)
        self.measureWidget = None
        if hasattr(slicer, "qSlicerMarkupsMeasurementsWidget"):
            self.measureWidget = slicer.qSlicerMarkupsMeasurementsWidget()
            self.measureWidget.setObjectName("MeasureWidget")
            self.measureWidget.createMarkupsButtonsColumns = 0
            self.measureWidget.setMRMLScene(slicer.mrmlScene, [tool[1] for tool in self.MEASURE_TOOLS])
            self.styleMeasureWidget()
            layout.addWidget(self.measureWidget)
        layout.addStretch(1)
        self.onMeasureSelected(None)
        theme().connect("themeChanged()", self.updateMeasureIcons)
        return scroll

    def styleMeasureWidget(self):
        widget = self.measureWidget
        # (its buttons, list and values: the tools, the list and the values
        # above; its Markups module: outside the Workbench)
        for name in ("createMarkupsGroupBox", "measurementsGroupBox", "measurementsLabel",
                     "goToMarkupsModulePushButton"):
            widget.findChild("QWidget", name).hide()
        # (what is measured is inside the box of the values: taken out of it,
        # the box hidden)
        displayBox = widget.findChild("QWidget", "measurementDisplayGroupBox")
        settingsBox = widget.findChild("QWidget", "measurementSettingsCollapsibleGroupBox")
        widget.layout().addWidget(settingsBox)
        displayBox.hide()
        box = widget.findChild("QWidget", "measurementSettingsCollapsibleGroupBox")
        box.title = "WHAT IS MEASURED"
        box.setProperty("astroRole", "plain")
        settings = widget.findChild("QWidget", "measurementSettingsTableWidget")
        settings.setProperty("astroRole", "segments")
        settings.verticalHeader().hide()
        settings.showGrid = False
        # as high as its rows
        settings.sizeAdjustPolicy = qt.QAbstractScrollArea.AdjustToContents
        settings.setSizePolicy(qt.QSizePolicy.Expanding, qt.QSizePolicy.Maximum)

    def onMeasureSelected(self, node):
        # the active markup of Slicer: the one of the headset (AstroVR) and
        # of the Markups module (not while a markup is being placed: the
        # placement would change type)
        logic = getattr(slicer.modules, "markups", None)
        interaction = slicer.app.applicationLogic().GetInteractionNode()
        if node is not None and logic is not None and logic.logic().GetActiveListID() != node.GetID() and \
                interaction.GetCurrentInteractionMode() != interaction.Place:
            logic.logic().SetActiveList(node)
        if self.measureWidget is not None:
            self.measureWidget.setCurrentNode(node)
            self.measureWidget.visible = node is not None
        self.updateMeasureValues(node)

    def updateMeasureValues(self, node):
        """The values of the chosen markup, one per line; in the table of
        what is measured, a velocity difference of zero too."""
        shown = node is not None
        self.measureValuesTitle.visible = shown
        self.measureValues.visible = shown
        if not shown:
            return
        texts = Measure.measurementTexts(node)
        self.measureValues.text = "\n".join(f"{name}: {value}" for name, value in texts) if texts else \
            "No value yet: place its points in a view."
        # (after Slicer's panel has written its values)
        qt.QTimer.singleShot(0, lambda: self.fillMeasureTable(dict(texts)))

    def fillMeasureTable(self, texts):
        if self.measureWidget is None:
            return
        try:
            table = self.measureWidget.findChild("QTableWidget", "measurementSettingsTableWidget")
        except ValueError:
            # the workbench left meanwhile (its widgets deleted)
            return
        if table is None:
            return
        for row in range(table.rowCount):
            nameItem, valueItem = table.item(row, 0), table.item(row, 1)
            if nameItem is not None and valueItem is not None and not valueItem.text() and \
                    nameItem.text() in texts:
                valueItem.setText(texts[nameItem.text()])

    def updateMeasureIcons(self):
        for button in self.measureToolButtons.values():
            button.setIcon(theme().icon(button.property("astroIcon"), "text"))

    def startMeasure(self, mode, className):
        """A new markup placed in the views: the tool of the header (checked
        meanwhile; a new markup at the first click)."""
        self.workbench.setInteraction(mode)

    def selectedMeasure(self):
        return self.measureList.selectedNode()

    def showSources(self, catalogue=None):
        """The Sources tab, with a catalogue (table node) if given."""
        self.tabs["Sources"].checked = True
        self.showTab(4)
        if catalogue is not None:
            self.sourcesWidget.setCatalogueNode(catalogue)

    # ------------------------------------------------------------------
    def updateTabIcons(self):
        """The icons of the tabs, in the colours of their text: muted, in the
        colour of the text on the open tab and under the mouse."""
        for name, button in self.tabs.items():
            icon = qt.QIcon()
            muted = theme().icon(self.TAB_ICONS[name], "muted").pixmap(20, 20)
            text = theme().icon(self.TAB_ICONS[name], "text").pixmap(20, 20)
            for mode, state, pixmap in ((qt.QIcon.Normal, qt.QIcon.Off, muted), (qt.QIcon.Normal, qt.QIcon.On, text),
                                        (qt.QIcon.Active, qt.QIcon.Off, text), (qt.QIcon.Active, qt.QIcon.On, text)):
                icon.addPixmap(pixmap, mode, state)
            button.setIcon(icon)
        self.fitTabs()

    def fitTabs(self):
        """Icon and name on every tab when they all fit in the width of the
        bar; else the icon only, but on the open tab (its name in the tooltip
        of each)."""
        buttons = list(self.tabs.values())
        if not buttons:
            return
        layout = self.tabBar.layout()
        margins = layout.contentsMargins
        available = self.tabBar.width - margins.left() - margins.right()
        for button in buttons:
            button.toolButtonStyle = qt.Qt.ToolButtonTextBesideIcon
        needed = sum(button.sizeHint.width() for button in buttons) + layout.spacing * (len(buttons) - 1)
        if needed > available:
            for button in buttons:
                if not button.checked:
                    button.toolButtonStyle = qt.Qt.ToolButtonIconOnly

    def showTab(self, index):
        self.stack.setCurrentIndex(index)
        # leaving the Mask tab ends the editing of the mask
        if index != 3:
            self.masksWidget.setEditing(False)
        if index == 2:
            panel = self.modelStep.widget()
            if panel is not None and self.modelContainer.indexOf(panel) < 0:
                self.modelContainer.addWidget(panel)
                theme().applyTo(panel)
            if panel is not None:
                panel.show()
            self.enterPanel(panel)
        elif index == 1 and self.stepGroup.checkedId() >= 0:
            self.enterPanel(STEPS[self.stepGroup.checkedId()].widget())
        else:
            self.enterPanel(None)

    def showStep(self, index):
        panel = STEPS[index].widget()
        if panel is None:
            return
        if self.stepLayout.indexOf(panel) < 0:
            for i in reversed(range(self.stepLayout.count())):
                item = self.stepLayout.itemAt(i)
                if item.widget() is not None:
                    item.widget().hide()
            self.stepLayout.addWidget(panel)
            theme().applyTo(panel)
        for i in range(self.stepLayout.count()):
            widget = self.stepLayout.itemAt(i).widget()
            if widget is not None:
                widget.visible = widget is panel
        self.enterPanel(panel)

    def inspectorDock(self):
        return slicer.util.mainWindow().findChild("QDockWidget", "WorkbenchInspector")

    def onMaskEffectChanged(self, effect):
        """The options of a Segment Editor effect (e.g. Paint) need more width
        than the panel usually has: the panel widens to show them (at most
        45% of the window) and returns to its width when no effect is active,
        unless it was resized meanwhile."""
        dock = self.inspectorDock()
        if dock is None:
            return
        if effect:
            # after the options of the effect are laid out
            qt.QTimer.singleShot(0, self.fitEffectWidth)
            return
        if self.widthBeforeEffect is not None and self.widthForEffect is not None and \
                abs(dock.width - self.widthForEffect) <= 4:
            slicer.util.mainWindow().resizeDocks([dock], [self.widthBeforeEffect], qt.Qt.Horizontal)
        self.widthBeforeEffect = None
        self.widthForEffect = None

    def fitEffectWidth(self):
        dock = self.inspectorDock()
        editor = self.masksWidget.segmentEditor()
        if dock is None or editor is None or not self.masksWidget.activeEffect():
            return
        qt.QCoreApplication.sendPostedEvents(None, qt.QEvent.LayoutRequest)
        hint = self.masksWidget.editorWidthHint()
        if hint <= 0:
            return
        # margins of the editor in the panel on both sides, and the scroll bar
        left = editor.mapTo(dock, qt.QPoint(0, 0)).x()
        needed = hint + 2 * max(left, 0) + 14
        mainWindow = slicer.util.mainWindow()
        target = min(needed, int(mainWindow.width * 0.45))
        if dock.width >= target:
            return
        if self.widthBeforeEffect is None:
            self.widthBeforeEffect = dock.width
        mainWindow.resizeDocks([dock], [target], qt.Qt.Horizontal)
        # (the dock has its new width once the layout of the window is applied)
        mainWindow.layout().activate()
        self.widthForEffect = dock.width

    def enterPanel(self, panel):
        """The module panel shown in the inspector is entered (as the module
        panel of Slicer does); the previous one is exited. A panel already
        entered by Slicer (its module selected in Slicer) is neither entered
        again nor exited here: Slicer keeps it."""
        if panel is self.shownPanel:
            return
        current = self.shownPanel
        if current is not None and getattr(self, "enteredPanel", None) is current:
            try:
                if current.isEntered:
                    current.exit()
            except (AttributeError, ValueError):
                pass
        self.enteredPanel = None
        self.shownPanel = panel
        if panel is not None:
            try:
                if not panel.isEntered:
                    panel.enter()
                    self.enteredPanel = panel
            except (AttributeError, ValueError):
                pass

    def familyOf(self, volume):
        """The dataset and its products that are data (volumes)."""
        if volume is None:
            return []
        products = [node for productID, name, detail, icon, node in Astro.productsOf(volume, slicer.mrmlScene)
                    if node.IsA("vtkMRMLAstroVolumeNode")]
        return [volume] + products

    def onInspectedChanged(self, node):
        if node is None or node is self.inspected:
            return
        self.inspect(node)

    def inspect(self, volume):
        """The sections of Inspect show a volume (the dataset or a product)."""
        self.inspected = volume
        self.infoWidget.setVolumeNode(volume)
        self.infoFold.visible = volume is not None
        self.displayWidget.setVolumeNode(volume)
        self.displayFold.visible = volume is not None
        self.contoursWidget.setVolumeNode(volume)
        self.contoursFold.visible = volume is not None
        self.masksWidget.setVolumeNode(volume)
        self.masksWidget.visible = volume is not None
        self.maskEmpty.visible = volume is None
        self.renderingWidget.setVolumeNode(volume)
        self.renderingFold.visible = volume is not None and Astro.dimensions(volume) >= 3
        self.sourcesWidget.setVolumeNode(volume)
        self.sourcesWidget.visible = volume is not None
        self.sourcesEmpty.visible = volume is None

    def setVolume(self, volume):
        changed = volume is not self.volume
        self.volume = volume
        # Inspect: the dataset, or the product of the dataset chosen in the
        # selector (kept while it is a product of the active dataset)
        family = self.familyOf(volume)
        self.inspectSelector.setNodeIDFilter([node.GetID() for node in family])
        self.inspectSelector.visible = len(family) > 1
        inspected = self.inspected if self.inspected in family else volume
        self.inspectSelector.blockSignals(True)
        self.inspectSelector.setCurrentNode(inspected)
        self.inspectSelector.blockSignals(False)
        self.inspect(inspected)
        done = 0
        for button in self.stepButtons:
            state = button.step.state(volume)
            button.setState(state)
            done += 1 if state == "done" else 0
        self.pipelineTitle.text = f"PIPELINE · {volume.GetName().upper()}" if volume is not None else "PIPELINE"
        self.pipelineSummary.text = f"{done} of {len(STEPS)} done" if volume is not None else ""
        if self.stepGroup.checkedId() < 0:
            self.stepButtons[0].checked = True
            self.showStep(0)

    def cleanup(self):
        self.inspected = None
        self.measureList.cleanup()
        self.infoWidget.setVolumeNode(None)
        self.displayWidget.setVolumeNode(None)
        self.contoursWidget.setVolumeNode(None)
        self.masksWidget.setEditing(False)
        self.masksWidget.setVolumeNode(None)
        self.renderingWidget.setVolumeNode(None)
        self.sourcesWidget.setVolumeNode(None)
        self.enterPanel(None)
        # the step panels are kept by their modules: they are taken out of
        # the inspector before it is deleted
        holder = panelHolder()
        for step in STEPS + [self.modelStep]:
            if step.panel is not None:
                step.panel.hide()
                step.panel.setParent(holder)
