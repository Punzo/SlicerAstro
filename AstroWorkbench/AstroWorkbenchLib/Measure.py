"""The list of the Measure tab of the Workbench: the markups of the views
(distances, angles, points, paths, regions, boxes) with their values on the
sky, one row each: its icon in its colour, its name, its values, show or
hide, delete (no dialog). Click: its values and what is measured (Slicer's
measurements panel below); double click: the views go to it. The points of
the catalogues (thousands of sources, in Sources) are not listed."""

import qt
import vtk

import slicer

# markups classes of the list: (class, theme icon, kind), the closed curve
# before the curve (a closed curve is a curve)
KINDS = (
    ("vtkMRMLMarkupsLineNode", "ruler", "Distance"),
    ("vtkMRMLMarkupsAngleNode", "angle", "Angle"),
    ("vtkMRMLMarkupsFiducialNode", "point", "Points"),
    ("vtkMRMLMarkupsClosedCurveNode", "closedCurve", "Region"),
    ("vtkMRMLMarkupsCurveNode", "curve", "Path"),
    ("vtkMRMLMarkupsROINode", "roi", "Box"),
)
EXCLUDED_ATTRIBUTES = ("SlicerAstro.SoFiACatalog",)


def theme():
    return slicer.app.property("SlicerAstroTheme")


def kindOf(node):
    for className, icon, kind in KINDS:
        if node.IsA(className):
            return icon, kind
    return None, None


def listed(node):
    if node is None or node.GetScene() is None or node.GetHideFromEditors() or kindOf(node)[0] is None:
        return False
    return not any(node.GetAttribute(name) for name in EXCLUDED_ATTRIBUTES)


def zeroVelocityText(node):
    """ "0 km/s (VRAD)": the velocity difference of a markup whose end points
    are in one channel of a cube (not defined for Slicer, so not written in
    the views; shown in the panel). None otherwise."""
    if node.IsA("vtkMRMLMarkupsClosedCurveNode") or node.GetNumberOfDefinedControlPoints() < 2:
        return None
    volume = slicer.vtkMRMLAstroMeasurement.GetMeasurementVolume(node)
    display = volume.GetAstroVolumeDisplayNode() if volume is not None else None
    image = volume.GetImageData() if volume is not None else None
    if display is None or image is None or image.GetDimensions()[2] < 2 or display.GetSpace() == "IJK":
        return None
    definition = display.GetVelocityDefinition()
    return f"0 km/s ({definition})" if definition else "0 km/s"


def measurementTexts(node):
    """[(name, value)]: the enabled measurements of a markup, with the
    velocity difference also when it is zero (see zeroVelocityText)."""
    texts = []
    for index in range(node.GetNumberOfMeasurements()):
        measurement = node.GetNthMeasurement(index)
        if measurement is None or not measurement.GetEnabled():
            continue
        name = measurement.GetName()
        if measurement.GetValueDefined():
            text = measurement.GetValueWithUnitsAsPrintableString().strip()
        elif name == "velocity difference":
            text = zeroVelocityText(node)
        else:
            text = None
        if text:
            texts.append((name, text))
    return texts


def valuesText(node):
    """ "4.502' · 181.4 km/s": the values of its enabled measurements."""
    values = [text for _, text in measurementTexts(node)]
    if values:
        return " \u00b7 ".join(values)
    points = node.GetNumberOfDefinedControlPoints()
    return "no point yet" if points == 0 else f"{points} point{'s' if points != 1 else ''}"


def showDirection(node):
    """Paths (open curves) with arrows along them: their direction (e.g. of
    a position-velocity path); once, then as the user sets it."""
    if not node.IsA("vtkMRMLMarkupsCurveNode") or node.IsA("vtkMRMLMarkupsClosedCurveNode") or \
            node.GetAttribute("SlicerAstro.DirectionShown"):
        return
    display = node.GetDisplayNode()
    if display is None:
        return
    node.SetAttribute("SlicerAstro.DirectionShown", "true")
    display.SetLineDirectionVisibility(True)


def tinted(iconName, color, size=18):
    """The icon of the theme in a colour (the colour of the markup)."""
    pixmap = theme().icon(iconName, "text").pixmap(size, size)
    painter = qt.QPainter(pixmap)
    painter.setCompositionMode(qt.QPainter.CompositionMode_SourceIn)
    painter.fillRect(pixmap.rect(), color)
    painter.end()
    return pixmap


