import math

import numpy as np

import qt
import slicer
import vtk
from slicer.ScriptedLoadableModule import (
    ScriptedLoadableModule,
    ScriptedLoadableModuleLogic,
    ScriptedLoadableModuleTest,
    ScriptedLoadableModuleWidget,
)


class AstroPVDiagramSelfTest(ScriptedLoadableModule):
    def __init__(self, parent):
        ScriptedLoadableModule.__init__(self, parent)
        self.parent.title = "Astro PVDiagram SelfTest"
        self.parent.categories = ["Testing.TestCases"]
        self.parent.dependencies = ["AstroVolume", "AstroPVDiagram"]
        self.parent.contributors = ["Davide Punzo (Kapteyn Astronomical Institute)"]
        self.parent.helpText = """
Self test of the AstroPVDiagram module: the position-velocity diagram along a
path (straight segments, spline, with a width) is compared with an independent
(numpy) interpolation of the data cube along the same path; the panel (path
drawn on the map preview, shape, width, result) and the views.
"""
        self.parent.hidden = True


class AstroPVDiagramSelfTestWidget(ScriptedLoadableModuleWidget):
    pass


class AstroPVDiagramSelfTestLogic(ScriptedLoadableModuleLogic):
    pass


def resample(pointsIJ):
    """Samples one pixel apart along a polyline (IJ of the moment map) and its
    end, as done by vtkSlicerAstroPVDiagramLogic."""
    points = [(float(p[0]), float(p[1])) for p in pointsIJ]
    path = [points[0]]
    toNext = 1.0
    last = points[0]
    for (x0, y0), (x1, y1) in zip(points[:-1], points[1:]):
        length = math.hypot(x1 - x0, y1 - y0)
        along = 0.0
        while length - along >= toNext:
            along += toNext
            fraction = along / length
            last = (x0 + (x1 - x0) * fraction, y0 + (y1 - y0) * fraction)
            path.append(last)
            toNext = 1.0
        toNext -= length - along
    end = points[-1]
    if math.hypot(end[0] - last[0], end[1] - last[1]) > 0.5:
        path.append(end)
    return path


def bilinear(cube, x, y):
    """Spectrum at (x, y) by bilinear interpolation; neighbours with a zero
    weight do not count (a blank one does not blank the value); None outside."""
    nz, ny, nx = cube.shape
    if x < -1e-6 or y < -1e-6 or x > nx - 1 + 1e-6 or y > ny - 1 + 1e-6:
        return None
    x = min(max(x, 0.0), nx - 1.0)
    y = min(max(y, 0.0), ny - 1.0)
    left, bottom = min(int(math.floor(x)), nx - 1), min(int(math.floor(y)), ny - 1)
    right, top = min(left + 1, nx - 1), min(bottom + 1, ny - 1)
    wx = 0.0 if right == left else x - left
    wy = 0.0 if top == bottom else y - bottom
    value = np.zeros(nz)
    for (i, j, w) in ((left, bottom, (1 - wx) * (1 - wy)), (right, bottom, wx * (1 - wy)),
                      (left, top, (1 - wx) * wy), (right, top, wx * wy)):
        if w > 0:
            value = value + cube[:, j, i] * w
    return value


def referencePV(cube, samples, width=1):
    """PV diagram (channels x columns): mean of the finite spectra at width
    positions across the path, one pixel apart along its normal."""
    n = len(samples)
    pv = np.full((cube.shape[0], n), np.nan)
    for c in range(n):
        before, after = samples[max(c - 1, 0)], samples[min(c + 1, n - 1)]
        tx, ty = after[0] - before[0], after[1] - before[1]
        norm = math.hypot(tx, ty)
        if norm > 0:
            tx, ty = tx / norm, ty / norm
        nxv, nyv = -ty, tx
        values = []
        for a in range(width):
            offset = a - 0.5 * (width - 1)
            spectrum = bilinear(cube, samples[c][0] + offset * nxv, samples[c][1] + offset * nyv)
            if spectrum is not None:
                values.append(spectrum)
        if values:
            stack = np.array(values)
            finite = np.isfinite(stack)
            count = finite.sum(axis=0)
            total = np.where(finite, stack, 0.0).sum(axis=0)
            pv[:, c] = np.where(count > 0, total / np.maximum(count, 1), np.nan)
    return pv


