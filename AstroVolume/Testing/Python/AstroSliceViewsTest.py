import math
import os
import re
import time

import ctk
import numpy as np
import vtk

import slicer
from slicer.ScriptedLoadableModule import (
    ScriptedLoadableModule,
    ScriptedLoadableModuleLogic,
    ScriptedLoadableModuleTest,
    ScriptedLoadableModuleWidget,
)


class AstroSliceViewsTest(ScriptedLoadableModule):
    def __init__(self, parent):
        ScriptedLoadableModule.__init__(self, parent)
        self.parent.title = "Astro Slice Views Test"
        self.parent.categories = ["Testing.TestCases"]
        self.parent.dependencies = ["AstroVolume"]
        self.parent.contributors = ["Davide Punzo (Kapteyn Astronomical Institute)"]
        self.parent.helpText = """
Test of the SlicerAstro slice views: astronomical orientation presets, WCS
axes and beam displayable managers, beam button of the slice controller and
mouse interactions (scroll, zoom, pan).
"""
        self.parent.hidden = True


class AstroSliceViewsTestWidget(ScriptedLoadableModuleWidget):
    pass


class AstroSliceViewsTestLogic(ScriptedLoadableModuleLogic):
    pass


class AstroSliceViewsTestTest(ScriptedLoadableModuleTest):
    def setUp(self):
        slicer.mrmlScene.Clear(0)

    def runTest(self):
        self.setUp()
        self.test_AstroSliceViews()
        self.setUp()
        self.test_WCSAxes()
        self.setUp()
        self.test_MouseMoveCompression()
        self.setUp()
        self.test_LineMeasurements()
        self.setUp()
        self.test_Beam3D()
        self.setUp()
        self.test_SkyAxes()
        self.setUp()
        self.test_Axes3DButton()
        self.setUp()
        self.test_RotatedSkyAxes()

    def sliceWidgets(self):
        layoutManager = slicer.app.layoutManager()
        return {name: layoutManager.sliceWidget(name) for name in layoutManager.sliceViewNames()}

    def test_AstroSliceViews(self):
        import AstroSampleData

        volumeNode = AstroSampleData.AstroSampleDataLogic().downloadSample("WEIN069")
        self.assertIsNotNone(volumeNode)
        slicer.util.mainWindow().moduleSelector().selectModule("AstroVolume")
        slicer.app.layoutManager().setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutFourUpView)
        slicer.app.processEvents()

        widgets = self.sliceWidgets()
        expectedOrientations = {"Red": "XY", "Yellow": "XZ", "Green": "ZY"}
        for name, widget in widgets.items():
            sliceNode = widget.mrmlSliceNode()

            # Only the SlicerAstro slice widgets, with astronomical presets.
            # Their class name is the one of Slicer: the Python effects of the
            # Segment Editor ignore the views with another name
            self.assertEqual(widget.sliceController().className(), "qMRMLSliceAstroControllerWidget", name)
            self.assertEqual(widget.className(), "qMRMLSliceWidget", name)
            presets = vtk.vtkStringArray()
            sliceNode.GetSliceOrientationPresetNames(presets)
            names = {presets.GetValue(i) for i in range(presets.GetNumberOfValues())}
            self.assertTrue({"XY", "XZ", "ZY"} <= names, name)
            self.assertFalse(names & {"Axial", "Sagittal", "Coronal"}, name)
            self.assertEqual(sliceNode.GetOrientation(), expectedOrientations[name], name)

            # WCS axes and beam displayable managers; the Slicer ruler is replaced
            view = widget.sliceView()
            self.assertIsNotNone(view.displayableManagerByClassName("vtkMRMLAstroTwoDAxesDisplayableManager"), name)
            self.assertIsNotNone(view.displayableManagerByClassName("vtkMRMLAstroBeamDisplayableManager"), name)
            self.assertIsNone(view.displayableManagerByClassName("vtkMRMLRulerDisplayableManager"), name)
            self.assertNotEqual(sliceNode.GetRulerType(), slicer.vtkMRMLAbstractViewNode.RulerTypeNone, name)

        # The Slicer application logic uses the slice logics of the views
        appLogic = slicer.app.applicationLogic()
        for name, widget in widgets.items():
            self.assertEqual(appLogic.GetSliceLogic(widget.mrmlSliceNode()), widget.sliceLogic(), name)

        # Beam button: enabled only in the XY views showing data with a beam
        def beamButton(name):
            return slicer.util.findChild(widgets[name], "BeamButton")

        self.assertFalse(beamButton("Red").enabled)  # WEIN069 has no beam (BMAJ = -1)
        # a beam entered by the user (Info section): the button enabled (the
        # volume observed, the view not changed)
        self.assertTrue(slicer.vtkSlicerAstroVolumeLogic.SetBeam(volumeNode, [0.012, 0.006, 30.]))
        slicer.app.processEvents()
        self.assertTrue(beamButton("Red").enabled)
        self.assertFalse(beamButton("Yellow").enabled)  # not the sky plane
        # in the bar of the controller (not in its "more" options): shown in
        # the sky plane, hidden in the position-velocity views
        self.assertFalse(beamButton("Red").isHidden())
        self.assertTrue(beamButton("Yellow").isHidden())
        moreButton = slicer.util.findChild(widgets["Red"], "MoreButton")
        self.assertFalse(moreButton.checked)
        self.assertTrue(beamButton("Red").isVisibleTo(widgets["Red"]))

        # Mouse interactions: scroll (slice offset), right drag (zoom), middle drag (pan)
        for name in ("Red", "Yellow"):
            widget = widgets[name]
            view = widget.sliceView()
            sliceNode = widget.mrmlSliceNode()
            interactor = view.interactor()
            # the view laid out and rendered (with other tests running on the
            # same display the layout can be late): events at its centre
            self.waitForView(view)
            x, y = view.width // 2, view.height // 2

            offset = sliceNode.GetSliceOffset()
            for _ in range(20):
                interactor.SetEventInformation(x, y, 0, 0, chr(0), 0, None)
                interactor.MouseMoveEvent()
                interactor.MouseWheelForwardEvent()
                slicer.app.processEvents()
                if abs(sliceNode.GetSliceOffset() - offset) > 1e-7:
                    break
                self.waitForView(view)
            self.assertNotAlmostEqual(sliceNode.GetSliceOffset(), offset, msg=name + ": scroll")

            fieldOfView = np.array(sliceNode.GetFieldOfView())
            interactor.SetEventInformation(x, y, 0, 0, chr(0), 0, None)
            interactor.RightButtonPressEvent()
            interactor.SetEventInformation(x, y + 40, 0, 0, chr(0), 0, None)
            interactor.MouseMoveEvent()
            interactor.RightButtonReleaseEvent()
            slicer.app.processEvents()
            self.assertFalse(np.allclose(sliceNode.GetFieldOfView(), fieldOfView), name + ": zoom")

            origin = np.array(sliceNode.GetXYZOrigin())
            interactor.SetEventInformation(x, y, 0, 0, chr(0), 0, None)
            interactor.MiddleButtonPressEvent()
            interactor.SetEventInformation(x + 30, y + 20, 0, 0, chr(0), 0, None)
            interactor.MouseMoveEvent()
            interactor.MiddleButtonReleaseEvent()
            slicer.app.processEvents()
            self.assertFalse(np.allclose(sliceNode.GetXYZOrigin(), origin), name + ": pan")

        # Layout changes keep the astronomical orientations and the interactions
        slicer.app.layoutManager().setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutFourOverFourView)
        slicer.app.processEvents()
        for name, widget in self.sliceWidgets().items():
            self.assertIn(widget.mrmlSliceNode().GetOrientation(), ("XY", "XZ", "ZY"), name)
            self.assertEqual(appLogic.GetSliceLogic(widget.mrmlSliceNode()), widget.sliceLogic(), name)

        self.delayDisplay("Test passed")

    def waitForView(self, view, timeout=10.0):
        """Wait until a slice view has a size and has been rendered."""
        import time

        end = time.time() + timeout
        while (view.width < 10 or view.height < 10) and time.time() < end:
            slicer.app.processEvents()
            time.sleep(0.05)
        self.assertGreater(view.width, 10)
        view.forceRender()
        slicer.app.processEvents()

    #
    # WCS axes
    #

    def writeRotatedCube(self):
        """Synthetic cube: TAN projection at declination +60 degrees, rotated by
        30 degrees (CROTA2), radio velocity axis."""
        from AstroFITSIOTest import beamCards, celestialWCS, radioVelocityWCS, writeFITS

        shape = (8, 120, 160)
        y, x = np.mgrid[0:shape[1], 0:shape[2]]
        plane = 0.05 * np.exp(-(((x - 80.) / 20.) ** 2 + ((y - 60.) / 15.) ** 2))
        data = np.repeat(plane[np.newaxis], shape[0], axis=0).astype(np.float32)
        wcs = celestialWCS(projection="TAN", crval=(150.0, 60.0), crpix=(80.5, 60.5),
                           cdelt=(-0.000833333, 0.000833333))
        wcs += [("CROTA2", 30.0)] + radioVelocityWCS() + beamCards() + [("OBJECT", "ROTATED")]
        path = os.path.join(slicer.app.temporaryPath, "AstroSliceViewsTestRotated.fits")
        writeFITS(path, data, -32, wcs)
        return path

    def waitForRenders(self, view, seconds=0.5):
        """Process the events (the views render when they are scheduled to);
        return the number of renders."""
        renders = [0]
        renderWindow = view.renderWindow()
        tag = renderWindow.AddObserver(vtk.vtkCommand.EndEvent, lambda caller, event: renders.__setitem__(0, renders[0] + 1))
        start = time.time()
        while time.time() - start < seconds:
            slicer.app.processEvents()
            time.sleep(0.005)
        renderWindow.RemoveObserver(tag)
        return renders[0]

    # the axis lines: pixels from the bottom and from the left side of the view
    AXIS = 5.

    def assertAxisLines(self, view, message):
        """The two axis lines from their corner to the ends of the view, all
        the ticks start on them; an outline under lines and ticks."""
        ticks, _ = self.axesActors(view)
        width, height = view.mrmlSliceNode().GetDimensions()[:2]
        points = [ticks.GetPoint(i)[:2] for i in range(ticks.GetNumberOfPoints())]
        segments = list(zip(points[0::2], points[1::2]))
        corner = (self.AXIS, self.AXIS)
        self.assertIn((corner, (float(width), self.AXIS)), segments, f"{message}: horizontal axis")
        self.assertIn((corner, (self.AXIS, float(height))), segments, f"{message}: vertical axis")
        for start, _ in segments:
            self.assertIn(self.AXIS, start, message)
            self.assertGreaterEqual(min(start), self.AXIS, message)
        renderer = view.displayableManagerByClassName("vtkMRMLAstroTwoDAxesDisplayableManager").vtkMarkerRenderer()
        actors = renderer.GetActors2D()
        lines = [actors.GetItemAsObject(i) for i in range(actors.GetNumberOfItems())]
        lines = [actor for actor in lines if not actor.IsA("vtkTextActor")]
        self.assertEqual(len(lines), 2, message)
        self.assertGreater(lines[0].GetProperty().GetLineWidth(), lines[1].GetProperty().GetLineWidth())

    def axesActors(self, view):
        """Polydata of the ticks and visible labels of the WCS axes."""
        displayableManager = view.displayableManagerByClassName("vtkMRMLAstroTwoDAxesDisplayableManager")
        renderer = displayableManager.vtkMarkerRenderer()
        ticks = None
        labels = []
        actors = renderer.GetActors2D()
        actors.InitTraversal()
        for _ in range(actors.GetNumberOfItems()):
            actor = actors.GetNextActor2D()
            if actor.IsA("vtkTextActor"):
                if actor.GetVisibility():
                    labels.append((actor.GetInput(), actor.GetPosition()))
            elif actor.GetMapper() and actor.GetMapper().GetInput():
                ticks = actor.GetMapper().GetInput()
        return ticks, labels

    def majorTicks(self, view):
        """Positions of the major ticks along the bottom (x) and left (y)
        sides: segments perpendicular to the side, 6 to 20 pixels long."""
        ticks, _ = self.axesActors(view)
        self.assertIsNotNone(ticks)
        points = [ticks.GetPoint(i) for i in range(ticks.GetNumberOfPoints())]
        bottom, left = [], []
        for start, end in zip(points[0::2], points[1::2]):
            if start[0] == end[0] and 6 < abs(end[1] - start[1]) < 20 and start[1] < 20:
                bottom.append(start[0])
            elif start[1] == end[1] and 6 < abs(end[0] - start[0]) < 20 and start[0] < 20:
                left.append(start[1])
        return sorted(bottom), sorted(left)

    def assertLabelsOnTicks(self, view, bottom, left, message):
        """The rendered labels are centred on a major tick: horizontally for
        the bottom axis, vertically for the left axis (within 2 pixels)."""
        displayableManager = view.displayableManagerByClassName("vtkMRMLAstroTwoDAxesDisplayableManager")
        renderer = displayableManager.vtkMarkerRenderer()
        actors = renderer.GetActors2D()
        actors.InitTraversal()
        for _ in range(actors.GetNumberOfItems()):
            actor = actors.GetNextActor2D()
            if not actor.IsA("vtkTextActor") or not actor.GetVisibility():
                continue
            # bounding box of the rendered text, relative to the anchor (position)
            box = [0., 0., 0., 0.]
            actor.GetBoundingBox(renderer, box)
            x, y = actor.GetPosition()
            if y <= 20.:
                centre, ticks = x + 0.5 * (box[0] + box[1]), bottom
            else:
                centre, ticks = y + 0.5 * (box[2] + box[3]), left
            self.assertTrue(ticks, f"{message}: label {actor.GetInput()} without ticks")
            distance = min(abs(centre - tick) for tick in ticks)
            self.assertLess(distance, 2., f"{message}: label {actor.GetInput()} {distance:.1f} px from its tick")

    def worldAt(self, sliceNode, volumeNode, x, y):
        """WCS coordinates of the point (x, y) of the slice view."""
        ras = sliceNode.GetXYToRAS().MultiplyPoint([x, y, 0., 1.])
        rasToIJK = vtk.vtkMatrix4x4()
        volumeNode.GetRASToIJKMatrix(rasToIJK)
        ijk = rasToIJK.MultiplyPoint(ras)[:3]
        world = [0., 0., 0.]
        self.assertTrue(volumeNode.GetAstroVolumeDisplayNode().GetReferenceSpace(ijk, world))
        return world

    def assertTicksOnWCS(self, view, volumeNode, horizontalAxis, verticalAxis, message):
        """The major ticks are where the sides of the view cross multiples of
        the tick step (within half a pixel), and they have labels."""
        sliceNode = view.mrmlSliceNode()
        bottom, left = self.majorTicks(view)
        _, labels = self.axesActors(view)
        self.assertGreaterEqual(len(labels), 2, message)
        self.assertAxisLines(view, message)
        self.assertLabelsOnTicks(view, bottom, left, message)
        for side, positions, axis in (("bottom", bottom, horizontalAxis), ("left", left, verticalAxis)):
            self.assertGreaterEqual(len(positions), 2, f"{message}: {side} ticks")
            def value(position):
                world = self.worldAt(sliceNode, volumeNode, position, self.AXIS) if side == "bottom" \
                    else self.worldAt(sliceNode, volumeNode, self.AXIS, position)
                return world[axis]
            values = np.array([value(position) for position in positions])
            if axis == 0:
                values = np.degrees(np.unwrap(np.radians(values)))
            step = np.median(np.abs(np.diff(values)))
            self.assertGreater(step, 0., f"{message}: {side} step")
            for position, tickValue in zip(positions, values):
                valuePerPixel = abs(value(position + 1.) - value(position))
                residual = (tickValue / step - round(tickValue / step)) * step
                self.assertLess(abs(residual) / valuePerPixel, 0.5,
                                f"{message}: {side} tick at {position:.1f} px, value {tickValue}, step {step}")
        return bottom, left

    def test_LineMeasurements(self):
        """Markups measure with the WCS of the active volume (not millimetres or
        angles in the slice plane): lines the separation and the velocity
        difference, curves the length on the sky, closed curves the solid
        angle, angles the angle on the sky; also after saving and loading the
        scene."""
        import math
        volumeNode = slicer.util.loadVolume(self.writeRotatedCube())
        selectionNode = slicer.app.applicationLogic().GetSelectionNode()
        selectionNode.SetActiveVolumeID(volumeNode.GetID())
        display = volumeNode.GetAstroVolumeDisplayNode()
        ijkToRAS = vtk.vtkMatrix4x4()
        volumeNode.GetIJKToRASMatrix(ijkToRAS)

        def ras(ijk):
            return ijkToRAS.MultiplyPoint(list(ijk) + [1.])[:3]

        def world(ijk):
            w = [0., 0., 0.]
            self.assertTrue(display.GetReferenceSpace([float(v) for v in ijk], w))
            return w

        def separation(w1, w2):
            l1, b1, l2, b2 = (math.radians(v) for v in (w1[0], w1[1], w2[0], w2[1]))
            c = math.sin(b1) * math.sin(b2) + math.cos(b1) * math.cos(b2) * math.cos(l2 - l1)
            return math.degrees(math.acos(min(1., c)))

        start, end = (20., 30., 1.), (130., 95., 6.)
        line = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLMarkupsLineNode", "L")
        line.AddControlPointWorld(vtk.vtkVector3d(*ras(start)))
        line.AddControlPointWorld(vtk.vtkVector3d(*ras(end)))
        slicer.app.processEvents()

        measurement = line.GetMeasurement("separation")
        self.assertIsNotNone(measurement)
        self.assertTrue(measurement.IsA("vtkMRMLAstroMeasurement"))
        expected = separation(world(start), world(end))
        self.assertAlmostEqual(measurement.GetValue(), expected, delta=1.e-9)
        self.assertEqual(measurement.GetUnits(), "'")  # 0.1 deg: arcmin
        velocity = line.GetMeasurement("velocity difference")
        self.assertTrue(velocity.GetValueDefined())
        self.assertAlmostEqual(velocity.GetValue(), world(end)[2] - world(start)[2], delta=1.e-6)
        self.assertIn("km/s", velocity.GetUnits())
        self.assertFalse(line.GetMeasurement("length").GetEnabled())
        self.assertIn("separation", line.GetPropertiesLabelText())

        # a line in one channel (sky plane): no velocity difference
        line.SetNthControlPointPositionWorld(1, ras((130., 95., 1.)))
        self.assertFalse(line.GetMeasurement("velocity difference").GetValueDefined())
        self.assertAlmostEqual(line.GetMeasurement("separation").GetValue(),
                               separation(world(start), world((130., 95., 1.))), delta=1.e-9)

        # open curve: length on the sky along the curve (2 points: the
        # separation), velocity range of its points
        curve = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLMarkupsCurveNode", "C")
        curve.AddControlPointWorld(vtk.vtkVector3d(*ras(start)))
        curve.AddControlPointWorld(vtk.vtkVector3d(*ras(end)))
        self.assertAlmostEqual(curve.GetMeasurement("sky length").GetValue() / separation(world(start), world(end)), 1.,
                               delta=1.e-6)
        self.assertAlmostEqual(curve.GetMeasurement("separation").GetValue(), separation(world(start), world(end)),
                               delta=1.e-9)
        self.assertAlmostEqual(curve.GetMeasurement("velocity difference").GetValue(),
                               abs(world(end)[2] - world(start)[2]), delta=1.e-6)
        self.assertFalse(curve.GetMeasurement("length").GetEnabled())

        # more points: the separation of the two farthest apart and the range
        # of the velocities, whatever their order along the curve (not the
        # first and last points)
        points = [(60., 60., 3.), (20., 30., 1.), (90., 70., 4.), (130., 95., 6.), (70., 50., 2.)]
        path = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLMarkupsCurveNode", "P")
        for point in points:
            path.AddControlPointWorld(vtk.vtkVector3d(*ras(point)))
        farthest = max(separation(world(a), world(b)) for a in points for b in points)
        self.assertAlmostEqual(path.GetMeasurement("separation").GetValue(), farthest, delta=1.e-9)
        self.assertGreater(farthest, separation(world(points[0]), world(points[-1])))
        velocities = [world(point)[2] for point in points]
        self.assertAlmostEqual(path.GetMeasurement("velocity difference").GetValue(),
                               max(velocities) - min(velocities), delta=1.e-6)
        # a point moved: updated
        path.SetNthControlPointPositionWorld(3, ras((100., 80., 5.)))
        points[3] = (100., 80., 5.)
        velocities = [world(point)[2] for point in points]
        self.assertAlmostEqual(path.GetMeasurement("separation").GetValue(),
                               max(separation(world(a), world(b)) for a in points for b in points), delta=1.e-9)
        self.assertAlmostEqual(path.GetMeasurement("velocity difference").GetValue(),
                               max(velocities) - min(velocities), delta=1.e-6)
        # all the points in one channel: no velocity difference
        for index, point in enumerate(points):
            path.SetNthControlPointPositionWorld(index, ras((point[0], point[1], 2.)))
        self.assertFalse(path.GetMeasurement("velocity difference").GetValueDefined())
        slicer.mrmlScene.RemoveNode(path)

        # closed curve (square of 40 pixels in one channel): perimeter and solid angle
        pixel = 0.000833333
        closed = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLMarkupsClosedCurveNode", "CC")
        closed.SetCurveTypeToLinear()
        for corner in ((60., 40., 2.), (100., 40., 2.), (100., 80., 2.), (60., 80., 2.)):
            closed.AddControlPointWorld(vtk.vtkVector3d(*ras(corner)))
        self.assertAlmostEqual(closed.GetMeasurement("sky length").GetValue() / (4. * 40. * pixel), 1., delta=2.e-3)
        area = closed.GetMeasurement("sky area")
        self.assertAlmostEqual(area.GetValue() / (40. * pixel) ** 2, 1., delta=2.e-3)
        self.assertIn("arcmin", area.GetUnits())
        self.assertFalse(closed.GetMeasurement("area").GetEnabled())

        # angle: right angle in pixels on the sky (conformal projection near the
        # centre); points in different channels: not defined
        angle = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLMarkupsAngleNode", "A")
        for point in ((100., 60., 3.), (80., 60., 3.), (80., 85., 3.)):
            angle.AddControlPointWorld(vtk.vtkVector3d(*ras(point)))
        self.assertAlmostEqual(angle.GetMeasurement("sky angle").GetValue(), 90., delta=0.05)
        self.assertFalse(angle.GetMeasurement("angle").GetEnabled())
        angle.SetNthControlPointPositionWorld(2, ras((80., 85., 6.)))
        self.assertFalse(angle.GetMeasurement("sky angle").GetValueDefined())

        # saved and loaded: computed again with the WCS
        scenePath = os.path.join(slicer.app.temporaryPath, "AstroSliceViewsTestMeasurements.mrb")
        if os.path.exists(scenePath):
            os.remove(scenePath)
        self.assertTrue(slicer.util.saveScene(scenePath))
        slicer.mrmlScene.Clear(0)
        slicer.util.loadScene(scenePath)
        os.remove(scenePath)
        line = slicer.util.getNode("L")
        selectionNode.SetActiveVolumeID(slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLAstroVolumeNode").GetID())
        slicer.app.processEvents()
        measurement = line.GetMeasurement("separation")
        self.assertTrue(measurement.IsA("vtkMRMLAstroMeasurement"))
        self.assertAlmostEqual(measurement.GetValue(), separation(world(start), world((130., 95., 1.))), delta=1.e-9)

    def test_CubeNotRead(self):
        """The views are updated also while a scene is loaded, with cubes whose
        file is not read yet: no image and no world coordinates."""
        layoutManager = slicer.app.layoutManager()
        layoutManager.setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutFourUpView)
        slicer.app.processEvents()
        volumeNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLAstroVolumeNode", "NotRead")
        volumeNode.SetAttribute("SlicerAstro.NAXIS", "3")
        displayNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLAstroVolumeDisplayNode")
        displayNode.SetAttribute("SlicerAstro.NAXIS", "3")
        volumeNode.SetAndObserveDisplayNodeID(displayNode.GetID())
        self.assertIsNone(volumeNode.GetImageData())
        self.assertEqual(displayNode.GetSpace(), "WCS")
        for name in ("Red", "Yellow", "Green"):
            sliceLogic = layoutManager.sliceWidget(name).sliceLogic()
            sliceNode = sliceLogic.GetSliceNode()
            sliceNode.SetRulerType(slicer.vtkMRMLAbstractViewNode.RulerTypeThin)
            sliceLogic.GetSliceCompositeNode().SetBackgroundVolumeID(volumeNode.GetID())
            width, height = sliceNode.GetDimensions()[:2]
            sliceLogic.ResizeSliceNode(width + 20, height + 10)
            slicer.app.processEvents()
            sliceLogic.ResizeSliceNode(width, height)
            layoutManager.sliceWidget(name).sliceView().forceRender()
        self.assertEqual(displayNode.GetSpace(), "WCS")
        self.assertIsNone(volumeNode.GetImageData())
        self.delayDisplay("Test passed")

    def test_MouseMoveCompression(self):
        """Mouse moves of the slice views: hover moves dropped (duplicates of the
        mouse moves), moves compressed (by default on Wayland): a drag of queued
        moves pans once, to the same position as without compression."""
        import qt

        volumeNode = slicer.util.loadVolume(self.writeRotatedCube())
        layoutManager = slicer.app.layoutManager()
        layoutManager.setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutOneUpRedSliceView)
        widget = layoutManager.sliceWidget("Red")
        view = widget.sliceView()
        sliceNode = widget.mrmlSliceNode()
        widget.sliceLogic().GetSliceCompositeNode().SetBackgroundVolumeID(volumeNode.GetID())
        sliceNode.SetOrientation("XY")
        self.waitForRenders(view)
        target = [child for child in view.children() if child.inherits("QVTKOpenGLNativeWidget")][0]
        module = slicer.modules.astrovolume
        enabled = module.mouseMoveCompression()

        def post(kind, x, y, button, buttons):
            event = qt.QMouseEvent(kind, qt.QPointF(x, y), qt.QPointF(target.mapToGlobal(qt.QPoint(int(x), int(y)))),
                                   button, buttons, qt.Qt.NoModifier)
            qt.QCoreApplication.postEvent(target, event)

        def drag(moves=50):
            widget.sliceLogic().FitSliceToAll()
            slicer.app.processEvents()
            x, y = view.width / 2, view.height / 2
            post(qt.QEvent.MouseButtonPress, x, y, qt.Qt.MiddleButton, qt.Qt.MiddleButton)
            for step in range(1, moves + 1):
                post(qt.QEvent.MouseMove, x + step, y + 0.5 * step, qt.Qt.NoButton, qt.Qt.MiddleButton)
            post(qt.QEvent.MouseButtonRelease, x + moves, y + 0.5 * moves, qt.Qt.MiddleButton, qt.Qt.NoButton)
            for _ in range(5):
                slicer.app.processEvents()
            return [round(v, 6) for v in sliceNode.GetXYZOrigin()]

        try:
            module.setMouseMoveCompression(False)
            droppedBefore = module.droppedHoverMoves()
            uncompressed = drag()
            # Qt sends a hover move with every mouse move: dropped (VTK turns both
            # into a mouse move of the interactor)
            self.assertGreaterEqual(module.droppedHoverMoves() - droppedBefore, 50)
            self.assertNotEqual(uncompressed, [0., 0., 0.], "the drag pans")
            module.setMouseMoveCompression(True)
            self.assertTrue(module.mouseMoveCompression())
            compressedBefore = module.compressedMouseMoves()
            compressed = drag()
            self.assertEqual(module.compressedMouseMoves() - compressedBefore, 49)
            self.assertEqual(compressed, uncompressed)
        finally:
            module.setMouseMoveCompression(enabled)

    def test_WCSAxes(self):
        """WCS axes of a rotated cube: ticks where the sides of the view cross
        the coordinate values, updated by panning, zooming and changing the
        orientation, once per render."""
        volumeNode = slicer.util.loadVolume(self.writeRotatedCube())
        self.assertTrue(volumeNode.IsA("vtkMRMLAstroVolumeNode"))
        layoutManager = slicer.app.layoutManager()
        layoutManager.setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutOneUpRedSliceView)
        widget = layoutManager.sliceWidget("Red")
        view = widget.sliceView()
        sliceNode = widget.mrmlSliceNode()
        widget.sliceLogic().GetSliceCompositeNode().SetBackgroundVolumeID(volumeNode.GetID())
        sliceNode.SetOrientation("XY")
        sliceNode.SetRulerType(slicer.vtkMRMLAbstractViewNode.RulerTypeThin)
        widget.sliceLogic().FitSliceToAll()
        self.waitForRenders(view)

        # sky plane: right ascension (bottom), declination (left)
        bottom, left = self.assertTicksOnWCS(view, volumeNode, 0, 1, "XY")

        # Pan (middle drag): the view is rendered again and the ticks move with the image
        interactor = view.interactor()
        x, y = view.width // 2, view.height // 2
        interactor.SetEventInformation(x, y, 0, 0, chr(0), 0, None)
        interactor.MiddleButtonPressEvent()
        interactor.SetEventInformation(x + 40, y + 25, 0, 0, chr(0), 0, None)
        interactor.MouseMoveEvent()
        interactor.MiddleButtonReleaseEvent()
        self.assertGreaterEqual(self.waitForRenders(view), 1, "pan: render")
        pannedBottom, pannedLeft = self.assertTicksOnWCS(view, volumeNode, 0, 1, "XY panned")
        self.assertNotEqual(pannedBottom, bottom, "pan: bottom ticks updated")
        self.assertNotEqual(pannedLeft, left, "pan: left ticks updated")

        # Zoom (right drag): tick spacing (pixels) or step changes, ticks still exact
        fieldOfView = sliceNode.GetFieldOfView()[0]
        interactor.SetEventInformation(x, y, 0, 0, chr(0), 0, None)
        interactor.RightButtonPressEvent()
        interactor.SetEventInformation(x, y + 80, 0, 0, chr(0), 0, None)
        interactor.MouseMoveEvent()
        interactor.RightButtonReleaseEvent()
        self.assertGreaterEqual(self.waitForRenders(view), 1, "zoom: render")
        self.assertNotAlmostEqual(sliceNode.GetFieldOfView()[0], fieldOfView, msg="zoom")
        zoomedBottom, zoomedLeft = self.assertTicksOnWCS(view, volumeNode, 0, 1, "XY zoomed")
        self.assertNotEqual(zoomedBottom, pannedBottom, "zoom: bottom ticks updated")

        # Orientation: right ascension and velocity, velocity and declination
        for orientation, horizontalAxis, verticalAxis in (("XZ", 0, 2), ("ZY", 2, 1), ("XY", 0, 1)):
            sliceNode.SetOrientation(orientation)
            widget.sliceLogic().FitSliceToAll()
            self.assertGreaterEqual(self.waitForRenders(view), 1, orientation + ": render")
            self.assertTicksOnWCS(view, volumeNode, horizontalAxis, verticalAxis, orientation)

        # PV slice (reformatted, containing the spectral axis): angular offset
        # along the slice (bottom) and velocity (left), labels on their ticks
        sliceNode.SetOrientation("XZ")
        transform = vtk.vtkTransform()
        transform.SetMatrix(sliceNode.GetSliceToRAS())
        transform.RotateY(30.)
        sliceNode.GetSliceToRAS().DeepCopy(transform.GetMatrix())
        sliceNode.UpdateMatrices()
        widget.sliceLogic().FitSliceToAll()
        self.assertGreaterEqual(self.waitForRenders(view), 1, "PV: render")
        self.assertEqual(sliceNode.GetOrientation(), "Reformat")
        pvBottom, pvLeft = self.majorTicks(view)
        self.assertGreaterEqual(len(pvBottom), 2, "PV: offset ticks")
        self.assertGreaterEqual(len(pvLeft), 2, "PV: velocity ticks")
        self.assertLabelsOnTicks(view, pvBottom, pvLeft, "PV")
        self.assertAxisLines(view, "PV")
        sliceNode.SetOrientation("XY")
        widget.sliceLogic().FitSliceToAll()
        self.waitForRenders(view)

        # The axes are updated once per render, not for every modification of
        # the slice node (e.g. every mouse move while panning)
        # (the view does not render meanwhile: under load, CTK renders at once
        # when enough time passed since the last render)
        ticks, _ = self.axesActors(view)
        ticksTime = ticks.GetMTime()
        view.renderEnabled = False
        for step in range(5):
            sliceNode.SetXYZOrigin(step * 3., 0., 0.)
        self.assertEqual(ticks.GetMTime(), ticksTime, "no update without render")
        view.renderEnabled = True
        view.forceRender()
        self.assertGreater(ticks.GetMTime(), ticksTime, "update at render")
        self.assertTicksOnWCS(view, volumeNode, 0, 1, "XY after render")

        # Beam: an ellipse on the sky with full axes BMAJ and BMIN (FWHM) and the
        # major axis at BPA from north through east (cube rotated by 30 degrees)
        sliceNode.SetAttribute("SlicerAstro.Beam", "on")
        sliceNode.Modified()
        self.waitForRenders(view)
        self.assertBeam(view, volumeNode, "beam")
        sliceNode.SetXYZOrigin(20., -10., 0.)
        self.waitForRenders(view)
        self.assertBeam(view, volumeNode, "beam after pan")
        # in the bottom-left corner of the visible data, inside the labels of
        # the 2D axes, also when zoomed in (the corner of the data out of the
        # view)
        self.assertBeamInCorner(view, "beam after pan")
        fieldOfView = sliceNode.GetFieldOfView()
        sliceNode.SetFieldOfView(fieldOfView[0] / 4., fieldOfView[1] / 4., fieldOfView[2])
        self.waitForRenders(view)
        self.assertBeam(view, volumeNode, "beam zoomed in")
        self.assertBeamInCorner(view, "beam zoomed in")
        sliceNode.SetFieldOfView(*fieldOfView)
        self.waitForRenders(view)

        # one render per pan step (updating the axes does not render the view
        # again, which would be two renders per step); on a slow computer a
        # render can fall in the next step: at most one more in all
        self.waitForRenders(view)
        steps = 3
        renders = 0
        for step in range(steps):
            sliceNode.SetXYZOrigin(step * 5., 2., 0.)
            stepRenders = self.waitForRenders(view, 0.3)
            self.assertGreaterEqual(stepRenders, 1, f"renders of pan step {step}")
            renders += stepRenders
        self.assertLessEqual(renders, steps + 1, "renders of the pan steps")

        self.delayDisplay("Test passed")

    def test_Beam3D(self):
        """3D resolution element: an ellipsoid with the beam (FWHM) on the sky
        and the spectral FWHM along the spectral axis, in the corner of the
        first pixel and channel of the cube rendered in the view; shown with
        the button of the 3D view controller."""
        volumeNode = slicer.util.loadVolume(self.writeRotatedCube())
        dimensions = volumeNode.GetImageData().GetDimensions()
        layoutManager = slicer.app.layoutManager()
        layoutManager.setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutOneUp3DView)
        slicer.app.processEvents()
        # the 3D view of the layout (after a scene clear, widgets of former
        # view nodes can remain, hidden)
        widget = next(layoutManager.threeDWidget(index) for index in range(layoutManager.threeDViewCount)
                      if layoutManager.threeDWidget(index).isVisible())
        viewNode = widget.mrmlViewNode()
        view = widget.threeDView()
        self.waitForView(view)
        logic = slicer.modules.volumerendering.logic()
        displayNode = logic.GetFirstVolumeRenderingDisplayNode(volumeNode) or \
            logic.CreateDefaultVolumeRenderingNodes(volumeNode)
        displayNode.SetVisibility(True)
        self.assertEqual(slicer.vtkMRMLAstroVolumeNode.GetBeam3DUnavailableReason(viewNode), "")

        # the toggle in the bar of the 3D view controller: enabled while a
        # cube with a beam is rendered in the view
        button = slicer.util.findChild(widget.threeDController(), "Beam3DButton")
        self.assertTrue(button.enabled)
        self.assertFalse(button.checked)
        beam = [float(volumeNode.GetAttribute(f"SlicerAstro.{key}")) for key in ("BMAJ", "BMIN", "BPA")]
        volumeNode.SetAttribute("SlicerAstro.BMAJ", "UNDEFINED")
        slicer.app.processEvents()
        self.assertFalse(button.enabled)
        self.assertIn("BMAJ", button.toolTip)
        # a beam entered by the user (Info section)
        self.assertTrue(slicer.vtkSlicerAstroVolumeLogic.SetBeam(volumeNode, beam))
        slicer.app.processEvents()
        self.assertTrue(button.enabled)
        button.click()
        self.assertEqual(viewNode.GetAttribute("SlicerAstro.Beam3D"), "on")
        displayableManager = view.displayableManagerByClassName("vtkMRMLAstroBeam3DDisplayableManager")

        def ellipsoidIJK():
            # rendered (the ellipsoid is updated before a render) until it is
            # there: the first renders of a new layout can be skipped
            import time
            end = time.time() + 5.
            while True:
                view.forceRender()
                slicer.app.processEvents()
                if displayableManager.GetEllipsoidActor().GetVisibility() or time.time() > end:
                    break
                time.sleep(0.05)
            data = displayableManager.GetEllipsoidPolyData()
            rasToIJK = vtk.vtkMatrix4x4()
            volumeNode.GetRASToIJKMatrix(rasToIJK)
            return np.array([rasToIJK.MultiplyPoint(list(data.GetPoint(i)) + [1.])[:3]
                             for i in range(data.GetNumberOfPoints())])

        points = ellipsoidIJK()
        self.assertTrue(displayableManager.GetEllipsoidActor().GetVisibility())
        # the label "beam" next to it
        self.assertEqual(displayableManager.GetLabelActor().GetInput(), "beam")
        self.assertTrue(displayableManager.GetLabelActor().GetVisibility())
        self.assertGreater(len(points), 100)
        # one channel deep (spectral FWHM of top-hat channels), inside the cube
        # near its first pixel and channel
        self.assertAlmostEqual(points[:, 2].max() - points[:, 2].min(), 1., places=3)
        self.assertTrue(np.all(points.min(axis=0) > -0.5))
        self.assertTrue(np.all(points.max(axis=0) < np.array(dimensions) * 0.5))
        # the equator: the beam on the sky (axes BMAJ and BMIN, position angle BPA)
        center = points.mean(axis=0)
        equator = points[np.abs(points[:, 2] - center[2]) < 1e-6]
        self.assertGreater(len(equator), 30)
        world = []
        for ijk in equator:
            coordinates = [0., 0., 0.]
            self.assertTrue(volumeNode.GetAstroVolumeDisplayNode().GetReferenceSpace(list(ijk), coordinates))
            world.append(coordinates[:2])
        self.assertEllipseOnSky(np.array(world), volumeNode, "3D beam")

        # the spectral FWHM (e.g. written by AstroSmoothing)
        volumeNode.SetAttribute("SlicerAstro.SpectralFWHM", "2.5")
        points = ellipsoidIJK()
        self.assertAlmostEqual(points[:, 2].max() - points[:, 2].min(), 2.5, places=3)

        # hidden: button off, or the cube not rendered in the view
        button.click()
        view.forceRender()
        self.assertFalse(displayableManager.GetEllipsoidActor().GetVisibility())
        self.assertFalse(displayableManager.GetLabelActor().GetVisibility())
        button.click()
        displayNode.SetVisibility(False)
        slicer.app.processEvents()
        view.forceRender()
        self.assertFalse(displayableManager.GetEllipsoidActor().GetVisibility())
        self.assertNotEqual(slicer.vtkMRMLAstroVolumeNode.GetBeam3DUnavailableReason(viewNode), "")
        self.assertFalse(button.enabled)
        self.assertTrue(button.checked)  # the choice kept for when a cube is rendered again
        displayNode.SetVisibility(True)
        slicer.app.processEvents()
        self.assertTrue(button.enabled)
        # a cube removed from the scene
        slicer.mrmlScene.RemoveNode(volumeNode)
        slicer.app.processEvents()
        self.assertFalse(button.enabled)
        self.delayDisplay("Test passed")

    #
    # WCS axes of the slice views and of the 3D views
    #

    def loadSkyCube(self, name, crval, cdeltSigns, rotation=0.):
        """Synthetic cube of 100 x 80 pixels of 6 arcsec and 40 channels of
        4 km/s around a position of the sky, rotated on it (degrees)."""
        from AstroFITSIOTest import beamCards, celestialWCS, radioVelocityWCS, writeFITS

        data = np.random.default_rng(1).normal(0., 0.001, (40, 80, 100)).astype(np.float32)
        data[15:25, 30:50, 35:65] += 0.05
        scale = 6. / 3600.
        wcs = celestialWCS(projection="SIN", crval=crval, crpix=(50.5, 40.5),
                           cdelt=(cdeltSigns[0] * scale, cdeltSigns[1] * scale))
        if rotation:
            wcs += [("CROTA2", rotation)]
        wcs += radioVelocityWCS(crval=1.1e6, cdelt=4000.) + beamCards() + [("OBJECT", name)]
        path = os.path.join(slicer.app.temporaryPath, f"AstroSliceViewsTest{name}.fits")
        writeFITS(path, data, -32, wcs)
        volumeNode = slicer.util.loadVolume(path)
        self.assertTrue(volumeNode.IsA("vtkMRMLAstroVolumeNode"))
        # the coordinates of the reference pixel, as written
        world = [0., 0., 0.]
        self.assertTrue(volumeNode.GetAstroVolumeDisplayNode().GetReferenceSpace([49.5, 39.5, 0.], world))
        np.testing.assert_allclose(world[:2], crval, atol=1e-6)
        return volumeNode

    def labelValues(self, axis, labels):
        """Values (degrees) of the labels of a right ascension (axis 0) or
        declination (axis 1) axis in their order, e.g. 23h 59m 45s, 0h 0m 0s,
        15s: the leading fields left out are the ones of the label before."""
        units = "hms" if axis == 0 else "\u00b0'\""
        values, fields, negative = [], [None, 0., 0.], False
        for label in labels:
            found = re.findall(r"(-?)\s*(\d+(?:\.\d+)?)\s*([" + units + "])", label)
            self.assertTrue(found, label)
            for sign, number, unit in found:
                index = units.index(unit)
                if index == 0:
                    negative = sign == "-"
                fields[index] = float(number)
                fields[index + 1:] = [0.] * (2 - index)
            self.assertIsNotNone(fields[0], f"the first label {label} has no {units[0]}")
            for index in (1, 2):
                self.assertLess(fields[index], 60., label)
            value = fields[0] + fields[1] / 60. + fields[2] / 3600.
            values.append(value * 15. if axis == 0 else (-value if negative else value))
        return np.array(values)

    def spectralValue(self, velocity, unit):
        """The radio velocity (m/s) of the synthetic cubes in the unit shown."""
        from AstroFITSIOTest import HI_REST_FREQUENCY

        return velocity * 1e-3 if unit == "km/s" else HI_REST_FREQUENCY * (1. - velocity / 299792458.) * 1e-6

    def assertLabelsMatchTicks(self, view, volumeNode, axes, message):
        """The number written at each tick of the horizontal and the vertical
        axis is the coordinate there, and the labels do not touch."""
        sliceNode = view.mrmlSliceNode()
        renderer = view.displayableManagerByClassName("vtkMRMLAstroTwoDAxesDisplayableManager").vtkMarkerRenderer()
        sides = ([], [])
        actors = renderer.GetActors2D()
        actors.InitTraversal()
        for _ in range(actors.GetNumberOfItems()):
            actor = actors.GetNextActor2D()
            if actor.IsA("vtkTextActor") and actor.GetVisibility() and actor.GetInput():
                box = [0., 0., 0., 0.]
                actor.GetBoundingBox(renderer, box)
                x, y = actor.GetPosition()
                side = 0 if y <= 20. else 1
                sides[side].append((x + box[0], x + box[1], y + box[2], y + box[3], actor.GetInput()))
        for side, axis in enumerate(axes):
            # (in the order of the coordinates: right ascension grows to the left)
            labels = sides[side]
            self.assertTrue(labels, f"{message}: axis {axis} has no labels")
            placed = sorted(labels, key=lambda label: label[2 * side])
            for first, second in zip(placed[:-1], placed[1:]):
                self.assertLess(first[2 * side + 1], second[2 * side],
                                f"{message}: {first[4]} and {second[4]} overlap")
            centres = [0.5 * (label[2 * side] + label[2 * side + 1]) for label in labels]
            texts = [label[4] for label in labels]
            world = [self.worldAt(sliceNode, volumeNode, *((centre, self.AXIS) if side == 0 else (self.AXIS, centre)))[axis]
                     for centre in centres]
            pixel = abs(self.worldAt(sliceNode, volumeNode, *((centres[0] + 1., self.AXIS) if side == 0 else
                                                              (self.AXIS, centres[0] + 1.)))[axis] - world[0])
            if axis == 2:
                values = [float(re.match(r"-?[\d.]+", text).group()) for text in texts]
                unit = "km/s" if "km/s" in texts[0] else "MHz"
                self.assertIn(unit, message)
                differences = np.array([self.spectralValue(velocity, unit) for velocity in world]) - values
                pixel = self.spectralValue(pixel, unit) - self.spectralValue(0., unit)
            else:
                differences = np.array(world) - self.labelValues(axis, texts)
                if axis == 0:
                    differences = (differences + 180.) % 360. - 180.
                    pixel = (pixel + 180.) % 360. - 180.
            self.assertLess(np.abs(differences).max(), 3. * abs(pixel), f"{message}: {texts} at {world}")

    def showIn3D(self, volumeNode):
        """The cube rendered in the 3D view of the layout; its widget."""
        layoutManager = slicer.app.layoutManager()
        widget = next(layoutManager.threeDWidget(index) for index in range(layoutManager.threeDViewCount)
                      if layoutManager.threeDWidget(index).isVisible())
        self.waitForView(widget.threeDView())
        logic = slicer.modules.volumerendering.logic()
        displayNode = logic.GetFirstVolumeRenderingDisplayNode(volumeNode) or \
            logic.CreateDefaultVolumeRenderingNodes(volumeNode)
        displayNode.SetVisibility(True)
        slicer.app.processEvents()
        return widget

    def axes3DManager(self, view):
        return view.displayableManagerByClassName("vtkMRMLAstroThreeDAxesDisplayableManager")

    def renderAxes3D(self, view, shown=True):
        """Rendered (the axes are updated before a render) until they are as
        expected: the first renders of a new layout can be skipped."""
        manager = self.axes3DManager(view)
        end = time.time() + 5.
        while True:
            view.forceRender()
            slicer.app.processEvents()
            if (manager.GetNumberOfVisibleFaces() > 0) == shown or time.time() > end:
                break
            time.sleep(0.05)
        self.assertEqual(manager.GetNumberOfVisibleFaces() > 0, shown)
        return manager

    def assertSkyLetters(self, viewNode, volumeNode, thirdAxis, message):
        """The letters at the ends of the axes of the 3D view are the
        directions in which the coordinates of the cube grow."""
        letters = [viewNode.GetAxisLabel(index) for index in range(6)]
        rasToIJK = vtk.vtkMatrix4x4()
        volumeNode.GetRASToIJKMatrix(rasToIJK)
        bounds = np.zeros(6)
        volumeNode.GetRASBounds(bounds)
        center = 0.5 * (bounds[0::2] + bounds[1::2])

        def world(ras):
            coordinates = [0., 0., 0.]
            ijk = rasToIJK.MultiplyPoint(list(ras) + [1.])[:3]
            self.assertTrue(volumeNode.GetAstroVolumeDisplayNode().GetReferenceSpace(ijk, coordinates))
            return np.array(coordinates)

        for direction in range(3):
            step = np.zeros(3)
            step[direction] = 5.
            change = world(center + step) - world(center - step)
            change[0] = ((change[0] + 180.) % 360. - 180.) * np.cos(np.radians(world(center)[1]))
            change[2] *= 1e-9  # (m/s or Hz: only when nothing changes on the sky)
            axis = int(np.argmax(np.abs(change)))
            negative, positive = (("W", "E"), ("S", "N"), ("-" + thirdAxis, "+" + thirdAxis))[axis]
            # (the velocity of the file: the frequency grows the other way)
            if (change[axis] < 0) != (axis == 2 and thirdAxis == "f"):
                negative, positive = positive, negative
            self.assertEqual(letters[2 * direction:2 * direction + 2], [negative, positive], message)

    def test_SkyAxes(self):
        """The axes of the slice views and of the 3D view have the coordinates
        of the cube, in both hemispheres, across 0h and the equator, and with
        flipped axes; the third axis is the one of the display options."""
        layoutManager = slicer.app.layoutManager()
        layoutManager.setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutFourUpView)
        slicer.app.processEvents()
        widget = layoutManager.sliceWidget("Red")
        view = widget.sliceView()
        sliceNode = widget.mrmlSliceNode()
        DisplayNode = slicer.vtkMRMLAstroVolumeDisplayNode
        for name, crval, cdeltSigns in (("North", (50., 41.5), (-1, 1)),
                                        ("South", (50., -41.5), (-1, 1)),
                                        ("Zero", (0.02, -0.02), (-1, 1)),
                                        ("Equator", (50., 0.), (-1, 1)),
                                        ("SouthFlipped", (201.36, -43.02), (1, -1)),
                                        ("SouthWestUp", (83.8, -69.), (1, 1))):
            volumeNode = self.loadSkyCube(name, crval, cdeltSigns)
            widget.sliceLogic().GetSliceCompositeNode().SetBackgroundVolumeID(volumeNode.GetID())
            sliceNode.SetRulerType(slicer.vtkMRMLAbstractViewNode.RulerTypeThin)
            options = ((DisplayNode.SpectralAxisRadioVelocity, "v", "km/s"),
                       (DisplayNode.SpectralAxisFrequency, "f", "MHz"))
            # the name of the axis in the 3D view: its real type
            names = {"km/s": "VRAD (km/s)", "MHz": "FREQ (MHz)"}
            for option, letter, title in options:
                slicer.modules.astrovolume.logic().SetDisplaySpectralAxis(volumeNode, option)
                for orientation, axes in (("XY", (0, 1)), ("XZ", (0, 2)), ("ZY", (2, 1))):
                    sliceNode.SetOrientation(orientation)
                    widget.sliceLogic().FitSliceToAll()
                    self.waitForRenders(view, 0.2)
                    self.assertLabelsMatchTicks(view, volumeNode, axes, f"{name} {orientation} {title}")

            # the 3D view alone: with room for the labels in any window
            layoutManager.setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutOneUp3DView)
            slicer.app.processEvents()
            view3D = self.showIn3D(volumeNode).threeDView()
            viewNode = view3D.mrmlViewNode()
            viewNode.SetRulerType(slicer.vtkMRMLAbstractViewNode.RulerTypeThin)
            # from the side: an axis seen along its direction has no labels
            view3D.resetFocalPoint()
            camera = view3D.cameraNode().GetCamera()
            camera.SetPosition(*(np.array(camera.GetFocalPoint()) + 400. * np.array([-0.55, 0.75, 0.35])))
            camera.SetViewUp(0., 0., 1.)
            camera.OrthogonalizeViewUp()
            view3D.renderWindow().GetRenderers().GetFirstRenderer().ResetCamera()
            for option, letter, title in options:
                slicer.modules.astrovolume.logic().SetDisplaySpectralAxis(volumeNode, option)
                manager = self.renderAxes3D(view3D)
                self.assertSkyLetters(viewNode, volumeNode, letter, f"{name} {title}")
                self.assertEqual(manager.GetTitle(2), names[title])
                spectral = manager.GetTickLabels(2).split("|")
                values = [float(text) for text in spectral]
                ends = [[0., 0., 0.], [0., 0., 0.]]
                for end, channel in zip(ends, (-0.5, 39.5)):
                    volumeNode.GetAstroVolumeDisplayNode().GetReferenceSpace([49.5, 39.5, channel], end)
                low, high = sorted(self.spectralValue(end[2], title) for end in ends)
                self.assertGreaterEqual(len(values), 2)
                self.assertTrue(all(low <= value <= high for value in values), f"{name}: {spectral} {low} {high}")
                for axis, size in ((0, 100 * 6. / 3600. / np.cos(np.radians(crval[1]))), (1, 80 * 6. / 3600.)):
                    texts = manager.GetTickLabels(axis).split("|")
                    values = (self.labelValues(axis, texts) - crval[axis] + 180.) % 360. - 180.
                    # in the cube (with the curvature of the sky near the
                    # pole), at the ticks, which have regular distances (the
                    # number beside a long one may be left out)
                    self.assertGreaterEqual(len(values), 2, f"{name}: {texts}")
                    self.assertLess(np.abs(values).max(), 0.53 * size, f"{name}: {texts}")
                    distances = np.abs(np.diff(values))
                    self.assertGreater(distances.min(), 1e-6, texts)
                    self.assertEqual(len(set(np.sign(np.diff(values)))), 1, texts)
                    ratios = distances / distances.min()
                    np.testing.assert_allclose(ratios, np.round(ratios), atol=1e-3, err_msg=str(texts))
                    self.assertLessEqual(ratios.max(), 2.001, texts)
            slicer.mrmlScene.RemoveNode(volumeNode)
            layoutManager.setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutFourUpView)
            slicer.app.processEvents()
        self.delayDisplay("Test passed")

    def assertAxesComplete(self, manager):
        """An axis is shown with its name (with the unit) and two numbers or
        more: with one, the values of the other ticks are not known."""
        shown = 0
        for axis in range(3):
            title, labels = manager.GetTitle(axis), manager.GetTickLabels(axis)
            self.assertEqual(bool(title), bool(labels), f"{axis}: {title}, {labels}")
            if labels:
                shown += 1
                self.assertGreaterEqual(len(labels.split("|")), 2, f"{title}: {labels}")
                self.assertEqual(len(set(labels.split("|"))), len(labels.split("|")), f"{title}: {labels}")
        if manager.GetTitle(2):
            self.assertIn("(", manager.GetTitle(2))
        self.assertGreaterEqual(shown, 2)

    def test_Axes3DButton(self):
        """The button of the 3D view controller shows and hides the axes of
        the cube; turning the camera computes nothing again."""
        layoutManager = slicer.app.layoutManager()
        layoutManager.setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutOneUp3DView)
        slicer.app.processEvents()
        volumeNode = self.loadSkyCube("South", (50., -41.5), (-1, 1))
        widget = self.showIn3D(volumeNode)
        view = widget.threeDView()
        viewNode = view.mrmlViewNode()
        none, thin = (slicer.vtkMRMLAbstractViewNode.RulerTypeNone, slicer.vtkMRMLAbstractViewNode.RulerTypeThin)
        viewNode.SetRulerType(none)
        slicer.app.processEvents()
        button = slicer.util.findChild(widget.threeDController(), "Axes3DButton")
        self.assertTrue(button.enabled)
        self.assertFalse(button.checked)
        self.assertEqual(slicer.vtkMRMLAstroVolumeNode.GetAxes3DUnavailableReason(viewNode), "")
        self.renderAxes3D(view, shown=False)
        button.click()
        self.assertEqual(viewNode.GetRulerType(), thin)
        manager = self.renderAxes3D(view)
        # the faces behind the data (all but the front one, seen from the front)
        self.assertIn(manager.GetNumberOfVisibleFaces(), (3, 4, 5))
        builds = manager.GetNumberOfBuilds()
        # the ticks belong to the cube: as many of them (each one has its lines
        # of the grid) from all the sides, near and far
        lines = manager.GetNumberOfGridLines()
        self.assertGreater(lines, 0)
        camera = view.cameraNode().GetCamera()
        for step in range(12):
            camera.Azimuth(30.)
            camera.Dolly((1.3, 1.3, 1. / 1.69)[step % 3])
            camera.Elevation(3.)
            camera.OrthogonalizeViewUp()
            view.forceRender()
            self.assertIn(manager.GetNumberOfVisibleFaces(), (3, 4, 5))
            self.assertEqual(manager.GetNumberOfGridLines(), lines)
            self.assertAxesComplete(manager)
        self.assertEqual(manager.GetNumberOfBuilds(), builds)
        # the texts are attached to the cube: in a small motion of the camera
        # each one moves a little, or is not shown any more
        renderer = view.renderWindow().GetRenderers().GetFirstRenderer()

        def numbers():
            props = renderer.GetViewProps()
            actors = [props.GetItemAsObject(index) for index in range(props.GetNumberOfItems())]
            return {(index, actor.GetInput()): np.array(actor.GetPosition()) for index, actor in enumerate(actors)
                    if actor.IsA("vtkTextActor") and actor.GetVisibility() and actor.GetInput()}
        before = numbers()
        self.assertGreater(len(before), 4)
        moved = 0
        for _ in range(8):
            camera.Azimuth(0.1)
            view.forceRender()
            after = numbers()
            moved += any(np.abs(after[text] - before[text]).max() > 5. for text in before.keys() & after.keys())
            self.assertFalse(any("\n" in text for _, text in after))
            before = after
        # (once: an axis may go to another edge of the cube)
        self.assertLess(moved, 2)
        # a small view: fewer numbers, two at least
        size = view.size
        minimum = view.minimumSize
        shown = 0
        ticks = [manager.GetNumberOfTicks(axis) for axis in range(3)]
        self.assertGreaterEqual(min(ticks), 3)
        try:
            # a number at all the ticks where there is room, also after a view
            # without it
            view.resetFocalPoint()
            view.lookFromAxis(ctk.ctkAxesWidget.Anterior)
            for width, height, everywhere in ((1100, 850, True), (330, 250, False), (1100, 850, True)):
                view.setFixedSize(width, height)
                slicer.app.processEvents()
                renderer.ResetCamera()
                self.renderAxes3D(view)
                self.assertAxesComplete(manager)
                for axis in range(2):
                    if everywhere:
                        # (the declination at the ends of the cube, 41 34' S, is
                        # reached in its middle and not on its sides)
                        onEdge = manager.GetNumberOfTicksOnEdge(axis)
                        self.assertIn(onEdge, (ticks[axis] - 1, ticks[axis]))
                        self.assertEqual(len(manager.GetTickLabels(axis).split("|")), onEdge, (width, axis))
                # the third axis too, seen from the front (the perspective
                # shows its edges inside the outline of the cube) or almost
                for turn, tilt in ((0., 0.), (6., 0.), (4., 3.), (-5., -9.)) if everywhere else ():
                    camera.Azimuth(turn)
                    camera.Elevation(tilt)
                    camera.OrthogonalizeViewUp()
                    self.renderAxes3D(view)
                    self.assertAxesComplete(manager)
                    self.assertTrue(manager.GetTitle(2), (turn, tilt))
                    self.assertTrue(manager.GetTitle(0) and manager.GetTitle(1), (turn, tilt))
            for width, height in ((420, 340), (330, 250), (240, 170)):
                view.setFixedSize(width, height)
                slicer.app.processEvents()
                for _ in range(4):
                    camera.Azimuth(25.)
                    camera.OrthogonalizeViewUp()
                    self.renderAxes3D(view)
                    self.assertAxesComplete(manager)
                    shown += bool(manager.GetTitle(2))
        finally:
            view.setMinimumSize(minimum)
            view.setMaximumSize(16777215, 16777215)
            view.resize(size)
        self.assertGreater(shown, 0)
        # the time of a render is for the cube, not for the walls behind it (the
        # box of 3D Slicer, shown by default there, has a share like the cube)
        viewNode.SetBoxVisible(False)
        self.renderAxes3D(view)
        props = renderer.GetViewProps()
        shares = [prop.GetRenderTimeMultiplier() for prop in
                  (props.GetItemAsObject(index) for index in range(props.GetNumberOfItems())) if prop.GetVisibility()]
        volume = renderer.GetVolumes().GetItemAsObject(0)
        self.assertGreater(volume.GetRenderTimeMultiplier(), 0.9 * sum(shares))
        # nor does the contrast of the slice views, that does not even render
        # the 3D view
        self.waitForRenders(view)
        astroDisplayNode = volumeNode.GetAstroVolumeDisplayNode()
        astroDisplayNode.SetAutoWindowLevel(False)
        self.waitForRenders(view)
        renders = [0]
        tag = view.renderWindow().AddObserver(vtk.vtkCommand.EndEvent,
                                              lambda caller, event: renders.__setitem__(0, renders[0] + 1))
        for window in (0.01, 0.02, 0.03):
            astroDisplayNode.SetWindowLevel(window, 0.)
            slicer.app.processEvents()
        view.renderWindow().RemoveObserver(tag)
        self.assertEqual(renders[0], 0)
        view.forceRender()
        self.assertEqual(manager.GetNumberOfBuilds(), builds)
        # a zoom on the data: the grid stays when the axes are out of the view
        camera.Zoom(6.)
        view.forceRender()
        self.assertEqual(manager.GetNumberOfGridLines(), lines)
        self.assertGreater(manager.GetNumberOfVisibleFaces(), 0)
        camera.Zoom(1. / 6.)
        # the letters follow a cube turned by half a turn around its third axis
        letters = [viewNode.GetAxisLabel(index) for index in range(6)]
        rotation = vtk.vtkTransform()
        rotation.RotateY(180.)
        transformNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLLinearTransformNode")
        transformNode.SetMatrixTransformToParent(rotation.GetMatrix())
        volumeNode.SetAndObserveTransformNodeID(transformNode.GetID())
        self.renderAxes3D(view)
        self.assertEqual([viewNode.GetAxisLabel(index) for index in range(6)],
                         [letters[1], letters[0], letters[2], letters[3], letters[5], letters[4]])
        volumeNode.SetAndObserveTransformNodeID(None)
        self.renderAxes3D(view)
        self.assertEqual([viewNode.GetAxisLabel(index) for index in range(6)], letters)
        # by code: the button follows
        viewNode.SetRulerType(none)
        slicer.app.processEvents()
        self.assertFalse(button.checked)
        self.renderAxes3D(view, shown=False)
        button.click()
        self.renderAxes3D(view)
        # the cube is not rendered: no axes, and why
        displayNode = slicer.modules.volumerendering.logic().GetFirstVolumeRenderingDisplayNode(volumeNode)
        displayNode.SetVisibility(False)
        slicer.app.processEvents()
        self.renderAxes3D(view, shown=False)
        self.assertFalse(button.enabled)
        self.assertTrue(button.checked)  # the choice kept for when a cube is rendered again
        reason = slicer.vtkMRMLAstroVolumeNode.GetAxes3DUnavailableReason(viewNode)
        self.assertIn("WCS", reason)
        self.assertIn(reason, button.toolTip)
        displayNode.SetVisibility(True)
        slicer.app.processEvents()
        self.assertTrue(button.enabled)
        self.renderAxes3D(view)
        # a cube removed from the scene
        slicer.mrmlScene.RemoveNode(volumeNode)
        slicer.app.processEvents()
        self.assertFalse(button.enabled)
        self.renderAxes3D(view, shown=False)
        viewNode.SetRulerType(none)
        self.delayDisplay("Test passed")

    def test_RotatedSkyAxes(self):
        """A cube rotated by 90 degrees on the sky: the declination along the
        first axis of the data, the right ascension along the second one, in
        all the views; the axes follow the units, and the letters the user."""
        layoutManager = slicer.app.layoutManager()
        layoutManager.setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutFourUpView)
        slicer.app.processEvents()
        volumeNode = self.loadSkyCube("Rotated90", (50., -41.5), (-1, 1), rotation=90.)
        displayNode = volumeNode.GetAstroVolumeDisplayNode()
        self.assertTrue(displayNode.AreSkyAxesSwapped([49.5, 39.5, 20.]))
        widget = layoutManager.sliceWidget("Red")
        view = widget.sliceView()
        sliceNode = widget.mrmlSliceNode()
        widget.sliceLogic().GetSliceCompositeNode().SetBackgroundVolumeID(volumeNode.GetID())
        sliceNode.SetRulerType(slicer.vtkMRMLAbstractViewNode.RulerTypeThin)
        for orientation, axes in (("XY", (1, 0)), ("XZ", (1, 2)), ("ZY", (2, 0))):
            sliceNode.SetOrientation(orientation)
            widget.sliceLogic().FitSliceToAll()
            self.waitForRenders(view, 0.2)
            self.assertLabelsMatchTicks(view, volumeNode, axes, f"rotated {orientation} km/s")

        layoutManager.setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutOneUp3DView)
        slicer.app.processEvents()
        view3D = self.showIn3D(volumeNode).threeDView()
        viewNode = view3D.mrmlViewNode()
        viewNode.SetRulerType(slicer.vtkMRMLAbstractViewNode.RulerTypeNone)
        viewNode.SetAxisLabelsVisible(True)
        viewNode.SetRulerType(slicer.vtkMRMLAbstractViewNode.RulerTypeThin)
        view3D.resetFocalPoint()
        camera = view3D.cameraNode().GetCamera()
        camera.SetPosition(*(np.array(camera.GetFocalPoint()) + 400. * np.array([-0.55, 0.75, 0.35])))
        camera.SetViewUp(0., 0., 1.)
        camera.OrthogonalizeViewUp()
        renderer = view3D.renderWindow().GetRenderers().GetFirstRenderer()
        renderer.ResetCamera()
        manager = self.renderAxes3D(view3D)
        self.assertEqual([manager.GetTitle(0), manager.GetTitle(1)], ["Dec", "RA"])
        self.assertSkyLetters(viewNode, volumeNode, "v", "rotated")
        for dataAxis, coordinate, center in ((0, 1, -41.5), (1, 0, 50.)):
            values = self.labelValues(coordinate, manager.GetTickLabels(dataAxis).split("|"))
            self.assertGreaterEqual(len(values), 2)
            self.assertLess(np.abs(values - center).max(), 0.15)

        # the other frames: the names of the FITS header, readable along any axis
        from vtkAstroCoordinatesPython import vtkAstroFrames as F
        logic = slicer.modules.astrovolume.logic()
        for frame, names in ((F.Galactic, {"GLON", "GLAT"}), (F.Supergalactic, {"SLON", "SLAT"}),
                             (slicer.vtkMRMLAstroVolumeDisplayNode.AsInFile, {"RA", "Dec"})):
            logic.SetDisplaySkyFrame(volumeNode, frame)
            self.renderAxes3D(view3D)
            self.assertEqual({manager.GetTitle(0), manager.GetTitle(1)}, names)

        # the unit of the settings of 3D Slicer, changed: at once in the name
        unitNode = slicer.mrmlScene.GetNodeByID("vtkMRMLSelectionNodeSingleton").GetUnitNode("velocity")
        suffix, coefficient = unitNode.GetSuffix(), unitNode.GetDisplayCoefficient()
        self.assertIn(suffix, manager.GetTitle(2))
        kilometres = [float(text) for text in manager.GetTickLabels(2).split("|")]
        try:
            wasModifying = unitNode.StartModify()
            unitNode.SetSuffix("m/s")
            unitNode.SetDisplayCoefficient(1.)
            unitNode.EndModify(wasModifying)
            self.assertGreater(self.waitForRenders(view3D), 0)
            self.renderAxes3D(view3D)
            spectralType = volumeNode.GetAstroVolumeDisplayNode().GetDisplaySpectralType()
            self.assertEqual(manager.GetTitle(2), f"{spectralType} (m/s)")
            metres = [float(text) for text in manager.GetTickLabels(2).split("|")]
            self.assertGreater(min(metres), 100. * max(kilometres))
        finally:
            wasModifying = unitNode.StartModify()
            unitNode.SetSuffix(suffix)
            unitNode.SetDisplayCoefficient(coefficient)
            unitNode.EndModify(wasModifying)
        self.renderAxes3D(view3D)
        self.assertIn(suffix, manager.GetTitle(2))

        # the letters of the view are at the ends of the axes meanwhile; shown
        # by the user, they stay
        self.assertFalse(viewNode.GetAxisLabelsVisible())
        viewNode.SetAxisLabelsVisible(True)
        self.renderAxes3D(view3D)
        self.renderAxes3D(view3D)
        self.assertTrue(viewNode.GetAxisLabelsVisible())
        viewNode.SetAxisLabelsVisible(False)
        self.renderAxes3D(view3D)
        viewNode.SetRulerType(slicer.vtkMRMLAbstractViewNode.RulerTypeNone)
        self.renderAxes3D(view3D, shown=False)
        self.assertFalse(viewNode.GetAxisLabelsVisible())
        viewNode.SetAxisLabelsVisible(True)
        viewNode.SetRulerType(slicer.vtkMRMLAbstractViewNode.RulerTypeThin)

        # the camera in the cube: no point of the grid without a position
        focalPoint = np.array(camera.GetFocalPoint())
        for direction in ((-0.55, 0.75, 0.35), (0., 1., 0.), (1., 0.2, 0.)):
            camera.SetPosition(*(focalPoint + 5. * np.array(direction)))
            camera.OrthogonalizeViewUp()
            renderer.ResetCameraClippingRange()
            self.renderAxes3D(view3D)
            props = renderer.GetViewProps()
            for prop in (props.GetItemAsObject(index) for index in range(props.GetNumberOfItems())):
                if prop.IsA("vtkActor") and prop.GetVisibility() and prop.GetMapper().IsA("vtkPolyDataMapper"):
                    self.assertTrue(np.all(np.isfinite(prop.GetBounds() or [0.])), str(direction))

        # a transform that is not linear: no axes, and the reason
        transform = vtk.vtkThinPlateSplineTransform()
        points = vtk.vtkPoints()
        moved = vtk.vtkPoints()
        for point in ((0., 0., 0.), (50., 0., 0.), (0., 50., 0.), (0., 0., 50.), (50., 50., 50.)):
            points.InsertNextPoint(point)
            moved.InsertNextPoint(point[0] + 0.001 * point[1] ** 2, point[1], point[2])
        transform.SetSourceLandmarks(points)
        transform.SetTargetLandmarks(moved)
        transform.SetBasisToR()
        transformNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLTransformNode")
        transformNode.SetAndObserveTransformToParent(transform)
        volumeNode.SetAndObserveTransformNodeID(transformNode.GetID())
        self.assertNotEqual(slicer.vtkMRMLAstroVolumeNode.GetAxes3DUnavailableReason(viewNode), "")
        volumeNode.SetAndObserveTransformNodeID(None)
        self.assertEqual(slicer.vtkMRMLAstroVolumeNode.GetAxes3DUnavailableReason(viewNode), "")

        # without data: no axes and no letters of the cube that was there
        viewNode.SetAxisLabelsVisible(True)
        viewNode.SetRulerType(slicer.vtkMRMLAbstractViewNode.RulerTypeNone)
        self.renderAxes3D(view3D, shown=False)
        self.assertTrue(viewNode.GetAxisLabelsVisible())
        for node in slicer.util.getNodesByClass("vtkMRMLVolumeNode"):
            slicer.mrmlScene.RemoveNode(node)
        self.renderAxes3D(view3D, shown=False)
        self.assertFalse(viewNode.GetAxisLabelsVisible())
        self.delayDisplay("Test passed")

    def beamPolyData(self, view):
        displayableManager = view.displayableManagerByClassName("vtkMRMLAstroBeamDisplayableManager")
        renderer = displayableManager.vtkMarkerRenderer()
        actors = renderer.GetActors2D()
        actors.InitTraversal()
        for _ in range(actors.GetNumberOfItems()):
            actor = actors.GetNextActor2D()
            data = actor.GetMapper().GetInput() if actor.GetVisibility() and actor.GetMapper() else None
            if data is not None and data.GetNumberOfLines() > 0:
                return data
        return None

    def assertBeamInCorner(self, view, message):
        """The beam in the bottom-left corner of the visible part of the data
        (view coordinates), inside the labels of the 2D axes."""
        sliceNode = view.mrmlSliceNode()
        sliceLogic = slicer.app.applicationLogic().GetSliceLogic(sliceNode)
        layer = sliceLogic.GetBackgroundLayer()
        dimensions = layer.GetVolumeNode().GetImageData().GetDimensions()
        ijkToXY = layer.GetXYToIJKTransform().GetInverse()
        channel = layer.GetXYToIJKTransform().TransformPoint(
            sliceNode.GetDimensions()[0] / 2., sliceNode.GetDimensions()[1] / 2., 0.)[2]
        corners = [ijkToXY.TransformPoint(i, j, channel) for i in (-0.5, dimensions[0] - 0.5)
                   for j in (-0.5, dimensions[1] - 0.5)]
        axes = sliceNode.GetRulerType() != slicer.vtkMRMLAbstractViewNode.RulerTypeNone
        left = max(min(c[0] for c in corners), 80. if axes else 0.)
        bottom = max(min(c[1] for c in corners), 34. if axes else 0.)
        beam = self.beamPolyData(view)
        self.assertIsNotNone(beam, message)
        bounds = beam.GetBounds()
        self.assertAlmostEqual(bounds[0], left + 10., delta=1., msg=message + ": left")
        self.assertAlmostEqual(bounds[2], bottom + 10., delta=1., msg=message + ": bottom")
        self.assertLessEqual(bounds[1], sliceNode.GetDimensions()[0], message)
        self.assertLessEqual(bounds[3], sliceNode.GetDimensions()[1], message)
        # the label "beam" right of the ellipse, at its height
        displayableManager = view.displayableManagerByClassName("vtkMRMLAstroBeamDisplayableManager")
        props = displayableManager.vtkMarkerRenderer().GetViewProps()
        labels = [props.GetItemAsObject(i) for i in range(props.GetNumberOfItems())
                  if props.GetItemAsObject(i).IsA("vtkTextActor")]
        self.assertEqual([label.GetInput() for label in labels], ["beam"], message)
        x, y = labels[0].GetPosition()
        self.assertAlmostEqual(x, bounds[1] + 6., delta=1., msg=message + ": label")
        self.assertAlmostEqual(y, (bounds[2] + bounds[3]) / 2., delta=1., msg=message + ": label")

    def assertBeam(self, view, volumeNode, message):
        beam = self.beamPolyData(view)  # the outline
        self.assertIsNotNone(beam, message)
        self.assertGreater(beam.GetNumberOfPoints(), 30, message)
        sliceNode = view.mrmlSliceNode()
        world = np.array([self.worldAt(sliceNode, volumeNode, *beam.GetPoint(i)[:2])[:2]
                          for i in range(beam.GetNumberOfPoints() - 1)])  # last point = first
        self.assertEllipseOnSky(world, volumeNode, message)

    def assertEllipseOnSky(self, world, volumeNode, message):
        """Points (longitude, latitude in degrees) on the FWHM ellipse of the
        beam of the volume: axes BMAJ and BMIN, position angle BPA."""
        center = world.mean(axis=0)
        east = (world[:, 0] - center[0]) * math.cos(math.radians(center[1]))
        north = world[:, 1] - center[1]
        distance = np.hypot(east, north)
        bmaj = float(volumeNode.GetAttribute("SlicerAstro.BMAJ"))
        bmin = float(volumeNode.GetAttribute("SlicerAstro.BMIN"))
        bpa = float(volumeNode.GetAttribute("SlicerAstro.BPA"))
        self.assertAlmostEqual(distance.max() / (bmaj / 2.), 1., delta=0.01, msg=message + ": major axis")
        self.assertAlmostEqual(distance.min() / (bmin / 2.), 1., delta=0.01, msg=message + ": minor axis")
        major = np.argmax(distance)
        positionAngle = math.degrees(math.atan2(east[major], north[major])) % 180.
        self.assertAlmostEqual(positionAngle, bpa % 180., delta=1., msg=message + ": position angle")