class MeasureRow(qt.QFrame):
    """A markup of the list."""

    def __init__(self, measureList, node):
        qt.QFrame.__init__(self)
        self.measureList = measureList
        self.node = node
        self.setProperty("astroRole", "measureRow")
        self.setObjectName(f"MeasureRow_{node.GetID()}")
        self.setCursor(qt.Qt.PointingHandCursor)
        layout = qt.QHBoxLayout(self)
        layout.setContentsMargins(10, 6, 6, 6)
        layout.setSpacing(10)
        self.iconLabel = qt.QLabel()
        self.iconLabel.setFixedSize(20, 20)
        layout.addWidget(self.iconLabel, 0, qt.Qt.AlignVCenter)
        texts = qt.QVBoxLayout()
        texts.setSpacing(1)
        self.nameLabel = qt.QLabel()
        self.nameLabel.setProperty("astroRole", "measureName")
        self.valuesLabel = qt.QLabel()
        self.valuesLabel.setProperty("astroRole", "measureValues")
        self.valuesLabel.setObjectName("MeasureRowValues")
        for label in (self.iconLabel, self.nameLabel, self.valuesLabel):
            label.setAttribute(qt.Qt.WA_TransparentForMouseEvents)
        texts.addWidget(self.nameLabel)
        texts.addWidget(self.valuesLabel)
        layout.addLayout(texts, 1)
        self.eyeButton = qt.QToolButton()
        self.eyeButton.setObjectName("MeasureRowVisibility")
        self.eyeButton.setProperty("astroRole", "toolbar")
        self.eyeButton.setAutoRaise(True)
        self.eyeButton.connect("clicked()", self.toggleVisibility)
        layout.addWidget(self.eyeButton)
        self.deleteButton = qt.QToolButton()
        self.deleteButton.setObjectName("MeasureRowDelete")
        self.deleteButton.setProperty("astroRole", "toolbar")
        self.deleteButton.setAutoRaise(True)
        self.deleteButton.toolTip = "Delete it"
        self.deleteButton.connect("clicked()", lambda: measureList.deleteNode(self.node))
        layout.addWidget(self.deleteButton)
        self.updateRow()

    def updateRow(self):
        node = self.node
        showDirection(node)
        icon, kind = kindOf(node)
        display = node.GetDisplayNode()
        color = qt.QColor.fromRgbF(*display.GetSelectedColor()) if display is not None else \
            theme().color("accent")
        self.iconLabel.setPixmap(tinted(icon, color))
        self.nameLabel.text = node.GetName()
        text = valuesText(node)
        self.valuesLabel.text = text
        self.toolTip = f"{kind}: {node.GetName()}\n{text}\nDouble click: the views go to it."
        visible = display is not None and display.GetVisibility()
        self.eyeButton.setIcon(theme().icon("eye" if visible else "eyeOff", "muted"))
        self.eyeButton.toolTip = "Hide it in the views" if visible else "Show it in the views"
        self.deleteButton.setIcon(theme().icon("trash", "muted"))

    def setSelected(self, selected):
        self.setProperty("selected", bool(selected))
        self.style().unpolish(self)
        self.style().polish(self)

    def toggleVisibility(self):
        display = self.node.GetDisplayNode()
        if display is not None:
            display.SetVisibility(not display.GetVisibility())

    def mousePressEvent(self, event):
        if event.button() == qt.Qt.LeftButton:
            self.measureList.select(self.node)

    def mouseDoubleClickEvent(self, event):
        self.measureList.goTo(self.node)


