import os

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


class AstroVolumeLogicTest(ScriptedLoadableModule):
    def __init__(self, parent):
        ScriptedLoadableModule.__init__(self, parent)
        self.parent.title = "Astro Volume Logic Test"
        self.parent.categories = ["Testing.TestCases"]
        self.parent.dependencies = ["AstroVolume"]
        self.parent.contributors = ["Davide Punzo (Kapteyn Astronomical Institute)"]
        self.parent.helpText = """
Functions of the AstroVolume logic, against analytic or numpy results: the beam
estimated from correlated noise, intensity histograms (single and double
precision cubes), the alignment of ROIs to the voxel grid of a volume and the
input masks of the modules (segments on the voxel grid of a volume).
"""
        self.parent.hidden = True


class AstroVolumeLogicTestWidget(ScriptedLoadableModuleWidget):
    pass


class AstroVolumeLogicTestLogic(ScriptedLoadableModuleLogic):
    pass


def maskSegmentation(volumeNode, masks, name="TestMask", sharedLayer=True):
    """Segmentation on the grid of volumeNode with one segment per boolean
    (z, y, x) mask of masks (dict name -> array); the segments share one
    labelmap layer (label values 1, 2, ...) if sharedLayer. Returns the
    segmentation node and the segment IDs (in the order of masks)."""
    segmentationNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentationNode", name)
    segmentationNode.CreateDefaultDisplayNodes()
    segmentationNode.SetReferenceImageGeometryParameterFromVolumeNode(volumeNode)
    segmentIDs = []
    for segmentName, mask in masks.items():
        segmentID = segmentationNode.GetSegmentation().AddEmptySegment(segmentName, segmentName)
        slicer.util.updateSegmentBinaryLabelmapFromArray(mask.astype(np.uint8), segmentationNode,
                                                         segmentID, volumeNode)
        segmentIDs.append(segmentID)
    if sharedLayer:
        segmentationNode.GetSegmentation().CollapseBinaryLabelmaps(False)
    return segmentationNode, segmentIDs


def segmentMask(segmentationNode, segmentID, volumeNode):
    """Mask of the segment on the voxel grid of the volume (z, y, x), by the logic."""
    from vtk.util.numpy_support import vtk_to_numpy
    mask = vtk.vtkImageData()
    if not slicer.vtkSlicerAstroVolumeLogic.CreateSegmentMask(segmentationNode, segmentID, volumeNode, mask):
        return None
    dims = mask.GetDimensions()
    return vtk_to_numpy(mask.GetPointData().GetScalars()).reshape(dims[2], dims[1], dims[0]).copy()


def doublePrecisionCopy(volumeNode, name):
    """Copy of an astronomical volume with 64-bit floating point voxels (BITPIX -64)."""
    logic = slicer.modules.astrovolume.logic()
    copyNode = logic.CloneAstroVolume(slicer.mrmlScene, volumeNode, None, "_double", name)
    cast = vtk.vtkImageCast()
    cast.SetInputData(volumeNode.GetImageData())
    cast.SetOutputScalarTypeToDouble()
    cast.Update()
    imageData = vtk.vtkImageData()
    imageData.DeepCopy(cast.GetOutput())
    copyNode.SetAndObserveImageData(imageData)
    copyNode.SetAttribute("SlicerAstro.BITPIX", "-64")
    return copyNode


