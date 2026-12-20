import math
import os
import shutil

import numpy as np

import qt
import slicer
from slicer.ScriptedLoadableModule import (
    ScriptedLoadableModule,
    ScriptedLoadableModuleLogic,
    ScriptedLoadableModuleTest,
    ScriptedLoadableModuleWidget,
)

SPEED_OF_LIGHT = 299792458.0
HI_REST_FREQUENCY = 1.420405751768e9
CO_REST_FREQUENCY = 115.2712018e9


class AstroReprojectTest(ScriptedLoadableModule):
    def __init__(self, parent):
        ScriptedLoadableModule.__init__(self, parent)
        self.parent.title = "Astro Reproject Test"
        self.parent.categories = ["Testing.TestCases"]
        self.parent.dependencies = ["AstroVolume", "AstroReproject"]
        self.parent.contributors = ["Davide Punzo (Kapteyn Astronomical Institute)"]
        self.parent.helpText = """
Tests of the AstroReproject engine on synthetic data with an analytic truth:
identity, rotation and projection changes (SIN, TAN, ZEA, AIT, ARC, STG, CAR),
celestial frames, the reproduction properties of the interpolation kernels
(Keys 1981), flux conservation (area average, exact overlap, Jy/pixel
interpolation), coverage, grids (union, intersection, resampling, manual),
spectral regridding (nearest, linear, cubic, channel overlap; frequency, radio,
optical and relativistic velocities; the kinematic frames of the FITS WCS
paper III, derived from their published definitions; velocity matching of
different lines), linear mosaics (Sault et al. 1996: every combination and
input type, Gaussian, Airy and volume primary beams, noise weights, the
sensitivity image against the measured noise, the Sault image), common and
target beams (Wild 1970; peak, flux and shape of point sources; units).
"""
        self.parent.hidden = True


class AstroReprojectTestWidget(ScriptedLoadableModuleWidget):
    pass


class AstroReprojectTestLogic(ScriptedLoadableModuleLogic):
    pass


def voxelArray(volumeNode):
    """Zero-copy (z, y, x) view on the voxels of an (astro) volume node."""
    from vtk.util.numpy_support import vtk_to_numpy
    imageData = volumeNode.GetImageData()
    dims = imageData.GetDimensions()
    return vtk_to_numpy(imageData.GetPointData().GetScalars()).reshape(dims[2], dims[1], dims[0])


def fitsCard(key, value=None):
    """80-character header card."""
    if value is None:
        return key.ljust(80)[:80]
    if isinstance(value, bool):
        text = ("T" if value else "F").rjust(20)
    elif isinstance(value, (int, np.integer)):
        text = str(int(value)).rjust(20)
    elif isinstance(value, (float, np.floating)):
        text = repr(float(value)).upper().rjust(20)
    else:
        text = ("'" + str(value).replace("'", "''").ljust(8) + "'").ljust(20)
    return f"{key:8s}= {text}"[:80].ljust(80)


def writeFITS(path, data, cards):
    """Single float image HDU with the WCS cards (list of (key, value))."""
    header = [("SIMPLE", True), ("BITPIX", -32), ("NAXIS", data.ndim)]
    header += [(f"NAXIS{axis}", size) for axis, size in enumerate(reversed(data.shape), start=1)]
    text = "".join(fitsCard(*card) for card in header + list(cards)) + "END".ljust(80)
    text += " " * (-len(text) % 2880)
    payload = np.ascontiguousarray(data, dtype=">f4").tobytes()
    with open(path, "wb") as f:
        f.write(text.encode("ascii") + payload + b"\0" * (-len(payload) % 2880))


def angularDistance(lon1, lat1, lon2, lat2):
    """Great-circle distance (degrees)."""
    lon1, lat1, lon2, lat2 = (math.radians(v) for v in (lon1, lat1, lon2, lat2))
    s = (math.sin((lat2 - lat1) / 2.) ** 2 +
         math.cos(lat1) * math.cos(lat2) * math.sin((lon2 - lon1) / 2.) ** 2)
    return math.degrees(2. * math.asin(min(1., math.sqrt(s))))


def gaussianSource(lon0, lat0, fwhm, peak=1.):
    """Circular Gaussian on the sky (degrees)."""
    sigma = fwhm / (2. * math.sqrt(2. * math.log(2.)))
    return lambda lon, lat: peak * math.exp(-0.5 * (angularDistance(lon, lat, lon0, lat0) / sigma) ** 2)


def ellipticalSource(lon0, lat0, major, minor, pa, peak=1.):
    """Elliptical Gaussian (FWHM major, minor in degrees; position angle of
    the major axis from north through east) on the tangent plane."""
    s1, s2 = (v / (2. * math.sqrt(2. * math.log(2.))) for v in (major, minor))
    angle = math.radians(pa)

    def source(lon, lat):
        east = (lon - lon0) * math.cos(math.radians(lat0))
        north = lat - lat0
        along = east * math.sin(angle) + north * math.cos(angle)
        across = east * math.cos(angle) - north * math.sin(angle)
        return peak * math.exp(-0.5 * ((along / s1) ** 2 + (across / s2) ** 2))
    return source


def besselJ1(x):
    """Bessel function of the first kind J1, from its power series
    sum_m (-1)^m (x/2)^(2m+1) / (m! (m+1)!) (Abramowitz & Stegun 9.1.10): an
    evaluation independent of the polynomial approximations of the engine."""
    total, term = 0., x / 2.
    for m in range(60):
        total += term
        term *= -(x / 2.) ** 2 / ((m + 1) * (m + 2))
    return total


def gaussianPrimaryBeam(distance, frequency, dish, factor=1.13):
    """Gaussian primary beam (distance in degrees), FWHM = factor lambda / D."""
    fwhm = math.degrees(factor * SPEED_OF_LIGHT / frequency / dish)
    return math.exp(-4. * math.log(2.) * (distance / fwhm) ** 2)


def airyPrimaryBeam(distance, frequency, dish):
    """Primary beam of a uniformly illuminated circular aperture:
    (2 J1(x) / x)^2, x = pi D sin(rho) / lambda (FWHM 1.029 lambda / D)."""
    x = math.pi * dish * math.sin(math.radians(distance)) * frequency / SPEED_OF_LIGHT
    return 1. if x < 1.e-8 else (2. * besselJ1(x) / x) ** 2


def celestialCards(projection="SIN", lon="RA--", lat="DEC-", crval=(180., 30.), crpix=(32.5, 32.5),
                   cdelt=(-0.002, 0.002), crota=None, frame=(("RADESYS", "FK5"), ("EQUINOX", 2000.))):
    cards = [("CTYPE1", f"{lon}-{projection}"), ("CRVAL1", crval[0]), ("CDELT1", cdelt[0]),
             ("CRPIX1", crpix[0]), ("CUNIT1", "deg"),
             ("CTYPE2", f"{lat}-{projection}"), ("CRVAL2", crval[1]), ("CDELT2", cdelt[1]),
             ("CRPIX2", crpix[1]), ("CUNIT2", "deg")]
    if crota is not None:
        cards.append(("CROTA2", crota))
    return cards + list(frame)