class MeasureList(qt.QFrame):
    """The markups of the views, one row each; onSelected(node) when one is
    chosen, onChanged(node) when the chosen one changes."""

    def __init__(self, onSelected=None, onChanged=None, parent=None):
        qt.QFrame.__init__(self, parent)
        self.setObjectName("MeasureList")
        self.setProperty("astroRole", "measureList")
        self.onSelected = onSelected
        self.onChanged = onChanged
        self.rows = {}
        self.selectedID = None
        self.nodeObservers = {}
        self.sceneObservers = []
        layout = qt.QVBoxLayout(self)
        layout.setContentsMargins(4, 4, 4, 4)
        layout.setSpacing(2)
        self.rowsLayout = qt.QVBoxLayout()
        self.rowsLayout.setSpacing(2)
        layout.addLayout(self.rowsLayout)
        self.empty = qt.QLabel("No measurements yet: choose a tool above, then click in a view.")
        self.empty.setObjectName("MeasureEmpty")
        self.empty.setProperty("astroRole", "label")
        self.empty.wordWrap = True
        self.empty.setContentsMargins(8, 10, 8, 10)
        layout.addWidget(self.empty)
        # one refresh for many changes (e.g. a scene loaded, a point dragged)
        self.timer = qt.QTimer(self)
        self.timer.setSingleShot(True)
        self.timer.setInterval(80)
        self.timer.connect("timeout()", self.refresh)
        self.observeScene()
        theme().connect("themeChanged()", self.scheduleRefresh)
        self.refresh()

    def observeScene(self):
        scene = slicer.mrmlScene
        for event in (scene.NodeAddedEvent, scene.NodeRemovedEvent, scene.EndCloseEvent, scene.EndImportEvent):
            self.sceneObservers.append(scene.AddObserver(event, lambda caller, event: self.scheduleRefresh()))

    def scheduleRefresh(self):
        self.timer.start()

    def nodes(self):
        """The markups listed (in the order of the scene)."""
        return [node for node in slicer.util.getNodesByClass("vtkMRMLMarkupsNode") if listed(node)]

    def observe(self, nodes):
        ids = {node.GetID() for node in nodes}
        for nodeID in list(self.nodeObservers):
            if nodeID not in ids:
                self.unobserve(nodeID)
        events = (vtk.vtkCommand.ModifiedEvent, slicer.vtkMRMLMarkupsNode.PointModifiedEvent,
                  slicer.vtkMRMLMarkupsNode.PointPositionDefinedEvent, slicer.vtkMRMLMarkupsNode.PointRemovedEvent,
                  slicer.vtkMRMLDisplayableNode.DisplayModifiedEvent)
        for node in nodes:
            if node.GetID() in self.nodeObservers:
                continue
            self.nodeObservers[node.GetID()] = (node, [node.AddObserver(event, self.onNodeModified)
                                                       for event in events])

    def unobserve(self, nodeID):
        node, tags = self.nodeObservers.pop(nodeID)
        for tag in tags:
            node.RemoveObserver(tag)

    def onNodeModified(self, caller, event):
        row = self.rows.get(caller.GetID())
        if row is not None:
            row.updateRow()
        else:
            self.scheduleRefresh()
        if caller.GetID() == self.selectedID and self.onChanged is not None:
            self.onChanged(caller)

    def refresh(self):
        nodes = self.nodes()
        self.observe(nodes)
        ids = [node.GetID() for node in nodes]
        for nodeID in list(self.rows):
            if nodeID not in ids:
                row = self.rows.pop(nodeID)
                self.rowsLayout.removeWidget(row)
                row.deleteLater()
        for index, node in enumerate(nodes):
            row = self.rows.get(node.GetID())
            if row is None:
                row = MeasureRow(self, node)
                self.rows[node.GetID()] = row
            else:
                row.updateRow()
            self.rowsLayout.insertWidget(index, row)
        self.empty.visible = not nodes
        if self.selectedID is not None and self.selectedID not in self.rows:
            # the chosen one deleted
            self.selectedID = None
            if self.onSelected is not None:
                self.onSelected(None)
        for nodeID, row in self.rows.items():
            row.setSelected(nodeID == self.selectedID)

    def select(self, node):
        """The markup chosen (None: none): its row highlighted, its values
        shown."""
        self.selectedID = node.GetID() if node is not None else None
        for nodeID, row in self.rows.items():
            row.setSelected(nodeID == self.selectedID)
        if self.onSelected is not None:
            self.onSelected(node)

    def selectedNode(self):
        return slicer.mrmlScene.GetNodeByID(self.selectedID) if self.selectedID else None

    def goTo(self, node):
        """The views go to the markup (its first point)."""
        self.select(node)
        if node.GetNumberOfControlPoints() > 0:
            slicer.modules.markups.logic().JumpSlicesToNthPointInMarkup(node.GetID(), 0, True)

    def deleteNode(self, node):
        if node is not None and node.GetScene() is not None:
            slicer.mrmlScene.RemoveNode(node)
        self.refresh()

    def cleanup(self):
        theme().disconnect("themeChanged()", self.scheduleRefresh)
        self.timer.stop()
        for tag in self.sceneObservers:
            slicer.mrmlScene.RemoveObserver(tag)
        self.sceneObservers = []
        for nodeID in list(self.nodeObservers):
            self.unobserve(nodeID)