class AstroVolumeLogicTestTest(ScriptedLoadableModuleTest):
    def setUp(self):
        slicer.mrmlScene.Clear(0)
        self.logic = slicer.modules.astrovolume.logic()
        self.directory = os.path.join(slicer.app.temporaryPath, "AstroVolumeLogicTest")
        os.makedirs(self.directory, exist_ok=True)

    def runTest(self):
        for test in (self.test_AxisLabels, self.test_RenderingMethod, self.test_EstimateBeamFromNoise, self.test_Histogram, self.test_SnapROIToVoxelGrid,
                     self.test_SegmentMask, self.test_BeamInInfo, self.test_AllBlankCube, self.test_NoiseWithBlanks,
                     self.test_NoiseInSmallUnits,
                     self.test_DisplayHistogramAndWindow, self.test_ContoursSection, self.test_InfoSection,
                     self.test_BrightnessUnits):
            self.setUp()
            test()

    #
    # helpers
    #

    def loadCube(self, name, data, cdelt=(-0.001, 0.001), extraCards=()):
        from AstroFITSIOTest import celestialWCS, radioVelocityWCS, writeFITS
        path = os.path.join(self.directory, name + ".fits")
        writeFITS(path, data, -32, celestialWCS(crpix=(data.shape[2] / 2, data.shape[1] / 2), cdelt=cdelt) +
                  radioVelocityWCS() + [("BUNIT", "JY/BEAM")] + list(extraCards))
        node = slicer.util.loadVolume(path)
        self.assertIsNotNone(node)
        return node

    @staticmethod
    def correlatedNoise(shape, fwhmMajor, fwhmMinor, positionAngle, seed):
        """White noise convolved (FFT, periodic) with a Gaussian beam; FWHM in
        pixels, position angle in degrees from North (+y) to East (-x, as
        CDELT1 < 0)."""
        rng = np.random.default_rng(seed)
        noise = rng.standard_normal(shape)
        ny, nx = shape[1], shape[2]
        y = np.fft.fftfreq(ny) * ny
        x = np.fft.fftfreq(nx) * nx
        xx, yy = np.meshgrid(x, y)
        angle = np.radians(positionAngle)
        major = -xx * np.sin(angle) + yy * np.cos(angle)
        minor = xx * np.cos(angle) + yy * np.sin(angle)
        toSigma = 1.0 / (2.0 * np.sqrt(2.0 * np.log(2.0)))
        kernel = np.exp(-0.5 * (major / (fwhmMajor * toSigma)) ** 2 - 0.5 * (minor / (fwhmMinor * toSigma)) ** 2)
        kernelFFT = np.fft.fft2(kernel)
        return np.real(np.fft.ifft2(np.fft.fft2(noise, axes=(1, 2)) * kernelFFT, axes=(1, 2))).astype(np.float32)

    #
    # tests
    #

    def test_AxisLabels(self):
        """The 3D views have the axes of the sky (W/E, S/N, -v/+v), also the view
        of the application, created before the logic observes the scene."""
        self.delayDisplay("Axis labels of the 3D views")
        views = slicer.util.getNodesByClass("vtkMRMLViewNode")
        self.assertTrue(views)
        for view in views:
            self.assertEqual([view.GetAxisLabel(index) for index in range(6)], ["W", "E", "-v", "+v", "S", "N"],
                             view.GetID())

    def test_RenderingMethod(self):
        """The renderer of the volume renderings (settings: GPU or CPU; not
        chosen: the GPU, the CPU with an OpenGL that interprets the shaders):
        the renderings of the scene are made again with it, the new ones use
        it."""
        self.delayDisplay("Renderer of the volume renderings")
        logic = slicer.modules.astrovolume.logic()
        previous = logic.GetVolumeRenderingMethod()
        try:
            node = self.loadCube("rendering", np.ones((4, 8, 8), dtype=np.float32))
            logic.SetVolumeRenderingMethod("GPU", True)
            rendering = logic.GetVolumeRenderingDisplayNode(node, True)
            self.assertTrue(rendering.IsA("vtkMRMLGPURayCastVolumeRenderingDisplayNode"), rendering.GetClassName())
            logic.SetVolumeRenderingMethod("CPU", True)
            self.assertEqual(logic.GetVolumeRenderingMethod(), "CPU")
            renderings = slicer.util.getNodesByClass("vtkMRMLVolumeRenderingDisplayNode")
            self.assertTrue(renderings)
            for rendering in renderings:
                self.assertTrue(rendering.IsA("vtkMRMLCPURayCastVolumeRenderingDisplayNode"), rendering.GetClassName())
            self.assertTrue(logic.GetVolumeRenderingDisplayNode(node, False).IsA(
                "vtkMRMLCPURayCastVolumeRenderingDisplayNode"))
            # a new rendering: CPU too
            other = self.loadCube("rendering2", np.ones((4, 8, 8), dtype=np.float32))
            self.assertTrue(logic.GetVolumeRenderingDisplayNode(other, True).IsA(
                "vtkMRMLCPURayCastVolumeRenderingDisplayNode"))
            logic.SetVolumeRenderingMethod("GPU", True)
            for rendering in slicer.util.getNodesByClass("vtkMRMLVolumeRenderingDisplayNode"):
                self.assertTrue(rendering.IsA("vtkMRMLGPURayCastVolumeRenderingDisplayNode"), rendering.GetClassName())
        finally:
            logic.SetVolumeRenderingMethod(previous, False)

    def test_EstimateBeamFromNoise(self):
        """The beam of interferometric noise (noise correlated on the scale of
        the beam); no beam for uncorrelated noise and too small images."""
        self.delayDisplay("Beam from the noise")
        cdelt = 0.001
        for fwhmMajor, fwhmMinor, positionAngle in ((8.0, 5.0, 30.0), (6.0, 6.0, 0.0), (9.0, 4.0, 125.0)):
            data = self.correlatedNoise((3, 160, 160), fwhmMajor, fwhmMinor, positionAngle, seed=11)
            node = self.loadCube(f"beam_{positionAngle:.0f}", data)
            beam = [0.0, 0.0, 0.0]
            self.assertTrue(slicer.vtkSlicerAstroVolumeLogic.EstimateBeamFromNoise(node, beam))
            message = f"beam {fwhmMajor}x{fwhmMinor} px at {positionAngle} deg: estimated {beam}"
            self.assertAlmostEqual(beam[0] / (fwhmMajor * cdelt), 1.0, delta=0.1, msg=message)
            self.assertAlmostEqual(beam[1] / (fwhmMinor * cdelt), 1.0, delta=0.1, msg=message)
            if fwhmMajor > 1.2 * fwhmMinor:
                difference = (beam[2] - positionAngle + 90.0) % 180.0 - 90.0
                self.assertLess(abs(difference), 8.0, message)

        # uncorrelated noise (e.g. single dish channels, optical images)
        rng = np.random.default_rng(3)
        node = self.loadCube("white", rng.standard_normal((3, 96, 96)).astype(np.float32))
        beam = [0.0, 0.0, 0.0]
        self.assertFalse(slicer.vtkSlicerAstroVolumeLogic.EstimateBeamFromNoise(node, beam))
        # too small for the autocorrelation
        node = self.loadCube("small", self.correlatedNoise((2, 10, 10), 3.0, 3.0, 0.0, seed=5))
        self.assertFalse(slicer.vtkSlicerAstroVolumeLogic.EstimateBeamFromNoise(node, beam))
        # mostly blank channels are skipped: blank cube, no estimate
        node = self.loadCube("blank", np.full((2, 64, 64), np.nan, dtype=np.float32))
        self.assertFalse(slicer.vtkSlicerAstroVolumeLogic.EstimateBeamFromNoise(node, beam))
        self.delayDisplay("Test passed")

    def test_Histogram(self):
        """Histograms of float and double cubes (blank voxels left out, the
        maximum in the last bin) equal numpy's."""
        self.delayDisplay("Histograms")
        rng = np.random.default_rng(7)
        data = rng.normal(0.0, 1.0, (6, 30, 40)).astype(np.float32)
        data[0, 0, :5] = np.nan
        floatNode = self.loadCube("histogram", data)
        doubleNode = doublePrecisionCopy(floatNode, "histogram_double")
        self.assertEqual(doubleNode.GetImageData().GetScalarType(), vtk.VTK_DOUBLE)

        dataMin = float(floatNode.GetAttribute("SlicerAstro.DATAMIN"))
        dataMax = float(floatNode.GetAttribute("SlicerAstro.DATAMAX"))
        self.assertAlmostEqual(dataMin, float(np.nanmin(data)), places=5)
        numberOfBins = 50
        binSpacing = (dataMax - dataMin) / (numberOfBins - 1)
        values = data[~np.isnan(data)].astype(np.float64)
        indices = np.clip(np.floor((values - dataMin) / binSpacing).astype(int), 0, numberOfBins - 1)
        expected = np.bincount(indices, minlength=numberOfBins)
        for node in (floatNode, doubleNode):
            histogram = vtk.vtkIntArray()
            self.logic.CalculateHistogram(node, histogram, binSpacing, numberOfBins)
            computed = np.array([histogram.GetValue(i) for i in range(histogram.GetNumberOfValues())])
            np.testing.assert_array_equal(computed, expected, err_msg=node.GetName())
            self.assertEqual(computed.sum(), values.size)

        # invalid bins: no histogram
        histogram = vtk.vtkIntArray()
        self.logic.CalculateHistogram(floatNode, histogram, 0.0, numberOfBins)
        self.assertEqual(histogram.GetNumberOfValues(), 0)
        self.delayDisplay("Test passed")

    def test_SegmentMask(self):
        """Input masks of the modules: a segment on the voxel grid of the data,
        read from its labelmap (segments sharing a layer told apart by their
        label value), resampled when the segmentation is transformed,
        converted from closed surfaces; empty and missing segments."""
        self.delayDisplay("Masks from segments")
        shape = (10, 16, 20)
        volumeNode = self.loadCube("segmentmask", np.zeros(shape, dtype=np.float32))
        z, y, x = np.indices(shape)
        ellipsoid = ((x - 9.) ** 2 / 25. + (y - 8.) ** 2 / 16. + (z - 5.) ** 2 / 9.) <= 1.
        box = np.zeros(shape, dtype=bool)
        box[1:4, 2:6, 13:18] = True
        segmentationNode, (ellipsoidID, boxID) = maskSegmentation(
            volumeNode, {"Ellipsoid": ellipsoid, "Box": box})
        segmentation = segmentationNode.GetSegmentation()
        self.assertEqual(segmentation.GetNumberOfLayers(), 1)
        self.assertNotEqual(segmentation.GetSegment(ellipsoidID).GetLabelValue(),
                            segmentation.GetSegment(boxID).GetLabelValue())

        # each segment of the shared layer, on the grid of the data (1 inside)
        for segmentID, expected in ((ellipsoidID, ellipsoid), (boxID, box)):
            mask = segmentMask(segmentationNode, segmentID, volumeNode)
            self.assertIsNotNone(mask)
            self.assertEqual(mask.shape, shape)
            self.assertEqual(mask.dtype, np.uint8)
            np.testing.assert_array_equal(mask, expected.astype(np.uint8), err_msg=segmentID)

        # segmentation moved by 3 voxels along i (transform): resampled
        ijkToRAS = vtk.vtkMatrix4x4()
        volumeNode.GetIJKToRASMatrix(ijkToRAS)
        shift = [3. * ijkToRAS.GetElement(row, 0) for row in range(3)]
        transformNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLLinearTransformNode", "Shift")
        matrix = vtk.vtkMatrix4x4()
        for row in range(3):
            matrix.SetElement(row, 3, shift[row])
        transformNode.SetMatrixTransformToParent(matrix)
        segmentationNode.SetAndObserveTransformNodeID(transformNode.GetID())
        shifted = np.zeros(shape, dtype=np.uint8)
        shifted[:, :, 3:] = box[:, :, :-3]
        np.testing.assert_array_equal(segmentMask(segmentationNode, boxID, volumeNode), shifted)
        segmentationNode.SetAndObserveTransformNodeID(None)

        # closed surfaces as source representation: converted for the segment
        surfaceNode, (surfaceID,) = maskSegmentation(volumeNode, {"Ellipsoid": ellipsoid}, "Surfaces",
                                                     sharedLayer=False)
        surfaceSegmentation = surfaceNode.GetSegmentation()
        surfaceName = slicer.vtkSegmentationConverter.GetSegmentationClosedSurfaceRepresentationName()
        labelmapName = slicer.vtkSegmentationConverter.GetSegmentationBinaryLabelmapRepresentationName()
        self.assertTrue(surfaceSegmentation.CreateRepresentation(surfaceName))
        surfaceSegmentation.SetSourceRepresentationName(surfaceName)
        surfaceSegmentation.RemoveRepresentation(labelmapName)
        self.assertIsNone(surfaceSegmentation.GetSegment(surfaceID).GetRepresentation(labelmapName))
        mask = segmentMask(surfaceNode, surfaceID, volumeNode)
        self.assertIsNotNone(mask)
        overlap = np.count_nonzero(mask.astype(bool) & ellipsoid)
        dice = 2. * overlap / (np.count_nonzero(mask) + np.count_nonzero(ellipsoid))
        self.assertGreater(dice, 0.85)
        # the segmentation is not changed (no labelmap added to it)
        self.assertIsNone(surfaceSegmentation.GetSegment(surfaceID).GetRepresentation(labelmapName))

        # empty segment: empty mask; missing segment or volume: no mask
        emptyID = segmentation.AddEmptySegment("Empty", "Empty")
        np.testing.assert_array_equal(segmentMask(segmentationNode, emptyID, volumeNode),
                                      np.zeros(shape, dtype=np.uint8))
        self.assertIsNone(segmentMask(segmentationNode, "NoSuchSegment", volumeNode))
        self.assertIsNone(segmentMask(None, boxID, volumeNode))
        self.assertIsNone(segmentMask(segmentationNode, boxID, None))
        self.delayDisplay("Test passed")

    def test_SnapROIToVoxelGrid(self):
        """A ROI is aligned to the voxel grid of a rotated volume (alignment
        transform, the ROI covers the original region), and a rotated ROI to
        the grid of a volume that is not rotated (transform removed)."""
        self.delayDisplay("ROI aligned to the voxel grid")
        data = np.zeros((10, 12, 14), dtype=np.float32)
        volumeNode = self.loadCube("roi", data)
        bounds = [0.0] * 6
        volumeNode.GetRASBounds(bounds)
        center = [(bounds[2 * axis] + bounds[2 * axis + 1]) / 2.0 for axis in range(3)]

        def rotation(degrees, name):
            transform = vtk.vtkTransform()
            transform.Translate(center)
            transform.RotateWXYZ(degrees, 0.3, 0.2, 1.0)
            transform.Translate([-value for value in center])
            node = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLLinearTransformNode", name)
            node.SetMatrixTransformToParent(transform.GetMatrix())
            return node

        # rotated volume, ROI in RAS
        volumeTransform = rotation(30.0, "VolumeRotation")
        volumeNode.SetAndObserveTransformNodeID(volumeTransform.GetID())
        roiNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLMarkupsROINode", "ROI")
        roiNode.SetXYZ(center)
        roiNode.SetRadiusXYZ(2.0, 3.0, 1.5)
        original = [0.0] * 6
        roiNode.GetRASBounds(original)
        self.assertFalse(self.logic.IsROIAlignedWithInputVolume(roiNode, volumeNode))
        self.logic.SnapROIToVoxelGrid(roiNode, volumeNode)
        self.assertTrue(self.logic.IsROIAlignedWithInputVolume(roiNode, volumeNode))
        alignmentNode = volumeNode.GetROIAlignmentTransformNode()
        self.assertIsNotNone(alignmentNode)
        self.assertEqual(roiNode.GetParentTransformNode(), alignmentNode)
        snapped = [0.0] * 6
        roiNode.GetRASBounds(snapped)
        for axis in range(3):
            self.assertLessEqual(snapped[2 * axis], original[2 * axis] + 1.e-6)
            self.assertGreaterEqual(snapped[2 * axis + 1], original[2 * axis + 1] - 1.e-6)
        # aligned: nothing changes
        roiNode.GetXYZ(center)
        self.logic.SnapROIToVoxelGrid(roiNode, volumeNode)
        after = [0.0] * 3
        roiNode.GetXYZ(after)
        for axis in range(3):
            self.assertAlmostEqual(after[axis], center[axis], places=9)

        # volume not rotated, ROI under a rotation: the transform is removed
        volumeNode.SetAndObserveTransformNodeID(None)
        volumeNode.GetRASBounds(bounds)
        center = [(bounds[2 * axis] + bounds[2 * axis + 1]) / 2.0 for axis in range(3)]
        roiNode.SetAndObserveTransformNodeID(rotation(20.0, "ROIRotation").GetID())
        roiNode.SetXYZ(center)
        roiNode.GetRASBounds(original)
        self.assertFalse(self.logic.IsROIAlignedWithInputVolume(roiNode, volumeNode))
        self.logic.SnapROIToVoxelGrid(roiNode, volumeNode)
        self.assertIsNone(roiNode.GetParentTransformNode())
        self.assertIsNone(volumeNode.GetROIAlignmentTransformNode())
        self.assertTrue(self.logic.IsROIAlignedWithInputVolume(roiNode, volumeNode))
        snapped = [0.0] * 6
        roiNode.GetRASBounds(snapped)
        for index in range(6):
            self.assertAlmostEqual(snapped[index], original[index], places=6)
        self.delayDisplay("Test passed")

    def test_BrightnessUnits(self):
        """Brightness units (BUNIT) read by vtkAstroUnits, as written by the
        FITS standard and by the radio packages (prefixes, beam-1, products,
        capitals), and the factors of the logic that use them: Jy per pixel
        (profiles, total flux) and the HI column density (contours)."""
        self.delayDisplay("Brightness units")
        import math
        from vtkAstroCoordinatesPython import vtkAstroUnits as U
        beam, pixel, jansky, kelvin = U.JanskyPerBeam, U.JanskyPerPixel, U.Jansky, U.Kelvin
        steradian = U.JanskyPerSteradian
        arcsec2 = (180. * 3600. / math.pi) ** 2  # arcsec2 per sr
        cases = (  # unit, kind, scale to the base unit (times km/s with a velocity), velocity
            ("JY/BEAM", beam, 1., False), ("Jy/beam", beam, 1., False), ("mJy/beam", beam, 1.e-3, False),
            ("uJy/beam", beam, 1.e-6, False), ("\u00b5Jy/beam", beam, 1.e-6, False),
            ("Jy beam-1", beam, 1., False), ("beam-1 Jy", beam, 1., False), ("Jy beam^-1", beam, 1., False),
            ("Jy beam**(-1)", beam, 1., False), ("Jy/(beam)", beam, 1., False), ("JY/B", beam, 1., False),
            # capitals only: M is milli (AIPS, GIPSY); FITS case: M is mega
            ("MJY/BEAM", beam, 1.e-3, False), ("MJy/beam", beam, 1.e6, False),
            ("Jy/beam km/s", beam, 1., True), ("Jy/beam.km/s", beam, 1., True), ("JY/BEAM*KM/S", beam, 1., True),
            ("Jy beam-1 km s-1", beam, 1., True), ("JY/BEAM M/S", beam, 1.e-3, True),
            ("mJy/beam km s^-1", beam, 1.e-3, True),
            ("K", kelvin, 1., False), ("mK", kelvin, 1.e-3, False), ("K km/s", kelvin, 1., True),
            ("K.km.s-1", kelvin, 1., True), ("K m/s", kelvin, 1.e-3, True),
            ("Jy/pixel", pixel, 1., False), ("JY/PIXEL", pixel, 1., False), ("mJy/pix", pixel, 1.e-3, False),
            ("Jy", jansky, 1., False),
            # surface brightness: MJy/sr (infrared maps; MJY/SR in capitals is
            # mega too), Jy/arcsec2
            ("MJy/sr", steradian, 1.e6, False), ("MJY/SR", steradian, 1.e6, False), ("Jy sr-1", steradian, 1., False),
            ("Jy/arcsec2", steradian, arcsec2, False), ("Jy arcsec**-2", steradian, arcsec2, False),
            ("mJy/arcsec^2", steradian, 1.e-3 * arcsec2, False), ("Jy/deg2", steradian, (180. / math.pi) ** 2, False))
        for unit, kind, scale, velocity in cases:
            self.assertEqual(U.GetBrightnessKind(unit), kind, unit)
            self.assertAlmostEqual(U.GetBrightnessScale(unit) / scale, 1., places=12, msg=unit)
            self.assertEqual(U.HasVelocityFactor(unit), velocity, unit)
        # not convertible to Jy (no bandpass, zero point or calibration), or not understood
        for unit in ("counts", "ADU", "mag", "10**(-20)*erg/s/cm**2/Angstrom", "UNDEFINED", "NONE", "", "W.U.",
                     "Jy/beam/km/s", "Jy**2", "Jy/beam km", "Jy/arcsec", "K/sr", "Jy beam-", "Jy beam^"):
            self.assertEqual(U.GetBrightnessKind(unit), U.UnknownBrightness, unit)
            self.assertEqual(U.GetBrightnessScale(unit), 0., unit)
            self.assertFalse(U.HasVelocityFactor(unit), unit)

        L = slicer.vtkSlicerAstroVolumeLogic
        node = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLAstroVolumeNode", "units")
        for key, value in (("BMAJ", "0.004"), ("BMIN", "0.003"), ("CDELT1", "-0.001"), ("CDELT2", "0.001")):
            node.SetAttribute("SlicerAstro." + key, value)

        def factor(unit, function=L.GetJyPerPixelFactor):
            node.SetAttribute("SlicerAstro.BUNIT", unit)
            return function(node)

        # Jy per pixel: unit scale * pixel area / beam area (per beam), unit scale (per pixel)
        perBeam = 1.e-6 / (math.pi / (4. * math.log(2.)) * 0.004 * 0.003)
        for unit, scale in (("JY/BEAM", 1.), ("Jy beam-1", 1.), ("mJy/beam", 1.e-3), ("uJy/beam", 1.e-6),
                            ("MJY/BEAM", 1.e-3)):
            self.assertAlmostEqual(factor(unit) / (scale * perBeam), 1., places=12, msg=unit)
        self.assertEqual(factor("Jy/pixel"), 1.)
        # Jy/sr: times the pixel solid angle (sr), with or without a beam
        pixelSr = 1.e-6 * (math.pi / 180.) ** 2
        self.assertAlmostEqual(factor("MJy/sr") / (1.e6 * pixelSr), 1., places=12)
        self.assertAlmostEqual(factor("Jy/arcsec2") / (1.e-6 * 3600. ** 2), 1., places=12)
        # pixel area: |CDELT1 CDELT2 det(PC)| (a rotation keeps it; a skewed
        # or scaled linear transformation changes it)
        angle = math.radians(30.)
        for pc, determinant in (((math.cos(angle), -math.sin(angle), math.sin(angle), math.cos(angle)), 1.),
                                ((1., 0.3, 0., 0.5), 0.5), ((0., 0., 0., 0.), 1.)):
            for key, value in zip(("PC1_1", "PC1_2", "PC2_1", "PC2_2"), pc):
                node.SetAttribute("SlicerAstro." + key, repr(value))
            self.assertAlmostEqual(factor("JY/BEAM") / (determinant * perBeam), 1., places=12, msg=str(pc))
            self.assertAlmostEqual(factor("MJy/sr") / (determinant * 1.e6 * pixelSr), 1., places=12, msg=str(pc))
        for key in ("PC1_1", "PC1_2", "PC2_1", "PC2_2"):
            node.RemoveAttribute("SlicerAstro." + key)
        self.assertAlmostEqual(factor("mJy/pixel"), 1.e-3, places=15)
        for unit in ("K", "Jy/beam km/s", "counts", "Jy", "UNDEFINED"):
            self.assertEqual(factor(unit), 0., unit)
        node.SetAttribute("SlicerAstro.BMAJ", "UNDEFINED")
        self.assertEqual(factor("mJy/beam"), 0.)
        self.assertEqual(factor("mJy/pixel"), 1.e-3)
        self.assertAlmostEqual(factor("MJy/sr") / (1.e6 * pixelSr), 1., places=12)
        node.SetAttribute("SlicerAstro.BMAJ", "0.004")

        # HI column density: N_HI = 1.8224e18 cm^-2 per K km/s; T_B = 606 S(mJy/beam) / (bmaj bmin, arcsec)
        # (Rayleigh-Jeans at 21 cm), i.e. 1.104e24 cm^-2 per Jy/beam km/s / (bmaj bmin)
        def columnDensity(unit):
            return factor(unit, L.GetHIColumnDensityFactor)
        perJyBeamKms = columnDensity("JY/BEAM km/s")
        self.assertAlmostEqual(perJyBeamKms / (1.104e24 / (14.4 * 10.8)), 1., delta=1.e-3)
        for unit, scale in (("Jy/beam km/s", 1.), ("Jy beam-1 km s-1", 1.), ("mJy/beam km/s", 1.e-3),
                            ("mJy/beam.m/s", 1.e-6), ("JY/BEAM*M/S", 1.e-3)):
            self.assertAlmostEqual(columnDensity(unit) / (scale * perJyBeamKms), 1., places=12, msg=unit)
        for unit, value in (("K km/s", 1.8224e18), ("K.km.s-1", 1.8224e18), ("mK km/s", 1.8224e15),
                            ("K m/s", 1.8224e15)):
            self.assertAlmostEqual(columnDensity(unit) / value, 1., places=12, msg=unit)
        for unit in ("JY/BEAM", "K", "Jy/pixel km/s", "Jy km/s", "km/s", "counts"):
            self.assertEqual(columnDensity(unit), 0., unit)

    def test_BeamInInfo(self):
        """Beam in the Info section of the AstroVolume module: the beam of the
        header is shown; without beam nothing is estimated until the user
        asks; the estimate fills the fields (not applied); Apply sets the beam
        of the data (fluxes in Jy)."""
        self.delayDisplay("Beam in the AstroVolume module")
        data = self.correlatedNoise((3, 160, 160), 8.0, 5.0, 30.0, seed=11)
        volumeNode = self.loadCube("info_nobeam", data)
        self.assertEqual(volumeNode.GetAttribute("SlicerAstro.BMAJ"), "UNDEFINED")
        slicer.app.applicationLogic().GetSelectionNode().SetActiveVolumeID(volumeNode.GetID())
        slicer.util.selectModule("AstroVolume")
        slicer.app.processEvents()
        widget = slicer.modules.astrovolume.widgetRepresentation().infoSection()
        major = slicer.util.findChild(widget, "InfoBeam_BMAJ")
        minor = slicer.util.findChild(widget, "InfoBeam_BMIN")
        angle = slicer.util.findChild(widget, "InfoBeam_BPA")
        # not estimated automatically
        self.assertEqual(major.value, 0.)
        self.assertIn("no beam", widget.beamStatus().lower())
        self.assertEqual(volumeNode.GetAttribute("SlicerAstro.BMAJ"), "UNDEFINED")
        self.assertEqual(slicer.vtkSlicerAstroVolumeLogic.GetJyPerPixelFactor(volumeNode), 0.)

        # estimate: the fields, not the data
        slicer.util.findChild(widget, "InfoEstimateBeam").click()
        self.assertAlmostEqual(major.value / (8.0 * 3.6), 1.0, delta=0.1)
        self.assertAlmostEqual(minor.value / (5.0 * 3.6), 1.0, delta=0.1)
        self.assertLess(abs(angle.value - 30.), 8.)
        self.assertIn("ESTIMATED", widget.beamStatus())
        self.assertEqual(volumeNode.GetAttribute("SlicerAstro.BMAJ"), "UNDEFINED")

        # apply: the beam of the data
        slicer.util.findChild(widget, "InfoApplyBeam").click()
        self.assertAlmostEqual(float(volumeNode.GetAttribute("SlicerAstro.BMAJ")) * 3600., major.value, places=6)
        self.assertAlmostEqual(float(volumeNode.GetAttribute("SlicerAstro.BMIN")) * 3600., minor.value, places=6)
        self.assertAlmostEqual(float(volumeNode.GetAttribute("SlicerAstro.BPA")), angle.value, places=6)
        self.assertGreater(slicer.vtkSlicerAstroVolumeLogic.GetJyPerPixelFactor(volumeNode), 0.)
        self.assertIn("applied", widget.beamStatus())

        # a beam entered by the user
        major.value = 40.
        minor.value = 30.
        angle.value = -10.
        self.assertIn("not applied", widget.beamStatus())
        slicer.util.findChild(widget, "InfoApplyBeam").click()
        self.assertAlmostEqual(float(volumeNode.GetAttribute("SlicerAstro.BMAJ")), 40. / 3600., places=12)
        self.assertAlmostEqual(float(volumeNode.GetAttribute("SlicerAstro.BPA")), -10., places=12)

        # the beam of a header keeps its precision (fields with 2 decimals)
        withBeam = self.loadCube("info_beam", data, extraCards=[("BMAJ", 0.0082401093), ("BMIN", 0.0081396336),
                                                                ("BPA", -79.44637)])
        slicer.app.applicationLogic().GetSelectionNode().SetActiveVolumeID(withBeam.GetID())
        slicer.app.processEvents()
        self.assertAlmostEqual(major.value, 0.0082401093 * 3600., places=2)
        self.assertNotIn("no beam", widget.beamStatus().lower())
        header = withBeam.GetAttribute("SlicerAstro.BMAJ")
        headerMinor = withBeam.GetAttribute("SlicerAstro.BMIN")
        slicer.util.findChild(widget, "InfoApplyBeam").click()
        self.assertEqual(withBeam.GetAttribute("SlicerAstro.BMAJ"), header)
        # only the position angle edited: the axes of the header kept exactly
        # (not converted back from the arcsec of the fields), the angle as
        # entered (the shortest exact string, not 17 digits)
        angle.value = -70.25
        slicer.util.findChild(widget, "InfoApplyBeam").click()
        self.assertEqual(float(withBeam.GetAttribute("SlicerAstro.BMAJ")), float(header))
        self.assertEqual(float(withBeam.GetAttribute("SlicerAstro.BMIN")), float(headerMinor))
        self.assertEqual(withBeam.GetAttribute("SlicerAstro.BMAJ"), "0.0082401093")
        self.assertEqual(withBeam.GetAttribute("SlicerAstro.BPA"), "-70.25")
        self.delayDisplay("Test passed")

    def test_AllBlankCube(self):
        """A cube without finite voxels loaded with the AstroVolume module
        shown: an empty data range (it crashed with the limits of the float
        type as range)."""
        slicer.util.selectModule("AstroVolume")
        slicer.app.processEvents()
        volumeNode = self.loadCube("allblank", np.full((2, 32, 32), np.nan, dtype=np.float32))
        slicer.app.processEvents()
        self.assertEqual(float(volumeNode.GetAttribute("SlicerAstro.DATAMIN")), 0.)
        self.assertEqual(float(volumeNode.GetAttribute("SlicerAstro.DATAMAX")), 0.)

    def test_NoiseWithBlanks(self):
        """The noise measured when a cube is loaded does not depend on its
        blank voxels (e.g. the corners of a mosaic, channels blanked at the
        ends of the band): they were counted as voxels without noise."""
        rng = np.random.default_rng(5)
        data = (0.002 * rng.standard_normal((20, 40, 50))).astype(np.float32)

        def noise(name, cube):
            return self.loadCube(name, cube).GetDisplayThreshold()

        self.assertAlmostEqual(noise("full", data) / 0.002, 1.0, delta=0.03)
        blank = data.copy()
        blank[:, :, :30] = np.nan
        self.assertAlmostEqual(noise("border", blank) / 0.002, 1.0, delta=0.05)
        blank[:6] = np.nan
        blank[-5:] = np.nan
        self.assertAlmostEqual(noise("channels", blank) / 0.002, 1.0, delta=0.05)

    def test_NoiseInSmallUnits(self):
        """The noise and the 3D colours of a cube do not depend on its unit
        (e.g. values of 1e-19 erg/s/cm2: the noise was replaced by a hundredth
        of the range, below a fixed value); that hundredth for a cube without noise."""
        rng = np.random.default_rng(7)
        data = 0.002 * rng.standard_normal((20, 40, 50))
        data[8:12, 15:25, 20:30] += 0.05

        def noiseAndOpacity(name, scale):
            node = self.loadCube(name, (data * scale).astype(np.float32))
            rendering = self.logic.GetVolumeRenderingDisplayNode(node, True)
            self.logic.synchronizePresetsToVolumeNode(node)
            opacity = rendering.GetVolumePropertyNode().GetVolumeProperty().GetScalarOpacity()
            point, points = [0.] * 4, []
            for index in range(opacity.GetSize()):
                opacity.GetNodeValue(index, point)
                points.append(point[0] / scale)
            return node.GetDisplayThreshold() / scale, points

        noise, opacity = noiseAndOpacity("unit", 1.)
        self.assertAlmostEqual(noise / 0.002, 1.0, delta=0.03)
        for scale in (1.e-17, 1.e6):
            scaledNoise, scaledOpacity = noiseAndOpacity("unit%g" % scale, scale)
            self.assertAlmostEqual(scaledNoise / noise, 1.0, places=4)
            np.testing.assert_allclose(scaledOpacity, opacity, rtol=1e-3, atol=1e-3 * noise)

        # a bad voxel makes the range huge: the noise stays the measured one
        bad = data.astype(np.float32)
        bad[10, 5, 5] = 1.e4
        self.assertAlmostEqual(self.loadCube("bad", bad).GetDisplayThreshold() / noise, 1.0, places=4)

        # the noise set by the Display panel, in a small unit
        node = self.loadCube("typed", (data * 1.e-17).astype(np.float32))
        section = slicer.qSlicerAstroDisplaySection()
        section.setVolumeNode(node)
        section.setNoise(3.e-20)
        self.assertAlmostEqual(node.GetDisplayThreshold() / 3.e-20, 1.0, places=6)

        # no noise: a model, with empty channels at its ends
        model = np.zeros((20, 40, 50), dtype=np.float32)
        model[8:12, 15:25, 20:30] = 0.05
        for scale in (1., 1.e-17):
            node = self.loadCube("model%g" % scale, (model * scale).astype(np.float32))
            self.assertAlmostEqual(node.GetDisplayThreshold() / scale / 0.0005, 1.0, places=4)

    def test_DisplayHistogramAndWindow(self):
        """Histogram of the finite voxels and window of the 2D colours with a
        percentage of the negative and of the positive values (numpy
        quantiles); the Display section applies them to the display node."""
        rng = np.random.default_rng(11)
        data = rng.normal(0.0, 1.0, (6, 30, 40)).astype(np.float32)
        data[2, 10:14, 10:16] += 25.0
        data[0, 0, :5] = np.nan
        volume = self.loadCube("display", data)
        logic = slicer.vtkSlicerAstroVolumeLogic
        # loaded data: the window of the 2D colours is the 99.5% clipping (the
        # bright source does not hide the rest)
        values = data[np.isfinite(data)].astype(np.float64)
        loadedWindow = (np.quantile(values[values < 0], 0.005), np.quantile(values[values > 0], 0.995))
        displayNode = volume.GetDisplayNode()
        # the colours of SlicerAstro whatever the way of loading (here Slicer's
        # volume loader): Observatory; Doppler for a velocity field
        self.assertEqual(displayNode.GetColorNode().GetName(), "Observatory")
        velocityField = self.loadCube("display_mom1", data[:1], extraCards=[("DATAMODEL", "FIRSTMOMENTMAP")])
        self.assertEqual(velocityField.GetDisplayNode().GetColorNode().GetName(), "Doppler")
        # the first (dark) colour only for the blank pixels: the values below the
        # range of the colours have the lowest colour, not shown as missing
        from vtk.util.numpy_support import vtk_to_numpy
        for node in (velocityField, volume):
            fieldDisplay = node.GetDisplayNode()
            window = (fieldDisplay.GetWindow(), fieldDisplay.GetLevel())
            fieldDisplay.SetWindowLevel(1.0, 0.5)
            table = fieldDisplay.GetColorNode().GetLookupTable()
            # the node got its colours before it was in the scene: its image has
            # the table only from here (the views do it for their own copy)
            fieldDisplay.SetAndObserveColorNodeID(fieldDisplay.GetColorNodeID())
            fieldDisplay.GetOutputImageDataConnection().GetProducer().Update()
            image = fieldDisplay.GetOutputImageData()
            colours = vtk_to_numpy(image.GetPointData().GetScalars()).copy()
            voxels = vtk_to_numpy(node.GetImageData().GetPointData().GetScalars())
            entries = [np.round(255 * np.array(table.GetTableValue(index)[:3])) for index in (0, 1, 255)]
            for pixels, entry in ((np.isnan(voxels), 0), (voxels <= 0.0, 1), (voxels >= 1.0, 2)):
                self.assertTrue(pixels.any())
                np.testing.assert_allclose(colours[pixels][:, :3], np.tile(entries[entry], (pixels.sum(), 1)), atol=1)
            fieldDisplay.SetWindowLevel(*window)
        self.assertAlmostEqual(displayNode.GetWindow(), loadedWindow[1] - loadedWindow[0], places=5)
        self.assertAlmostEqual(displayNode.GetLevel(), (loadedWindow[1] + loadedWindow[0]) / 2, places=5)
        centres, counts = vtk.vtkDoubleArray(), vtk.vtkDoubleArray()
        self.assertTrue(logic.ComputeHistogram(volume, 50, centres, counts))
        values = data[np.isfinite(data)].astype(np.float64)
        expectedCounts, edges = np.histogram(values, bins=50, range=(values.min(), values.max()))
        np.testing.assert_allclose([counts.GetValue(i) for i in range(50)], expectedCounts)
        np.testing.assert_allclose([centres.GetValue(i) for i in range(50)], (edges[:-1] + edges[1:]) / 2, rtol=1e-12)
        for percentage in (95.0, 99.5, 100.0):
            window = [0.0, 0.0]
            self.assertTrue(logic.ComputeClippedWindow(volume, percentage, window))
            if percentage == 100.0:
                expected = (values.min(), values.max())
            else:
                expected = (np.quantile(values[values < 0], 1 - percentage / 100),
                            np.quantile(values[values > 0], percentage / 100))
            np.testing.assert_allclose(window, expected, rtol=1e-9)

        # the Display section (reusable widget of the AstroVolume panel and
        # the Workbench)
        section = slicer.qSlicerAstroDisplaySection()
        section.setVolumeNode(volume)
        # no percentage shown as chosen before one is chosen
        self.assertEqual(slicer.util.findChild(section, "DisplayPercentages").currentIndex, -1)
        section.applyPercentage(section.percentages().index(99.5))
        displayNode = volume.GetDisplayNode()
        window = [0.0, 0.0]
        logic.ComputeClippedWindow(volume, 99.5, window)
        self.assertAlmostEqual(displayNode.GetWindow(), window[1] - window[0], places=6)
        self.assertAlmostEqual(displayNode.GetLevel(), (window[1] + window[0]) / 2, places=6)
        section.setNoise(2.0)
        self.assertAlmostEqual(volume.GetDisplayThreshold(), 2.0)
        histogram = slicer.util.findChild(section, "DisplayHistogram")
        self.assertEqual(int(sum(histogram.binCounts())), values.size)
        self.assertAlmostEqual(histogram.noise, 2.0)

        # zoom on the noise: the bins of the visible values (logic
        # ComputeHistogramInRange), all the values again with a double click
        histogram.resize(380, 150)
        histogram.setViewRange(-3.0, 9.0)
        self.assertTrue(histogram.isZoomed())
        centres = list(histogram.binCentres())
        self.assertAlmostEqual(centres[0] - (centres[1] - centres[0]) / 2, -3.0, places=9)
        inRange = values[(values >= -3.0) & (values <= 9.0)]
        self.assertEqual(int(sum(histogram.binCounts())), inRange.size)
        rangeCentres, rangeCounts = vtk.vtkDoubleArray(), vtk.vtkDoubleArray()
        self.assertTrue(logic.ComputeHistogramInRange(volume, 40, -3.0, 9.0, rangeCentres, rangeCounts))
        expectedCounts, edges = np.histogram(inRange, bins=40, range=(-3.0, 9.0))
        np.testing.assert_allclose([rangeCounts.GetValue(i) for i in range(40)], expectedCounts)

        # the σ handle is dragged: the noise of the data follows
        handle = histogram.noiseHandlePosition()
        self.assertGreater(handle.x(), 0)

        def mouse(eventType, x, y, buttons):
            event = qt.QMouseEvent(eventType, qt.QPointF(x, y), qt.QPointF(x, y), qt.Qt.LeftButton, buttons,
                                   qt.Qt.NoModifier)
            slicer.app.sendEvent(histogram, event)

        target = handle.x() + 40.0
        mouse(qt.QEvent.MouseButtonPress, handle.x(), handle.y(), qt.Qt.LeftButton)
        mouse(qt.QEvent.MouseMove, target, handle.y(), qt.Qt.LeftButton)
        # applied while dragging (the 3D colour functions follow live)
        import time
        end = time.time() + 0.2
        while time.time() < end:
            slicer.app.processEvents()
        self.assertGreater(volume.GetDisplayThreshold(), 2.0)
        mouse(qt.QEvent.MouseButtonRelease, target, handle.y(), qt.Qt.NoButton)
        self.assertGreater(histogram.noise, 2.0)
        self.assertAlmostEqual(volume.GetDisplayThreshold(), histogram.noise, places=9)
        self.assertGreater(histogram.noiseHandlePosition().x(), handle.x() + 30.0)
        # the window lines dragged: the 2D colours follow at once
        section.onHistogramWindowDragged(-1.0, 5.0)
        self.assertAlmostEqual(displayNode.GetWindow(), 6.0, places=9)
        self.assertAlmostEqual(displayNode.GetLevel(), 2.0, places=9)
        mouse(qt.QEvent.MouseButtonDblClick, 100.0, 100.0, qt.Qt.LeftButton)
        self.assertFalse(histogram.isZoomed())
        self.assertEqual(int(sum(histogram.binCounts())), values.size)
        self.delayDisplay("Test passed")

    def test_ContoursSection(self):
        """Contour colour families (interpolated between their stops), the
        contours of each source with their visibility, and the Contours
        section (reusable widget of the AstroVolume panel and the Workbench):
        levels in units of the noise, one colour per level, source rows,
        delete."""
        logic = slicer.vtkSlicerAstroVolumeLogic
        names = vtk.vtkStringArray()
        logic.GetContourColorFamilies(names)
        families = [names.GetValue(i) for i in range(names.GetNumberOfValues())]
        self.assertEqual(families, ["Amber", "Cyan", "Deep blue", "White", "Observatory ramp"])
        colours = vtk.vtkDoubleArray()
        self.assertTrue(logic.GetContourFamilyColors("Amber", 3, colours))
        self.assertEqual((colours.GetNumberOfTuples(), colours.GetNumberOfComponents()), (3, 3))
        np.testing.assert_allclose([colours.GetTuple3(i) for i in range(3)],
                                   np.array([(255, 200, 87), (232, 138, 26), (160, 72, 6)]) / 255.0, atol=1e-12)
        self.assertTrue(logic.GetContourFamilyColors("Amber", 9, colours))
        np.testing.assert_allclose(colours.GetTuple3(1), (np.array((255, 200, 87)) + (250, 170, 50)) / 2 / 255.0,
                                   atol=1e-12)
        # an unknown family gives the first one
        unknown = vtk.vtkDoubleArray()
        self.assertTrue(logic.GetContourFamilyColors("No such family", 3, unknown))
        self.assertEqual(unknown.GetTuple3(2), (160 / 255.0, 72 / 255.0, 6 / 255.0))
        self.assertFalse(logic.GetContourFamilyColors("Amber", 0, unknown))

        rng = np.random.default_rng(5)
        data = rng.normal(0.0, 1.0, (4, 40, 40)).astype(np.float32)
        yy, xx = np.mgrid[0:40, 0:40]
        data += (20.0 * np.exp(-((xx - 20) ** 2 + (yy - 20) ** 2) / (2 * 4.0 ** 2)))[None].astype(np.float32)
        volume = self.loadCube("contours", data)
        volume.SetDisplayThreshold(1.0)
        section = slicer.qSlicerAstroContoursSection()
        section.setVolumeNode(volume)
        section.setLevels("3, 6, 12", slicer.qSlicerAstroContoursSection.Sigma)
        self.assertEqual(section.drawContours(), 3)
        self.assertIn("3 levels drawn", section.status())

        contours = slicer.modules.astrovolume.logic().GetContoursSegmentationForVolume(volume, False)
        sourceIDs, levels = vtk.vtkStringArray(), vtk.vtkIntArray()
        logic.GetContourSources(contours, sourceIDs, levels)
        self.assertEqual((sourceIDs.GetNumberOfValues(), sourceIDs.GetValue(0), levels.GetValue(0)),
                         (1, volume.GetID(), 3))
        # lines of 2 points, whatever the scale of the screen
        self.assertEqual(contours.GetDisplayNode().GetSliceIntersectionThickness(),
                         int(2.0 * section.devicePixelRatioF() + 0.5))
        # one colour of the default family (Amber) per level, lowest first
        segmentation = contours.GetSegmentation()
        np.testing.assert_allclose([segmentation.GetNthSegment(i).GetColor() for i in range(3)],
                                   np.array([(255, 200, 87), (232, 138, 26), (160, 72, 6)]) / 255.0, atol=1e-6)
        self.assertTrue(logic.GetContourSourceVisibility(contours, volume.GetID()))

        # the source row toggles its contours, the delete button removes them
        eye = slicer.util.findChild(section, f"ContoursSourceShow_{volume.GetID()}")
        eye.click()
        self.assertFalse(logic.GetContourSourceVisibility(contours, volume.GetID()))
        logic.SetContourSourceVisibility(contours, volume.GetID(), True)
        self.assertTrue(logic.GetContourSourceVisibility(contours, volume.GetID()))
        slicer.util.findChild(section, "ContoursDelete").click()
        self.assertEqual(segmentation.GetNumberOfSegments(), 0)
        self.assertEqual(section.status(), "")

        # without a noise, levels in sigma are refused
        volume.SetDisplayThreshold(0.0)
        section.setLevels("3", slicer.qSlicerAstroContoursSection.Sigma)
        self.assertEqual(section.drawContours(), 0)
        self.assertIn("noise", section.status())
        section.setLevels("5", slicer.qSlicerAstroContoursSection.DataUnit)
        self.assertEqual(section.drawContours(), 1)
        self.delayDisplay("Test passed")

    def test_InfoSection(self):
        """Info section (reusable widget of the AstroVolume panel and the
        Workbench) and its logic: facts, beam (GetBeam, SetBeam: estimate,
        edit, apply; the header precision is kept when the beam is not
        changed), coordinates of the volume (sky frame, format, spectral axis
        and frame), channel width, FITS keywords with a filter."""
        logic = slicer.vtkSlicerAstroVolumeLogic
        data = self.correlatedNoise((3, 160, 160), 8.0, 5.0, 30.0, seed=11)
        volume = self.loadCube("info_section", data)
        beam = [0.0, 0.0, 0.0]
        self.assertFalse(logic.GetBeam(volume, beam))
        self.assertEqual(beam, [0.0, 0.0, 0.0])

        section = slicer.qSlicerAstroInfoSection()
        # the file icon of "As in the file" follows the theme (a slot
        # connected to themeChanged)
        self.assertGreaterEqual(section.metaObject().indexOfSlot("updateCoordinateIcons()"), 0)
        section.setVolumeNode(volume)
        self.assertEqual(section.fact("Object"), volume.GetName())
        self.assertEqual(section.fact("Dimensions"), "160×160×3")
        self.assertEqual(section.fact("Unit"), "Jy/beam")
        self.assertEqual(section.fact("Beam"), "—")
        self.assertIn("No beam", section.beamStatus())
        # channel width at the centre of the field (radioVelocityWCS)
        width = logic.GetChannelWidth(volume)
        self.assertGreater(width, 0.0)
        self.assertTrue(section.fact("Channel width").startswith(f"{width:.3g} "))

        # estimate (fields only), then apply
        self.assertTrue(section.estimateBeam())
        self.assertIn("ESTIMATED", section.beamStatus())
        self.assertFalse(logic.GetBeam(volume, beam))
        major = slicer.util.findChild(section, "InfoBeam_BMAJ")
        self.assertAlmostEqual(major.value / (8.0 * 3.6), 1.0, delta=0.1)
        self.assertTrue(section.applyBeam())
        self.assertTrue(logic.GetBeam(volume, beam))
        self.assertAlmostEqual(beam[0] * 3600.0, major.value, places=6)
        self.assertIn("applied", section.beamStatus())
        self.assertNotEqual(section.fact("Beam"), "—")

        # SetBeam: the larger axis is the major one; refused without axes
        self.assertTrue(logic.SetBeam(volume, [10.0 / 3600, 20.0 / 3600, -15.0]))
        self.assertTrue(logic.GetBeam(volume, beam))
        self.assertAlmostEqual(beam[0], 20.0 / 3600, places=15)
        self.assertAlmostEqual(beam[1], 10.0 / 3600, places=15)
        self.assertEqual(beam[2], -15.0)
        self.assertFalse(logic.SetBeam(volume, [0.0, 20.0 / 3600, 0.0]))
        # the fields follow the data; applying unchanged fields keeps the
        # full precision of the header
        precise = "0.0055555555555555558"
        volume.SetAttribute("SlicerAstro.BMAJ", precise)
        self.assertAlmostEqual(major.value, 20.0, places=2)
        self.assertTrue(section.applyBeam())
        self.assertEqual(volume.GetAttribute("SlicerAstro.BMAJ"), precise)

        # coordinates of this volume (by default as in the file): one item
        # per frame or axis, the one of the file selected (file icon)
        from vtkAstroCoordinatesPython import vtkAstroFrames as F
        D = slicer.vtkMRMLAstroVolumeDisplayNode
        displayNode = volume.GetAstroVolumeDisplayNode()
        skyFrame = slicer.util.findChild(section, "InfoSkyFrame")
        self.assertEqual(skyFrame.currentText, "FK5 (J2000)")
        texts = [skyFrame.itemText(index) for index in range(skyFrame.count)]
        self.assertIn("FK4 (B1950)", texts)
        self.assertTrue(skyFrame.view().isRowHidden(0))
        preview = lambda name: slicer.util.findChild(section, "InfoPreview" + name).text
        self.assertEqual(preview("LongitudeName"), "RA")
        self.assertIn("h", preview("Longitude"))
        skyFrame.setCurrentIndex(skyFrame.findData(F.Galactic))
        self.assertEqual(displayNode.GetDisplaySkyFrame(), F.Galactic)
        self.assertEqual(displayNode.GetLongitudeName(), "l")
        self.assertEqual(preview("LongitudeName"), "l")
        self.assertEqual(slicer.util.findChild(section, "InfoCoordinateFormat").button(0).text, "dms")
        # the item of the file: as in the file
        skyFrame.setCurrentIndex(skyFrame.findData(F.FK5))
        self.assertEqual(displayNode.GetDisplaySkyFrame(), D.AsInFile)
        coordinateFormat = slicer.util.findChild(section, "InfoCoordinateFormat")
        coordinateFormat.setCurrentIndex(1)
        self.assertFalse(logic.IsRightAscensionSexagesimal(volume))
        self.assertNotIn("h", preview("Longitude"))
        coordinateFormat.setCurrentIndex(0)
        self.assertTrue(logic.IsRightAscensionSexagesimal(volume))
        # spectral axis: the radio velocities of the file; optical velocities
        # (also the definition of the data, for the modules)
        spectralAxis = slicer.util.findChild(section, "InfoSpectralAxis")
        self.assertEqual(spectralAxis.currentText, "Radio velocity")
        self.assertEqual(section.fact("Spectral axis"), "Radio velocity · Barycentric")
        spectralAxis.setCurrentIndex(spectralAxis.findData(D.SpectralAxisOpticalVelocity))
        self.assertTrue(logic.IsOpticalVelocityDefinition(volume))
        self.assertEqual(preview("SpectralName"), "Optical velocity")
        spectralAxis.setCurrentIndex(spectralAxis.findData(D.SpectralAxisRadioVelocity))
        self.assertEqual(displayNode.GetDisplaySpectralAxis(), D.SpectralAxisAsInFile)
        self.assertFalse(logic.IsOpticalVelocityDefinition(volume))
        # spectral frame: LSRK; topocentric not possible (no date and place of
        # the observation): shown as in the file, with why
        spectralFrame = slicer.util.findChild(section, "InfoSpectralFrame")
        self.assertEqual(spectralFrame.currentText, "Barycentric")
        spectralFrame.setCurrentIndex(spectralFrame.findData(F.LSRK))
        self.assertEqual(displayNode.GetDisplaySpectralFrame(), F.LSRK)
        self.assertIn("LSRK", preview("Spectral"))
        status = slicer.util.findChild(section, "InfoCoordinatesStatus")
        self.assertTrue(status.isHidden())
        spectralFrame.setCurrentIndex(spectralFrame.findData(F.Topocentric))
        self.assertFalse(status.isHidden())
        self.assertIn("spectral frame", status.text)
        spectralFrame.setCurrentIndex(spectralFrame.findData(F.Barycentric))
        self.assertEqual(displayNode.GetDisplaySpectralFrame(), D.AsInFile)
        self.assertTrue(status.isHidden())
        # no rest frequency to set: the file has velocities
        self.assertTrue(slicer.util.findChild(section, "InfoRestFrequency").parentWidget().isHidden())
        # a line of the list: list and Apply; "Other frequency…" (and "Other
        # wavelength…"): the field and Apply on a line below the list, so
        # that the row fits the panel
        for listName, fieldName, applyName in (("InfoRestFrequency", "InfoRestFrequencyValue", "InfoApplyRestFrequency"),
                                               ("InfoLine", "InfoLineWavelength", "InfoApplyLine")):
            lines = slicer.util.findChild(section, listName)
            field = slicer.util.findChild(section, fieldName)
            apply = slicer.util.findChild(section, applyName)
            grid = lines.parentWidget().layout()
            lines.setCurrentIndex(0)
            self.assertTrue(field.isHidden())
            self.assertEqual(grid.itemAtPosition(0, 1).widget(), apply)
            lines.setCurrentIndex(lines.count - 1)
            self.assertFalse(field.isHidden())
            self.assertEqual(grid.itemAtPosition(0, 1).widget(), lines)
            self.assertEqual(grid.itemAtPosition(1, 0).widget(), field)
            self.assertEqual(grid.itemAtPosition(1, 1).widget(), apply)
            lines.setCurrentIndex(0)
            self.assertTrue(field.isHidden())
            self.assertEqual(grid.itemAtPosition(0, 1).widget(), apply)

        # FITS keywords, filtered
        total = section.keywordRowCount()
        self.assertGreater(total, 10)
        section.setKeywordFilter("BMAJ")
        self.assertEqual(section.keywordRowCount(), 1)
        section.setKeywordFilter("")
        self.assertEqual(section.keywordRowCount(), total)
        section.setVolumeNode(None)
        self.assertFalse(section.enabled)
        self.assertEqual(section.fact("Object"), "")
        self.delayDisplay("Test passed")