class AstroReprojectTestTest(ScriptedLoadableModuleTest):
    def setUp(self):
        slicer.mrmlScene.Clear(0)
        self.directory = os.path.join(slicer.app.temporaryPath, "AstroReprojectTest")
        if os.path.isdir(self.directory):
            shutil.rmtree(self.directory)
        os.makedirs(self.directory)
        self.logic = slicer.modules.astroreproject.logic()

    def runTest(self):
        for test in (self.test_Identity, self.test_RotationAndProjection, self.test_CelestialFrames,
                     self.test_FluxConservation, self.test_ResampleFactors, self.test_SpectralAxes,
                     self.test_SpectralFrames, self.test_VelocityMatching, self.test_SpectralOverlap,
                     self.test_Mosaic, self.test_CommonBeam, self.test_TargetBeam, self.test_ManualGrid,
                     self.test_InputsAndOutputs, self.test_Widget, self.test_WidgetChannelsCoveringInputs,
                     self.test_OutputLargerThanMemory, self.test_InterpolationKernels, self.test_Projections,
                     self.test_UnionAndIntersection, self.test_SpectralInterpolation,
                     self.test_SpectralUnionAndIntersection, self.test_RelativisticVelocity,
                     self.test_KinematicFrames, self.test_JyPerPixelInterpolation, self.test_MinimumCoverage,
                     self.test_MosaicCombinations, self.test_MosaicUnits, self.test_AiryPrimaryBeam, self.test_PrimaryBeamVolume,
                     self.test_NoiseWeighting, self.test_SensitivityAndSault, self.test_CommonBeamMosaic,
                     self.test_BeamsAndUnits, self.test_ObservationTime, self.test_EclipticFrame,
                     self.test_OutputFrames, self.test_ContinuumPrimaryBeam, self.test_ChannelOverlapBlanks,
                     self.test_Distortion, self.test_ErrorsAndWarnings, self.test_NoiseAfterChannelResampling,
                     self.test_NoiseAfterConvolution, self.test_PointingOfNonEquatorialData, self.test_Cancel):
            self.setUp()
            test()

    #
    # helpers
    #

    def volume(self, name, shape, cards, model=None, spectralModel=None):
        """Astro volume of shape (z, y, x) with the WCS cards; voxels: model(lon,
        lat) (degrees) times spectralModel(v) (display spectral value of the
        channel, m/s), evaluated at the world coordinates of each voxel."""
        data = np.zeros(shape, dtype=np.float32)
        path = os.path.join(self.directory, name + ".fits")
        writeFITS(path, data if len(shape) == 3 else data[0], cards)
        node = slicer.util.loadVolume(path)
        self.assertIsNotNone(node, name)
        node.SetName(name)
        if model is not None:
            voxels = voxelArray(node)
            nz, ny, nx = voxels.shape
            plane = np.zeros((ny, nx))
            for j in range(ny):
                for i in range(nx):
                    world = self.world(node, (i, j, 0))
                    plane[j, i] = model(world[0], world[1])
            spectrum = np.ones(nz)
            if spectralModel is not None:
                for k in range(nz):
                    spectrum[k] = spectralModel(self.world(node, (0, 0, k))[2])
            voxels[:] = (spectrum[:, None, None] * plane[None, :, :]).astype(np.float32)
            node.GetImageData().Modified()
            node.UpdateRangeAttributes()
        return node

    def world(self, node, ijk):
        world = [0., 0., 0.]
        self.assertTrue(node.GetAstroVolumeDisplayNode().GetReferenceSpace([float(v) for v in ijk], world))
        return world

    def parameters(self, inputs, **values):
        """Parameters node (not in the scene) with the inputs and values
        (name: value, e.g. SpatialGridMode=...)."""
        pnode = slicer.vtkMRMLAstroReprojectParametersNode()
        pnode.SetInputVolumeNodeIDs(";".join(node.GetID() for node in inputs))
        pnode.SetInputVolumeNodeID(inputs[0].GetID())
        for key, value in values.items():
            getattr(pnode, "Set" + key)(value)
        return pnode

    def reproject(self, pnode):
        success = self.logic.Reproject(pnode)
        self.assertTrue(success, self.logic.GetLastError())
        output = slicer.mrmlScene.GetNodeByID(pnode.GetOutputVolumeNodeID())
        self.assertIsNotNone(output)
        return output

    def compareWithModel(self, node, model, tolerance, spectralModel=None, step=3, margin=4):
        """Max |voxel - model| over the non-blank voxels (sampled every step
        pixels, margin pixels from the edges) below tolerance; returns the
        number of compared voxels."""
        voxels = voxelArray(node)
        nz, ny, nx = voxels.shape
        compared = 0
        worst = 0.
        for k in range(nz):
            spectral = spectralModel(self.world(node, (0, 0, k))[2]) if spectralModel else 1.
            for j in range(margin, ny - margin, step):
                for i in range(margin, nx - margin, step):
                    value = float(voxels[k, j, i])
                    if math.isnan(value):
                        continue
                    world = self.world(node, (i, j, k))
                    worst = max(worst, abs(value - spectral * model(world[0], world[1])))
                    compared += 1
        self.assertGreater(compared, 0)
        self.assertLess(worst, tolerance, f"{node.GetName()}: max error {worst}")
        return compared

    def pixelArea(self, node):
        """Pixel solid angle at the reference pixel (deg^2)."""
        return abs(float(node.GetAttribute("SlicerAstro.CDELT1")) * float(node.GetAttribute("SlicerAstro.CDELT2")))

    def fill(self, node, values):
        """Voxels of node set to values (z, y, x)."""
        voxels = voxelArray(node)
        voxels[:] = np.asarray(values, dtype=np.float32).reshape(voxels.shape)
        node.GetImageData().Modified()
        node.UpdateRangeAttributes()

    def skyPlane(self, node):
        """World coordinates (degrees) of the pixel centres: lon, lat (y, x)."""
        dims = node.GetImageData().GetDimensions()
        lon = np.zeros((dims[1], dims[0]))
        lat = np.zeros((dims[1], dims[0]))
        for j in range(dims[1]):
            for i in range(dims[0]):
                world = self.world(node, (i, j, 0))
                lon[j, i], lat[j, i] = world[0], world[1]
        return lon, lat

    def spectralValue(self, node, channel):
        """Value of the spectral axis (FITS units) at a channel (from 0), from
        the WCS attributes of the output."""
        crval = float(node.GetAttribute("SlicerAstro.CRVAL3"))
        cdelt = float(node.GetAttribute("SlicerAstro.CDELT3"))
        crpix = float(node.GetAttribute("SlicerAstro.CRPIX3"))
        return crval + (channel + 1. - crpix) * cdelt

    def lineCentre(self, node, i, j):
        """Display spectral value (m/s) of the intensity-weighted line centre at pixel (i, j)."""
        spectrum = np.nan_to_num(voxelArray(node)[:, j, i].astype(float))
        values = np.array([self.world(node, (i, j, k))[2] for k in range(len(spectrum))])
        return float(np.sum(spectrum * values) / np.sum(spectrum))

    #
    # tests
    #

    def test_Identity(self):
        """Reprojection on the own grid: the voxels are unchanged (every method)."""
        self.delayDisplay("Identity")
        model = gaussianSource(180.01, 30.005, 0.02)
        node = self.volume("identity", (1, 40, 48), celestialCards(crpix=(24.5, 20.5)), model)
        # blank pixels: blank in the output, their neighbours unchanged
        voxelArray(node)[0, 18:22, 20:25] = np.nan
        node.GetImageData().Modified()
        P = slicer.vtkMRMLAstroReprojectParametersNode
        for method in (P.NearestNeighbour, P.Bilinear, P.Bicubic, P.Lanczos3, P.AreaAverage, P.ExactOverlap):
            pnode = self.parameters([node], ReferenceVolumeNodeID=node.GetID(),
                                    SpatialGridMode=P.SpatialReference, InterpolationOrder=method)
            output = self.reproject(pnode)
            self.assertEqual(output.GetImageData().GetDimensions(), node.GetImageData().GetDimensions())
            np.testing.assert_allclose(voxelArray(output), voxelArray(node), rtol=0., atol=2.e-6, equal_nan=True,
                                       err_msg=f"method {method}")
            slicer.mrmlScene.RemoveNode(output)

    def test_RotationAndProjection(self):
        """A source reprojected from SIN (north up) on a rotated TAN grid with
        other pixel sizes: the voxels follow the sky model; the source keeps
        its position."""
        self.delayDisplay("Rotation and projection")
        model = gaussianSource(180.0, 30.0, 0.03)
        node = self.volume("sin", (1, 64, 64), celestialCards(), model)
        reference = self.volume("tan", (1, 50, 56), celestialCards(projection="TAN", crpix=(28.5, 25.5),
                                                                   cdelt=(-0.0025, 0.0025), crota=30.))
        P = slicer.vtkMRMLAstroReprojectParametersNode
        for method, tolerance in ((P.Bilinear, 0.02), (P.Bicubic, 0.006), (P.Lanczos3, 0.006)):
            pnode = self.parameters([node], ReferenceVolumeNodeID=reference.GetID(),
                                    SpatialGridMode=P.SpatialReference, InterpolationOrder=method)
            output = self.reproject(pnode)
            self.assertEqual(output.GetImageData().GetDimensions(), (56, 50, 1))
            self.assertAlmostEqual(float(output.GetAttribute("SlicerAstro.CROTA2")), 30., places=6)
            self.compareWithModel(output, model, tolerance)
            slicer.mrmlScene.RemoveNode(output)

    def test_CelestialFrames(self):
        """Galactic (CAR) data on an equatorial FK5 grid and on an FK4 B1950
        grid: the source positions are converted (vtkAstroFrames)."""
        self.delayDisplay("Celestial frames")
        from vtkAstroCoordinatesPython import vtkAstroFrames
        # a source near (l, b) = (120, 10), in the equatorial frames
        lon0, lat0 = 120.0, 10.0
        equatorial = [0., 0.]
        vtkAstroFrames.ConvertCelestial(lon0, lat0, vtkAstroFrames.Galactic, 0., vtkAstroFrames.FK5, 2000.,
                                        51544.5, equatorial)
        galactic = self.volume("galactic", (1, 64, 64),
                               celestialCards(projection="CAR", lon="GLON", lat="GLAT", crval=(lon0, lat0),
                                              frame=()),
                               gaussianSource(lon0, lat0, 0.03))
        P = slicer.vtkMRMLAstroReprojectParametersNode
        fk5 = self.volume("fk5", (1, 48, 48), celestialCards(crval=tuple(equatorial), crpix=(24.5, 24.5)))
        output = self.reproject(self.parameters([galactic], ReferenceVolumeNodeID=fk5.GetID(),
                                                SpatialGridMode=P.SpatialReference, InterpolationOrder=P.Bicubic))
        self.compareWithModel(output, gaussianSource(equatorial[0], equatorial[1], 0.03), 0.006)

        b1950 = [0., 0.]
        vtkAstroFrames.ConvertCelestial(lon0, lat0, vtkAstroFrames.Galactic, 0., vtkAstroFrames.FK4, 1950.,
                                        33281.923, b1950)
        fk4 = self.volume("fk4", (1, 48, 48),
                          celestialCards(crval=tuple(b1950), crpix=(24.5, 24.5),
                                         frame=(("RADESYS", "FK4"), ("EQUINOX", 1950.))))
        output = self.reproject(self.parameters([galactic], ReferenceVolumeNodeID=fk4.GetID(),
                                                SpatialGridMode=P.SpatialReference, InterpolationOrder=P.Bicubic))
        self.compareWithModel(output, gaussianSource(b1950[0], b1950[1], 0.03), 0.006)

    def test_FluxConservation(self):
        """Jy/pixel data on 2.5 times larger pixels: the total flux is kept by
        the area average and the exact overlap; Jy/beam data keep their
        surface brightness."""
        self.delayDisplay("Flux conservation")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        model = gaussianSource(180.003, 29.998, 0.025)
        node = self.volume("jypix", (1, 64, 64), celestialCards() + [("BUNIT", "JY/PIXEL")], model)
        total = float(np.nansum(voxelArray(node)))
        for method in (P.AreaAverage, P.ExactOverlap):
            output = self.reproject(self.parameters([node], SpatialGridMode=P.SpatialResample,
                                                    SpatialResampleFactor=2.5, InterpolationOrder=method))
            self.assertEqual(output.GetImageData().GetDimensions()[:2], (26, 26))
            self.assertAlmostEqual(float(np.nansum(voxelArray(output))) / total, 1., delta=2.e-3,
                                   msg=f"method {method}")
            slicer.mrmlScene.RemoveNode(output)

        beam = self.volume("jybeam", (1, 64, 64), celestialCards() + [("BUNIT", "JY/BEAM"), ("BMAJ", 0.01),
                                                                      ("BMIN", 0.01), ("BPA", 0.)], model)
        for method in (P.AreaAverage, P.ExactOverlap):
            output = self.reproject(self.parameters([beam], SpatialGridMode=P.SpatialResample,
                                                    SpatialResampleFactor=2.5, InterpolationOrder=method))
            ratio = self.pixelArea(output) / self.pixelArea(beam)
            self.assertAlmostEqual(float(np.nansum(voxelArray(output))) * ratio /
                                   float(np.nansum(voxelArray(beam))), 1., delta=2.e-3)
            slicer.mrmlScene.RemoveNode(output)

    def test_ResampleFactors(self):
        """Smaller pixels (factor 0.5) and wider channels (factor 2): sizes,
        pixel steps and the reference position."""
        self.delayDisplay("Resample factors")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        cards = celestialCards(crpix=(16.5, 12.5)) + [
            ("CTYPE3", "VRAD"), ("CRVAL3", 1000.), ("CDELT3", 5000.), ("CRPIX3", 1.), ("CUNIT3", "m/s"),
            ("RESTFREQ", HI_REST_FREQUENCY), ("SPECSYS", "BARYCENT")]
        node = self.volume("cube", (9, 24, 32), cards, gaussianSource(180., 30., 0.02),
                           lambda v: math.exp(-0.5 * ((v - 21000.) / 8000.) ** 2))
        output = self.reproject(self.parameters([node], SpatialGridMode=P.SpatialResample,
                                                SpatialResampleFactor=0.5, SpectralGridMode=P.SpectralResample,
                                                SpectralResampleFactor=2.))
        self.assertEqual(output.GetImageData().GetDimensions(), (64, 48, 5))
        self.assertAlmostEqual(float(output.GetAttribute("SlicerAstro.CDELT1")), -0.001, places=12)
        self.assertAlmostEqual(float(output.GetAttribute("SlicerAstro.CDELT3")), 10000., places=6)
        # the same sky position at the centre of input pixel (16, 12) and of output pixel (32.5, 24.5)
        inputWorld = self.world(node, (15., 11., 0.))
        outputWorld = self.world(output, (30.5, 22.5, 0.))
        self.assertAlmostEqual(inputWorld[0], outputWorld[0], places=9)
        self.assertAlmostEqual(inputWorld[1], outputWorld[1], places=9)
        # the first wide channel covers input channels 0 and 1
        self.assertAlmostEqual(self.world(output, (0, 0, 0))[2], 3500., places=3)

    def test_SpectralAxes(self):
        """A line in a VRAD cube regridded on FREQ, VOPT and WAVE channels: the
        line centre stays at the same velocity."""
        self.delayDisplay("Spectral axes")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        cards = celestialCards(crpix=(4.5, 4.5)) + [
            ("CTYPE3", "VRAD"), ("CRVAL3", 100000.), ("CDELT3", 2000.), ("CRPIX3", 1.), ("CUNIT3", "m/s"),
            ("RESTFREQ", HI_REST_FREQUENCY), ("SPECSYS", "BARYCENT")]
        v0 = 160000.
        node = self.volume("line", (64, 8, 8), cards, lambda lon, lat: 1.,
                           lambda v: math.exp(-0.5 * ((v - v0) / 10000.) ** 2))
        self.assertAlmostEqual(self.lineCentre(node, 4, 4), v0, delta=50.)
        c = SPEED_OF_LIGHT
        f0 = HI_REST_FREQUENCY
        for spectralType, start, step in (("FREQ", f0 * (1. - 110000. / c), -8.e3),
                                          ("VOPT", 110000., 2100.),
                                          ("WAVE", c / f0 * (1. + 110000. / c), 1.5e-6)):
            pnode = self.parameters([node], SpatialGridMode=P.SpatialInput, SpectralGridMode=P.SpectralManual,
                                    SpectralType=spectralType,
                                    SpectralFrame="BARYCENT", RestFrequency=f0, SpectralStart=start,
                                    SpectralStep=step, SpectralCount=60, SpectralMethod=P.SpectralCubic)
            output = self.reproject(pnode)
            self.assertEqual(output.GetImageData().GetDimensions()[2], 60)
            # display axis: radio velocity for FREQ, optical velocity for VOPT/WAVE
            centre = self.lineCentre(output, 4, 4)
            vrad = centre if spectralType == "FREQ" else c * (1. - 1. / (1. + centre / c))
            self.assertAlmostEqual(vrad, v0, delta=300., msg=spectralType)
            # the keywords every cube has (vtkFITSReader), read by the other
            # modules (e.g. Modeling): the second reference of the spectral
            # axis no longer applies to the resampled axis
            self.assertEqual(output.GetAttribute("SlicerAstro.DUNIT3"), "NONE", spectralType)
            self.assertEqual(output.GetAttribute("SlicerAstro.DRVAL3"), "0.", spectralType)
            slicer.mrmlScene.RemoveNode(output)

    def test_SpectralFrames(self):
        """Barycentric data on an LSRK axis: the line moves by the LSRK
        velocity of the source direction (vtkAstroFrames)."""
        self.delayDisplay("Spectral frames")
        from vtkAstroCoordinatesPython import vtkAstroFrames
        P = slicer.vtkMRMLAstroReprojectParametersNode
        c = SPEED_OF_LIGHT
        f0 = HI_REST_FREQUENCY
        cards = celestialCards(crval=(270., 30.), crpix=(4.5, 4.5)) + [
            ("CTYPE3", "FREQ"), ("CRVAL3", 1.42e9), ("CDELT3", -1.e4), ("CRPIX3", 1.), ("CUNIT3", "Hz"),
            ("RESTFREQ", f0), ("SPECSYS", "BARYCENT")]
        fLine = 1.4196e9
        node = self.volume("bary", (100, 8, 8), cards, lambda lon, lat: 1.,
                           lambda v: math.exp(-0.5 * ((f0 * (1. - v / c) - fLine) / 4.e4) ** 2))
        pnode = self.parameters([node], SpatialGridMode=P.SpatialInput, SpectralGridMode=P.SpectralInput,
                                SpectralFrame="LSRK")
        self.assertTrue(self.logic.SetManualGridFromInput(pnode, False, True, False), self.logic.GetLastError())
        pnode.SetSpectralGridMode(P.SpectralManual)
        pnode.SetSpectralFrame("LSRK")
        output = self.reproject(pnode)
        self.assertEqual(output.GetAttribute("SlicerAstro.SPECSYS"), "LSRK")
        world = self.world(node, (4, 4, 0))
        import vtk
        lsrk = vtk.reference(0.)
        self.assertTrue(vtkAstroFrames.ConvertFrequency(fLine, vtkAstroFrames.Barycentric, vtkAstroFrames.LSRK,
                                                        world[0], world[1], 51544.5, (0., 0., 0.), lsrk))
        expected = c * (1. - float(lsrk) / f0)
        self.assertAlmostEqual(self.lineCentre(output, 4, 4), expected, delta=100.)
        self.assertGreater(abs(expected - c * (1. - fLine / f0)), 5000.)

    def test_VelocityMatching(self):
        """A CO cube on the channels of an HI cube: matched by velocity (each
        cube with its rest frequency) the lines align; matched by frequency
        the CO data are outside the HI band."""
        self.delayDisplay("Velocity matching")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        c = SPEED_OF_LIGHT
        v0 = 250000.
        line = lambda v: math.exp(-0.5 * ((v - v0) / 15000.) ** 2)

        def cube(name, f0, df):
            cards = celestialCards(crpix=(4.5, 4.5)) + [
                ("CTYPE3", "FREQ"), ("CRVAL3", f0 * (1. - 150000. / c)), ("CDELT3", -df), ("CRPIX3", 1.),
                ("CUNIT3", "Hz"), ("RESTFREQ", f0), ("SPECSYS", "BARYCENT")]
            return self.volume(name, (50, 8, 8), cards, lambda lon, lat: 1., line)

        hi = cube("hi", HI_REST_FREQUENCY, 2.e4)
        co = cube("co", CO_REST_FREQUENCY, 1.5e6)
        output = self.reproject(self.parameters([co], ReferenceVolumeNodeID=hi.GetID(), SpatialGridMode=P.SpatialInput,
                                                SpectralGridMode=P.SpectralReference,
                                                SpectralMatching=P.MatchVelocity))
        self.assertEqual(output.GetImageData().GetDimensions()[2], 50)
        self.assertAlmostEqual(self.lineCentre(output, 4, 4), self.lineCentre(hi, 4, 4), delta=500.)
        slicer.mrmlScene.RemoveNode(output)
        pnode = self.parameters([co], ReferenceVolumeNodeID=hi.GetID(), SpatialGridMode=P.SpatialInput,
                                SpectralGridMode=P.SpectralReference,
                                SpectralMatching=P.MatchFrequency)
        success = self.logic.Reproject(pnode)
        if success:
            output = slicer.mrmlScene.GetNodeByID(pnode.GetOutputVolumeNodeID())
            self.assertTrue(np.all(np.isnan(voxelArray(output))))

    def test_SpectralOverlap(self):
        """Channels 3 times wider (channel overlap): the integrated flux and
        the mean noise level are kept, the noise drops by sqrt(3)."""
        self.delayDisplay("Spectral overlap")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        cards = celestialCards(crpix=(8.5, 8.5)) + [
            ("CTYPE3", "VRAD"), ("CRVAL3", 0.), ("CDELT3", 1000.), ("CRPIX3", 1.), ("CUNIT3", "m/s"),
            ("RESTFREQ", HI_REST_FREQUENCY), ("SPECSYS", "BARYCENT")]
        node = self.volume("noise", (90, 16, 16), cards)
        rng = np.random.default_rng(3)
        voxels = voxelArray(node)
        voxels[:] = rng.normal(1., 1., voxels.shape).astype(np.float32)
        node.GetImageData().Modified()
        output = self.reproject(self.parameters([node], SpatialGridMode=P.SpatialInput, SpectralGridMode=P.SpectralResample,
                                                SpectralResampleFactor=3., SpectralMethod=P.SpectralAuto))
        result = voxelArray(output)
        self.assertEqual(result.shape[0], 30)
        np.testing.assert_allclose(result.sum(axis=0) * 3., voxels.sum(axis=0), rtol=1.e-4)
        self.assertAlmostEqual(float(np.std(result)) * math.sqrt(3.), float(np.std(voxels)), delta=0.05)

    def test_Mosaic(self):
        """Two overlapping pointings of the same sky (primary beam corrected,
        Gaussian primary beams): the optimal mosaic is the sky model and the
        weight is sum(A^2) (Sault et al. 1996)."""
        self.delayDisplay("Mosaic")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        c = SPEED_OF_LIGHT
        frequency = 1.4e9
        model = lambda lon, lat: 0.5 + gaussianSource(180., 30., 0.15)(lon, lat)
        cards = lambda ra: (celestialCards(crval=(ra, 30.), crpix=(32.5, 32.5), cdelt=(-0.01, 0.01)) +
                            [("CTYPE3", "FREQ"), ("CRVAL3", frequency), ("CDELT3", 1.e5), ("CRPIX3", 1.),
                             ("CUNIT3", "Hz"), ("RESTFREQ", HI_REST_FREQUENCY), ("SPECSYS", "BARYCENT"),
                             ("OBSRA", ra), ("OBSDEC", 30.), ("BUNIT", "JY/BEAM")])
        east = self.volume("east", (1, 64, 64), cards(180.2), model)
        west = self.volume("west", (1, 64, 64), cards(179.8), model)
        dish = 25.
        fwhm = math.degrees(1.13 * c / frequency / dish)
        pnode = self.parameters([east, west], SpatialGridMode=P.SpatialUnion, CelestialFrame="FK5",
                                Projection="SIN", PixelSizeX=36., PixelSizeY=36., Combination=P.CombineOptimal,
                                InputCorrection=P.FluxCorrect, PrimaryBeamModel=P.GaussianPrimaryBeam, DishDiameter=dish, PrimaryBeamFactor=1.13,
                                PrimaryBeamCutoff=0.2, InputNoises="0.01;0.02", ComputeWeight=1, ComputeSensitivity=1, SaultImage=1,
                                SaultFraction=0.1)
        output = self.reproject(pnode)
        self.compareWithModel(output, model, 2.e-2, margin=2)
        weight = slicer.mrmlScene.GetNodeByID(pnode.GetWeightVolumeNodeID())
        self.assertIsNotNone(weight)
        self.assertIsNotNone(slicer.mrmlScene.GetNodeByID(pnode.GetSensitivityVolumeNodeID()))
        self.assertIsNotNone(slicer.mrmlScene.GetNodeByID(pnode.GetSaultVolumeNodeID()))
        # the union covers both pointings: wider than one
        self.assertGreater(output.GetImageData().GetDimensions()[0], 70)

        def beam(node, ra, world):
            """Primary beam of a pointing (0 below the cutoff or outside its data)."""
            ijk = [0., 0., 0.]
            node.GetAstroVolumeDisplayNode().GetIJKSpace(world, ijk)
            dims = node.GetImageData().GetDimensions()
            if not (-0.5 <= ijk[0] <= dims[0] - 0.5 and -0.5 <= ijk[1] <= dims[1] - 0.5):
                return 0.
            sigma = fwhm / (2. * math.sqrt(2. * math.log(2.)))
            a = math.exp(-0.5 * (angularDistance(world[0], world[1], ra, 30.) / sigma) ** 2)
            return a if a >= 0.2 else 0.
        weights = voxelArray(weight)
        ny, nx = weights.shape[1:]
        for i, j in ((nx // 2, ny // 2), (nx // 3, ny // 2), (nx // 4, ny // 3), (2 * nx // 3, 2 * ny // 3)):
            world = self.world(weight, (i, j, 0))
            expected = beam(east, 180.2, world) ** 2 + beam(west, 179.8, world) ** 2
            self.assertAlmostEqual(float(weights[0, j, i]), expected, delta=0.01, msg=f"pixel {i} {j}")

    def test_CommonBeam(self):
        """Common beam of a circular and an elongated beam (CASA algorithm):
        every beam deconvolves from it and it is close to the smallest
        enclosing ellipse."""
        self.delayDisplay("Common beam")
        import vtk
        from vtkAstroReprojectPython import vtkAstroBeams
        beams = vtk.vtkDoubleArray()
        beams.SetNumberOfComponents(3)
        for beam in ((3., 3., 0.), (4., 2., 0.), (3.5, 1.5, 60.)):
            beams.InsertNextTuple3(*beam)
        common = [0., 0., 0.]
        self.assertTrue(vtkAstroBeams.CommonBeam(beams, common))
        self.assertGreaterEqual(common[0], 4. - 1.e-9)
        self.assertGreaterEqual(common[1], 3. - 1.e-9)
        self.assertLess(common[0] * common[1], 1.25 * 4. * 3.)
        for index in range(beams.GetNumberOfTuples()):
            kernel = [0., 0., 0.]
            self.assertNotEqual(vtkAstroBeams.Deconvolve(common, beams.GetTuple3(index), kernel),
                                vtkAstroBeams.NotDeconvolvable)
        # equal beams: the beam itself
        beams.Reset()
        beams.InsertNextTuple3(5., 3., 20.)
        beams.InsertNextTuple3(5., 3., 20.)
        self.assertTrue(vtkAstroBeams.CommonBeam(beams, common))
        np.testing.assert_allclose(common, (5., 3., 20.), atol=1.e-6)
        # convolution and deconvolution are inverse
        convolved = [0., 0., 0.]
        vtkAstroBeams.Convolve((5., 3., 20.), (4., 2., -30.), convolved)
        back = [0., 0., 0.]
        self.assertEqual(vtkAstroBeams.Deconvolve(convolved, (4., 2., -30.), back), vtkAstroBeams.Deconvolved)
        np.testing.assert_allclose(back[:2], (5., 3.), atol=1.e-6)
        self.assertAlmostEqual((back[2] - 20. + 90.) % 180. - 90., 0., places=5)

    def test_TargetBeam(self):
        """A point source convolved to a twice larger beam: the peak is kept in
        Jy/beam; Jy/pixel data become Jy/beam with the total flux as peak."""
        self.delayDisplay("Target beam")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        beam = 0.012
        source = gaussianSource(180., 30., beam)
        node = self.volume("point", (1, 64, 64),
                           celestialCards() + [("BUNIT", "JY/BEAM"), ("BMAJ", beam), ("BMIN", beam), ("BPA", 0.)],
                           source)
        output = self.reproject(self.parameters([node], SpatialGridMode=P.SpatialInput, ResolutionMode=P.ResolutionTarget,
                                                TargetBeamMajor=2. * beam * 3600., TargetBeamMinor=2. * beam * 3600.,
                                                TargetBeamPA=0.))
        self.assertAlmostEqual(float(np.nanmax(voxelArray(output))), 1., delta=0.02)
        self.assertAlmostEqual(float(output.GetAttribute("SlicerAstro.BMAJ")), 2. * beam, places=9)
        slicer.mrmlScene.RemoveNode(output)
        # target beam close to the beam of the data (kernel much smaller than
        # a pixel): the data are almost unchanged
        output = self.reproject(self.parameters([node], SpatialGridMode=P.SpatialInput, ResolutionMode=P.ResolutionTarget,
                                                TargetBeamMajor=1.01 * beam * 3600., TargetBeamMinor=beam * 3600.,
                                                TargetBeamPA=0.))
        np.testing.assert_allclose(voxelArray(output), voxelArray(node), atol=0.02)
        slicer.mrmlScene.RemoveNode(output)

        # rotated elliptical beam (rotated kernel: FFT convolution) to a large
        # circular beam: a point source becomes the circular target beam
        major, minor, pa = 0.012, 0.006, 30.
        def ellipse(lon, lat):
            east = (lon - 180.) * math.cos(math.radians(30.))
            north = lat - 30.
            along = east * math.sin(math.radians(pa)) + north * math.cos(math.radians(pa))
            across = east * math.cos(math.radians(pa)) - north * math.sin(math.radians(pa))
            s1, s2 = (v / (2. * math.sqrt(2. * math.log(2.))) for v in (major, minor))
            return math.exp(-0.5 * ((along / s1) ** 2 + (across / s2) ** 2))
        rotated = self.volume("rotatedbeam", (1, 96, 96), celestialCards(crpix=(48.5, 48.5)) +
                              [("BUNIT", "JY/BEAM"), ("BMAJ", major), ("BMIN", minor), ("BPA", pa)], ellipse)
        target = 0.04
        output = self.reproject(self.parameters([rotated], SpatialGridMode=P.SpatialInput,
                                                ResolutionMode=P.ResolutionTarget, TargetBeamMajor=target * 3600.,
                                                TargetBeamMinor=target * 3600., TargetBeamPA=0.))
        result = np.nan_to_num(voxelArray(output)[0].astype(float))
        self.assertAlmostEqual(float(result.max()), 1., delta=0.02)
        y, x = np.mgrid[0:result.shape[0], 0:result.shape[1]]
        total = result.sum()
        cx, cy = (result * x).sum() / total, (result * y).sum() / total
        sxx = (result * (x - cx) ** 2).sum() / total
        syy = (result * (y - cy) ** 2).sum() / total
        sxy = (result * (x - cx) * (y - cy)).sum() / total
        expected = (target / 0.002 / (2. * math.sqrt(2. * math.log(2.)))) ** 2
        self.assertAlmostEqual(sxx / expected, 1., delta=0.03)
        self.assertAlmostEqual(syy / expected, 1., delta=0.03)
        self.assertLess(abs(sxy) / expected, 0.01)

        pixels = self.volume("pixels", (1, 64, 64), celestialCards() + [("BUNIT", "JY/PIXEL")], source)
        total = float(np.nansum(voxelArray(pixels)))
        output = self.reproject(self.parameters([pixels], SpatialGridMode=P.SpatialInput, ResolutionMode=P.ResolutionTarget,
                                                TargetBeamMajor=2. * beam * 3600., TargetBeamMinor=2. * beam * 3600.,
                                                TargetBeamPA=0.))
        self.assertEqual(output.GetAttribute("SlicerAstro.BUNIT").upper(), "JY/BEAM")
        # unit-peak kernel (CASA): the peak of a Gaussian source of FWHM s with
        # a beam of FWHM k is S k^2 / (k^2 + s^2)
        k = 2. * beam
        self.assertAlmostEqual(float(np.nanmax(voxelArray(output))) / total, k * k / (k * k + beam * beam),
                               delta=0.01)

    def test_ManualGrid(self):
        """Manual grid from the input (north up), the description of the
        output grid, and a manual Galactic grid."""
        self.delayDisplay("Manual grid")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        model = gaussianSource(180., 30., 0.03)
        node = self.volume("rotated", (1, 48, 48), celestialCards(crpix=(24.5, 24.5), crota=25.), model)
        pnode = self.parameters([node], SpatialGridMode=P.SpatialManual)
        self.assertTrue(self.logic.SetManualGridFromInput(pnode, True, False, True), self.logic.GetLastError())
        self.assertEqual(pnode.GetRotation(), 0.)
        self.assertAlmostEqual(pnode.GetPixelSizeX(), 7.2, places=5)
        self.assertGreater(pnode.GetSizeX(), 48)
        description = self.logic.DescribeOutputGrid(pnode)
        self.assertTrue(description, self.logic.GetLastError())
        output = self.reproject(pnode)
        self.assertAlmostEqual(float(output.GetAttribute("SlicerAstro.CROTA2") or 0.), 0., places=9)
        self.compareWithModel(output, model, 0.02)
        slicer.mrmlScene.RemoveNode(output)

        from vtkAstroCoordinatesPython import vtkAstroFrames
        galactic = [0., 0.]
        vtkAstroFrames.ConvertCelestial(180., 30., vtkAstroFrames.FK5, 2000., vtkAstroFrames.Galactic, 0.,
                                        51544.5, galactic)
        pnode = self.parameters([node], SpatialGridMode=P.SpatialManual, CelestialFrame="GALACTIC",
                                Projection="CAR", CenterLongitude=galactic[0], CenterLatitude=galactic[1],
                                PixelSizeX=10., PixelSizeY=10., SizeX=40, SizeY=40, Rotation=0.)
        output = self.reproject(pnode)
        self.assertTrue(output.GetAttribute("SlicerAstro.CTYPE1").startswith("GLON"))
        self.compareWithModel(output, gaussianSource(galactic[0], galactic[1], 0.03), 0.02)

        # the Galactic longitude is shown in degrees (the right ascension of
        # the input in hours), with the names of the Galactic axes
        noPrevious, values = [-1., -1., -1.], [0., 0., 0.]
        inputDisplay = node.GetAstroVolumeDisplayNode()
        self.assertTrue(inputDisplay.IsLongitudeRightAscension())
        self.assertEqual((inputDisplay.GetLongitudeName(), inputDisplay.GetLatitudeName()), ("RA", "Dec"))
        self.assertIn("h", inputDisplay.GetDisplayStringFromValueX(180., noPrevious, values, 0))
        display = output.GetAstroVolumeDisplayNode()
        self.assertFalse(display.IsLongitudeRightAscension())
        self.assertEqual((display.GetLongitudeName(), display.GetLatitudeName()), ("l", "b"))
        longitude = display.GetDisplayStringFromValueX(galactic[0], noPrevious, values, 0)
        self.assertTrue(longitude.startswith(f"{int(galactic[0])}\u00B0"), longitude)
        self.assertNotIn("h", longitude)
        # also with the right ascension in hours (Inspect > Info): degrees
        slicer.vtkSlicerAstroVolumeLogic.SetRightAscensionSexagesimal(output, True)
        self.assertNotIn("h", display.GetDisplayStringFromValueX(galactic[0], noPrevious, values, 0))

    def test_Widget(self):
        """The module widget: its parameters node, the grid summary and Apply."""
        self.delayDisplay("Widget")
        model = gaussianSource(180., 30., 0.03)
        node = self.volume("widget", (1, 32, 32), celestialCards(crpix=(16.5, 16.5)), model)
        selectionNode = slicer.app.applicationLogic().GetSelectionNode()
        selectionNode.SetActiveVolumeID(node.GetID())
        slicer.util.mainWindow().moduleSelector().selectModule("AstroReproject")
        widget = slicer.modules.astroreproject.widgetRepresentation()
        pnode = widget.mrmlAstroReprojectParametersNode()
        self.assertIsNotNone(pnode)
        P = slicer.vtkMRMLAstroReprojectParametersNode
        pnode.SetInputVolumeNodeIDs(node.GetID())
        pnode.SetSpatialGridMode(P.SpatialResample)
        pnode.SetSpatialResampleFactor(2.)
        slicer.app.processEvents()
        summary = slicer.util.findChild(widget, "GridSummaryLabel")
        self.assertIn("16", summary.text)
        slicer.util.findChild(widget, "ApplyButton").click()
        slicer.qSlicerAstroBackgroundRunner().waitForJobs()
        slicer.app.processEvents()
        output = slicer.mrmlScene.GetNodeByID(pnode.GetOutputVolumeNodeID())
        self.assertIsNotNone(output)
        self.assertEqual(output.GetImageData().GetDimensions(), (16, 16, 1))

        # explanations of the selected options, manual grid from the input
        combo = slicer.util.findChild(widget, "SpatialGridModeComboBox")
        explanation = slicer.util.findChild(widget, "SpatialGridModeComboBoxExplanation")
        resampleText = explanation.text
        self.assertTrue(resampleText)
        combo.currentIndex = combo.findData(P.SpatialManual)
        slicer.app.processEvents()
        self.assertEqual(pnode.GetSpatialGridMode(), P.SpatialManual)
        self.assertNotEqual(explanation.text, resampleText)
        self.assertEqual((pnode.GetSizeX(), pnode.GetSizeY()), (32, 32))
        self.assertAlmostEqual(pnode.GetPixelSizeX(), 7.2, places=5)
        for item in range(combo.count):
            self.assertTrue(combo.itemData(item, qt.Qt.ToolTipRole), f"tooltip of option {item}")

        # segmented choices with their explanation; no output or parameters selectors
        resolution = slicer.util.findChild(widget, "ResolutionModeButton")
        resolutionText = slicer.util.findChild(widget, "ResolutionModeButtonExplanation")
        keepText = resolutionText.text
        resolution.setCurrentIndex(P.ResolutionTarget)
        slicer.app.processEvents()
        self.assertEqual(pnode.GetResolutionMode(), P.ResolutionTarget)
        self.assertNotEqual(resolutionText.text, keepText)
        pnode.SetResolutionMode(P.ResolutionKeep)
        self.assertEqual(len(slicer.util.findChildren(widget, className="qMRMLNodeComboBox")), 0)

        # inputs: a second input (mosaic) gets a row with a remove button and
        # the noise per input; the result card shows the output
        other = self.volume("widget2", (1, 32, 32), celestialCards(crval=(180.05, 30.), crpix=(16.5, 16.5)), model)
        # (loading made it the active volume, followed by a single input)
        selectionNode.SetActiveVolumeID(node.GetID())
        slicer.app.processEvents()
        self.assertEqual(pnode.GetInputVolumeNodeIDs(), node.GetID())
        widget.addInputVolume(other)
        slicer.app.processEvents()
        self.assertEqual(pnode.GetInputVolumeNodeIDs(), node.GetID() + ";" + other.GetID())
        self.assertIsNotNone(slicer.util.findChild(widget, "ExtraInput1"))
        self.assertIsNotNone(slicer.util.findChild(widget, "InputNoiseField1"))
        self.assertEqual(slicer.util.findChild(widget, "ApplyButton").text, "Make the mosaic")
        widget.removeInputVolume(other.GetID())
        slicer.app.processEvents()
        self.assertEqual(pnode.GetInputVolumeNodeIDs(), node.GetID())
        self.assertTrue(slicer.util.findChild(widget, "ResultCard").visible)
        self.delayDisplay("Test passed")

    def test_WidgetChannelsCoveringInputs(self):
        """The channels covering the inputs (or their common range), chosen in
        the panel, start from the spectral axis, frame, rest frequency and
        width of the first input: CO cubes keep the rest frequency of CO, not
        the default (HI), which gave a grid of 10^5 channels."""
        self.delayDisplay("Channels covering the inputs")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        restFrequency = 230.538e9
        cards = lambda ra: (celestialCards(crval=(ra, 30.), crpix=(8.5, 8.5), cdelt=(-0.001, 0.001)) +
                            [("CTYPE3", "FREQ"), ("CRVAL3", 230.0e9), ("CDELT3", -1.5e7), ("CRPIX3", 1.),
                             ("CUNIT3", "Hz"), ("RESTFREQ", restFrequency), ("SPECSYS", "LSRK"),
                             ("BUNIT", "JY/BEAM")])
        north = self.volume("north", (8, 16, 16), cards(180.005))
        south = self.volume("south", (8, 16, 16), cards(179.995))
        selectionNode = slicer.app.applicationLogic().GetSelectionNode()
        selectionNode.SetActiveVolumeID(north.GetID())
        slicer.util.mainWindow().moduleSelector().selectModule("AstroReproject")
        widget = slicer.modules.astroreproject.widgetRepresentation()
        pnode = widget.mrmlAstroReprojectParametersNode()
        pnode.SetRestFrequency(HI_REST_FREQUENCY)
        pnode.SetSpectralFrame("BARYCENT")
        widget.addInputVolume(south)
        pnode.SetSpatialGridMode(P.SpatialUnion)
        slicer.app.processEvents()
        for mode in (P.SpectralUnion, P.SpectralIntersection):
            pnode.SetRestFrequency(HI_REST_FREQUENCY)
            combo = slicer.util.findChild(widget, "SpectralGridModeComboBox")
            combo.currentIndex = combo.findData(P.SpectralInput)
            combo.currentIndex = combo.findData(mode)
            slicer.app.processEvents()
            self.assertEqual(pnode.GetSpectralGridMode(), mode)
            self.assertAlmostEqual(pnode.GetRestFrequency() / restFrequency, 1., places=9)
            self.assertEqual(pnode.GetSpectralFrame(), "LSRK")
            # the channels of the inputs (8, of about 19.5 km/s)
            description = self.logic.DescribeOutputGrid(pnode)
            self.assertIn(" x 8 voxels", description)
        self.delayDisplay("Test passed")

    def test_OutputLargerThanMemory(self):
        """An output grid larger than the memory is refused with a message
        (no output), instead of failing to allocate it."""
        self.delayDisplay("Output larger than the memory")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        node = self.volume("small", (1, 16, 16), celestialCards(crpix=(8.5, 8.5)))
        pnode = self.parameters([node], SpatialGridMode=P.SpatialManual)
        self.assertTrue(self.logic.SetManualGridFromInput(pnode, True, False, False), self.logic.GetLastError())
        # 10^6 x 10^6 pixels: 4 TB
        pnode.SetSizeX(1000000)
        pnode.SetSizeY(1000000)
        volumes = len(slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode"))
        self.assertFalse(self.logic.Reproject(pnode))
        self.assertIn("larger than the memory", self.logic.GetLastError())
        self.assertEqual(len(slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode")), volumes)
        self.delayDisplay("Test passed")

    def test_InputsAndOutputs(self):
        """Inputs of the parameters node with their noise and primary beam kept
        aligned (logic), and the output replaced only by a reprojection of the
        same inputs."""
        self.delayDisplay("Inputs and outputs")
        model = gaussianSource(180., 30., 0.03)
        a = self.volume("inputA", (1, 16, 16), celestialCards(crpix=(8.5, 8.5)), model)
        b = self.volume("inputB", (1, 16, 16), celestialCards(crpix=(8.5, 8.5)), model)
        c = self.volume("inputC", (1, 16, 16), celestialCards(crpix=(8.5, 8.5)), model)
        pnode = slicer.vtkMRMLAstroReprojectParametersNode()
        logic = self.logic
        logic.SetSingleInputVolume(pnode, a.GetID())
        self.assertTrue(logic.AddInputVolume(pnode, b.GetID()))
        self.assertFalse(logic.AddInputVolume(pnode, b.GetID()))
        self.assertTrue(logic.AddInputVolume(pnode, c.GetID()))
        self.assertTrue(logic.SetInputNoise(pnode, 1, 0.25))
        self.assertTrue(logic.SetInputPrimaryBeam(pnode, 2, a.GetID()))
        self.assertEqual(pnode.GetInputNoises(), ";0.25;")
        self.assertTrue(logic.RemoveInputVolume(pnode, a.GetID()))
        self.assertEqual(pnode.GetInputVolumeNodeIDs(), b.GetID() + ";" + c.GetID())
        self.assertEqual(pnode.GetInputVolumeNodeID(), b.GetID())
        self.assertAlmostEqual(logic.GetInputNoise(pnode, 0), 0.25)
        self.assertEqual(logic.GetInputPrimaryBeam(pnode, 1), a.GetID())
        # the first input: an input moved to the front with its noise and beam
        logic.SetFirstInputVolume(pnode, c.GetID())
        self.assertEqual(pnode.GetInputVolumeNodeIDs(), c.GetID() + ";" + b.GetID())
        self.assertEqual(logic.GetInputPrimaryBeam(pnode, 0), a.GetID())
        self.assertAlmostEqual(logic.GetInputNoise(pnode, 1), 0.25)
        # a new volume replaces the first input
        logic.SetFirstInputVolume(pnode, a.GetID())
        self.assertEqual(pnode.GetInputVolumeNodeIDs(), a.GetID() + ";" + b.GetID())
        self.assertEqual(logic.GetInputPrimaryBeam(pnode, 0), "")

        # the output of the same input is replaced, other inputs get new data
        logic.SetSingleInputVolume(pnode, a.GetID())
        pnode.SetSpatialGridMode(pnode.SpatialInput)
        first = self.reproject(pnode)
        firstName = first.GetName()
        self.assertEqual(first.GetAttribute(logic.GetReprojectInputsAttributeName()), a.GetID())
        second = self.reproject(pnode)
        self.assertEqual(second.GetName(), firstName)
        self.assertIsNone(slicer.mrmlScene.GetNodeByID(first.GetID()))
        logic.SetSingleInputVolume(pnode, b.GetID())
        third = self.reproject(pnode)
        self.assertIsNotNone(slicer.mrmlScene.GetNodeByID(second.GetID()))
        self.assertNotEqual(third.GetID(), second.GetID())
        self.delayDisplay("Test passed")

    #
    # analytic properties of the algorithms
    #

    def shiftedPair(self, shape, shift, cards=()):
        """An input and a reference grid on the same TAN projection with the
        reference pixel moved by shift (pixels): output pixel (i, j) is input
        pixel (i + shift[0], j + shift[1]) exactly (a pure translation)."""
        ny, nx = shape
        crpix = (nx / 2. + 0.5, ny / 2. + 0.5)
        node = self.volume("shifted", (1, ny, nx), celestialCards(projection="TAN", crpix=crpix) + list(cards))
        reference = self.volume("shiftedReference", (1, ny, nx),
                                celestialCards(projection="TAN", crpix=(crpix[0] - shift[0], crpix[1] - shift[1])))
        return node, reference

    def test_InterpolationKernels(self):
        """Reproduction properties of the kernels on a sub-pixel translation:
        nearest neighbour picks the nearest pixel; bilinear is exact on
        bilinear functions; Catmull-Rom (Keys 1981, a = -1/2) is exact on
        quadratics; the normalized Lanczos-3 kernel keeps a flat image flat."""
        self.delayDisplay("Interpolation kernels")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        shift = (0.3, 0.65)
        node, reference = self.shiftedPair((40, 40), shift)
        y, x = np.mgrid[0:40, 0:40].astype(float)
        bilinear = lambda x, y: 1. + 0.03 * x - 0.02 * y + 0.001 * x * y
        quadratic = lambda x, y: 1. + 0.03 * x - 0.02 * y + 0.001 * x * x + 0.0015 * y * y - 0.0007 * x * y
        inner = (slice(4, -4), slice(4, -4))
        for method, function, expected in (
                (P.NearestNeighbour, quadratic, lambda: quadratic(np.round(x + shift[0]), np.round(y + shift[1]))),
                (P.Bilinear, bilinear, lambda: bilinear(x + shift[0], y + shift[1])),
                (P.Bicubic, quadratic, lambda: quadratic(x + shift[0], y + shift[1])),
                (P.Lanczos3, lambda x, y: 2.5 + 0. * x, lambda: 2.5 + 0. * x)):
            self.fill(node, function(x, y))
            output = self.reproject(self.parameters([node], ReferenceVolumeNodeID=reference.GetID(),
                                                    SpatialGridMode=P.SpatialReference, InterpolationOrder=method))
            np.testing.assert_allclose(voxelArray(output)[0][inner], expected()[inner], rtol=2.e-6, atol=2.e-6,
                                       err_msg=f"method {method}")
            slicer.mrmlScene.RemoveNode(output)
        # Catmull-Rom is not exact on a cubic (third-order kernel): the test
        # above distinguishes it from interpolating splines of other orders
        self.fill(node, 1.e-4 * x ** 3)
        output = self.reproject(self.parameters([node], ReferenceVolumeNodeID=reference.GetID(),
                                                SpatialGridMode=P.SpatialReference, InterpolationOrder=P.Bicubic))
        error = np.abs(voxelArray(output)[0] - 1.e-4 * (x + shift[0]) ** 3)[inner]
        # the error of the Catmull-Rom kernel on a cubic: f''' t (1 - t) (1 - 2 t) / 6
        # (8.4e-6 at t = 0.3, the same at every pixel)
        self.assertAlmostEqual(float(np.max(error)), 6.e-4 * 0.3 * 0.7 * 0.4 / 6., delta=1.e-6)

    def test_Projections(self):
        """A source reprojected on ZEA, AIT, ARC, STG, CAR, SFL and MER grids
        (every projection of the panel; manual grid from the input): the
        voxels follow the sky model."""
        self.delayDisplay("Projections")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        model = gaussianSource(180.01, 30.005, 0.03)
        node = self.volume("projections", (1, 64, 64), celestialCards(), model)
        for projection in ("ZEA", "AIT", "ARC", "STG", "CAR", "SFL", "MER"):
            pnode = self.parameters([node], SpatialGridMode=P.SpatialManual, InterpolationOrder=P.Bicubic)
            self.assertTrue(self.logic.SetManualGridFromInput(pnode, True, False, True), self.logic.GetLastError())
            pnode.SetProjection(projection)
            output = self.reproject(pnode)
            self.assertTrue(output.GetAttribute("SlicerAstro.CTYPE1").endswith(projection), projection)
            self.compareWithModel(output, model, 0.006)
            slicer.mrmlScene.RemoveNode(output)

    def test_UnionAndIntersection(self):
        """Grids of two overlapping inputs (the second with smaller pixels):
        the union covers both, the intersection their common area; the
        default pixel is the smallest of the inputs."""
        self.delayDisplay("Union and intersection")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        a = self.volume("unionA", (1, 40, 40), celestialCards(crpix=(20.5, 20.5)))
        b = self.volume("unionB", (1, 54, 54), celestialCards(crval=(180., 30.04), crpix=(27.5, 27.5),
                                                              cdelt=(-0.0015, 0.0015)))
        # declination ranges: a 29.96-30.04, b 29.9995-30.0805 (degrees)
        for mode, height in ((P.SpatialUnion, (30.0805 - 29.96) / 0.0015),
                             (P.SpatialIntersection, (30.04 - 29.9995) / 0.0015)):
            output = self.reproject(self.parameters([a, b], SpatialGridMode=mode, CelestialFrame="FK5",
                                                    Projection="SIN", PixelSizeX=0., PixelSizeY=0.))
            self.assertAlmostEqual(abs(float(output.GetAttribute("SlicerAstro.CDELT2"))), 0.0015, places=9)
            dims = output.GetImageData().GetDimensions()
            self.assertLessEqual(abs(dims[1] - height), 2., f"mode {mode}: {dims}")
            self.assertLessEqual(abs(dims[0] - 0.081 / 0.0015), 2., f"mode {mode}: {dims}")
            slicer.mrmlScene.RemoveNode(output)

    def spectralCube(self, name, channels, start=0., step=1000., spectralType="VRAD", unit="m/s", size=6):
        cards = celestialCards(crpix=(size / 2. + 0.5, size / 2. + 0.5)) + [
            ("CTYPE3", spectralType), ("CRVAL3", start), ("CDELT3", step), ("CRPIX3", 1.), ("CUNIT3", unit),
            ("RESTFREQ", HI_REST_FREQUENCY), ("SPECSYS", "BARYCENT")]
        return self.volume(name, (channels, size, size), cards)

    def test_SpectralInterpolation(self):
        """Channels moved by 0.3 of a channel: nearest takes the nearest
        channel, linear is exact on a linear spectrum, cubic (Catmull-Rom) on
        a quadratic one; Automatic interpolates linearly for narrower
        channels."""
        self.delayDisplay("Spectral interpolation")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        node = self.spectralCube("channels", 30)
        k = np.arange(30, dtype=float)
        linear = lambda k: 2. + 0.1 * k
        quadratic = lambda k: 2. + 0.1 * k - 0.004 * k * k
        for method, spectrum, step, expected in (
                (P.SpectralNearest, quadratic, 1000., lambda m: quadratic(np.round(m + 0.3))),
                (P.SpectralLinear, linear, 1000., lambda m: linear(m + 0.3)),
                (P.SpectralCubic, quadratic, 1000., lambda m: quadratic(m + 0.3)),
                (P.SpectralAuto, linear, 500., lambda m: linear(0.3 + 0.5 * m))):
            self.fill(node, np.broadcast_to(spectrum(k)[:, None, None], (30, 6, 6)))
            count = 24 if step == 1000. else 48
            output = self.reproject(self.parameters([node], SpatialGridMode=P.SpatialInput,
                                                    SpectralGridMode=P.SpectralManual, SpectralType="VRAD",
                                                    SpectralFrame="BARYCENT", RestFrequency=HI_REST_FREQUENCY,
                                                    SpectralStart=300., SpectralStep=step, SpectralCount=count,
                                                    SpectralMethod=method))
            m = np.arange(count, dtype=float)
            result = voxelArray(output)[:, 3, 3].astype(float)
            # (cubic: the first and last channels fall back to linear)
            inner = slice(2, count - 3)
            np.testing.assert_allclose(result[inner], expected(m)[inner], rtol=1.e-5, err_msg=f"method {method}")
            slicer.mrmlScene.RemoveNode(output)

    def test_SpectralUnionAndIntersection(self):
        """Channels covering two cubes (0-38 km/s and 10-58 km/s, channels of
        2 km/s): 30 channels from 0 km/s; their common range: 15 channels from
        10 km/s."""
        self.delayDisplay("Spectral union and intersection")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        a = self.spectralCube("rangeA", 20, 0., 2000.)
        b = self.spectralCube("rangeB", 25, 10000., 2000.)
        for mode, count, first in ((P.SpectralUnion, 30, 0.), (P.SpectralIntersection, 15, 10000.)):
            output = self.reproject(self.parameters([a, b], SpatialGridMode=P.SpatialInput, SpectralGridMode=mode,
                                                    SpectralType="VRAD", SpectralFrame="BARYCENT",
                                                    RestFrequency=HI_REST_FREQUENCY, SpectralStep=0.))
            self.assertEqual(output.GetImageData().GetDimensions()[2], count, f"mode {mode}")
            self.assertAlmostEqual(self.spectralValue(output, 0), first, delta=1.e-3)
            self.assertAlmostEqual(abs(float(output.GetAttribute("SlicerAstro.CDELT3"))), 2000., delta=1.e-6)
            slicer.mrmlScene.RemoveNode(output)

    def test_RelativisticVelocity(self):
        """A line at 0.9 times the rest frequency on a VELO (relativistic,
        apparent radial velocity) axis: v = c (f0^2 - f^2) / (f0^2 + f^2)
        (FITS WCS paper III, Table 3), not the radio or optical velocity."""
        self.delayDisplay("Relativistic velocity")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        c = SPEED_OF_LIGHT
        f0 = HI_REST_FREQUENCY
        fLine = 0.9 * f0
        node = self.spectralCube("velo", 100, fLine + 5.e6, -1.e5, "FREQ", "Hz")
        frequencies = fLine + 5.e6 - 1.e5 * np.arange(100)
        spectrum = np.exp(-0.5 * ((frequencies - fLine) / 5.e5) ** 2)
        self.fill(node, np.broadcast_to(spectrum[:, None, None], (100, 6, 6)))
        expected = c * (f0 * f0 - fLine * fLine) / (f0 * f0 + fLine * fLine)
        self.assertGreater(abs(expected - c * (1. - fLine / f0)), 1.e6)  # radio
        self.assertGreater(abs(expected - c * (f0 / fLine - 1.)), 1.e6)  # optical
        output = self.reproject(self.parameters([node], SpatialGridMode=P.SpatialInput,
                                                SpectralGridMode=P.SpectralManual, SpectralType="VELO",
                                                SpectralFrame="BARYCENT", RestFrequency=f0,
                                                SpectralStart=expected - 30. * 20000., SpectralStep=20000.,
                                                SpectralCount=61, SpectralMethod=P.SpectralCubic))
        # channels uniform in the relativistic velocity: VELO, or the
        # equivalent optical velocity axis sampled in it (VOPT-V2W, paper III)
        ctype = output.GetAttribute("SlicerAstro.CTYPE3")
        self.assertTrue(ctype.startswith("VELO") or ctype == "VOPT-V2W", ctype)
        result = np.nan_to_num(voxelArray(output)[:, 3, 3].astype(float))
        velocities = []
        for k in range(len(result)):
            # display value of the channel (optical velocity) -> frequency -> VELO
            frequency = f0 / (1. + self.world(output, (0, 0, k))[2] / c)
            velocities.append(c * (f0 * f0 - frequency * frequency) / (f0 * f0 + frequency * frequency))
        velocities = np.array(velocities)
        np.testing.assert_allclose(velocities, expected - 30. * 20000. + 20000. * np.arange(61), atol=1.)
        self.assertAlmostEqual(float(np.sum(result * velocities) / np.sum(result)), expected, delta=300.)

    def test_KinematicFrames(self):
        """Barycentric data on GALACTOC, LOCALGRP and CMBDIPOL axes. The
        expected shifts are derived here from the published definitions
        (independent of the J2000 vectors of the engine): solar motion
        (U, V, W) = (9, 12, 7) km/s (LSRD) plus a Galactic rotation of 220
        km/s towards (l, b) = (90, 0) (GALACTOC); 308 km/s towards (105, -7)
        (Local Group); 369.5 km/s towards (264.4, 48.4) (CMB dipole), the
        values of casacore MeasTable (the FITS WCS paper III names; its Table
        12 quotes other approximate values for LOCALGRP and CMBDIPOL)."""
        self.delayDisplay("Kinematic frames")
        from vtkAstroCoordinatesPython import vtkAstroFrames
        import vtk
        P = slicer.vtkMRMLAstroReprojectParametersNode
        c = SPEED_OF_LIGHT
        f0 = HI_REST_FREQUENCY
        ra, dec = 150., 20.
        cards = celestialCards(crval=(ra, dec), crpix=(4.5, 4.5)) + [
            ("CTYPE3", "FREQ"), ("CRVAL3", f0 + 3.e6), ("CDELT3", -2.e4), ("CRPIX3", 1.), ("CUNIT3", "Hz"),
            ("RESTFREQ", f0), ("SPECSYS", "BARYCENT")]
        node = self.volume("kinematic", (300, 8, 8), cards, lambda lon, lat: 1.,
                           lambda v: math.exp(-0.5 * ((f0 * (1. - v / c) - f0) / 4.e4) ** 2))

        def unit(lon, lat):
            return np.array([math.cos(math.radians(lat)) * math.cos(math.radians(lon)),
                             math.cos(math.radians(lat)) * math.sin(math.radians(lon)), math.sin(math.radians(lat))])

        def galacticToFK5(l, b):
            fk5 = [0., 0.]
            vtkAstroFrames.ConvertCelestial(l, b, vtkAstroFrames.Galactic, 0., vtkAstroFrames.FK5, 2000., 51544.5, fk5)
            return unit(*fk5)
        source = unit(ra, dec)
        solar = math.sqrt(9. ** 2 + 12. ** 2 + 7. ** 2)
        lsrd = (solar * 1.e3, galacticToFK5(math.degrees(math.atan2(12., 9.)), math.degrees(math.asin(7. / solar))))
        definitions = {"GALACTOC": (lsrd, (220.e3, galacticToFK5(90., 0.))),
                       "LOCALGRP": ((308.e3, galacticToFK5(105., -7.)),),
                       "CMBDIPOL": ((369.5e3, galacticToFK5(264.4, 48.4)),)}
        frames = {"GALACTOC": vtkAstroFrames.Galactocentric, "LOCALGRP": vtkAstroFrames.LocalGroup,
                  "CMBDIPOL": vtkAstroFrames.CMB}
        for name, steps in definitions.items():
            # the observer of the frame moves at -V relative to the barycentre
            # (V: velocity of the Sun in the frame); relativistic Doppler factor
            frequency = f0
            for speed, direction in steps:
                beta = -speed * float(np.dot(direction, source)) / c
                frequency *= math.sqrt((1. + beta) / (1. - beta))
            engine = vtk.reference(0.)
            self.assertTrue(vtkAstroFrames.ConvertFrequency(f0, vtkAstroFrames.Barycentric, frames[name], ra, dec,
                                                            51544.5, (0., 0., 0.), engine))
            self.assertAlmostEqual(float(engine) / frequency, 1., delta=1.e-8, msg=name)  # 3 m/s

            pnode = self.parameters([node], SpatialGridMode=P.SpatialInput, SpectralGridMode=P.SpectralInput)
            self.assertTrue(self.logic.SetManualGridFromInput(pnode, False, True, False), self.logic.GetLastError())
            pnode.SetSpectralGridMode(P.SpectralManual)
            pnode.SetSpectralFrame(name)
            output = self.reproject(pnode)
            self.assertEqual(output.GetAttribute("SlicerAstro.SPECSYS"), name)
            self.assertAlmostEqual(float(output.GetAttribute("SlicerAstro.RESTFREQ")), f0, delta=1.e-3)
            expected = c * (1. - frequency / f0)
            self.assertGreater(abs(expected), 50.e3, name)
            self.assertAlmostEqual(self.lineCentre(output, 4, 4), expected, delta=100., msg=name)
            slicer.mrmlScene.RemoveNode(output)

    def test_JyPerPixelInterpolation(self):
        """Jy/pixel data interpolated (bilinear, bicubic) on pixels twice
        larger: the values are scaled by the ratio of the pixel areas, the
        total flux is kept."""
        self.delayDisplay("Jy/pixel interpolation")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        node = self.volume("jypixinterp", (1, 64, 64), celestialCards() + [("BUNIT", "JY/PIXEL")],
                           gaussianSource(180., 30., 0.03))
        total = float(np.nansum(voxelArray(node)))
        for method in (P.Bilinear, P.Bicubic):
            output = self.reproject(self.parameters([node], SpatialGridMode=P.SpatialResample,
                                                    SpatialResampleFactor=2., InterpolationOrder=method))
            self.assertAlmostEqual(float(np.nansum(voxelArray(output))) / total, 1., delta=5.e-3, msg=f"{method}")
            slicer.mrmlScene.RemoveNode(output)

    def test_MinimumCoverage(self):
        """Output pixels on the edge of the data (area average and exact
        overlap): a pixel covered for 30% is blank with a minimum coverage of
        0.5 and keeps the surface brightness with 0.2."""
        self.delayDisplay("Minimum coverage")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        node, reference = self.shiftedPair((12, 12), (0.7, 0.), [("BUNIT", "JY/BEAM")])
        self.fill(node, np.full((12, 12), 3.))
        for method in (P.AreaAverage, P.ExactOverlap):
            for coverage, lastColumn in ((0.5, np.nan), (0.2, 3.)):
                output = self.reproject(self.parameters([node], ReferenceVolumeNodeID=reference.GetID(),
                                                        SpatialGridMode=P.SpatialReference, InterpolationOrder=method,
                                                        Supersampling=10, MinimumCoverage=coverage))
                result = voxelArray(output)[0]
                # columns 0-10 are covered, column 11 for 0.3
                np.testing.assert_allclose(result[:, :11], 3., rtol=1.e-5, err_msg=f"method {method}")
                np.testing.assert_allclose(result[:, 11], lastColumn, rtol=1.e-4, equal_nan=True,
                                           err_msg=f"method {method}, coverage {coverage}")
                slicer.mrmlScene.RemoveNode(output)

    def pointings(self, shape=(96, 96), pixel=0.01, offsets=(0.15, -0.15), frequency=1.4e9, channels=1):
        """Pointings of one mosaic on the same pixel grid (centre (180, 0)),
        their pointing centres (OBSRA, OBSDEC) offset in right ascension."""
        ny, nx = shape
        nodes = []
        for index, offset in enumerate(offsets):
            cards = (celestialCards(crval=(180., 0.), crpix=(nx / 2. + 0.5, ny / 2. + 0.5), cdelt=(-pixel, pixel)) +
                     [("CTYPE3", "FREQ"), ("CRVAL3", frequency), ("CDELT3", 0.5e9 if channels > 1 else 1.e5),
                      ("CRPIX3", 1.), ("CUNIT3", "Hz"), ("RESTFREQ", HI_REST_FREQUENCY), ("SPECSYS", "BARYCENT"),
                      ("OBSRA", 180. + offset), ("OBSDEC", 0.), ("BUNIT", "JY/BEAM")])
            nodes.append(self.volume(f"pointing{index}", (channels, ny, nx), cards))
        return nodes

    def distances(self, node, ra, dec):
        lon, lat = self.skyPlane(node)
        return np.vectorize(angularDistance)(lon, lat, ra, dec)

    def test_MosaicCombinations(self):
        """Linear mosaics of the same sky observed by two pointings (Gaussian
        primary beams), for every combination and input image type: input
        images A^n S (n = 0: primary beam corrected, 1: not corrected, 2:
        multiplied by the beam). Optimal: sum(w A I_c A) / sum(w A^2) (Sault et
        al. 1996; CASA linearmosaic, Miriad linmos), primary beam weighted:
        sum(w A I_c) / sum(w A), with I_c the corrected image: all give the sky
        S where a beam is above the cutoff, blank elsewhere."""
        self.delayDisplay("Mosaic combinations")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        frequency, dish, cutoff = 1.4e9, 25., 0.2
        nodes = self.pointings()
        lon, lat = self.skyPlane(nodes[0])
        sky = np.vectorize(lambda lon, lat: 0.5 + gaussianSource(180., 0., 0.15)(lon, lat))(lon, lat)
        beams = [np.vectorize(lambda d: gaussianPrimaryBeam(d, frequency, dish))(self.distances(node, 180. + offset, 0.))
                 for node, offset in zip(nodes, (0.15, -0.15))]
        covered = np.maximum(beams[0], beams[1]) >= cutoff
        safe = np.abs(np.maximum(beams[0], beams[1]) - cutoff) > 1.e-4
        self.assertTrue(np.any(~covered) and np.any(covered))
        for correction, power in ((P.FluxCorrect, 0), (P.PrimaryBeamWeighted, 1), (P.PrimaryBeamSquaredWeighted, 2)):
            for node, beam in zip(nodes, beams):
                self.fill(node, beam ** power * sky)
            for combination in (P.CombineOptimal, P.CombinePrimaryBeam):
                pnode = self.parameters(nodes, ReferenceVolumeNodeID=nodes[0].GetID(),
                                        SpatialGridMode=P.SpatialReference, Combination=combination,
                                        InputCorrection=correction, PrimaryBeamModel=P.GaussianPrimaryBeam,
                                        DishDiameter=dish, PrimaryBeamFactor=1.13, PrimaryBeamCutoff=cutoff,
                                        ComputeWeight=1)
                output = self.reproject(pnode)
                result = voxelArray(output)[0].astype(float)
                message = f"combination {combination}, correction {correction}"
                np.testing.assert_allclose(result[covered & safe], sky[covered & safe], rtol=2.e-5, err_msg=message)
                self.assertTrue(np.all(np.isnan(result[~covered & safe])), message)
                # weights: sum(A^2) (optimal), sum(A) (primary beam weighted)
                weight = voxelArray(slicer.mrmlScene.GetNodeByID(pnode.GetWeightVolumeNodeID()))[0].astype(float)
                exponent = 2 if combination == P.CombineOptimal else 1
                expected = sum(np.where(beam >= cutoff, beam ** exponent, 0.) for beam in beams)
                np.testing.assert_allclose(weight[safe], expected[safe], rtol=1.e-5, atol=1.e-6, err_msg=message)
                self.assertEqual(output.GetAttribute("SlicerAstro.BUNIT").upper(), "JY/BEAM")
                slicer.mrmlScene.RemoveNode(output)
        # mean of corrected images (no primary beam): the sky everywhere
        for node, beam in zip(nodes, beams):
            self.fill(node, sky)
        output = self.reproject(self.parameters(nodes, ReferenceVolumeNodeID=nodes[0].GetID(),
                                                SpatialGridMode=P.SpatialReference, Combination=P.CombineMean))
        np.testing.assert_allclose(voxelArray(output)[0], sky, rtol=2.e-5)

    def test_MosaicUnits(self):
        """Units (BUNIT, vtkAstroUnits): inputs whose units differ by a prefix
        or by their writing (JY/BEAM, mJy/beam, Jy beam-1) are combined in the
        unit of the first input; units of different kinds (K and Jy/beam) are
        refused; mJy/pixel data convolved to a beam are in Jy/beam."""
        self.delayDisplay("Mosaic units")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        nodes = self.pointings()
        lon, lat = self.skyPlane(nodes[0])
        sky = np.vectorize(lambda lon, lat: 0.5 + gaussianSource(180., 0., 0.15)(lon, lat))(lon, lat)

        def mosaic():
            return self.parameters(nodes, ReferenceVolumeNodeID=nodes[0].GetID(),
                                   SpatialGridMode=P.SpatialReference, Combination=P.CombineMean)

        for unit, scale in (("mJy/beam", 1.e3), ("Jy beam-1", 1.), ("uJy/beam", 1.e6)):
            nodes[1].SetAttribute("SlicerAstro.BUNIT", unit)
            self.fill(nodes[0], sky)
            self.fill(nodes[1], sky * scale)
            output = self.reproject(mosaic())
            np.testing.assert_allclose(voxelArray(output)[0], sky, rtol=2.e-5, err_msg=unit)
            self.assertEqual(output.GetAttribute("SlicerAstro.BUNIT"), "JY/BEAM", unit)
            slicer.mrmlScene.RemoveNode(output)
        # the unit of the first input: mJy/beam
        nodes[0].SetAttribute("SlicerAstro.BUNIT", "mJy/beam")
        nodes[1].SetAttribute("SlicerAstro.BUNIT", "JY/BEAM")
        self.fill(nodes[0], sky * 1.e3)
        self.fill(nodes[1], sky)
        output = self.reproject(mosaic())
        np.testing.assert_allclose(voxelArray(output)[0], sky * 1.e3, rtol=2.e-5)
        self.assertEqual(output.GetAttribute("SlicerAstro.BUNIT"), "mJy/beam")
        slicer.mrmlScene.RemoveNode(output)
        # different kinds: refused
        nodes[1].SetAttribute("SlicerAstro.BUNIT", "K")
        self.assertFalse(self.logic.Reproject(mosaic()))
        self.assertIn("can not be combined", self.logic.GetLastError())

        # mJy/pixel to a target beam: Jy/beam, as the same data in Jy/pixel
        beam = 0.012
        source = gaussianSource(180., 30., beam)
        outputs = []
        for name, unit, scale in (("jypixel", "JY/PIXEL", 1.), ("mjypixel", "mJy/pixel", 1.e3)):
            node = self.volume(name, (1, 64, 64), celestialCards() + [("BUNIT", unit)],
                               lambda lon, lat, scale=scale: scale * source(lon, lat))
            output = self.reproject(self.parameters([node], SpatialGridMode=P.SpatialInput,
                                                    ResolutionMode=P.ResolutionTarget,
                                                    TargetBeamMajor=2. * beam * 3600.,
                                                    TargetBeamMinor=2. * beam * 3600., TargetBeamPA=0.))
            self.assertEqual(output.GetAttribute("SlicerAstro.BUNIT"), "JY/BEAM", name)
            outputs.append(voxelArray(output).astype(float))
        np.testing.assert_allclose(outputs[1], outputs[0], rtol=1.e-5, atol=1.e-9)

    def test_AiryPrimaryBeam(self):
        """Airy primary beam (uniformly illuminated dish) in a cube of three
        channels (1, 1.5 and 2 GHz): the weight of a single pointing is A^2
        with A = (2 J1(x) / x)^2, x = pi D sin(rho) / lambda, at the frequency
        of each channel (the beam shrinks as 1 / frequency); the data not
        corrected for the beam (A S) are corrected; below the cutoff: blank."""
        self.delayDisplay("Airy primary beam")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        dish, cutoff = 25., 0.2
        node = self.pointings(shape=(80, 80), pixel=0.02, offsets=(0.,), frequency=1.e9, channels=3)[0]
        distance = self.distances(node, 180., 0.)
        frequencies = (1.e9, 1.5e9, 2.e9)
        beams = [np.vectorize(lambda d: airyPrimaryBeam(d, f, dish))(distance) for f in frequencies]
        # half power at 1.029 lambda / D (FWHM of the Airy pattern), first
        # null at 1.22 lambda / D
        halfPower = math.degrees(1.029 / 2. * SPEED_OF_LIGHT / 1.e9 / dish)
        self.assertAlmostEqual(airyPrimaryBeam(halfPower, 1.e9, dish), 0.5, delta=1.e-3)
        self.assertAlmostEqual(airyPrimaryBeam(math.degrees(1.2197 * SPEED_OF_LIGHT / 1.e9 / dish), 1.e9, dish), 0.,
                               delta=1.e-6)
        sky = np.vectorize(lambda d: 1. + 0.5 * math.cos(math.radians(d) * 50.))(distance)
        self.fill(node, np.stack([beam * sky for beam in beams]))
        pnode = self.parameters([node], SpatialGridMode=P.SpatialInput, SpectralGridMode=P.SpectralInput,
                                Combination=P.CombineOptimal, InputCorrection=P.PrimaryBeamWeighted,
                                PrimaryBeamModel=P.AiryPrimaryBeam, DishDiameter=dish, PrimaryBeamCutoff=cutoff,
                                ComputeWeight=1)
        output = self.reproject(pnode)
        weight = voxelArray(slicer.mrmlScene.GetNodeByID(pnode.GetWeightVolumeNodeID()))
        result = voxelArray(output)
        for k, beam in enumerate(beams):
            covered = beam >= cutoff
            safe = np.abs(beam - cutoff) > 1.e-4
            np.testing.assert_allclose(weight[k][covered & safe], (beam ** 2)[covered & safe], rtol=1.e-5,
                                       err_msg=f"channel {k}")
            np.testing.assert_allclose(result[k][covered & safe], sky[covered & safe], rtol=2.e-5)
            self.assertTrue(np.all(np.isnan(result[k][~covered & safe])))
        # the covered area scales as 1 / frequency^2
        areas = [int(np.sum(beam >= cutoff)) for beam in beams]
        self.assertAlmostEqual(areas[0] / areas[2], 4., delta=0.2)

    def test_PrimaryBeamVolume(self):
        """A primary beam given as a volume (here elliptical, unlike the
        models): the data A S are corrected with it, the weight is A^2."""
        self.delayDisplay("Primary beam volume")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        node, beamNode = self.pointings(shape=(48, 48), offsets=(0., 0.))
        beam = np.vectorize(ellipticalSource(180., 0., 0.4, 0.25, 40.))(*self.skyPlane(node))
        sky = np.vectorize(lambda lon, lat: 1. + gaussianSource(180.05, 0.02, 0.1)(lon, lat))(*self.skyPlane(node))
        self.fill(node, beam * sky)
        self.fill(beamNode, beam)
        pnode = self.parameters([node], SpatialGridMode=P.SpatialInput, Combination=P.CombineOptimal,
                                InputCorrection=P.PrimaryBeamWeighted, PrimaryBeamModel=P.VolumePrimaryBeam,
                                PrimaryBeamCutoff=0.2, ComputeWeight=1)
        self.assertTrue(self.logic.SetInputPrimaryBeam(pnode, 0, beamNode.GetID()))
        output = self.reproject(pnode)
        covered = beam >= 0.2 + 1.e-4
        np.testing.assert_allclose(voxelArray(output)[0][covered], sky[covered], rtol=2.e-5)
        self.assertTrue(np.all(np.isnan(voxelArray(output)[0][beam < 0.2 - 1.e-4])))
        weight = voxelArray(slicer.mrmlScene.GetNodeByID(pnode.GetWeightVolumeNodeID()))[0]
        np.testing.assert_allclose(weight[covered], beam[covered] ** 2, rtol=1.e-5)

    def test_NoiseWeighting(self):
        """Inverse variance weights (w = 1 / sigma^2): two images of 1 and 4
        with noises 1 and 2 combine to (1 + 4 / 4) / (1 + 1 / 4) = 1.6; the
        plain mean is 2.5."""
        self.delayDisplay("Noise weighting")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        nodes = self.pointings(shape=(16, 16), offsets=(0., 0.))
        self.fill(nodes[0], np.full((16, 16), 1.))
        self.fill(nodes[1], np.full((16, 16), 4.))
        for weighting, expected in ((1, 1.6), (0, 2.5)):
            output = self.reproject(self.parameters(nodes, ReferenceVolumeNodeID=nodes[0].GetID(),
                                                    SpatialGridMode=P.SpatialReference, Combination=P.CombineOptimal,
                                                    PrimaryBeamModel=P.NoPrimaryBeam, InputNoises="1;2",
                                                    NoiseWeighting=weighting))
            np.testing.assert_allclose(voxelArray(output), expected, rtol=1.e-6)
            slicer.mrmlScene.RemoveNode(output)

    def test_SensitivityAndSault(self):
        """Noise of an optimal mosaic of two pointings (noises 1 and 2,
        Gaussian primary beams, noise weighting): the sensitivity image is
        1 / sqrt(sum(A^2 / sigma^2)) and predicts the noise of the mosaic (the
        mosaic divided by it has unit standard deviation); the Sault image
        (Sault et al. 1996, eq. 2; Miriad linmos options=taper) is the mosaic
        times min(1, sqrt(W / W_t)), W = sum(A^2 / sigma^2), W_t = fraction
        of the peak of W: flux correct inside, uniform noise 1 / sqrt(W_t)
        outside."""
        self.delayDisplay("Sensitivity and Sault image")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        frequency, dish, cutoff, fraction = 1.4e9, 25., 0.2, 0.5
        noises = (1., 2.)
        nodes = self.pointings(shape=(128, 128))
        beams = [np.vectorize(lambda d: gaussianPrimaryBeam(d, frequency, dish))(self.distances(node, 180. + offset, 0.))
                 for node, offset in zip(nodes, (0.15, -0.15))]
        rng = np.random.default_rng(7)
        for node, beam, sigma in zip(nodes, beams, noises):
            # primary beam corrected noise images: sigma / A
            self.fill(node, np.where(beam > 0.1, rng.normal(0., sigma, beam.shape) / np.maximum(beam, 0.1), 0.))
        pnode = self.parameters(nodes, ReferenceVolumeNodeID=nodes[0].GetID(), SpatialGridMode=P.SpatialReference,
                                Combination=P.CombineOptimal, InputCorrection=P.FluxCorrect,
                                PrimaryBeamModel=P.GaussianPrimaryBeam, DishDiameter=dish, PrimaryBeamCutoff=cutoff,
                                InputNoises="1;2", NoiseWeighting=1, ComputeWeight=1, ComputeSensitivity=1,
                                SaultImage=1, SaultFraction=fraction)
        output = self.reproject(pnode)
        mosaic = voxelArray(output)[0].astype(float)
        sensitivity = voxelArray(slicer.mrmlScene.GetNodeByID(pnode.GetSensitivityVolumeNodeID()))[0].astype(float)
        sault = voxelArray(slicer.mrmlScene.GetNodeByID(pnode.GetSaultVolumeNodeID()))[0].astype(float)
        weight = voxelArray(slicer.mrmlScene.GetNodeByID(pnode.GetWeightVolumeNodeID()))[0].astype(float)
        W = sum(np.where(beam >= cutoff, beam ** 2 / sigma ** 2, 0.) for beam, sigma in zip(beams, noises))
        valid = ~np.isnan(mosaic) & (np.abs(np.maximum(beams[0], beams[1]) - cutoff) > 1.e-4)
        np.testing.assert_allclose(weight[valid], W[valid], rtol=1.e-5)
        np.testing.assert_allclose(sensitivity[valid], 1. / np.sqrt(W[valid]), rtol=1.e-5)
        # the predicted noise is the measured one (about 7000 pixels: 2%)
        z = mosaic[valid] / sensitivity[valid]
        self.assertGreater(z.size, 5000)
        self.assertAlmostEqual(float(np.std(z)), 1., delta=0.04)
        self.assertAlmostEqual(float(np.mean(z)), 0., delta=0.04)
        # Sault image
        threshold = fraction * float(np.max(W[valid]))
        np.testing.assert_allclose(sault[valid], (mosaic * np.minimum(1., np.sqrt(W / threshold)))[valid],
                                   rtol=1.e-4, atol=1.e-6)
        outer = valid & (W < threshold)
        self.assertGreater(int(np.sum(outer)), 2000)
        self.assertAlmostEqual(float(np.std(sault[outer])) * math.sqrt(threshold), 1., delta=0.05)

    def test_CommonBeamMosaic(self):
        """Two Jy/beam images with different beams (circular 43", elliptical
        58" x 29" at 30 degrees), each with a 1 Jy point source: convolved to
        their common beam, the output has that beam, the sources keep a peak
        of 1 Jy/beam and an integrated flux of 1 Jy (sum of the pixels times
        the pixel area over the beam area)."""
        self.delayDisplay("Common beam mosaic")
        from vtkAstroReprojectPython import vtkAstroBeams
        import vtk
        P = slicer.vtkMRMLAstroReprojectParametersNode
        beam1, beam2 = (0.012, 0.012, 0.), (0.016, 0.008, 30.)
        nodes = []
        for name, dec, beam in (("beamA", 30., beam1), ("beamB", 30.1, beam2)):
            cards = celestialCards(crval=(180., dec), crpix=(24.5, 24.5)) + [
                ("BUNIT", "JY/BEAM"), ("BMAJ", beam[0]), ("BMIN", beam[1]), ("BPA", beam[2])]
            nodes.append(self.volume(name, (1, 48, 48), cards, ellipticalSource(180., dec, *beam)))
        for node, beam in zip(nodes, (beam1, beam2)):
            area = vtkAstroBeams.Area(beam[0], beam[1])
            self.assertAlmostEqual(float(np.nansum(voxelArray(node))) * self.pixelArea(node) / area, 1., delta=0.01)
        beams = vtk.vtkDoubleArray()
        beams.SetNumberOfComponents(3)
        beams.InsertNextTuple3(*beam1)
        beams.InsertNextTuple3(*beam2)
        common = [0., 0., 0.]
        self.assertTrue(vtkAstroBeams.CommonBeam(beams, common))
        output = self.reproject(self.parameters(nodes, SpatialGridMode=P.SpatialUnion, CelestialFrame="FK5",
                                                Projection="SIN", PixelSizeX=0., PixelSizeY=0.,
                                                InterpolationOrder=P.Bicubic, Combination=P.CombineMean,
                                                ResolutionMode=P.ResolutionCommonBeam))
        self.assertAlmostEqual(float(output.GetAttribute("SlicerAstro.BMAJ")), common[0], delta=1.e-6)
        self.assertAlmostEqual(float(output.GetAttribute("SlicerAstro.BMIN")), common[1], delta=1.e-6)
        result = np.nan_to_num(voxelArray(output)[0].astype(float))
        pixel = abs(float(output.GetAttribute("SlicerAstro.CDELT2")))
        area = vtkAstroBeams.Area(common[0], common[1]) / self.pixelArea(output)
        # covariance of the common beam in pixels (x to the west, y to the north)
        fwhmToSigma = 1. / (2. * math.sqrt(2. * math.log(2.)))
        pa = math.radians(common[2])
        major = np.array([-math.sin(pa), math.cos(pa)])
        minor = np.array([-math.cos(pa), -math.sin(pa)])
        expected = ((common[0] * fwhmToSigma / pixel) ** 2 * np.outer(major, major) +
                    (common[1] * fwhmToSigma / pixel) ** 2 * np.outer(minor, minor))
        half = result.shape[0] // 2
        for part in (result[:half], result[half:]):
            # (peak between pixels: up to 2% lower)
            self.assertAlmostEqual(float(part.max()), 0.99, delta=0.015)
            self.assertAlmostEqual(float(part.sum()) / area, 1., delta=0.03)
            # the shape of the common beam (second moments of the sources;
            # exact for samples of a Gaussian of sigma > 1 pixel)
            y, x = np.mgrid[0:part.shape[0], 0:part.shape[1]]
            total = part.sum()
            cx, cy = (part * x).sum() / total, (part * y).sum() / total
            measured = np.array([[(part * (x - cx) ** 2).sum(), (part * (x - cx) * (y - cy)).sum()],
                                 [(part * (x - cx) * (y - cy)).sum(), (part * (y - cy) ** 2).sum()]]) / total
            np.testing.assert_allclose(measured, expected, atol=0.02 * np.trace(expected))

    def test_BeamsAndUnits(self):
        """Convolution to a target beam by unit: a brightness temperature (K)
        keeps extended emission (a flat background stays flat) and a point
        source of the beam size drops to b^2 / t^2 of its peak; a target
        smaller than the beam of the data is refused; Jy/beam data need their
        beam."""
        self.delayDisplay("Beams and units")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        beam, target = 0.012, 0.024
        model = lambda lon, lat: 0.5 + gaussianSource(180., 30., beam)(lon, lat)
        node = self.volume("kelvin", (1, 64, 64), celestialCards() + [("BUNIT", "K"), ("BMAJ", beam),
                                                                    ("BMIN", beam), ("BPA", 0.)], model)
        output = self.reproject(self.parameters([node], SpatialGridMode=P.SpatialInput,
                                                ResolutionMode=P.ResolutionTarget, TargetBeamMajor=target * 3600.,
                                                TargetBeamMinor=target * 3600., TargetBeamPA=0.))
        self.assertEqual(output.GetAttribute("SlicerAstro.BUNIT").upper(), "K")
        self.assertAlmostEqual(float(output.GetAttribute("SlicerAstro.BMAJ")), target, places=9)
        result = voxelArray(output)[0].astype(float)
        self.assertAlmostEqual(float(np.nanmax(result)), 0.5 + beam ** 2 / target ** 2, delta=0.01)
        # far from the source, also at the edges (the corners, with less than
        # half of the kernel on the data, are blank)
        np.testing.assert_allclose(result[:3, 8:-8], 0.5, atol=2.e-3)
        np.testing.assert_allclose(result[8:-8, :3], 0.5, atol=2.e-3)
        slicer.mrmlScene.RemoveNode(output)

        jybeam = self.volume("narrower", (1, 32, 32), celestialCards(crpix=(16.5, 16.5)) + [
            ("BUNIT", "JY/BEAM"), ("BMAJ", beam), ("BMIN", beam), ("BPA", 0.)])
        pnode = self.parameters([jybeam], SpatialGridMode=P.SpatialInput, ResolutionMode=P.ResolutionTarget,
                                TargetBeamMajor=0.5 * beam * 3600., TargetBeamMinor=0.5 * beam * 3600.)
        self.assertFalse(self.logic.Reproject(pnode))
        self.assertIn("smaller than the beam", self.logic.GetLastError())
        nobeam = self.volume("nobeam", (1, 32, 32), celestialCards(crpix=(16.5, 16.5)) + [("BUNIT", "JY/BEAM")])
        pnode = self.parameters([nobeam], SpatialGridMode=P.SpatialInput, ResolutionMode=P.ResolutionTarget,
                                TargetBeamMajor=60., TargetBeamMinor=60.)
        self.assertFalse(self.logic.Reproject(pnode))
        self.assertIn("beam (BMAJ, BMIN, BPA) is needed", self.logic.GetLastError())

    def test_ObservationTime(self):
        """Topocentric data observed from 0h to 12h (MJD-OBS at the start,
        MJD-AVG at 6h) on barycentric channels: the conversion uses MJD-AVG,
        the representative time of the observation (FITS WCS paper III, sect.
        7), not the start. A linear spectrum (value = input channel) gives
        the input channel of each output channel exactly."""
        self.delayDisplay("Observation time")
        from vtkAstroCoordinatesPython import vtkAstroFrames
        import vtk
        P = slicer.vtkMRMLAstroReprojectParametersNode
        f0 = HI_REST_FREQUENCY
        ra, dec = 83.8, 10.
        start, average = 51544.0, 51544.25
        # an observatory at latitude 52.9 deg (ITRF, metres)
        observatory = (3828445., 445223., 5064921.)
        cards = celestialCards(crval=(ra, dec), crpix=(2.5, 2.5)) + [
            ("CTYPE3", "FREQ"), ("CRVAL3", f0 + 5.e5), ("CDELT3", -1.e4), ("CRPIX3", 1.), ("CUNIT3", "Hz"),
            ("RESTFREQ", f0), ("SPECSYS", "TOPOCENT"), ("MJD-OBS", start), ("MJD-AVG", average),
            ("OBSGEO-X", observatory[0]), ("OBSGEO-Y", observatory[1]), ("OBSGEO-Z", observatory[2])]
        node = self.volume("topocentric", (100, 4, 4), cards)
        self.fill(node, np.broadcast_to(np.arange(100.)[:, None, None], (100, 4, 4)))
        pnode = self.parameters([node], SpatialGridMode=P.SpatialInput, SpectralGridMode=P.SpectralManual,
                                SpectralType="FREQ", SpectralFrame="BARYCENT", RestFrequency=f0,
                                SpectralStart=f0 + 2.e5, SpectralStep=-1.e4, SpectralCount=40,
                                SpectralMethod=P.SpectralLinear)
        output = self.reproject(pnode)
        result = voxelArray(output)[:, 2, 2].astype(float)

        def inputChannel(frequency, mjd):
            topocentric = vtk.reference(0.)
            self.assertTrue(vtkAstroFrames.ConvertFrequency(frequency, vtkAstroFrames.Barycentric,
                                                            vtkAstroFrames.Topocentric, ra, dec, mjd, observatory,
                                                            topocentric))
            return (float(topocentric) - (f0 + 5.e5)) / -1.e4
        for k in (0, 20, 39):
            frequency = f0 + 2.e5 - 1.e4 * k
            # 6 hours of Earth rotation: about 0.3 km/s (0.14 channel)
            self.assertGreater(abs(inputChannel(frequency, average) - inputChannel(frequency, start)), 0.05)
            self.assertAlmostEqual(result[k], inputChannel(frequency, average), delta=2.e-3, msg=f"channel {k}")

    def test_EclipticFrame(self):
        """Ecliptic coordinates (FITS ELON/ELAT, mean ecliptic and equinox of
        J2000): a source at FK5 (150, 60) deg is at ecliptic (127.0370102814,
        44.0366752362) deg (astropy BarycentricMeanEcliptic, IAU 2006). An
        ecliptic map reprojected on an equatorial grid, and an equatorial map
        on a manual ecliptic grid, put the source there."""
        self.delayDisplay("Ecliptic frame")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        fk5 = (150., 60.)
        ecliptic = (127.0370102814, 44.0366752362)
        eclipticFrame = (("RADESYS", "FK5"), ("EQUINOX", 2000.))
        node = self.volume("ecliptic", (1, 64, 64),
                           celestialCards(projection="CAR", lon="ELON", lat="ELAT", crval=ecliptic, frame=eclipticFrame),
                           gaussianSource(ecliptic[0], ecliptic[1], 0.03))
        display = node.GetAstroVolumeDisplayNode()
        self.assertFalse(display.IsLongitudeRightAscension())
        self.assertEqual((display.GetLongitudeName(), display.GetLatitudeName()), ("\u03bb", "\u03b2"))
        reference = self.volume("equatorial", (1, 48, 48), celestialCards(crval=fk5, crpix=(24.5, 24.5)))
        output = self.reproject(self.parameters([node], ReferenceVolumeNodeID=reference.GetID(),
                                                SpatialGridMode=P.SpatialReference, InterpolationOrder=P.Bicubic))
        self.compareWithModel(output, gaussianSource(fk5[0], fk5[1], 0.03), 0.006)
        slicer.mrmlScene.RemoveNode(output)
        # the grid of the ecliptic input: frame and equinox
        pnode = self.parameters([node], SpatialGridMode=P.SpatialManual)
        self.assertTrue(self.logic.SetManualGridFromInput(pnode, True, False, True), self.logic.GetLastError())
        self.assertEqual((pnode.GetCelestialFrame(), pnode.GetEquinox()), ("ECLIPTIC", 2000.))

        equatorial = self.volume("equatorialSource", (1, 64, 64), celestialCards(crval=fk5),
                                 gaussianSource(fk5[0], fk5[1], 0.03))
        pnode = self.parameters([equatorial], SpatialGridMode=P.SpatialManual, CelestialFrame="ECLIPTIC", Equinox=2000.,
                                Projection="SIN", CenterLongitude=ecliptic[0], CenterLatitude=ecliptic[1],
                                PixelSizeX=7.2, PixelSizeY=7.2, SizeX=48, SizeY=48, Rotation=0.,
                                InterpolationOrder=P.Bicubic)
        self.assertIn("ECLIPTIC J2000", self.logic.DescribeOutputGrid(pnode))
        output = self.reproject(pnode)
        self.assertTrue(output.GetAttribute("SlicerAstro.CTYPE1").startswith("ELON"))
        self.assertTrue(output.GetAttribute("SlicerAstro.CTYPE2").startswith("ELAT"))
        self.compareWithModel(output, gaussianSource(ecliptic[0], ecliptic[1], 0.03), 0.006)

    def test_OutputFrames(self):
        """Manual grids in the Supergalactic frame and in FK4 B1950: a source
        at FK5 J2000 (150, 60) deg is at the positions computed by astropy
        (AstroFramesTest): Supergalactic (47.7298525587, -5.6464840258), FK4
        B1950 (149.1139436348, 60.2399584397)."""
        self.delayDisplay("Output frames")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        node = self.volume("fk5source", (1, 64, 64), celestialCards(crval=(150., 60.)),
                           gaussianSource(150., 60., 0.03))
        for frame, equinox, position, axis in (("SUPERGALACTIC", 0., (47.7298525587, -5.6464840258), "SLON"),
                                               ("FK4", 1950., (149.1139436348, 60.2399584397), "RA--")):
            pnode = self.parameters([node], SpatialGridMode=P.SpatialManual, CelestialFrame=frame, Equinox=equinox,
                                    Projection="SIN", CenterLongitude=position[0], CenterLatitude=position[1],
                                    PixelSizeX=7.2, PixelSizeY=7.2, SizeX=48, SizeY=48, Rotation=0.,
                                    InterpolationOrder=P.Bicubic)
            output = self.reproject(pnode)
            self.assertTrue(output.GetAttribute("SlicerAstro.CTYPE1").startswith(axis), frame)
            self.compareWithModel(output, gaussianSource(position[0], position[1], 0.03), 0.006)
            slicer.mrmlScene.RemoveNode(output)

    def test_ContinuumPrimaryBeam(self):
        """A continuum image without spectral axis: the primary beam model is
        computed at its observed frequency (SlicerAstro.ObservedFrequency, the
        frequency of a removed single-channel axis); without it, at the rest
        frequency (for images without RESTFRQ the reader assumes HI,
        1.420405752 GHz)."""
        self.delayDisplay("Continuum primary beam")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        path = os.path.join(self.directory, "continuum.fits")
        writeFITS(path, np.zeros((48, 48)), celestialCards(crval=(180., 0.), crpix=(24.5, 24.5), cdelt=(-0.01, 0.01)) +
                  [("OBSRA", 180.1), ("OBSDEC", 0.), ("BUNIT", "JY/BEAM")])
        node = slicer.util.loadVolume(path)
        self.fill(node, np.ones((48, 48)))
        node.SetAttribute("SlicerAstro.ObservedFrequency", "1.4e9")
        pnode = self.parameters([node], SpatialGridMode=P.SpatialInput, Combination=P.CombineOptimal,
                                InputCorrection=P.FluxCorrect, PrimaryBeamModel=P.GaussianPrimaryBeam,
                                DishDiameter=25., PrimaryBeamCutoff=0.2, ComputeWeight=1)
        self.reproject(pnode)
        weight = voxelArray(slicer.mrmlScene.GetNodeByID(pnode.GetWeightVolumeNodeID()))[0].astype(float)
        beam = np.vectorize(lambda d: gaussianPrimaryBeam(d, 1.4e9, 25.))(self.distances(node, 180.1, 0.))
        safe = np.abs(beam - 0.2) > 1.e-4
        np.testing.assert_allclose(weight[safe], np.where(beam >= 0.2, beam ** 2, 0.)[safe], rtol=1.e-5, atol=1.e-6)
        node.RemoveAttribute("SlicerAstro.ObservedFrequency")
        pnode = self.parameters([node], SpatialGridMode=P.SpatialInput, Combination=P.CombineOptimal,
                                InputCorrection=P.FluxCorrect, PrimaryBeamModel=P.GaussianPrimaryBeam,
                                DishDiameter=25., PrimaryBeamCutoff=0.2, ComputeWeight=1)
        self.reproject(pnode)
        weight = voxelArray(slicer.mrmlScene.GetNodeByID(pnode.GetWeightVolumeNodeID()))[0].astype(float)
        beam = np.vectorize(lambda d: gaussianPrimaryBeam(d, HI_REST_FREQUENCY, 25.))(self.distances(node, 180.1, 0.))
        safe = np.abs(beam - 0.2) > 1.e-4
        np.testing.assert_allclose(weight[safe], np.where(beam >= 0.2, beam ** 2, 0.)[safe], rtol=1.e-5, atol=1.e-6)

    def test_ChannelOverlapBlanks(self):
        """Channel overlap (channels twice as wide) with blank channels: an
        output channel half covered by valid data is their mean, an output
        channel without valid data is blank."""
        self.delayDisplay("Channel overlap and blanks")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        node = self.spectralCube("blanks", 20)
        spectrum = 1. + np.arange(20.)
        spectrum[5] = np.nan
        spectrum[8:10] = np.nan
        self.fill(node, np.broadcast_to(spectrum[:, None, None], (20, 6, 6)))
        output = self.reproject(self.parameters([node], SpatialGridMode=P.SpatialInput,
                                                SpectralGridMode=P.SpectralResample, SpectralResampleFactor=2.,
                                                SpectralMethod=P.SpectralOverlap))
        result = voxelArray(output)[:, 3, 3].astype(float)
        self.assertEqual(len(result), 10)
        self.assertAlmostEqual(result[0], 1.5, places=5)    # channels 0 and 1
        self.assertAlmostEqual(result[2], 5., places=5)     # channel 4 (5 blank)
        self.assertTrue(math.isnan(result[4]))              # channels 8 and 9 blank

    def test_Distortion(self):
        """An image with SIP distortion (A_2_0 = 1e-3, Shupe et al. 2005)
        reprojected on the linear TAN grid with the same reference: a source
        at the pixel offset u = 20 from CRPIX is at u + A_2_0 u^2 = 20.4 on
        the linear grid (same projection plane: exact)."""
        self.delayDisplay("Distortion (SIP)")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        cards = celestialCards(projection="TAN-SIP", crpix=(32.5, 32.5)) + [
            ("A_ORDER", 2), ("A_2_0", 1.e-3), ("B_ORDER", 2), ("B_0_2", 0.)]
        node = self.volume("sip", (1, 64, 64), cards)
        reference = self.volume("linear", (1, 64, 64), celestialCards(projection="TAN", crpix=(32.5, 32.5)))
        y, x = np.mgrid[0:64, 0:64].astype(float)
        u0 = 20.
        # pixel (0-based) 31.5 + u0 has u = u0
        self.fill(node, np.exp(-0.5 * ((x - 31.5 - u0) ** 2 + (y - 31.5) ** 2) / 1.5 ** 2))
        output = self.reproject(self.parameters([node], ReferenceVolumeNodeID=reference.GetID(),
                                                SpatialGridMode=P.SpatialReference, InterpolationOrder=P.Bicubic))
        result = np.nan_to_num(voxelArray(output)[0].astype(float))
        cx, cy = (result * x).sum() / result.sum(), (result * y).sum() / result.sum()
        self.assertAlmostEqual(cx, 31.5 + u0 + 1.e-3 * u0 ** 2, delta=0.05)
        self.assertAlmostEqual(cy, 31.5, delta=0.05)

    def test_ErrorsAndWarnings(self):
        """Refused computations (with their reason) and warnings: noise
        weighting without noise, a primary beam volume on another grid, no
        dish diameter, inputs that do not overlap (sky, channels), velocity
        matching without rest frequency; different beams without a common
        resolution, an unknown spectral frame, a combination without primary
        beam. The noise of an input is by default the one estimated at load
        (DisplayThreshold)."""
        self.delayDisplay("Errors and warnings")
        P = slicer.vtkMRMLAstroReprojectParametersNode

        def refused(pnode, reason):
            self.assertFalse(self.logic.Reproject(pnode), reason)
            self.assertIn(reason, self.logic.GetLastError())

        a, b = self.pointings(shape=(16, 16), offsets=(0., 0.))
        for node in (a, b):
            node.SetAttribute("SlicerAstro.DisplayThreshold", "0")
        refused(self.parameters([a, b], SpatialGridMode=P.SpatialInput, Combination=P.CombineOptimal,
                                NoiseWeighting=1, PrimaryBeamModel=P.NoPrimaryBeam), "noise of the data is needed")
        small = self.volume("smallbeam", (1, 8, 8), celestialCards(crpix=(4.5, 4.5)))
        pnode = self.parameters([a], SpatialGridMode=P.SpatialInput, Combination=P.CombineOptimal,
                                PrimaryBeamModel=P.VolumePrimaryBeam)
        self.logic.SetInputPrimaryBeam(pnode, 0, small.GetID())
        refused(pnode, "primary beam volume with the grid of the data")
        refused(self.parameters([a], SpatialGridMode=P.SpatialInput, Combination=P.CombineOptimal,
                                PrimaryBeamModel=P.GaussianPrimaryBeam, DishDiameter=0.), "dish diameter is needed")
        far = self.volume("far", (1, 16, 16), celestialCards(crval=(181., 0.), crpix=(8.5, 8.5)))
        refused(self.parameters([a, far], SpatialGridMode=P.SpatialIntersection, CelestialFrame="FK5",
                                Projection="SIN", PixelSizeX=0.), "do not overlap")
        low, high = self.spectralCube("lowChannels", 20, 0., 2000.), self.spectralCube("highChannels", 20, 100000., 2000.)
        refused(self.parameters([low, high], SpatialGridMode=P.SpatialInput, SpectralGridMode=P.SpectralIntersection,
                                SpectralType="VRAD", SpectralFrame="BARYCENT", RestFrequency=HI_REST_FREQUENCY,
                                SpectralStep=0.), "do not overlap")
        # an optical cube without RESTWAV (or RESTFRQ): no line is assumed
        cards = celestialCards(crpix=(3.5, 3.5)) + [("CTYPE3", "WAVE"), ("CRVAL3", 6.5e-7), ("CDELT3", 1.e-10),
                                                    ("CRPIX3", 1.), ("CUNIT3", "m"), ("SPECSYS", "BARYCENT")]
        noRest = self.volume("noRestFrequency", (10, 6, 6), cards)
        refused(self.parameters([noRest], ReferenceVolumeNodeID=low.GetID(), SpatialGridMode=P.SpatialInput,
                                SpectralGridMode=P.SpectralReference, SpectralMatching=P.MatchVelocity),
                "rest frequencies")

        # warnings
        beams = []
        for name, beam in (("beam1", (0.01, 0.01, 0.)), ("beam2", (0.012, 0.006, 45.))):
            node = self.volume(name, (1, 16, 16), celestialCards(crpix=(8.5, 8.5)) + [
                ("BUNIT", "JY/BEAM"), ("BMAJ", beam[0]), ("BMIN", beam[1]), ("BPA", beam[2])])
            node.SetAttribute("SlicerAstro.DisplayThreshold", "2")
            beams.append(node)
        pnode = self.parameters(beams, SpatialGridMode=P.SpatialInput, Combination=P.CombineOptimal,
                                PrimaryBeamModel=P.NoPrimaryBeam, NoiseWeighting=1, ComputeSensitivity=1)
        output = self.reproject(pnode)
        warnings = self.logic.GetLastWarnings()
        self.assertIn("different beams", warnings)
        self.assertIn("no primary beam model", warnings)
        common = [0., 0., 0.]
        self.assertTrue(self.logic.GetCommonBeam(pnode, common))
        self.assertAlmostEqual(float(output.GetAttribute("SlicerAstro.BMAJ")) * 3600., common[0], delta=1.e-3)
        # noises 2 and 2 (DisplayThreshold): 1 / sqrt(1/4 + 1/4)
        sensitivity = voxelArray(slicer.mrmlScene.GetNodeByID(pnode.GetSensitivityVolumeNodeID()))
        np.testing.assert_allclose(sensitivity, 1. / math.sqrt(0.5), rtol=1.e-6)
        cards = celestialCards(crpix=(3.5, 3.5)) + [("CTYPE3", "VRAD"), ("CRVAL3", 0.), ("CDELT3", 1000.),
                                                    ("CRPIX3", 1.), ("CUNIT3", "m/s"), ("RESTFREQ", HI_REST_FREQUENCY),
                                                    ("SPECSYS", "SOURCE")]
        source = self.volume("sourceFrame", (10, 6, 6), cards)
        pnode = self.parameters([source], SpatialGridMode=P.SpatialInput, SpectralGridMode=P.SpectralInput)
        self.assertTrue(self.logic.SetManualGridFromInput(pnode, False, True, False), self.logic.GetLastError())
        pnode.SetSpectralGridMode(P.SpectralManual)
        pnode.SetSpectralFrame("LSRK")
        self.reproject(pnode)
        self.assertIn("SPECSYS) unknown", self.logic.GetLastWarnings())

    def test_NoiseAfterChannelResampling(self):
        """Independent channels of noise sigma averaged by the channel
        overlap: an output channel of n input channels has the noise
        sigma sqrt(sum w_j^2) / sum w_j = sigma / sqrt(n). The sensitivity
        output gives it exactly; the standard deviation of the result agrees
        (Gaussian noise, 1% statistical error)."""
        self.delayDisplay("Noise after channel resampling")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        sigma = 2.
        node = self.spectralCube("noisyChannels", 60, size=40)
        rng = np.random.default_rng(1)
        self.fill(node, rng.normal(0., sigma, (60, 40, 40)))
        for factor in (2., 3.):
            pnode = self.parameters([node], SpatialGridMode=P.SpatialInput, SpectralGridMode=P.SpectralResample,
                                    SpectralResampleFactor=factor, SpectralMethod=P.SpectralOverlap,
                                    Combination=P.CombineMean, PrimaryBeamModel=P.NoPrimaryBeam,
                                    InputNoises=str(sigma), ComputeSensitivity=1)
            output = self.reproject(pnode)
            expected = sigma / math.sqrt(factor)
            sensitivity = voxelArray(slicer.mrmlScene.GetNodeByID(pnode.GetSensitivityVolumeNodeID()))
            np.testing.assert_allclose(sensitivity, expected, rtol=1.e-6)
            self.assertAlmostEqual(float(np.std(voxelArray(output))) / expected, 1., delta=0.03)

    def test_NoiseAfterConvolution(self):
        """Noise after the convolution to a target beam T. Jy/beam data of
        beam B with noise correlated as the beam (white noise convolved with
        a Gaussian of covariance B / 2: autocorrelation of covariance B):
        sigma' / sigma = (Omega_T / Omega_B) (det B / det(2 T - B))^(1/4)
        (here 28.8" circular -> 72" x 43.2" at 30 deg: 1.489). Jy/pixel data with
        independent pixels: sigma' / sigma = sqrt(sum k_i^2), k the target
        beam with unit peak (about sqrt(pi sigma_x sigma_y) pixels). The
        sensitivity output gives the factor, the standard deviation of the
        result agrees (statistical error about 1.5%)."""
        self.delayDisplay("Noise after convolution")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        size, pixel = 384, 0.002
        beam = (0.008, 0.008, 0.)
        target = (0.020, 0.012, 30.)
        fwhmToSigma = 1. / (2. * math.sqrt(2. * math.log(2.)))

        def covariance(fwhm):
            """Covariance (pixels^2; x = east, y = north) of a beam."""
            major, minor, pa = fwhm[0] / pixel * fwhmToSigma, fwhm[1] / pixel * fwhmToSigma, math.radians(fwhm[2])
            u = np.array([math.sin(pa), math.cos(pa)])
            v = np.array([math.cos(pa), -math.sin(pa)])
            return major ** 2 * np.outer(u, u) + minor ** 2 * np.outer(v, v)

        rng = np.random.default_rng(2)
        # correlated noise: the white noise filtered by the transform of a
        # Gaussian of covariance B / 2 (x = -east on the pixel grid: the sign
        # of the off-diagonal terms does not matter for a circular beam)
        fy = np.fft.fftfreq(size)[:, None]
        fx = np.fft.fftfreq(size)[None, :]
        B = covariance(beam)
        transfer = np.exp(-2. * math.pi ** 2 * (B[0, 0] * fx ** 2 + 2. * B[0, 1] * fx * fy + B[1, 1] * fy ** 2) / 2.)
        correlated = np.real(np.fft.ifft2(np.fft.fft2(rng.normal(0., 1., (size, size))) * transfer))
        correlated /= np.std(correlated)
        T = covariance(target)
        expected = (math.sqrt(np.linalg.det(T) / np.linalg.det(B)) *
                    (np.linalg.det(B) / np.linalg.det(2. * T - B)) ** 0.25)
        # Jy/pixel: the kernel is the target beam (unit peak); the sum of its
        # squares does not depend on the orientation of the x axis
        y, x = np.mgrid[-40:41, -40:41].astype(float)
        inverse = np.linalg.inv(T)
        kernel = np.exp(-0.5 * (inverse[0, 0] * x * x + 2. * inverse[0, 1] * x * y + inverse[1, 1] * y * y))
        perPixel = math.sqrt(float(np.sum(kernel ** 2)))
        for name, unit, beamCards, noise, factor in (
                ("correlatedNoise", "JY/BEAM", [("BMAJ", beam[0]), ("BMIN", beam[1]), ("BPA", beam[2])],
                 correlated, expected),
                ("pixelNoise", "JY/PIXEL", [], rng.normal(0., 1., (size, size)), perPixel)):
            node = self.volume(name, (1, size, size), celestialCards(crval=(180., 0.), crpix=(size / 2. + 0.5,) * 2,
                                                                     cdelt=(-pixel, pixel)) +
                               [("BUNIT", unit)] + beamCards)
            self.fill(node, noise)
            pnode = self.parameters([node], SpatialGridMode=P.SpatialInput, ResolutionMode=P.ResolutionTarget,
                                    TargetBeamMajor=target[0] * 3600., TargetBeamMinor=target[1] * 3600.,
                                    TargetBeamPA=target[2], Combination=P.CombineMean,
                                    PrimaryBeamModel=P.NoPrimaryBeam, InputNoises="1", ComputeSensitivity=1)
            output = self.reproject(pnode)
            sensitivity = voxelArray(slicer.mrmlScene.GetNodeByID(pnode.GetSensitivityVolumeNodeID()))
            np.testing.assert_allclose(sensitivity[np.isfinite(sensitivity)], factor, rtol=1.e-3, err_msg=name)
            margin = 40
            inner = voxelArray(output)[0, margin:-margin, margin:-margin].astype(float)
            self.assertAlmostEqual(float(np.std(inner)) / factor, 1., delta=0.06, msg=name)

    def test_PointingOfNonEquatorialData(self):
        """A primary beam model on Galactic data: the pointing centre
        (OBSRA, OBSDEC: FK5 J2000, the RADESYS and EQUINOX of the header) is
        converted to Galactic coordinates. Without OBSRA, OBSDEC the beam is
        centred on the reference position (CRVAL), with a warning."""
        self.delayDisplay("Pointing of Galactic data")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        from vtkAstroCoordinatesPython import vtkAstroFrames as F
        frequency, dish, cutoff = 1.4e9, 25., 0.2
        centre, pointing = [0., 0.], [0., 0.]
        self.assertTrue(F.ConvertCelestial(180., 0., F.FK5, 2000., F.Galactic, 0., 0., centre))
        self.assertTrue(F.ConvertCelestial(180.1, 0.05, F.FK5, 2000., F.Galactic, 0., 0., pointing))
        path = os.path.join(self.directory, "galacticPointing.fits")
        writeFITS(path, np.zeros((48, 48)),
                  celestialCards(lon="GLON", lat="GLAT", crval=tuple(centre), crpix=(24.5, 24.5), cdelt=(-0.01, 0.01)) +
                  [("OBSRA", 180.1), ("OBSDEC", 0.05), ("BUNIT", "JY/BEAM")])
        node = slicer.util.loadVolume(path)
        self.fill(node, np.ones((48, 48)))
        node.SetAttribute("SlicerAstro.ObservedFrequency", str(frequency))
        for obs, expectedCentre in ((True, pointing), (False, centre)):
            if not obs:
                node.RemoveAttribute("SlicerAstro.OBSRA")
                node.RemoveAttribute("SlicerAstro.OBSDEC")
            pnode = self.parameters([node], SpatialGridMode=P.SpatialInput, Combination=P.CombineOptimal,
                                    InputCorrection=P.FluxCorrect, PrimaryBeamModel=P.GaussianPrimaryBeam,
                                    DishDiameter=dish, PrimaryBeamCutoff=cutoff, ComputeWeight=1)
            self.reproject(pnode)
            warned = "no pointing centre" in self.logic.GetLastWarnings()
            self.assertEqual(warned, not obs)
            weight = voxelArray(slicer.mrmlScene.GetNodeByID(pnode.GetWeightVolumeNodeID()))[0].astype(float)
            beam = np.vectorize(lambda d: gaussianPrimaryBeam(d, frequency, dish))(
                self.distances(node, expectedCentre[0], expectedCentre[1]))
            safe = np.abs(beam - cutoff) > 1.e-4
            np.testing.assert_allclose(weight[safe], np.where(beam >= cutoff, beam ** 2, 0.)[safe], rtol=1.e-5,
                                       atol=1.e-6)

    def test_Cancel(self):
        """A long reprojection (exact overlap, 4 million output pixels)
        started from the panel and cancelled with the Cancel button of the
        run button: no output, the reason is "cancelled"."""
        self.delayDisplay("Cancel")
        P = slicer.vtkMRMLAstroReprojectParametersNode
        node = self.volume("large", (1, 1000, 1000), celestialCards(crpix=(500.5, 500.5)))
        selectionNode = slicer.app.applicationLogic().GetSelectionNode()
        selectionNode.SetActiveVolumeID(node.GetID())
        slicer.util.mainWindow().moduleSelector().selectModule("AstroReproject")
        widget = slicer.modules.astroreproject.widgetRepresentation()
        pnode = widget.mrmlAstroReprojectParametersNode()
        pnode.SetInputVolumeNodeIDs(node.GetID())
        pnode.SetOutputVolumeNodeID("")
        pnode.SetSpatialGridMode(P.SpatialResample)
        pnode.SetSpatialResampleFactor(2.)
        pnode.SetInterpolationOrder(P.ExactOverlap)
        slicer.app.processEvents()
        volumes = len(slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode"))
        run = slicer.util.findChild(widget, "RunButton")
        run.pushButton().click()
        self.assertTrue(run.running, "the reprojection did not start: " + self.logic.GetLastError())
        slicer.app.processEvents()
        run.cancelButton().click()
        slicer.qSlicerAstroBackgroundRunner().waitForJobs()
        slicer.app.processEvents()
        self.assertFalse(run.running)
        self.assertEqual(self.logic.GetLastError(), "cancelled")
        self.assertEqual(len(slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode")), volumes)
        pnode.SetInterpolationOrder(P.Bilinear)
        pnode.SetSpatialResampleFactor(1.)
        self.delayDisplay("Test passed")