def voxelArray(volumeNode):
    """Zero-copy (z, y, x) view on the voxels of an (astro) volume node."""
    from vtk.util.numpy_support import vtk_to_numpy
    imageData = volumeNode.GetImageData()
    dims = imageData.GetDimensions()
    return vtk_to_numpy(imageData.GetPointData().GetScalars()).reshape(dims[2], dims[1], dims[0])


class AstroPVDiagramSelfTestTest(ScriptedLoadableModuleTest):
    def setUp(self):
        slicer.mrmlScene.Clear(0)

    def runTest(self):
        self.setUp()
        self.test_AstroPVDiagramSelfTest()
        self.setUp()
        self.test_CubeMarkupsNotOnPVDiagram()

    def controlPointsIJ(self, path, momentMap):
        rasToIJK = vtk.vtkMatrix4x4()
        momentMap.GetRASToIJKMatrix(rasToIJK)
        points = []
        for index in range(path.GetNumberOfControlPoints()):
            ras = [0.0, 0.0, 0.0]
            path.GetNthControlPointPosition(index, ras)
            points.append(rasToIJK.MultiplyPoint(ras + [1.0])[:2])
        return points

    def curveSamplesIJ(self, path, momentMap):
        rasToIJK = vtk.vtkMatrix4x4()
        momentMap.GetRASToIJKMatrix(rasToIJK)
        curvePoints = path.GetCurvePointsWorld()
        return [rasToIJK.MultiplyPoint(list(curvePoints.GetPoint(i)) + [1.0])[:2]
                for i in range(curvePoints.GetNumberOfPoints())]

    def assertPV(self, cube, outputVolume, expected, message):
        pvArray = voxelArray(outputVolume)
        self.assertEqual(pvArray.shape, (1,) + expected.shape, message)
        computed = pvArray[0].astype(np.float64)
        scale = np.nanmax(np.abs(cube))
        same = np.allclose(computed, expected, atol=1e-6 * scale, equal_nan=True)
        self.assertTrue(same, "%s: max abs diff %g" % (message, np.nanmax(np.abs(computed - expected))))

    @staticmethod
    def spectralLabels(sliceName="Yellow"):
        """Labels of the vertical axis of a slice view showing a PV diagram:
        (value in the SI unit of its type, position from the bottom)"""
        sliceView = slicer.app.layoutManager().sliceWidget(sliceName).sliceView()
        sliceView.forceRender()
        managers = vtk.vtkCollection()
        sliceView.getDisplayableManagers(managers)
        labels = []
        for index in range(managers.GetNumberOfItems()):
            manager = managers.GetItemAsObject(index)
            if manager.GetClassName() != "vtkMRMLAstroTwoDAxesDisplayableManager":
                continue
            actors = manager.vtkMarkerRenderer().GetActors2D()
            actors.InitTraversal()
            for _ in range(actors.GetNumberOfItems()):
                actor = actors.GetNextActor2D()
                if not actor.IsA("vtkTextActor") or not actor.GetVisibility():
                    continue
                for unit, factor in (("km/s", 1.0e3), ("MHz", 1.0e6)):
                    if actor.GetInput().endswith(unit):
                        labels.append((float(actor.GetInput().split()[0]) * factor, unit, actor.GetPosition()[1]))
        return labels

    def assertAxisLines(self, sliceName="Yellow"):
        """The two axis lines of a slice view, over its whole width and height."""
        sliceView = slicer.app.layoutManager().sliceWidget(sliceName).sliceView()
        sliceView.forceRender()
        manager = sliceView.displayableManagerByClassName("vtkMRMLAstroTwoDAxesDisplayableManager")
        actors = manager.vtkMarkerRenderer().GetActors2D()
        lines = [actors.GetItemAsObject(index) for index in range(actors.GetNumberOfItems())]
        lines = [actor for actor in lines if not actor.IsA("vtkTextActor")]
        self.assertTrue(lines)
        polyData = lines[-1].GetMapper().GetInput()
        points = [polyData.GetPoint(index) for index in range(polyData.GetNumberOfPoints())]
        width, height = sliceView.mrmlSliceNode().GetDimensions()[:2]
        segments = list(zip(points[0::2], points[1::2]))
        self.assertTrue(any(start[1] == end[1] and end[0] - start[0] > 0.9 * width for start, end in segments))
        self.assertTrue(any(start[0] == end[0] and end[1] - start[1] > 0.9 * height for start, end in segments))

    def assertSpectralAxisOfCube(self, cube, pvDiagram):
        """The rows of the PV diagram (shown in the Yellow view) have the
        values the cube shows, whatever the coordinates chosen for it, on the
        axis of the view and under the cursor."""
        from AstroWorkbenchLib import Astro
        astroLogic = slicer.modules.astrovolume.logic()
        display = cube.GetDisplayNode()
        dims = cube.GetImageData().GetDimensions()

        def value(row):
            world = [0.0, 0.0, 0.0]
            self.assertTrue(display.GetDisplaySpace([dims[0] * 0.5, dims[1] * 0.5, row], world))
            return world[2]

        ijkToRAS = vtk.vtkMatrix4x4()
        pvDiagram.GetIJKToRASMatrix(ijkToRAS)
        position = ijkToRAS.MultiplyPoint([2.0, 30.0, 0.0, 1.0])[:3]
        xyToIJK = slicer.app.layoutManager().sliceWidget("Yellow").sliceLogic().GetBackgroundLayer().GetXYToIJKTransform()
        for option, expectedUnit in ((display.SpectralAxisAsInFile, "MHz"), (display.SpectralAxisRadioVelocity, "km/s"),
                                     (display.SpectralAxisOpticalVelocity, "km/s"),
                                     (display.SpectralAxisFrequency, "MHz")):
            astroLogic.SetDisplaySpectralAxis(cube, option)
            slicer.app.processEvents()
            labels = self.spectralLabels()
            self.assertAxisLines()
            self.assertGreaterEqual(len(labels), 2, option)
            for shown, unit, y in labels:
                self.assertEqual(unit, expectedUnit)
                row = xyToIJK.TransformDoublePoint([0.0, y, 0.0])[1]
                # (the labels are placed on whole pixels of the view)
                pixel = abs(xyToIJK.TransformDoublePoint([0.0, y + 1.0, 0.0])[1] - row)
                self.assertLess(abs(value(row) - shown), abs(value(row + 1.0) - value(row)) * (1.1 * pixel + 0.01),
                                f"{shown} {unit}")
            readout = Astro.readout(pvDiagram, position)
            self.assertEqual(readout["longitudeName"], "offset")
            self.assertEqual(readout["dec"], "")
            self.assertIn(expectedUnit, readout["velocity"])
            factor = 1.0e6 if expectedUnit == "MHz" else 1.0e3
            self.assertAlmostEqual(float(readout["velocity"].split()[0]), value(30.0) / factor, delta=0.06)
        astroLogic.SetDisplaySpectralAxis(cube, display.SpectralAxisAsInFile)
        slicer.app.processEvents()

    def test_AstroPVDiagramSelfTest(self):
        import AstroSampleData

        self.delayDisplay("Loading WEIN069")
        volumeNode = AstroSampleData.AstroSampleDataLogic().downloadSample("WEIN069")
        self.assertIsNotNone(volumeNode)
        slicer.app.applicationLogic().GetSelectionNode().SetActiveVolumeID(volumeNode.GetID())

        mainWindow = slicer.util.mainWindow()
        mainWindow.moduleSelector().selectModule("AstroVolume")
        mainWindow.moduleSelector().selectModule("AstroPVDiagram")
        widget = slicer.modules.astropvdiagram.widgetRepresentation()
        logic = slicer.modules.astropvdiagram.logic()

        parametersNode = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLAstroPVDiagramParametersNode")
        self.assertEqual(parametersNode.GetInputVolumeNodeID(), volumeNode.GetID())
        # the moment-0 map shared by the modules, the path (an open curve)
        momentMap = slicer.mrmlScene.GetNodeByID(parametersNode.GetMomentMapNodeID())
        self.assertEqual(momentMap.GetName(), volumeNode.GetName() + "_mom0")
        path = slicer.util.getNode("PVDiagramLine")
        self.assertTrue(path.IsA("vtkMRMLMarkupsCurveNode"))
        self.assertNotIn("vtkMRMLSliceNodeYellow", path.GetDisplayNode().GetViewNodeIDs())
        # in the space of the cube: never drawn on a PV diagram
        self.assertEqual(path.GetAttribute(slicer.vtkSlicerAstroVolumeLogic.GetCubeSpaceMarkupsAttributeName()), "1")
        self.assertTrue(path.GetDisplayVisibility())
        # no output selectors, no Generate or Auto update buttons
        for name in ("OutputNodeSelector", "GeneratePVPushButton", "AutoUpdateCheckBox", "ParametersNodeComboBox"):
            self.assertEqual(slicer.util.findChildren(widget, name), [])
        info = slicer.util.findChild(widget, "PVDiagramPathInfo")
        self.assertIn("Click", info.text)

        cube = voxelArray(volumeNode).astype(np.float64)

        self.delayDisplay("Straight path: the PV diagram follows the points")
        widget.setInterpolation(False)
        slicer.app.processEvents()
        self.assertEqual(path.GetCurveType(), slicer.vtkCurveGenerator.CURVE_TYPE_LINEAR_SPLINE)
        path.AddControlPoint(0, 0, 0)
        path.AddControlPoint(30, 0, 0)
        path.AddControlPoint(30, 0, 40)
        slicer.app.processEvents()
        outputVolume = slicer.mrmlScene.GetNodeByID(parametersNode.GetOutputVolumeNodeID())
        self.assertIsNotNone(outputVolume)
        self.assertEqual(outputVolume.GetAttribute("SlicerAstro.DATAMODEL"), "PVDIAGRAM")
        self.assertEqual(outputVolume.GetName(), volumeNode.GetName() + "_PVDiagram")
        self.assertEqual(logic.GetPVDiagram(volumeNode), outputVolume)
        samples = resample(self.controlPointsIJ(path, momentMap))
        self.assertPV(cube, outputVolume, referencePV(cube, samples), "straight path")
        # the points stay on the plane and in the extent of the map
        dims = momentMap.GetImageData().GetDimensions()
        for i, j in self.controlPointsIJ(path, momentMap):
            self.assertTrue(-1e-6 <= i <= dims[0] - 1 + 1e-6 and -1e-6 <= j <= dims[1] - 1 + 1e-6)

        # its rows show the coordinates chosen for the cube
        self.assertEqual(outputVolume.GetPVDiagramCube(), volumeNode)
        self.assertIsNone(volumeNode.GetPVDiagramCube())
        self.assertSpectralAxisOfCube(volumeNode, outputVolume)

        # offset step (degrees) = length of the path on the sky / (columns - 1)
        length = 0.0
        display = volumeNode.GetAstroVolumeDisplayNode()
        previous = None
        for x, y in samples:
            world = [0.0, 0.0, 0.0]
            display.GetReferenceSpace([x, y, 0.0], world)
            if previous is not None:
                ra1, dec1, ra2, dec2 = (math.radians(v) for v in (previous[0], previous[1], world[0], world[1]))
                h = math.sin((dec2 - dec1) / 2) ** 2 + math.cos(dec1) * math.cos(dec2) * math.sin((ra2 - ra1) / 2) ** 2
                length += math.degrees(2 * math.asin(min(1.0, math.sqrt(h))))
            previous = world
        self.assertAlmostEqual(float(outputVolume.GetAttribute("SlicerAstro.CDELT1")),
                               length / (len(samples) - 1), delta=1e-9)
        self.assertIn("3 points", info.text)
        self.assertIn("%d columns" % len(samples), info.text)
        self.assertIn("%.2f" % (length * 60.0), info.text)
        result = slicer.util.findChild(widget, "PVDiagramResult")
        self.assertTrue(result.isVisible())

        # a path drawn point by point: the view, not zoomed or panned by the
        # user, is fitted again to the longer PV diagram (all its columns)
        yellow = slicer.mrmlScene.GetNodeByID("vtkMRMLSliceNodeYellow")
        columns = outputVolume.GetImageData().GetDimensions()[0]
        self.assertAlmostEqual(yellow.GetFieldOfView()[0], columns, places=6)
        path.AddControlPoint(10, 0, 40)
        slicer.app.processEvents()
        longer = outputVolume.GetImageData().GetDimensions()[0]
        self.assertGreater(longer, columns)
        self.assertAlmostEqual(yellow.GetFieldOfView()[0], longer, places=6)
        path.RemoveNthControlPoint(3)
        slicer.app.processEvents()
        self.assertEqual(outputVolume.GetImageData().GetDimensions()[0], columns)

        # the view resized (e.g. the window): still filled by the PV diagram,
        # and followed; its picture shows the same field of view
        self.assertAlmostEqual(yellow.GetFieldOfView()[0], columns, places=6)
        view = slicer.app.layoutManager().sliceWidget("Yellow").sliceView()
        fitted, size = list(yellow.GetFieldOfView()), qt.QSize(view.size)
        view.resize(size.width() // 2, size.height())
        self.assertLess(yellow.GetDimensions()[0], size.width() * view.devicePixelRatioF() * 0.75)
        self.assertEqual(list(yellow.GetFieldOfView()), fitted)
        self.assertTrue(logic.IsPVDiagramViewAsFitted())
        view.resize(size)
        self.assertEqual(list(yellow.GetFieldOfView()), fitted)
        shown = []
        observer = yellow.AddObserver(vtk.vtkCommand.ModifiedEvent,
                                      lambda node, event: shown.append(list(node.GetFieldOfView())))
        figure = slicer.qSlicerAstroFigureMaker().renderView(view)
        yellow.RemoveObserver(observer)
        self.assertFalse(figure.isNull())
        self.assertTrue(shown)
        for fieldOfView in shown:
            self.assertAlmostEqual(fieldOfView[1] / fieldOfView[0], fitted[1] / fitted[0], delta=0.01)
        self.assertEqual(list(yellow.GetFieldOfView()), fitted)

        # the Yellow view shows it; moving a point updates it without fitting
        # the view again (the zoom of the user kept)
        yellowComposite = slicer.mrmlScene.GetNodeByID("vtkMRMLSliceCompositeNodeYellow")
        self.assertEqual(yellowComposite.GetBackgroundVolumeID(), outputVolume.GetID())
        yellow = slicer.mrmlScene.GetNodeByID("vtkMRMLSliceNodeYellow")
        self.assertEqual(yellow.GetOrientation(), "PVDiagram")
        greenSlice = slicer.mrmlScene.GetNodeByID("vtkMRMLSliceNodeGreen")
        self.assertEqual(greenSlice.GetOrientation(), "XY")
        fov = list(yellow.GetFieldOfView())
        yellow.SetFieldOfView(fov[0] * 0.5, fov[1] * 0.5, fov[2])
        zoomed = list(yellow.GetFieldOfView())
        historyBefore = [n for n in outputVolume.GetAttributeNames() if n.startswith("SlicerAstro._HISTORY")]
        path.SetNthControlPointPosition(2, 20, 0, 30)
        slicer.app.processEvents()
        self.assertEqual(list(yellow.GetFieldOfView()), zoomed)
        samples = resample(self.controlPointsIJ(path, momentMap))
        self.assertPV(cube, outputVolume, referencePV(cube, samples), "moved point")
        # the path in the header, replaced (not accumulated) at each update
        history = [n for n in outputVolume.GetAttributeNames() if n.startswith("SlicerAstro._HISTORY")]
        self.assertEqual(len(history), len(historyBefore))
        pvCards = [outputVolume.GetAttribute(n) for n in history
                   if outputVolume.GetAttribute(n).startswith("PV diagram")]
        self.assertEqual(len(pvCards), 4)

        self.delayDisplay("Width: mean of the spectra across the path")
        widthField = slicer.util.findChild(widget, "PVDiagramWidth")
        widthField.value = 5
        slicer.app.processEvents()
        self.assertEqual(parametersNode.GetWidth(), 5)
        self.assertPV(cube, outputVolume, referencePV(cube, samples, 5), "width 5")
        widget.setWidth(1)
        slicer.app.processEvents()

        self.delayDisplay("Spline path")
        shape = slicer.util.findChild(widget, "PVDiagramShape")
        shape.setCurrentIndex(1)
        slicer.app.processEvents()
        self.assertTrue(parametersNode.GetInterpolation())
        self.assertEqual(path.GetCurveType(), slicer.vtkCurveGenerator.CURVE_TYPE_CARDINAL_SPLINE)
        samples = resample(self.curveSamplesIJ(path, momentMap))
        self.assertPV(cube, outputVolume, referencePV(cube, samples), "spline path")

        self.delayDisplay("Path drawn on the map preview")
        widget.clearPath()
        slicer.app.processEvents()
        self.assertEqual(path.GetNumberOfControlPoints(), 0)
        preview = slicer.util.findChild(widget, "PVDiagramPreview")

        def click(position, button):
            for eventType in (qt.QEvent.MouseButtonPress, qt.QEvent.MouseButtonRelease):
                buttons = button if eventType == qt.QEvent.MouseButtonPress else qt.Qt.NoButton
                slicer.app.sendEvent(preview, qt.QMouseEvent(eventType, position, position, button, buttons,
                                                             qt.Qt.NoModifier))

        for i, j in ((10.0, 20.0), (60.0, 25.0)):
            position = preview.mapToWidget(i, j)
            click(position, qt.Qt.LeftButton)
        slicer.app.processEvents()
        self.assertEqual(path.GetNumberOfDefinedControlPoints(), 2)
        points = self.controlPointsIJ(path, momentMap)
        self.assertAlmostEqual(points[1][0], 60.0, delta=1.0)
        self.assertAlmostEqual(points[1][1], 25.0, delta=1.0)
        position = preview.mapToWidget(points[1][0], points[1][1])
        click(position, qt.Qt.RightButton)
        slicer.app.processEvents()
        self.assertEqual(path.GetNumberOfDefinedControlPoints(), 1)

        self.delayDisplay("Draw in views: place mode on the path")
        draw = slicer.util.findChild(widget, "PVDiagramDrawButton")
        draw.click()
        interaction = slicer.app.applicationLogic().GetInteractionNode()
        self.assertEqual(interaction.GetCurrentInteractionMode(), interaction.Place)
        self.assertEqual(slicer.app.applicationLogic().GetSelectionNode().GetActivePlaceNodeID(), path.GetID())
        interaction.SetCurrentInteractionMode(interaction.ViewTransform)
        self.assertFalse(draw.checked)

        # leaving the module hides the path
        mainWindow.moduleSelector().selectModule("AstroVolume")
        self.assertFalse(path.GetDisplayVisibility())
        self.delayDisplay("Test passed")

    def test_CubeMarkupsNotOnPVDiagram(self):
        """Markups in the space of the cubes (boxes, lines, source points) are
        not drawn in the slice views showing a PV diagram, whose plane is the
        position-velocity plane of the diagram; given back to these views when
        they no longer show a PV diagram. Views set by the owner of the
        markups are kept otherwise."""
        self.delayDisplay("Markups of the cube and PV diagram views")
        astroLogic = slicer.vtkSlicerAstroVolumeLogic
        scene = slicer.mrmlScene

        def volume(name, dataModel):
            node = scene.AddNewNodeByClass("vtkMRMLAstroVolumeNode", name)
            image = vtk.vtkImageData()
            image.SetDimensions(8, 6, 4 if dataModel == "DATA" else 1)
            image.AllocateScalars(vtk.VTK_FLOAT, 1)
            node.SetAndObserveImageData(image)
            node.SetAttribute("SlicerAstro.DATAMODEL", dataModel)
            return node

        cube = volume("cube", "DATA")
        pvDiagram = volume("cube_PV", "PVDIAGRAM")
        yellowID, redID = "vtkMRMLSliceNodeYellow", "vtkMRMLSliceNodeRed"
        yellow = scene.GetNodeByID(yellowID)
        yellowComposite = scene.GetNodeByID("vtkMRMLSliceCompositeNodeYellow")
        threeDID = slicer.util.getNodesByClass("vtkMRMLViewNode")[0].GetID()

        def showInYellow(node):
            yellowComposite.SetBackgroundVolumeID(node.GetID() if node else None)
            slicer.app.processEvents()

        roi = scene.AddNewNodeByClass("vtkMRMLMarkupsROINode", "box")
        roi.CreateDefaultDisplayNodes()
        astroLogic.SetCubeSpaceMarkups(roi)
        self.assertEqual(roi.GetAttribute(astroLogic.GetCubeSpaceMarkupsAttributeName()), "1")
        roiDisplay = roi.GetDisplayNode()
        points = scene.AddNewNodeByClass("vtkMRMLMarkupsFiducialNode", "user points")
        points.CreateDefaultDisplayNodes()
        pointsDisplay = points.GetDisplayNode()

        showInYellow(cube)
        self.assertFalse(astroLogic.IsPVDiagramView(yellow))
        self.assertTrue(roiDisplay.GetVisibleInAllViews())

        # shown in all the views: in all but the PV diagram view
        showInYellow(pvDiagram)
        self.assertTrue(astroLogic.IsPVDiagramView(yellow))
        self.assertFalse(roiDisplay.IsDisplayableInView(yellowID))
        for viewID in (redID, threeDID):
            self.assertTrue(roiDisplay.IsDisplayableInView(viewID), viewID)
        # markups not in the space of the cubes (e.g. placed by the user):
        # unchanged
        self.assertTrue(pointsDisplay.GetVisibleInAllViews())
        # a view added meanwhile shows the box too
        newView = scene.AddNewNodeByClass("vtkMRMLViewNode")
        self.assertTrue(roiDisplay.IsDisplayableInView(newView.GetID()))
        scene.RemoveNode(newView)
        # back in all the views (as the owner set them)
        showInYellow(cube)
        self.assertTrue(roiDisplay.GetVisibleInAllViews())
        self.assertEqual(roiDisplay.GetNumberOfViewNodeIDs(), 0)
        self.assertFalse([name for name in roiDisplay.GetAttributeNames() if "PVDiagramViews" in name])

        # views set by the owner: the PV diagram view removed, given back
        roiDisplay.SetViewNodeIDs([redID, yellowID])
        showInYellow(pvDiagram)
        self.assertEqual(list(roiDisplay.GetViewNodeIDs()), [redID])
        showInYellow(cube)
        self.assertEqual(sorted(roiDisplay.GetViewNodeIDs()), sorted([redID, yellowID]))

        # only the PV diagram view: shown nowhere (not in all the views)
        roiDisplay.SetViewNodeIDs([yellowID])
        showInYellow(pvDiagram)
        for viewID in (redID, yellowID, threeDID):
            self.assertFalse(roiDisplay.IsDisplayableInView(viewID), viewID)
        showInYellow(cube)
        self.assertEqual(list(roiDisplay.GetViewNodeIDs()), [yellowID])
        self.assertTrue(roiDisplay.GetShowInAllViewsByDefault())

        # markups of a map (a line, a path): not in the views containing the
        # spectral axis either, back when they are turned to the sky; the box
        # stays there
        roiDisplay.RemoveAllViewNodeIDs()
        line = scene.AddNewNodeByClass("vtkMRMLMarkupsLineNode", "line")
        line.CreateDefaultDisplayNodes()
        astroLogic.SetMapMarkups(line)
        lineDisplay = line.GetDisplayNode()
        yellowOrientation = yellow.GetOrientation()
        red = scene.GetNodeByID(redID)
        redOrientation = red.GetOrientation()
        red.SetOrientation("XY")
        for orientation, spectral in (("XZ", True), ("XY", False), ("ZY", True), ("XY", False)):
            yellow.SetOrientation(orientation)
            slicer.app.processEvents()
            self.assertEqual(lineDisplay.IsDisplayableInView(yellowID), not spectral, orientation)
            self.assertTrue(roiDisplay.IsDisplayableInView(yellowID), orientation)
            for viewID in (redID, threeDID):
                self.assertTrue(lineDisplay.IsDisplayableInView(viewID), (orientation, viewID))
        # on a PV diagram neither, whatever the orientation of the view
        showInYellow(pvDiagram)
        self.assertFalse(lineDisplay.IsDisplayableInView(yellowID))
        showInYellow(cube)
        self.assertTrue(lineDisplay.IsDisplayableInView(yellowID))
        scene.RemoveNode(line)
        yellow.SetOrientation(yellowOrientation)
        red.SetOrientation(redOrientation)

        # the owner changes the views meanwhile (all the views): its choice,
        # without the PV diagram view
        showInYellow(pvDiagram)
        roiDisplay.RemoveAllViewNodeIDs()
        slicer.app.processEvents()
        self.assertFalse(roiDisplay.IsDisplayableInView(yellowID))
        self.assertTrue(roiDisplay.IsDisplayableInView(redID))
        # the PV diagram removed from the scene: the view shows nothing
        scene.RemoveNode(pvDiagram)
        slicer.app.processEvents()
        self.assertTrue(roiDisplay.GetVisibleInAllViews())
        self.delayDisplay("Test passed")
