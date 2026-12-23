import glob
import gzip
import math
import os
import shutil
import stat
import tempfile

import numpy as np

import slicer
import vtk
from slicer.ScriptedLoadableModule import (
    ScriptedLoadableModule,
    ScriptedLoadableModuleLogic,
    ScriptedLoadableModuleTest,
    ScriptedLoadableModuleWidget,
)

SPEED_OF_LIGHT = 299792458.0
HI_REST_FREQUENCY = 1.42040575177e9

# BITPIX -> big-endian numpy type of the FITS data
FITS_TYPES = {8: ">u1", 16: ">i2", 32: ">i4", 64: ">i8", -32: ">f4", -64: ">f8"}


class AstroFITSIOTest(ScriptedLoadableModule):
    def __init__(self, parent):
        ScriptedLoadableModule.__init__(self, parent)
        self.parent.title = "Astro FITS IO Test"
        self.parent.categories = ["Testing.TestCases"]
        self.parent.dependencies = ["AstroVolume"]
        self.parent.contributors = ["Davide Punzo (Kapteyn Astronomical Institute)"]
        self.parent.helpText = """
Reading and writing of FITS files: synthetic files (written by the test) with
known voxel values and world coordinates: data types and scaling, blank voxels,
projections, celestial frames, spectral axes and header dialects, dimensions,
extensions, compression (gzip, tile compression) and save/load round trips.
"""
        self.parent.hidden = True


class AstroFITSIOTestWidget(ScriptedLoadableModuleWidget):
    pass


class AstroFITSIOTestLogic(ScriptedLoadableModuleLogic):
    pass


#
# FITS writing (no dependencies)
#


def fitsCard(key, value=None, comment=None):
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
    card = f"{key:8s}= {text}"
    if comment:
        card += " / " + comment
    return card[:80].ljust(80)


def fitsHeader(cards):
    text = "".join(fitsCard(*card) if isinstance(card, tuple) else fitsCard(card) for card in cards)
    text += "END".ljust(80)
    text += " " * (-len(text) % 2880)
    return text.encode("ascii")


def fitsData(data, bitpix):
    payload = np.ascontiguousarray(data, dtype=FITS_TYPES[bitpix]).tobytes()
    return payload + b"\0" * (-len(payload) % 2880)


def imageCards(data, bitpix, wcs, primary=True):
    """Structural cards of an image HDU, then the WCS (list of (key, value))."""
    cards = [("SIMPLE", True)] if primary else [("XTENSION", "IMAGE")]
    cards += [("BITPIX", bitpix), ("NAXIS", data.ndim)]
    cards += [(f"NAXIS{axis}", size) for axis, size in enumerate(reversed(data.shape), start=1)]
    if not primary:
        cards += [("PCOUNT", 0), ("GCOUNT", 1)]
    return cards + list(wcs)


def writeFITS(path, data, bitpix, wcs, extension=False):
    """Single image HDU, or (extension) an empty primary HDU and an image extension."""
    if extension:
        content = fitsHeader([("SIMPLE", True), ("BITPIX", 8), ("NAXIS", 0), ("EXTEND", True)])
        content += fitsHeader(imageCards(data, bitpix, wcs, primary=False)) + fitsData(data, bitpix)
    else:
        content = fitsHeader(imageCards(data, bitpix, wcs)) + fitsData(data, bitpix)
    opener = gzip.open if path.endswith(".gz") else open
    with opener(path, "wb") as f:
        f.write(content)


def writeTileCompressedFITS(path, data, wcs):
    """Tile-compressed (.fz) float image: one tile, GZIP_1, no quantization (lossless)."""
    tile = gzip.compress(np.ascontiguousarray(data, dtype=">f4").tobytes())
    cards = [("XTENSION", "BINTABLE"), ("BITPIX", 8), ("NAXIS", 2), ("NAXIS1", 8), ("NAXIS2", 1),
             ("PCOUNT", len(tile)), ("GCOUNT", 1), ("TFIELDS", 1),
             ("TTYPE1", "COMPRESSED_DATA"), ("TFORM1", f"1PB({len(tile)})"),
             ("ZIMAGE", True), ("ZBITPIX", -32), ("ZNAXIS", data.ndim)]
    cards += [(f"ZNAXIS{axis}", size) for axis, size in enumerate(reversed(data.shape), start=1)]
    cards += [(f"ZTILE{axis}", size) for axis, size in enumerate(reversed(data.shape), start=1)]
    cards += [("ZCMPTYPE", "GZIP_1"), ("ZQUANTIZ", "NONE")] + list(wcs)
    table = np.array([len(tile), 0], dtype=">i4").tobytes() + tile
    table += b"\0" * (-len(table) % 2880)
    content = fitsHeader([("SIMPLE", True), ("BITPIX", 8), ("NAXIS", 0), ("EXTEND", True)])
    content += fitsHeader(cards) + table
    with open(path, "wb") as f:
        f.write(content)


def readHeaderCards(path):
    """Keywords and values of the primary header of a FITS file."""
    cards = {}
    with open(path, "rb") as f:
        while True:
            block = f.read(2880)
            if not block:
                break
            for start in range(0, 2880, 80):
                card = block[start:start + 80].decode("ascii", "replace")
                key = card[:8].strip()
                if key == "END":
                    return cards
                if card[8:10] == "= ":
                    cards[key] = card[10:].split("/")[0].strip().strip("'").strip()
    return cards


def celestialWCS(projection="SIN", lon="RA--", lat="DEC-", crval=(180.0, 30.0), crpix=(3.0, 3.0),
                 cdelt=(-0.001, 0.001), frame=(("RADESYS", "FK5"), ("EQUINOX", 2000.0))):
    return [(f"CTYPE1", f"{lon}-{projection}"), ("CRVAL1", crval[0]), ("CDELT1", cdelt[0]),
            ("CRPIX1", crpix[0]), ("CUNIT1", "deg"),
            (f"CTYPE2", f"{lat}-{projection}"), ("CRVAL2", crval[1]), ("CDELT2", cdelt[1]),
            ("CRPIX2", crpix[1]), ("CUNIT2", "deg")] + list(frame)


def radioVelocityWCS(crval=1000.0, cdelt=5000.0, crpix=1.0):
    return [("CTYPE3", "VRAD"), ("CRVAL3", crval), ("CDELT3", cdelt), ("CRPIX3", crpix), ("CUNIT3", "m/s"),
            ("RESTFREQ", HI_REST_FREQUENCY), ("SPECSYS", "BARYCENT")]


def beamCards(bunit="JY/BEAM"):
    return [("BUNIT", bunit), ("BMAJ", 0.004), ("BMIN", 0.003), ("BPA", 30.0)]


def cubeData(shape=(4, 5, 6), dtype=np.float32):
    """Distinct values (no two voxels equal)."""
    return (np.arange(np.prod(shape)).reshape(shape) * 0.25 - 3.0).astype(dtype)


def separationMilliarcsec(a, b):
    """Angular distance (mas) of two (longitude, latitude) positions in degrees."""
    import math
    la, ba, lb, bb = map(math.radians, (a[0], a[1], b[0], b[1]))
    x = math.cos(bb) * math.sin(lb - la)
    y = math.cos(ba) * math.sin(bb) - math.sin(ba) * math.cos(bb) * math.cos(lb - la)
    z = math.sin(ba) * math.sin(bb) + math.cos(ba) * math.cos(bb) * math.cos(lb - la)
    return math.degrees(math.atan2(math.hypot(x, y), z)) * 3.6e6


def voxelArray(volumeNode):
    from vtk.util.numpy_support import vtk_to_numpy
    imageData = volumeNode.GetImageData()
    dims = imageData.GetDimensions()
    return vtk_to_numpy(imageData.GetPointData().GetScalars()).reshape(dims[2], dims[1], dims[0])


class AstroFITSIOTestTest(ScriptedLoadableModuleTest):
    def setUp(self):
        slicer.mrmlScene.Clear(0)
        self.directory = os.path.join(slicer.app.temporaryPath, "AstroFITSIOTest")
        if os.path.isdir(self.directory):
            for path in glob.glob(os.path.join(self.directory, "**"), recursive=True):
                os.chmod(path, stat.S_IRWXU)
            shutil.rmtree(self.directory)
        os.makedirs(self.directory)

    def runTest(self):
        for test in (self.test_DataTypes, self.test_WesterborkUnits, self.test_Projections,
                     self.test_EquatorAndOneDegreePixels, self.test_TickLabels,
                     self.test_CelestialFrames, self.test_SpectralAxes, self.test_HeaderDialects,
                     self.test_Dimensions,
                     self.test_MissingWCS, self.test_Extension, self.test_ExtensionsAndParts,
                     self.test_WavelengthsWithoutLine, self.test_DisplayOptions,
                     self.test_Compression, self.test_DamagedFile, self.test_PathNotASCII,
                     self.test_NamesWithBrackets, self.test_FailedSave,
                     self.test_RoundTrip, self.test_RoundTripHeaders, self.test_DataRange,
                     self.test_Memory, self.test_LargeCube):
            self.setUp()
            test()

    #
    # helpers
    #

    def load(self, path):
        """The astronomical volume read from path, or None."""
        try:
            node = slicer.util.loadVolume(path)
        except RuntimeError:
            return None
        return node

    def assertVoxels(self, node, expected, rtol=1.e-6):
        voxels = voxelArray(node)
        self.assertEqual(voxels.shape, expected.shape)
        nanExpected = np.isnan(expected)
        self.assertTrue(np.array_equal(np.isnan(voxels), nanExpected))
        np.testing.assert_allclose(voxels[~nanExpected], expected[~nanExpected], rtol=rtol, atol=1.e-12)

    def world(self, node, ijk):
        world = [0.0, 0.0, 0.0]
        self.assertTrue(node.GetAstroVolumeDisplayNode().GetReferenceSpace([float(v) for v in ijk], world))
        return world

    def assertWorld(self, node, ijk, expected, places=(9, 9, 6)):
        world = self.world(node, ijk)
        for axis in range(len(expected)):
            self.assertAlmostEqual(world[axis], expected[axis], places=places[axis],
                                   msg=f"{node.GetName()}: axis {axis} at {ijk}: {world} != {expected}")

    def displayWorld(self, node, ijk):
        """World coordinates shown (display options of Inspect > Info)."""
        world = [0.0, 0.0, 0.0]
        self.assertTrue(node.GetAstroVolumeDisplayNode().GetDisplaySpace([float(v) for v in ijk], world))
        return world

    def assertRoundTripWCS(self, node):
        """Pixel -> world -> pixel at the corners."""
        dims = node.GetImageData().GetDimensions()
        displayNode = node.GetAstroVolumeDisplayNode()
        for i in (0, dims[0] - 1):
            for j in (0, dims[1] - 1):
                for k in {0, dims[2] - 1}:
                    world = self.world(node, (i, j, k))
                    ijk = [0.0, 0.0, 0.0]
                    self.assertTrue(displayNode.GetIJKSpace(world, ijk))
                    for axis, value in enumerate((i, j, k)):
                        self.assertAlmostEqual(ijk[axis], value, places=6)

    #
    # tests
    #

    def test_DataTypes(self):
        """BITPIX 8, 16, 32, 64, -32, -64 with BSCALE/BZERO and blank voxels (BLANK, NaN)."""
        self.delayDisplay("FITS data types")
        shape = (4, 5, 6)
        cases = {8: (1.0, 0.0, None), 16: (2.0, 10.0, -32768), 32: (0.5, -3.0, -2147483648),
                 64: (1.0, 0.0, None), -32: (1.0, 0.0, None), -64: (1.0, 0.0, None)}
        for bitpix, (bscale, bzero, blank) in cases.items():
            raw = (np.arange(np.prod(shape)).reshape(shape) % 200).astype(np.float64)
            if bitpix < 0:
                raw = raw * 0.37 - 5.0
                raw[0, 0, 1] = np.nan
            elif blank is not None:
                raw[0, 0, 1] = blank
            cards = celestialWCS() + radioVelocityWCS() + beamCards() + [("BSCALE", bscale), ("BZERO", bzero)]
            if blank is not None:
                cards.append(("BLANK", blank))
            path = os.path.join(self.directory, f"bitpix{bitpix:+d}.fits")
            writeFITS(path, raw, bitpix, cards)
            node = self.load(path)
            self.assertIsNotNone(node, f"BITPIX {bitpix}")
            self.assertTrue(node.IsA("vtkMRMLAstroVolumeNode"))
            expectedType = vtk.VTK_DOUBLE if bitpix in (64, -64) else vtk.VTK_FLOAT
            self.assertEqual(node.GetImageData().GetScalarType(), expectedType, f"BITPIX {bitpix}")
            expected = raw * bscale + bzero
            if blank is not None:
                expected[raw == blank] = np.nan
            self.assertVoxels(node, expected)
        self.delayDisplay("Test passed")

    def test_WesterborkUnits(self):
        """W.U. (Westerbork units) are converted to Jy/beam (5 mJy/beam)."""
        self.delayDisplay("Westerbork units")
        data = cubeData()
        path = os.path.join(self.directory, "wu.fits")
        writeFITS(path, data, -32, celestialWCS() + radioVelocityWCS() + beamCards("W.U."))
        node = self.load(path)
        self.assertIsNotNone(node)
        self.assertEqual(node.GetAttribute("SlicerAstro.BUNIT"), "JY/BEAM")
        self.assertVoxels(node, data.astype(np.float64) * 0.005)
        self.delayDisplay("Test passed")

    def test_Projections(self):
        """Celestial projections: the reference pixel is at the reference coordinates;
        pixel -> world -> pixel is the identity; CAR at the equator is linear."""
        self.delayDisplay("Celestial projections")
        data = cubeData()
        for projection in ("SIN", "TAN", "CAR", "SFL", "ZEA", "AIT", "ARC", "STG", "NCP"):
            crval = (180.0, 0.0) if projection in ("CAR", "SFL", "AIT") else (180.0, 30.0)
            path = os.path.join(self.directory, f"projection_{projection}.fits")
            writeFITS(path, data, -32, celestialWCS(projection, crval=crval) + radioVelocityWCS() + beamCards())
            node = self.load(path)
            self.assertIsNotNone(node, projection)
            self.assertEqual(node.GetAstroVolumeDisplayNode().GetWCSStatus(), 0, projection)
            self.assertWorld(node, (2, 2, 0), (crval[0], crval[1], 1000.0))
            self.assertRoundTripWCS(node)
            if projection == "CAR":
                # plate carree with the reference point at the equator: linear
                for i, j in ((0, 0), (5, 4), (1, 3)):
                    self.assertWorld(node, (i, j, 0), (180.0 - 0.001 * (i - 2), 0.001 * (j - 2), 1000.0))
        self.delayDisplay("Test passed")

    def test_EquatorAndOneDegreePixels(self):
        """Headers with the values of missing keywords: the reference point
        exactly on the equator (CRVAL2 = 0) has the orientation of the ones
        beside it; pixels of exactly 1 degree are valid, missing pixel steps
        are not."""
        self.delayDisplay("Reference point on the equator, pixels of 1 degree")
        data = cubeData()
        for increment in (5000.0, -5000.0):
            matrices = []
            for number, declination in enumerate((-0.5, 0.0, 0.5)):
                path = os.path.join(self.directory, f"equator_{number}.fits")
                writeFITS(path, data, -32, celestialWCS(crval=(180.0, declination)) +
                          radioVelocityWCS(cdelt=increment) + beamCards())
                node = self.load(path)
                self.assertIsNotNone(node)
                matrix = vtk.vtkMatrix4x4()
                node.GetIJKToRASDirectionMatrix(matrix)
                matrices.append([matrix.GetElement(row, column) for row in range(3) for column in range(3)])
                slicer.mrmlScene.RemoveNode(node)
            self.assertEqual(matrices[0], matrices[1])
            self.assertEqual(matrices[2], matrices[1])
        for steps in ((-1.0, 1.0), (1.0, 1.0)):
            path = os.path.join(self.directory, "one_degree.fits")
            writeFITS(path, data, -32, celestialWCS("CAR", crval=(180.0, 0.0), cdelt=steps) + radioVelocityWCS() +
                      beamCards())
            node = self.load(path)
            self.assertIsNotNone(node)
            self.assertEqual(node.GetAstroVolumeDisplayNode().GetSpace(), "WCS")
            for i, j in ((2, 2), (0, 0), (5, 4)):
                self.assertWorld(node, (i, j, 0), (180.0 + steps[0] * (i - 2), steps[1] * (j - 2), 1000.0))
            slicer.mrmlScene.RemoveNode(node)
        cards = [card for card in celestialWCS("CAR", crval=(180.0, 0.0)) if card[0] not in ("CDELT1", "CDELT2")]
        path = os.path.join(self.directory, "no_steps.fits")
        writeFITS(path, data, -32, cards + radioVelocityWCS() + beamCards())
        node = self.load(path)
        self.assertIsNotNone(node)
        self.assertNotEqual(node.GetAstroVolumeDisplayNode().GetSpace(), "WCS")
        self.delayDisplay("Test passed")

    def test_TickLabels(self):
        """Labels of the ticks of the axes: the decimals of their step (also
        for very small fields), the fields equal to the ones of the label
        before left out."""
        self.delayDisplay("Labels of the ticks")
        path = os.path.join(self.directory, "ticks.fits")
        writeFITS(path, cubeData(), -32, celestialWCS() + radioVelocityWCS() + beamCards())
        displayNode = self.load(path).GetAstroVolumeDisplayNode()

        def labels(axis, values, step):
            fields = [0.0, -1.0, 0.0]
            return [" ".join(displayNode.GetTickLabel(axis, value, step, fields).split()) for value in values]

        slicer.vtkSlicerAstroVolumeLogic.SetDisplaySexagesimal(displayNode.GetDisplayableNode(), False)
        for step, decimals in ((30.0, 0), (0.5, 1), (1.0e-3, 3), (2.0e-7, 7), (5.0e-9, 9)):
            texts = labels(1, [30.0, 30.0 + step], step)
            self.assertAlmostEqual(float(texts[1].strip("\u00b0")) - float(texts[0].strip("\u00b0")), step,
                                   delta=1.0e-4 * step, msg=str(texts))
            # the same decimals for all the ticks
            self.assertEqual([len(text.strip("\u00b0").partition(".")[2]) for text in texts], [decimals] * 2, texts)
        self.delayDisplay("Test passed")

    def test_CelestialFrames(self):
        """FK5, ICRS, FK4 (B1950) and Galactic coordinates."""
        self.delayDisplay("Celestial frames")
        data = cubeData()
        frames = {
            "fk5": ("RA--", "DEC-", (("RADESYS", "FK5"), ("EQUINOX", 2000.0))),
            "icrs": ("RA--", "DEC-", (("RADESYS", "ICRS"),)),
            "fk4": ("RA--", "DEC-", (("RADESYS", "FK4"), ("EQUINOX", 1950.0))),
            "galactic": ("GLON", "GLAT", ()),
        }
        for name, (lon, lat, frame) in frames.items():
            path = os.path.join(self.directory, f"frame_{name}.fits")
            writeFITS(path, data, -32, celestialWCS(lon=lon, lat=lat, frame=frame) + radioVelocityWCS() + beamCards())
            node = self.load(path)
            self.assertIsNotNone(node, name)
            self.assertEqual(node.GetAstroVolumeDisplayNode().GetWCSStatus(), 0, name)
            self.assertWorld(node, (2, 2, 0), (180.0, 30.0, 1000.0))
            self.assertRoundTripWCS(node)
            self.assertVoxels(node, data)
        self.delayDisplay("Test passed")

    def test_SpectralAxes(self):
        """Spectral axes and conventions: velocities (radio, optical, AIPS),
        frequency (RESTFREQ or RESTFRQ), wavelength. SlicerAstro shows frequency
        axes as radio velocities and wavelength axes as optical velocities."""
        self.delayDisplay("Spectral axes")
        data = cubeData()
        c = SPEED_OF_LIGHT
        f0 = HI_REST_FREQUENCY
        lambda0 = 0.21106114
        channels = range(data.shape[0])
        cases = {
            # name: (spectral cards, velocity definition, expected velocity of channel k [m/s])
            "vrad": (radioVelocityWCS(), "VRAD", lambda k: 1000.0 + 5000.0 * k),
            "vopt": ([("CTYPE3", "VOPT"), ("CRVAL3", 2000.0), ("CDELT3", -4000.0), ("CRPIX3", 1.0),
                      ("CUNIT3", "m/s"), ("RESTFREQ", f0)], "VOPT", lambda k: 2000.0 - 4000.0 * k),
            "freq_restfreq": ([("CTYPE3", "FREQ"), ("CRVAL3", 1.42e9), ("CDELT3", -2.0e5), ("CRPIX3", 1.0),
                               ("CUNIT3", "Hz"), ("RESTFREQ", f0), ("SPECSYS", "BARYCENT")], "VRAD",
                              lambda k: c * (1.0 - (1.42e9 - 2.0e5 * k) / f0)),
            "freq_restfrq": ([("CTYPE3", "FREQ"), ("CRVAL3", 1.42e9), ("CDELT3", -2.0e5), ("CRPIX3", 1.0),
                              ("CUNIT3", "Hz"), ("RESTFRQ", f0), ("SPECSYS", "LSRK")], "VRAD",
                             lambda k: c * (1.0 - (1.42e9 - 2.0e5 * k) / f0)),
            "aips_velo": ([("CTYPE3", "VELO-HEL"), ("CRVAL3", 3000.0), ("CDELT3", 2000.0), ("CRPIX3", 1.0),
                           ("RESTFREQ", f0)], "VOPT", lambda k: 3000.0 + 2000.0 * k),
            "wave": ([("CTYPE3", "WAVE"), ("CRVAL3", 0.2112), ("CDELT3", 1.0e-5), ("CRPIX3", 1.0),
                      ("CUNIT3", "m"), ("RESTWAV", lambda0)], "VOPT",
                     lambda k: c * ((0.2112 + 1.0e-5 * k) / lambda0 - 1.0)),
            # pixel steps only in a CD matrix (e.g. the MUSE cubes: CD3_3, no CDELT3)
            "wave_cd": ([("CTYPE3", "WAVE"), ("CRVAL3", 0.2112), ("CD3_3", 1.0e-5), ("CRPIX3", 1.0),
                         ("CUNIT3", "m"), ("RESTWAV", lambda0)], "VOPT",
                        lambda k: c * ((0.2112 + 1.0e-5 * k) / lambda0 - 1.0)),
        }
        for name, (spectral, definition, velocity) in cases.items():
            path = os.path.join(self.directory, f"spectral_{name}.fits")
            celestial = celestialWCS()
            if name.endswith("_cd"):
                celestial = [("CD1_1", value) if key == "CDELT1" else ("CD2_2", value) if key == "CDELT2"
                             else (key, value) for key, value in celestial]
            writeFITS(path, data, -32, celestial + spectral + beamCards())
            node = self.load(path)
            self.assertIsNotNone(node, name)
            displayNode = node.GetAstroVolumeDisplayNode()
            self.assertEqual(displayNode.GetWCSStatus(), 0, name)
            self.assertEqual(displayNode.GetVelocityDefinition()[:4], definition, name)
            for k in channels:
                self.assertAlmostEqual(self.world(node, (2, 2, k))[2], velocity(k), delta=1.e-3,
                                       msg=f"{name}: channel {k}")
            # radio <-> optical velocities: v_opt = c v_rad / (c - v_rad)
            radio = [self.world(node, (2, 2, k))[2] for k in channels] if definition == "VRAD" else None
            if radio:
                self.assertTrue(displayNode.SetOpticalVelocityDefinition())
                for k in channels:
                    expected = c * radio[k] / (c - radio[k])
                    self.assertAlmostEqual(self.world(node, (2, 2, k))[2], expected, delta=1.e-3,
                                           msg=f"{name}: optical velocity of channel {k}")
                self.assertTrue(displayNode.SetRadioVelocityDefinition())
                for k in channels:
                    self.assertAlmostEqual(self.world(node, (2, 2, k))[2], radio[k], delta=1.e-3)
        self.delayDisplay("Test passed")

    def test_WavelengthsWithoutLine(self):
        """Optical data in wavelengths without a rest wavelength (e.g. MUSE
        cubes from the archive): the axis stays in wavelengths (Angstrom in
        the readouts), no line is assumed. Setting the line (Info section)
        gives optical velocities; the saved file keeps its wavelength axis
        with RESTFRQ, and loads in velocities."""
        self.delayDisplay("Wavelengths without a line")
        c = SPEED_OF_LIGHT
        data = cubeData(shape=(5, 5, 6))
        # 6560-6580 Angstrom in vacuum (Halpha at 6564.61 inside)
        lambdas = [6560.e-10 + 5.e-10 * k for k in range(5)]
        spectral = [("CTYPE3", "WAVE"), ("CRVAL3", 6560.0), ("CDELT3", 5.0), ("CRPIX3", 1.0),
                    ("CUNIT3", "Angstrom")]
        path = os.path.join(self.directory, "wavelengths.fits")
        writeFITS(path, data, -32, celestialWCS() + spectral + beamCards())
        node = self.load(path)
        self.assertIsNotNone(node)
        displayNode = node.GetAstroVolumeDisplayNode()
        self.assertEqual(displayNode.GetWCSStatus(), 0)
        self.assertTrue(displayNode.IsWavelengthAxis())
        self.assertTrue(slicer.vtkSlicerAstroVolumeLogic.IsWavelengthAxis(node))
        self.assertEqual(node.GetAttribute("SlicerAstro.CTYPE3")[:4], "WAVE")
        for k, wavelength in enumerate(lambdas):
            self.assertAlmostEqual(self.world(node, (2, 2, k))[2], wavelength, delta=1.e-15)
        # readouts in Angstrom
        values = [0.0, 0.0, 0.0]
        text = displayNode.GetDisplayStringFromValueZ(lambdas[1], values, values, 2)
        self.assertIn("6565.00", text)
        self.assertIn("\u00c5", text)
        # the part dialog shows the wavelengths of the channels
        dialog = slicer.qSlicerAstroSubCubePage()
        self.assertTrue(dialog.setFile(path, 0))
        self.assertIn("6560.0 to 6580.0 \u00c5", slicer.util.findChild(dialog, "SubCubeVelocities").text)

        # the Info section offers the line (Halpha preselected) and sets it
        section = slicer.qSlicerAstroInfoSection()
        section.setVolumeNode(node)
        self.assertFalse(slicer.util.findChild(section, "InfoLine").parentWidget().isHidden())
        # no velocities without the line: only the axis of the file or frequencies
        D = slicer.vtkMRMLAstroVolumeDisplayNode
        self.assertNotEqual(displayNode.GetSpectralAxisUnavailableReason(D.SpectralAxisRadioVelocity), "")
        self.assertNotEqual(displayNode.GetSpectralAxisUnavailableReason(D.SpectralAxisOpticalVelocity), "")
        self.assertEqual(displayNode.GetSpectralAxisUnavailableReason(D.SpectralAxisFrequency), "")
        lambda0 = 6564.61e-10
        self.assertAlmostEqual(section.selectedLineWavelength(), lambda0, delta=1.e-16)
        self.assertTrue(section.applyLine())
        self.assertFalse(displayNode.IsWavelengthAxis())
        self.assertEqual(displayNode.GetVelocityDefinition()[:4], "VOPT")
        self.assertTrue(slicer.util.findChild(section, "InfoLine").parentWidget().isHidden())
        self.assertAlmostEqual(float(node.GetAttribute("SlicerAstro.RESTFREQ")), c / lambda0, delta=1.)
        velocities = [c * (wavelength / lambda0 - 1.0) for wavelength in lambdas]
        for k, velocity in enumerate(velocities):
            self.assertAlmostEqual(self.world(node, (2, 2, k))[2], velocity, delta=1.e-3)

        # saved: the wavelength axis of the file with RESTFRQ; loaded again in
        # velocities
        savedPath = os.path.join(self.directory, "wavelengths_line.fits")
        self.assertTrue(slicer.util.saveNode(node, savedPath))
        header = readHeaderCards(savedPath)
        self.assertEqual(header["CTYPE3"][:4], "WAVE")
        self.assertAlmostEqual(float(header["RESTFRQ"]), c / lambda0, delta=1.)
        reloaded = self.load(savedPath)
        self.assertEqual(reloaded.GetAstroVolumeDisplayNode().GetVelocityDefinition()[:4], "VOPT")
        for k, velocity in enumerate(velocities):
            self.assertAlmostEqual(self.world(reloaded, (2, 2, k))[2], velocity, delta=1.e-3)

        # air wavelengths (AWAV, MUSE): velocities of Halpha near zero once set
        airPath = os.path.join(self.directory, "air_wavelengths.fits")
        air = [("CTYPE3", "AWAV")] + spectral[1:]
        writeFITS(airPath, data, -32, celestialWCS() + air + beamCards())
        airNode = self.load(airPath)
        self.assertTrue(slicer.vtkSlicerAstroVolumeLogic.IsWavelengthAxis(airNode))
        self.assertTrue(slicer.vtkSlicerAstroVolumeLogic.SetRestWavelength(airNode, lambda0))
        for k in range(5):
            self.assertLess(abs(self.world(airNode, (2, 2, k))[2]), 2.e6)
        # a cube already in velocities is not changed
        self.assertFalse(slicer.vtkSlicerAstroVolumeLogic.SetRestWavelength(reloaded, lambda0))
        self.delayDisplay("Test passed")

    def test_DisplayOptions(self):
        """Display options of the coordinates of each volume (Inspect > Info,
        by default as in the file): sky frame, format, spectral axis and
        spectral frame, against astropy (the values of AstroFramesTest); the
        data keep their WCS unless a radio or optical velocity is chosen; the
        options are saved with the scene; rest frequency."""
        self.delayDisplay("Display options of the coordinates")
        L = slicer.vtkSlicerAstroVolumeLogic
        D = slicer.vtkMRMLAstroVolumeDisplayNode
        from vtkAstroCoordinatesPython import vtkAstroFrames as F
        c = SPEED_OF_LIGHT
        f0 = HI_REST_FREQUENCY
        data = cubeData()
        # sky frames: FK5 (150, 60) at the reference pixel (astropy 8.0.2)
        path = os.path.join(self.directory, "display_fk5.fits")
        writeFITS(path, data, -32, celestialWCS(crval=(150.0, 60.0)) + radioVelocityWCS() + beamCards())
        cube = self.load(path)
        displayNode = cube.GetAstroVolumeDisplayNode()
        self.assertEqual(displayNode.GetLongitudeName(), "RA")
        expected = {
            F.ICRS: ((149.9999997414, 60.000004953), "RA", "Dec"),
            F.FK5: ((150.0, 60.0), "RA", "Dec"),
            # FK4 B1950 (epoch B1950: no MJD-OBS): E-terms of aberration included
            F.FK4: ((149.1139436348, 60.2399584397), "RA", "Dec"),
            F.Galactic: ((152.3300468025, 46.1441254153), "l", "b"),
            F.Supergalactic: ((47.7298525587, -5.6464840258), "SGL", "SGB"),
            F.Ecliptic: ((127.0370102814, 44.0366752362), "\u03BB", "\u03B2"),
        }
        for frame, (position, longitudeName, latitudeName) in expected.items():
            L.SetDisplaySkyFrame(cube, frame)
            self.assertEqual(displayNode.GetSkyFrameUnavailableReason(frame), "")
            world = self.displayWorld(cube, (2, 2, 0))
            error = separationMilliarcsec(world[:2], position)
            # FK4: astropy and ERFA differ by a few mas (as AstroFramesTest)
            tolerance = 10.0 if frame == F.FK4 else 1.0
            self.assertLess(error, tolerance,
                            f"{F.GetCelestialFrameName(frame)}: {world} != {position}: {error:.3f} mas")
            self.assertAlmostEqual(world[2], 1000.0, places=6)
            self.assertEqual(displayNode.GetLongitudeName(), longitudeName)
            self.assertEqual(displayNode.GetLatitudeName(), latitudeName)
            # the data keep their WCS (the modules use it)
            self.assertWorld(cube, (2, 2, 0), (150.0, 60.0, 1000.0))
        # away from the reference pixel too: back to the pixel of the data
        L.SetDisplaySkyFrame(cube, F.Galactic)
        for ijk in ((0, 0, 0), (5, 4, 3)):
            galactic = self.displayWorld(cube, ijk)
            fk5 = self.world(cube, ijk)
            back = [0.0, 0.0]
            self.assertTrue(F.ConvertCelestial(galactic[0], galactic[1], F.Galactic, 0., F.FK5, 2000., 0., back))
            self.assertLess(separationMilliarcsec(back, fk5[:2]), 1.0)

        # format: sexagesimal or decimal degrees
        values = [0.0, 0.0, 0.0]
        L.SetDisplaySkyFrame(cube, D.AsInFile)
        self.assertTrue(L.IsRightAscensionSexagesimal(cube))
        self.assertIn("h", displayNode.GetDisplayStringFromValueX(150.0, values, values, 0))
        L.SetDisplaySexagesimal(cube, False)
        self.assertFalse(L.IsRightAscensionSexagesimal(cube))
        text = displayNode.GetDisplayStringFromValueX(150.25, values, values, 2)
        self.assertIn("150.25", text)
        self.assertNotIn("h", text)
        self.assertIn("60.5", displayNode.GetDisplayStringFromValueY(60.5, values, values, 2))
        L.SetDisplaySexagesimal(cube, True)

        # spectral axis of a velocity cube (VRAD): frequencies
        self.assertEqual(displayNode.GetFileSpectralType(), "VRAD")
        self.assertTrue(displayNode.GetDisplaySpectralType().startswith("VRAD"))
        L.SetDisplaySpectralAxis(cube, D.SpectralAxisFrequency)
        self.assertTrue(displayNode.GetDisplaySpectralType().startswith("FREQ"))
        self.assertEqual(displayNode.GetDisplaySpectralQuantity(), "frequency")
        for k in range(data.shape[0]):
            velocity = 1000.0 + 5000.0 * k
            self.assertAlmostEqual(self.displayWorld(cube, (2, 2, k))[2], f0 * (1.0 - velocity / c), delta=1.e-3)
            self.assertAlmostEqual(self.world(cube, (2, 2, k))[2], velocity, places=6)
        self.assertFalse(L.IsOpticalVelocityDefinition(cube))
        # optical velocities: also the definition of the data (modules)
        L.SetDisplaySpectralAxis(cube, D.SpectralAxisOpticalVelocity)
        self.assertTrue(L.IsOpticalVelocityDefinition(cube))
        optical = c * (1.0 / (1.0 - 1000.0 / c) - 1.0)
        self.assertAlmostEqual(self.displayWorld(cube, (2, 2, 0))[2], optical, delta=1.e-6)
        self.assertAlmostEqual(self.world(cube, (2, 2, 0))[2], optical, delta=1.e-6)
        # as in the file: radio velocities again (the definition of the reader)
        L.SetDisplaySpectralAxis(cube, D.SpectralAxisAsInFile)
        self.assertFalse(L.IsOpticalVelocityDefinition(cube))
        self.assertAlmostEqual(self.displayWorld(cube, (2, 2, 0))[2], 1000.0, delta=1.e-6)
        self.assertFalse(L.CanSetRestFrequency(cube))

        # a frequency cube (barycentric) with the date and the position of
        # the observation (astropy 8.0.2)
        ra, dec = 10.68458, 41.26917
        truth = {"TOPOCENT": 1420000000.0, "GEOCENTR": 1419999221.344327, "BARYCENT": 1419902890.8567622,
                 "LSRK": 1419882061.2926528, "LSRD": 1419890378.9341106}
        spectral = [("CTYPE3", "FREQ"), ("CRVAL3", truth["BARYCENT"]), ("CDELT3", -2.0e5), ("CRPIX3", 1.0),
                    ("CUNIT3", "Hz"), ("RESTFRQ", f0), ("SPECSYS", "BARYCENT"), ("MJD-OBS", 59380.5),
                    ("OBSGEO-X", -1601185.4), ("OBSGEO-Y", -5041977.5), ("OBSGEO-Z", 3554875.9)]
        path = os.path.join(self.directory, "display_freq.fits")
        writeFITS(path, data, -32, celestialWCS(crval=(ra, dec)) + spectral + beamCards())
        frequencies = self.load(path)
        frequencyDisplay = frequencies.GetAstroVolumeDisplayNode()
        # as in the file: frequencies (the data: radio velocities)
        self.assertEqual(frequencyDisplay.GetFileSpectralType(), "FREQ")
        self.assertEqual(frequencyDisplay.GetDisplaySpectralQuantity(), "frequency")
        self.assertAlmostEqual(self.displayWorld(frequencies, (2, 2, 0))[2], truth["BARYCENT"], delta=1.e-3)
        self.assertAlmostEqual(self.world(frequencies, (2, 2, 0))[2], c * (1.0 - truth["BARYCENT"] / f0),
                               delta=1.e-3)
        names = {"TOPOCENT": F.Topocentric, "GEOCENTR": F.Geocentric, "BARYCENT": F.Barycentric,
                 "LSRK": F.LSRK, "LSRD": F.LSRD}
        for name, frame in names.items():
            L.SetDisplaySpectralFrame(frequencies, frame)
            self.assertEqual(frequencyDisplay.GetSpectralFrameUnavailableReason(frame), "", name)
            self.assertEqual(frequencyDisplay.GetDisplaySpectralFrameName(), F.GetSpectralFrameName(frame))
            frequency = self.displayWorld(frequencies, (2, 2, 0))[2]
            # 0.1 m/s
            self.assertLess(abs(frequency - truth[name]) / truth[name] * c, 0.1, f"{name}: {frequency}")
            # the data keep their frame
            self.assertAlmostEqual(self.world(frequencies, (2, 2, 0))[2], c * (1.0 - truth["BARYCENT"] / f0),
                                   delta=1.e-3)
        # LSRK radio velocities
        L.SetDisplaySpectralFrame(frequencies, F.LSRK)
        L.SetDisplaySpectralAxis(frequencies, D.SpectralAxisRadioVelocity)
        self.assertAlmostEqual(self.displayWorld(frequencies, (2, 2, 0))[2], c * (1.0 - truth["LSRK"] / f0),
                               delta=0.1)
        self.assertIn("LSRK", frequencyDisplay.AddDisplaySpectralInfoToStringZ("1 km/s"))
        # of each volume: the velocity cube keeps its own coordinates
        self.assertEqual(displayNode.GetDisplaySpectralFrame(), D.AsInFile)
        self.assertEqual(displayNode.GetDisplaySpectralAxis(), D.SpectralAxisAsInFile)
        self.assertAlmostEqual(self.displayWorld(cube, (2, 2, 0))[2], 1000.0, delta=1.e-6)
        # saved with the scene
        sceneDisplay = slicer.vtkMRMLAstroVolumeDisplayNode()
        sceneDisplay.Copy(frequencyDisplay)
        self.assertEqual(sceneDisplay.GetDisplaySpectralFrame(), F.LSRK)
        path = os.path.join(self.directory, "display_options.mrml")
        sceneCopy = slicer.vtkMRMLScene()
        sceneCopy.RegisterNodeClass(slicer.vtkMRMLAstroVolumeDisplayNode())
        sceneCopy.SetURL(path)
        sceneCopy.AddNode(sceneDisplay)
        self.assertTrue(sceneCopy.Commit())
        sceneCopy.Clear(1)
        sceneCopy.SetURL(path)
        self.assertTrue(sceneCopy.Connect())
        read = sceneCopy.GetFirstNodeByClass("vtkMRMLAstroVolumeDisplayNode")
        self.assertEqual(read.GetDisplaySpectralFrame(), F.LSRK)
        self.assertEqual(read.GetDisplaySpectralAxis(), D.SpectralAxisRadioVelocity)
        self.assertEqual(read.GetDisplaySkyFrame(), D.AsInFile)
        self.assertTrue(read.GetDisplaySexagesimal())
        # the date but no observatory (e.g. a VLA cube with DATE-OBS, no
        # OBSGEO): geocentric yes, topocentric not possible, with why (not NaN)
        path = os.path.join(self.directory, "display_noobsgeo.fits")
        writeFITS(path, data, -32, celestialWCS() + radioVelocityWCS() + [("DATE-OBS", "1999-01-02T12:51:38.7")] +
                  beamCards())
        dated = self.load(path)
        datedDisplay = dated.GetAstroVolumeDisplayNode()
        self.assertEqual(datedDisplay.GetSpectralFrameUnavailableReason(F.Geocentric), "")
        self.assertNotEqual(datedDisplay.GetSpectralFrameUnavailableReason(F.Topocentric), "")
        L.SetDisplaySpectralFrame(dated, F.Topocentric)
        self.assertAlmostEqual(self.displayWorld(dated, (2, 2, 0))[2], 1000.0, delta=1.e-6)
        L.SetDisplaySpectralFrame(dated, F.Geocentric)
        self.assertTrue(math.isfinite(self.displayWorld(dated, (2, 2, 0))[2]))
        self.assertNotAlmostEqual(self.displayWorld(dated, (2, 2, 0))[2], 1000.0, delta=1.0)
        # no SPECSYS: shown in the frame of the file, with why
        path = os.path.join(self.directory, "display_nospecsys.fits")
        writeFITS(path, data, -32, celestialWCS() + radioVelocityWCS()[:-1] + beamCards())
        noFrame = self.load(path)
        noFrameDisplay = noFrame.GetAstroVolumeDisplayNode()
        self.assertNotEqual(noFrameDisplay.GetSpectralFrameUnavailableReason(F.LSRK), "")
        L.SetDisplaySpectralFrame(noFrame, F.LSRK)
        self.assertAlmostEqual(self.displayWorld(noFrame, (2, 2, 0))[2], 1000.0, delta=1.e-6)
        L.SetDisplaySpectralFrame(frequencies, D.AsInFile)
        L.SetDisplaySpectralAxis(frequencies, D.SpectralAxisAsInFile)
        self.assertAlmostEqual(self.displayWorld(frequencies, (2, 2, 0))[2], truth["BARYCENT"], delta=1.e-3)

        # rest frequency (frequency axes only): CO (1-0) instead of HI
        self.assertTrue(L.CanSetRestFrequency(frequencies))
        self.assertAlmostEqual(L.GetRestFrequency(frequencies), f0, delta=1.e-3)
        names = [L.GetRadioLineName(index) for index in range(L.GetNumberOfRadioLines())]
        co = L.GetRadioLineFrequency(names.index(next(name for name in names if name.startswith("CO"))))
        self.assertAlmostEqual(co, 115.2712018e9, delta=1.)
        self.assertTrue(L.SetRestFrequency(frequencies, co))
        self.assertAlmostEqual(L.GetRestFrequency(frequencies), co, delta=1.e-3)
        self.assertAlmostEqual(float(frequencies.GetAttribute("SlicerAstro.RESTFREQ")), co, delta=1.e-3)
        for k in range(data.shape[0]):
            frequency = truth["BARYCENT"] - 2.0e5 * k
            self.assertAlmostEqual(self.world(frequencies, (2, 2, k))[2], c * (1.0 - frequency / co), delta=1.e-3)
            self.assertAlmostEqual(self.displayWorld(frequencies, (2, 2, k))[2], frequency, delta=1.e-3)
        self.assertFalse(L.SetRestFrequency(frequencies, 0.0))
        self.delayDisplay("Test passed")

    def test_HeaderDialects(self):
        """Headers of older software: GIPSY frequency axes with the velocity
        in VELR or DRVAL3 (converted to barycentric frequencies, worked
        examples of the Kapteyn Package documentation, "Spectral coordinates:
        background information"), the rest frequency derived from DRVAL3,
        and the standard WCS of a DSS image whose plate solution WCSLIB
        could not translate."""
        self.delayDisplay("Header dialects")
        c = SPEED_OF_LIGHT
        data = cubeData()

        # GIPSY: topocentric frequency axis and barycentric velocity of the
        # reference pixel; (cards, convention, barycentric CRVAL3 and CDELT3 [Hz], velocity [m/s])
        f0 = 1.420405752e9
        gipsy = {
            "optical_velr": ([("CTYPE3", "FREQ-OHEL"), ("CRVAL3", 1418921567.851), ("CDELT3", -9765.625),
                              ("CUNIT3", "HZ"), ("VELR", 304000.0)],
                             "VOPT", 1418966870.14, -9765.3132202, 304000.0),
            "optical_drval": ([("CTYPE3", "FREQ-OLSR"), ("CRVAL3", 1378.35117405), ("CDELT3", 0.09765625),
                               ("CUNIT3", "MHZ"), ("DRVAL3", 9120.0), ("DUNIT3", "KM/S")],
                              "VOPT", 1378471216.43, 97647.745732, 9120000.0),
            "radio_velr": ([("CTYPE3", "FREQ-RHEL"), ("CRVAL3", 1.37835117405), ("CDELT3", 9.765625e-5),
                            ("CUNIT3", "GHZ"), ("VELR", 8850750.904)],
                           "VRAD", 1378471216.43, 97647.745732, 8850750.904),
            "radio_khz": ([("CTYPE3", "FREQ-RLSR"), ("CRVAL3", 1378351.17405), ("CDELT3", 97.65625),
                           ("CUNIT3", "KHZ"), ("DRVAL3", 8850750.904), ("DUNIT3", "M/S")],
                          "VRAD", 1378471216.43, 97647.745732, 8850750.904),
        }
        for name, (spectral, definition, crval3, cdelt3, velocity) in gipsy.items():
            path = os.path.join(self.directory, f"gipsy_{name}.fits")
            writeFITS(path, data, -32, celestialWCS() + spectral + [("CRPIX3", 1.0), ("RESTFREQ", f0)] + beamCards())
            node = self.load(path)
            self.assertIsNotNone(node, name)
            displayNode = node.GetAstroVolumeDisplayNode()
            self.assertEqual(displayNode.GetWCSStatus(), 0, name)
            self.assertEqual(displayNode.GetVelocityDefinition()[:4], definition, name)
            # velocities of the channels from the barycentric frequencies
            # (0.5 m/s: about 2 Hz), and the velocity of the reference pixel
            for k in range(data.shape[0]):
                frequency = crval3 + cdelt3 * k
                expected = c * (f0 / frequency - 1.0) if definition == "VOPT" else c * (1.0 - frequency / f0)
                self.assertAlmostEqual(self.world(node, (2, 2, k))[2], expected, delta=0.5,
                                       msg=f"{name}: channel {k}")
            self.assertAlmostEqual(self.world(node, (2, 2, 0))[2], velocity, delta=0.5, msg=name)

        # no rest frequency: derived from the velocity (DRVAL3) and the
        # frequency (CRVAL3) of the reference pixel
        derived = {
            "mhz_kms": ([("CRVAL3", 1415.0), ("CDELT3", -0.1), ("CUNIT3", "MHZ"),
                         ("DRVAL3", 1000.0), ("DUNIT3", "KM/S")], 1415.0e6, 1.0e6),
            "hz_ms": ([("CRVAL3", 1.415e9), ("CDELT3", -1.0e5), ("CUNIT3", "Hz"),
                       ("DRVAL3", 2.0e6), ("DUNIT3", "M/S")], 1.415e9, 2.0e6),
            "ghz_kms": ([("CRVAL3", 1.415), ("CDELT3", -1.0e-4), ("CUNIT3", "GHZ"),
                         ("DRVAL3", 500.0), ("DUNIT3", "km/s")], 1.415e9, 5.0e5),
        }
        for name, (spectral, frequency, velocity) in derived.items():
            path = os.path.join(self.directory, f"restfreq_{name}.fits")
            writeFITS(path, data, -32, celestialWCS() + [("CTYPE3", "FREQ"), ("CRPIX3", 1.0)] + spectral + beamCards())
            node = self.load(path)
            self.assertIsNotNone(node, name)
            expected = frequency * np.sqrt((c + velocity) / (c - velocity))
            self.assertAlmostEqual(float(node.GetAttribute("SlicerAstro.RESTFREQ")) / expected, 1.0, delta=1.e-9,
                                   msg=name)

        # DSS image whose plate solution (here only a PPO keyword) WCSLIB can
        # not translate: the standard WCS of the header (PC matrix, also in
        # the PC00i00j form) is used
        image = cubeData((5, 6))
        angle = np.radians(20.0)
        pc = [("PC1_1", np.cos(angle)), ("PC1_2", -np.sin(angle)), ("PC2_1", np.sin(angle)), ("PC2_2", np.cos(angle))]
        oldPc = [("PC00" + key[2] + "00" + key[4], value) for key, value in pc]
        celestial = celestialWCS("TAN", crval=(150.0, 20.0))
        referencePath = os.path.join(self.directory, "dss_reference.fits")
        writeFITS(referencePath, image, -32, celestial + pc)
        reference = self.load(referencePath)
        self.assertIsNotNone(reference)
        for name, matrix in (("pc", pc), ("pc00", oldPc)):
            path = os.path.join(self.directory, f"dss_{name}.fits")
            writeFITS(path, image, -32, celestial + matrix + [("PPO3", 0.0)])
            node = self.load(path)
            self.assertIsNotNone(node, name)
            self.assertEqual(node.GetAttribute("SlicerAstro.DSS"), "1", name)
            self.assertEqual(node.GetAstroVolumeDisplayNode().GetWCSStatus(), 0, name)
            for ijk in ((0, 0, 0), (2, 2, 0), (5, 4, 0), (1, 3, 0)):
                self.assertWorld(node, ijk, self.world(reference, ijk)[:2])
        self.delayDisplay("Test passed")

    def test_Dimensions(self):
        """2D images, 4D cubes with a degenerate Stokes axis; polarization cubes
        (NAXIS4 > 1) are rejected."""
        self.delayDisplay("Dimensions")
        image = cubeData((5, 6))
        path = os.path.join(self.directory, "image2d.fits")
        writeFITS(path, image, -32, celestialWCS() + beamCards())
        node = self.load(path)
        self.assertIsNotNone(node)
        self.assertEqual(node.GetImageData().GetDimensions(), (6, 5, 1))
        self.assertVoxels(node, image[np.newaxis])
        self.assertWorld(node, (2, 2, 0), (180.0, 30.0))
        # no third WCS axis: no spectral keywords (out of the WCS arrays)
        self.assertNoSpectralAxis(node)

        # a spectrum stored as an image with one row (NAXIS2 = 1): one dimension
        spectrum = cubeData((1, 6))
        path = os.path.join(self.directory, "spectrum.fits")
        writeFITS(path, spectrum, -32, [("CTYPE1", "VRAD"), ("CRVAL1", 1000.0), ("CDELT1", 5000.0),
                                        ("CRPIX1", 1.0), ("CUNIT1", "m/s"), ("CTYPE2", "DEC--SIN"),
                                        ("CRVAL2", 30.0), ("CDELT2", 0.001), ("CRPIX2", 1.0),
                                        ("CUNIT2", "deg"), ("BUNIT", "JY/BEAM")])
        node = self.load(path)
        self.assertIsNotNone(node)
        self.assertEqual(node.GetAttribute("SlicerAstro.NAXIS"), "1")
        self.assertIsNone(node.GetAttribute("SlicerAstro.CTYPE2"))
        self.assertEqual(node.GetImageData().GetDimensions(), (6, 1, 1))
        self.assertVoxels(node, spectrum[np.newaxis])
        self.assertEqual(node.GetAstroVolumeDisplayNode().GetWCSStatus(), 0)
        for k in (0, 3, 5):
            self.assertAlmostEqual(self.world(node, (k, 0, 0))[0], 1000.0 + 5000.0 * k, delta=1.e-6)
        self.assertNoSpectralAxis(node)

        stokes = [("CTYPE4", "STOKES"), ("CRVAL4", 1.0), ("CDELT4", 1.0), ("CRPIX4", 1.0)]
        cube = cubeData()
        path = os.path.join(self.directory, "cube4d.fits")
        writeFITS(path, cube[np.newaxis], -32, celestialWCS() + radioVelocityWCS() + stokes + beamCards())
        node = self.load(path)
        self.assertIsNotNone(node)
        self.assertEqual(node.GetImageData().GetDimensions(), (6, 5, 4))
        self.assertVoxels(node, cube)
        self.assertWorld(node, (2, 2, 1), (180.0, 30.0, 6000.0))
        displayNode = node.GetAstroVolumeDisplayNode()
        self.assertTrue(displayNode.HasSpectralAxis())
        self.assertEqual(displayNode.GetSpectralAxisUnit(), "m/s")
        self.assertTrue(displayNode.GetVelocityDefinition().startswith("VRAD"))

        path = os.path.join(self.directory, "polarization.fits")
        writeFITS(path, np.stack([cube, cube]), -32, celestialWCS() + radioVelocityWCS() + stokes + beamCards())
        numberOfVolumes = slicer.mrmlScene.GetNumberOfNodesByClass("vtkMRMLAstroVolumeNode")
        node = self.load(path)
        self.assertIsNone(node)
        self.assertEqual(slicer.mrmlScene.GetNumberOfNodesByClass("vtkMRMLAstroVolumeNode"), numberOfVolumes)
        self.delayDisplay("Test passed")

    def assertNoSpectralAxis(self, node):
        displayNode = node.GetAstroVolumeDisplayNode()
        self.assertFalse(displayNode.HasSpectralAxis())
        self.assertEqual(displayNode.GetSpectralAxisUnit(), "")
        self.assertEqual(displayNode.GetVelocityDefinition(), "")
        self.assertFalse(displayNode.IsWavelengthAxis())
        self.assertFalse(displayNode.SetRadioVelocityDefinition())
        self.assertFalse(displayNode.SetOpticalVelocityDefinition())
        self.assertFalse(slicer.modules.astrovolume.logic().CanSetRestFrequency(node))

    def test_MissingWCS(self):
        """Without world coordinates the data are still loaded."""
        self.delayDisplay("Missing WCS")
        data = cubeData()
        path = os.path.join(self.directory, "nowcs.fits")
        writeFITS(path, data, -32, [("BUNIT", "JY/BEAM")])
        node = self.load(path)
        self.assertIsNotNone(node)
        self.assertVoxels(node, data)
        self.delayDisplay("Test passed")

    def test_CopyBeforeReading(self):
        """The views copy the display nodes while a scene is loaded, also those
        of the volumes whose file is not read yet: no world coordinates, no
        error, and the coordinates once the file is read."""
        self.delayDisplay("Copy of a display node without its file")
        path = os.path.join(self.directory, "copied.fits")
        writeFITS(path, cubeData(), -32, celestialWCS() + radioVelocityWCS() + beamCards())
        display = self.load(path).GetDisplayNode()
        notRead = slicer.vtkMRMLAstroVolumeDisplayNode()
        notRead.SetAttribute("SlicerAstro.NAXIS", "3")
        self.assertEqual(notRead.GetSpace(), "WCS")

        copy = slicer.vtkMRMLAstroVolumeDisplayNode()
        slicer.mrmlScene.AddNode(copy)
        for source in (notRead, display, notRead, display):
            copy.Copy(source)
            self.assertEqual(copy.GetSpace(), "WCS")
            self.assertEqual(copy.HasSpectralAxis(), source is display)
            self.assertEqual(copy.GetFileSpectralType(), display.GetFileSpectralType() if source is display else "")
            self.assertEqual(copy.GetVelocityDefinition(), source.GetVelocityDefinition())
            world = [0.0, 0.0, 0.0]
            self.assertEqual(copy.GetDisplaySpace([1.0, 1.0, 1.0], world), source is display)
        slicer.mrmlScene.RemoveNode(copy)
        self.delayDisplay("Test passed")

    def test_Extension(self):
        """Data in an image extension after an empty primary HDU."""
        self.delayDisplay("Image extension")
        data = cubeData()
        path = os.path.join(self.directory, "extension.fits")
        writeFITS(path, data, -32, celestialWCS() + radioVelocityWCS() + beamCards(), extension=True)
        node = self.load(path)
        self.assertIsNotNone(node)
        self.assertVoxels(node, data)
        self.assertWorld(node, (2, 2, 3), (180.0, 30.0, 16000.0))
        self.delayDisplay("Test passed")

    def test_ExtensionsAndParts(self):
        """A file with two image extensions (e.g. DATA and STAT of MUSE cubes),
        also gzip-compressed: the list of its image HDUs, the data of each
        HDU (the first by default), a part of the data (only those voxels,
        WCS of the part), the options kept by the storage node, and the
        Extension row of the Info section."""
        self.delayDisplay("Extensions and parts")
        data = cubeData()
        stat = data * 2.0 + 1.0
        wcs = celestialWCS(crpix=(3.0, 2.0)) + radioVelocityWCS(crpix=2.0) + beamCards()
        content = fitsHeader([("SIMPLE", True), ("BITPIX", 8), ("NAXIS", 0), ("EXTEND", True)])
        for name, values in (("DATA", data), ("STAT", stat)):
            content += fitsHeader(imageCards(values, -32, wcs + [("EXTNAME", name)], primary=False))
            content += fitsData(values, -32)
        paths = []
        for fileName in ("extensions.fits", "extensions.fits.gz"):
            path = os.path.join(self.directory, fileName)
            opener = gzip.open if path.endswith(".gz") else open
            with opener(path, "wb") as f:
                f.write(content)
            paths.append(path)

        # the image HDUs of the file (headers only)
        from vtkFitsPython import vtkFITSReader
        for path in paths:
            numbers, names, descriptions = vtk.vtkIntArray(), vtk.vtkStringArray(), vtk.vtkStringArray()
            self.assertEqual(vtkFITSReader.GetImageHDUs(path, numbers, names, descriptions), 2, path)
            self.assertEqual([numbers.GetValue(i) for i in range(2)], [2, 3])
            self.assertEqual([names.GetValue(i) for i in range(2)], ["DATA", "STAT"])
            shape = " x ".join(str(size) for size in reversed(data.shape))
            self.assertTrue(descriptions.GetValue(0).startswith(shape), descriptions.GetValue(0))

        # a slash and a quote in a name, and in the comment of its card: the
        # compressed file (read without CFITSIO) gives the same name
        position = content.index(b"EXTNAME ", content.index(b"EXTNAME ") + 1)
        card = b"EXTNAME = 'NGC 1/2''s map' / the observer's name".ljust(80)
        named = content[:position] + card + content[position + 80:]
        for fileName in ("named.fits", "named.fits.gz"):
            path = os.path.join(self.directory, fileName)
            with (gzip.open if path.endswith(".gz") else open)(path, "wb") as f:
                f.write(named)
            names = vtk.vtkStringArray()
            self.assertEqual(vtkFITSReader.GetImageHDUs(path, None, names, None), 2, path)
            self.assertEqual(names.GetValue(1), "NGC 1/2's map", path)

        def load(path, **options):
            loaded = vtk.vtkCollection()
            properties = {"fileName": path}
            properties.update(options)
            self.assertTrue(slicer.app.coreIOManager().loadNodes("AstroVolumeFile", properties, loaded))
            return loaded.GetItemAsObject(0)

        for path in paths:
            # the first image HDU by default, another HDU on request
            first = load(path)
            self.assertVoxels(first, data)
            second = load(path, hdu=3)
            self.assertVoxels(second, stat)
            self.assertIn("_STAT", second.GetName())
            self.assertEqual(second.GetStorageNode().GetHDUNumber(), 3)
            # a part: voxels i 1-3, j 0-2, k 1-3 (only these are read)
            part = load(path, subExtent=[1, 3, 0, 2, 1, 3])
            self.assertVoxels(part, data[1:4, 0:3, 1:4])
            self.assertTrue(part.GetStorageNode().GetUseSubExtent())
            self.assertEqual(list(part.GetStorageNode().GetSubExtent()), [1, 3, 0, 2, 1, 3])
            # the WCS of the part: its first voxel is the voxel (1, 0, 1)
            for ijk in ((0, 0, 0), (2, 2, 3)):
                expected = self.world(first, (ijk[0] + 1, ijk[1], ijk[2] + 1))
                self.assertWorld(part, ijk, expected)
            self.assertRoundTripWCS(part)

        # the Info section: the extensions of the file, another one loaded
        # or shown
        section = slicer.qSlicerAstroInfoSection()
        section.setVolumeNode(first)
        self.assertEqual(len(section.extensionNames()), 2)
        self.assertTrue(section.extensionNames()[1].startswith("STAT"))
        self.assertIs(section.loadExtension(3), second)

        # the part dialog (Workbench, Open part of a FITS file): the
        # extension and the ranges are chosen, then only that part is read
        dialog = slicer.qSlicerAstroSubCubePage()
        self.assertTrue(dialog.setFile(paths[0], 0))
        extension = slicer.util.findChild(dialog, "SubCubeExtension")
        self.assertEqual(extension.count, 2)
        self.assertEqual(dialog.hduNumber(), 2)
        extension.setCurrentIndex(1)
        self.assertEqual(dialog.hduNumber(), 3)
        dialog.setSubExtent(1, 3, 0, 2, 1, 3)
        self.assertEqual(list(dialog.subExtent()), [1, 3, 0, 2, 1, 3])
        slicer.util.findChild(dialog, "SubCubeLoadPart").click()
        part = dialog.load()
        self.assertVoxels(part, stat[1:4, 0:3, 1:4])
        self.assertEqual(part.GetStorageNode().GetHDUNumber(), 3)
        self.assertIn("_STAT", part.GetName())
        self.assertTrue(part.GetName().endswith("_part"), part.GetName())

        # the page to open data: one FITS data file chosen, its extension
        # and its part are chosen next to the files (no other page)
        host = slicer.app.property("SlicerAstroPageHost")
        page = host.showOpen(slicer.util.mainWindow())
        page.setDirectory(os.path.dirname(paths[0]))
        page.setSelectedFiles([paths[0]])
        self.assertTrue(page.isPartShown())
        self.assertEqual(slicer.util.findChild(page, "AstroOpenFolder").text, "Import the folder")
        openButton = slicer.util.findChild(page, "AstroOpenButton")
        self.assertEqual(openButton.text, "Open")
        widget = page.partWidget()
        self.assertTrue(widget.isWhole())
        extension = slicer.util.findChild(widget, "SubCubeExtension")
        self.assertEqual(extension.count, 2)
        extension.setCurrentIndex(1)
        self.assertEqual(openButton.text, "Open the part")
        widget.setSubExtent(1, 3, 0, 2, 1, 3)
        self.assertFalse(widget.isWhole())
        slicer.util.findChild(page, "AstroOpenPartWhole").click()
        self.assertTrue(widget.isWhole())
        widget.setSubExtent(1, 3, 0, 2, 1, 3)
        ids = page.openSelection()
        self.assertEqual(len(ids), 1)
        self.assertFalse(page.isVisible())
        opened = slicer.mrmlScene.GetNodeByID(ids[0])
        self.assertVoxels(opened, stat[1:4, 0:3, 1:4])
        self.assertEqual(opened.GetStorageNode().GetHDUNumber(), 3)
        self.assertTrue(opened.GetStorageNode().GetUseSubExtent())
        # no part: several files, or a file compressed as a whole (gzip: its
        # headers are read by decompressing it)
        page = host.showOpen(slicer.util.mainWindow())
        page.setSelectedFiles(paths)
        self.assertEqual(len(page.selectedFiles()), 2)
        self.assertFalse(page.isPartShown())
        self.assertEqual(slicer.util.findChild(page, "AstroOpenButton").text, "Open 2 files")
        page.setSelectedFiles([paths[1]])
        self.assertFalse(page.isPartShown())
        page.setSelectedFiles([paths[0]])
        self.assertTrue(page.isPartShown())
        self.assertTrue(page.partWidget().isWhole())
        page.closePage()
        self.delayDisplay("Test passed")

    def test_Compression(self):
        """gzip-compressed (.fits.gz, also in a read-only directory),
        bzip2-compressed (.fits.bz2, also with several streams) and
        tile-compressed (.fz) files: same voxels and world coordinates as the
        plain file, no file written next to them, no temporary file left."""
        self.delayDisplay("Compressed files")
        data = cubeData()
        data[1, 2, 3] = np.nan
        wcs = celestialWCS() + radioVelocityWCS() + beamCards()
        # the decompressed copies of the reader (SlicerAstro-<time>-<count>-<name>)
        # of the files of this test (other tests run at the same time)

        def readerFiles():
            return {path for name in ("compressed.fits", "readonly.fits", "streams.FITS")
                    for path in glob.glob(os.path.join(tempfile.gettempdir(), f"SlicerAstro-*-*-{name}*"))}

        temporaryFiles = readerFiles()

        plainPath = os.path.join(self.directory, "plain.fits")
        writeFITS(plainPath, data, -32, wcs)
        gzipPath = os.path.join(self.directory, "compressed.fits.gz")
        writeFITS(gzipPath, data, -32, wcs)
        tilePath = os.path.join(self.directory, "compressed.fits.fz")
        writeTileCompressedFITS(tilePath, data, wcs)
        readOnlyDirectory = os.path.join(self.directory, "readonly")
        os.makedirs(readOnlyDirectory)
        readOnlyPath = os.path.join(readOnlyDirectory, "readonly.fits.gz")
        writeFITS(readOnlyPath, data, -32, wcs)
        os.chmod(readOnlyDirectory, stat.S_IRUSR | stat.S_IXUSR)
        filesBefore = sorted(os.listdir(self.directory)), sorted(os.listdir(readOnlyDirectory))

        # bzip2 (bzip2 in the superbuild), also several streams (pbzip2, lbzip2)
        import bz2

        with open(plainPath, "rb") as f:
            plain = f.read()
        bzip2Path = os.path.join(self.directory, "compressed.fits.bz2")
        with open(bzip2Path, "wb") as f:
            f.write(bz2.compress(plain))
        streamsPath = os.path.join(self.directory, "streams.FITS.BZ2")
        with open(streamsPath, "wb") as f:
            half = len(plain) // 2
            f.write(bz2.compress(plain[:half]) + bz2.compress(plain[half:]))
        filesBefore = sorted(os.listdir(self.directory)), sorted(os.listdir(readOnlyDirectory))

        reference = self.load(plainPath)
        self.assertIsNotNone(reference)
        for path in (gzipPath, tilePath, readOnlyPath, bzip2Path, streamsPath):
            node = self.load(path)
            self.assertIsNotNone(node, path)
            self.assertVoxels(node, data)
            for ijk in ((0, 0, 0), (5, 4, 3), (2, 2, 1)):
                self.assertEqual(self.world(node, ijk), self.world(reference, ijk))
            for key in ("SlicerAstro.CTYPE3", "SlicerAstro.BMAJ", "SlicerAstro.BUNIT", "SlicerAstro.NAXIS3"):
                self.assertEqual(node.GetAttribute(key), reference.GetAttribute(key), f"{path}: {key}")

        self.assertEqual((sorted(os.listdir(self.directory)), sorted(os.listdir(readOnlyDirectory))), filesBefore)
        self.assertEqual(readerFiles(), temporaryFiles)
        os.chmod(readOnlyDirectory, stat.S_IRWXU)
        self.delayDisplay("Test passed")

    def test_DamagedFile(self):
        """A truncated cube or mask is not loaded: its voxels are undefined."""
        data = cubeData((40, 50, 60))
        wcs = celestialWCS() + radioVelocityWCS()
        for bitpix, dtype in ((-32, np.float32), (-64, np.float64), (16, np.int16), (32, np.int32)):
            path = os.path.join(self.directory, f"complete{bitpix}.fits")
            writeFITS(path, data.astype(dtype), bitpix, wcs)
            self.assertIsNotNone(self.load(path))
            with open(path, "rb") as f:
                content = f.read()
            for extension in ("fits", "fits.gz"):
                truncated = os.path.join(self.directory, f"truncated{bitpix}.{extension}")
                with (gzip.open if extension.endswith("gz") else open)(truncated, "wb") as f:
                    f.write(content[:len(content) // 2])
                numberOfVolumes = slicer.mrmlScene.GetNumberOfNodesByClass("vtkMRMLVolumeNode")
                self.assertIsNone(self.load(truncated), truncated)
                self.assertEqual(slicer.mrmlScene.GetNumberOfNodesByClass("vtkMRMLVolumeNode"), numberOfVolumes)
        with self.assertRaises(RuntimeError):
            slicer.util.loadSegmentation(os.path.join(self.directory, "truncated32.fits"))
        self.delayDisplay("Test passed")

    def test_PathNotASCII(self):
        """A path with accents and other scripts."""
        data = cubeData()
        directory = os.path.join(self.directory, "donn\u00e9es")
        os.makedirs(directory)
        path = os.path.join(directory, "cub\u00e9 \u6e2c.fits")
        writeFITS(path, data, -32, celestialWCS() + radioVelocityWCS())
        # (loadVolume tries the other readers when one fails)
        node = slicer.util.loadNodeFromFile(path, "AstroVolumeFile")
        self.assertIsNotNone(node)
        self.assertVoxels(node, data)
        saved = os.path.join(directory, "sauv\u00e9.fits")
        self.assertTrue(slicer.util.saveNode(node, saved))
        self.assertVoxels(self.load(saved), data)
        self.delayDisplay("Test passed")

    def test_NamesWithDots(self):
        """The dots of a name are part of it: the mask of survey_v1.2GB is a
        mask (the name was cut at the first dot, without "_mask"), and the
        data have the whole name."""
        shape = (8, 9, 10)
        wcs = celestialWCS() + radioVelocityWCS()
        labels = np.zeros(shape, np.int16)
        labels[2:4, 3:6, 4:7] = 1
        for extension in (".fits", ".fits.gz", ".FIT"):
            slicer.mrmlScene.Clear(0)
            cube, mask = (os.path.join(self.directory, f"survey_v1.2GB{kind}{extension}") for kind in ("", "_mask"))
            writeFITS(cube, np.arange(np.prod(shape), dtype=np.float32).reshape(shape), -32, wcs)
            writeFITS(mask, labels, 16, wcs)
            for path, kind in ((cube, "AstroVolumeFile"), (mask, "SegmentationFile")):
                self.assertEqual(slicer.app.coreIOManager().fileType(path), kind)
            volume = slicer.util.loadNodeFromFile(cube, "AstroVolumeFile")
            self.assertEqual(volume.GetName(), "survey_v1.2GB")
            # the name offered in the Add data dialog
            options = slicer.app.ioManager().fileOptionsWidget("AstroVolume")
            options.setFileName(cube)
            self.assertEqual(options.findChild("QLineEdit", "NameLineEdit").text, "survey_v1.2GB")
            segmentation = slicer.util.loadNodeFromFile(mask, "SegmentationFile")
            self.assertTrue(segmentation.IsA("vtkMRMLSegmentationNode"))
            self.assertEqual(segmentation.GetName(), "survey_v1.2GB_mask")
            self.assertEqual(segmentation.GetSegmentation().GetNumberOfSegments(), 1)
        self.delayDisplay("Test passed")

    def test_NamesWithBrackets(self):
        """Names that have a meaning for CFITSIO (a template in parentheses, an
        extension or a part in square brackets), e.g. "cube (1).fits" of a web
        browser: loaded, saved over themselves and under another name, plain
        and compressed; no other file is left."""
        data = cubeData()
        directory = os.path.join(self.directory, "run (2) [old]")
        os.makedirs(directory)
        names = ("cube (1).fits", "cube[1].fits", "cube[2:3,*,*] (3).fits", "a+1.fits",
                 "cube (1).fits.gz", "cube[2].fits.gz")
        if os.name == "nt":
            # (: and * are not allowed in the names of the files of Windows)
            names = [name for name in names if not set(name) & set(":*")]
        for name in names:
            writeFITS(os.path.join(directory, name), data, -32, celestialWCS() + radioVelocityWCS())
        self.assertEqual(sorted(os.listdir(directory)), sorted(names))
        for count, name in enumerate(names):
            path = os.path.join(directory, name)
            # (loadVolume tries the other readers when one fails)
            node = slicer.util.loadNodeFromFile(path, "AstroVolumeFile")
            self.assertIsNotNone(node, name)
            self.assertVoxels(node, data)
            changed = data + count
            voxelArray(node)[:] = changed
            node.GetImageData().Modified()
            self.assertTrue(slicer.util.saveNode(node, path), name)
            self.assertEqual(sorted(os.listdir(directory)), sorted(names), name)
            self.assertVoxels(slicer.util.loadNodeFromFile(path, "AstroVolumeFile"), changed)
            with open(path, "rb") as f:
                self.assertEqual(f.read(2) == b"\x1f\x8b", name.endswith(".gz"), name)
            slicer.mrmlScene.Clear()
        self.delayDisplay("Test passed")

    def test_FailedSave(self):
        """A save that fails (here: the size of the files limited, as a full
        disk) leaves the existing file as it was, and no other file."""
        try:
            import resource
            import signal
        except ImportError:
            return  # Windows: no such limit
        data = cubeData((40, 200, 200))
        path = os.path.join(self.directory, "existing.fits")
        writeFITS(path, data, -32, celestialWCS() + radioVelocityWCS())
        with open(path, "rb") as f:
            content = f.read()
        node = self.load(path)
        storageNode = node.GetStorageNode()
        files = sorted(os.listdir(self.directory))
        handler = signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
        limits = resource.getrlimit(resource.RLIMIT_FSIZE)
        resource.setrlimit(resource.RLIMIT_FSIZE, (1 << 20, limits[1]))
        try:
            self.assertEqual(storageNode.WriteData(node), 0)
        finally:
            resource.setrlimit(resource.RLIMIT_FSIZE, limits)
            signal.signal(signal.SIGXFSZ, handler)
        with open(path, "rb") as f:
            self.assertEqual(f.read(), content)
        self.assertEqual(sorted(os.listdir(self.directory)), files)
        # and with room on the disk
        node.GetImageData().GetPointData().GetScalars().Fill(7.)
        node.GetImageData().Modified()
        self.assertEqual(storageNode.WriteData(node), 1)
        self.assertEqual(sorted(os.listdir(self.directory)), files)
        self.assertVoxels(self.load(path), np.full_like(data, 7.))
        self.delayDisplay("Test passed")

    def peakMemoryOfLoad(self, path):
        """Loaded node and the peak increase of the resident memory (MB) while
        loading path (Linux: /proc/self/status, the peak reset with
        /proc/self/clear_refs)."""
        import gc

        def status(key):
            with open("/proc/self/status") as f:
                for line in f:
                    if line.startswith(key):
                        return int(line.split()[1]) / 1024.
        gc.collect()
        # memory of the reader only: no automatic 3D rendering (its texture is
        # in the system memory with software rendering)
        logic = slicer.modules.astrovolume.logic()
        autoShow = logic.GetAutoShowActiveVolume()
        logic.SetAutoShowActiveVolume(False)
        try:
            before = status("VmRSS")
            with open("/proc/self/clear_refs", "w") as f:
                f.write("5")
            node = self.load(path)
            return node, status("VmHWM") - before
        finally:
            logic.SetAutoShowActiveVolume(autoShow)

    def test_Memory(self):
        """Peak memory of loading a 256 MB cube (plain and gzip compressed):
        at most 1.1 times the voxels (no copy of the cube); no temporary files
        left (Linux only)."""
        if not os.path.exists("/proc/self/clear_refs"):
            # (runTest calls the tests directly: no unittest skip)
            self.delayDisplay("Memory: skipped (peak memory measured on Linux only)")
            return
        self.delayDisplay("Memory")
        shape = (128, 512, 1024)
        data = np.zeros(shape, dtype=np.float32)
        data[:, 200:300, 400:600] = 1.
        data[-1, -1, -1] = 7.
        wcs = celestialWCS(crpix=(512.5, 256.5)) + radioVelocityWCS()
        voxelsMB = data.nbytes / 2. ** 20
        for name in ("memory.fits", "memory.fits.gz"):
            path = os.path.join(self.directory, name)
            writeFITS(path, data, -32, wcs)
            files = sorted(os.listdir(self.directory))
            node, peak = self.peakMemoryOfLoad(path)
            self.assertIsNotNone(node, name)
            voxels = voxelArray(node)
            self.assertEqual(voxels.shape, shape)
            self.assertEqual(float(voxels[-1, -1, -1]), 7.)
            self.assertEqual(float(voxels[0, 250, 500]), 1.)
            self.assertLess(peak, 1.1 * voxelsMB + 32., f"{name}: peak memory {peak:.0f} MB for {voxelsMB:.0f} MB")
            self.assertEqual(sorted(os.listdir(self.directory)), files, f"{name}: temporary files left")
            del voxels, node
            slicer.mrmlScene.Clear(0)
            os.remove(path)

    def test_LargeCube(self):
        """A cube of more than 2^31 voxels (64-bit voxel indices): voxels at
        the start and at the end, peak memory. Opt-in (8.7 GB of memory and
        of disk): SLICERASTRO_LARGE_TESTS=1."""
        if os.environ.get("SLICERASTRO_LARGE_TESTS") != "1" or not os.path.exists("/proc/self/clear_refs"):
            self.delayDisplay("Cube of more than 2^31 voxels: skipped (set SLICERASTRO_LARGE_TESTS=1, Linux)")
            return
        self.delayDisplay("Cube of more than 2^31 voxels")
        nz, ny, nx = 520, 2048, 2048
        self.assertGreater(nx * ny * nz, 2 ** 31)
        header = fitsHeader([("SIMPLE", True), ("BITPIX", -32), ("NAXIS", 3), ("NAXIS1", nx), ("NAXIS2", ny),
                             ("NAXIS3", nz)] + celestialWCS(crpix=(1024.5, 1024.5)) + radioVelocityWCS())
        path = os.path.join(self.directory, "large.fits")
        voxels = nx * ny * nz
        # sparse file: zeros, except the first and the last voxels
        with open(path, "wb") as f:
            f.write(header)
            f.write(np.array([3.], dtype=">f4").tobytes())
            f.seek(len(header) + 4 * (voxels - 1))
            f.write(np.array([5.], dtype=">f4").tobytes())
            f.truncate(len(header) + 4 * voxels + (-4 * voxels) % 2880)
        try:
            node, peak = self.peakMemoryOfLoad(path)
            self.assertIsNotNone(node)
            self.assertEqual(node.GetImageData().GetDimensions(), (nx, ny, nz))
            values = voxelArray(node)
            self.assertEqual(float(values[0, 0, 0]), 3.)
            self.assertEqual(float(values[-1, -1, -1]), 5.)
            self.assertEqual(float(values[nz // 2, ny // 2, nx // 2]), 0.)
            voxelsMB = 4. * voxels / 2. ** 20
            self.assertLess(peak, 1.1 * voxelsMB + 32., f"peak memory {peak:.0f} MB for {voxelsMB:.0f} MB")
            del values, node
        finally:
            slicer.mrmlScene.Clear(0)
            os.remove(path)

    def test_RoundTripHeaders(self):
        """Saved and loaded again (e.g. a scene): the same world coordinates for
        the WCS that the reader converts (NCP, rotated CD matrix, CD matrix of
        a wavelength cube with a line), and the keywords of the file as they
        were (strings that read as numbers, integers, logicals; no keywords of
        the original HDU structure; no defaults of the reader)."""
        self.delayDisplay("Save and load: WCS and keywords")
        data = cubeData(shape=(5, 6, 7))
        cos, sin = math.cos(math.radians(25.0)), math.sin(math.radians(25.0))
        rotatedCD = [("CD1_1", -0.001 * cos), ("CD1_2", 0.001 * sin), ("CD2_1", 0.001 * sin), ("CD2_2", 0.001 * cos)]
        cases = {
            # NCP at declination 30: SIN with PV2_2 = cot(30) (PV needed in the saved file)
            "ncp": celestialWCS("NCP", crval=(180.0, 30.0)) + radioVelocityWCS(),
            # rotated CD matrix (no CDELT): CDELT and PC must not be applied twice
            "rotatedcd": [("CTYPE1", "RA---TAN"), ("CRVAL1", 150.0), ("CRPIX1", 3.0), ("CUNIT1", "deg"),
                          ("CTYPE2", "DEC--TAN"), ("CRVAL2", 60.0), ("CRPIX2", 3.0), ("CUNIT2", "deg")]
                         + rotatedCD + radioVelocityWCS() + [("RADESYS", "ICRS")],
            # CD matrix of a wavelength cube with a line (MUSE): converted to optical velocities
            "musecd": [("CTYPE1", "RA---TAN"), ("CRVAL1", 180.0), ("CRPIX1", 3.0), ("CUNIT1", "deg"),
                       ("CD1_1", -5.55555555555556e-05), ("CD1_2", 0.0), ("CD2_1", 0.0),
                       ("CTYPE2", "DEC--TAN"), ("CRVAL2", -19.0), ("CRPIX2", 3.0), ("CUNIT2", "deg"),
                       ("CD2_2", 5.55555555555556e-05), ("CTYPE3", "AWAV"), ("CRVAL3", 6560.0),
                       ("CD3_3", 1.25), ("CRPIX3", 1.0), ("CUNIT3", "Angstrom"), ("CD1_3", 0.0),
                       ("CD2_3", 0.0), ("CD3_1", 0.0), ("CD3_2", 0.0), ("RESTWAV", 6.564614e-07),
                       ("SPECSYS", "BARYCENT"), ("RADESYS", "FK5"), ("EQUINOX", 2000.0)],
        }
        keywords = [("BUNIT", "10**(-20)*erg/s/cm**2/Angstrom"), ("TELESCOP", "0.9 m"),
                    ("PROPID", "12345"), ("NITERS", 1334907), ("FLAGGED", True), ("OBJECT", "SYNTHETIC")]
        dims = (7, 6, 5)
        corners = [(i, j, k) for i in (0, dims[0] - 1) for j in (0, dims[1] - 1) for k in (0, dims[2] - 1)]
        for name, wcs in cases.items():
            for extension in (False, True):
                label = f"{name}{'_extension' if extension else ''}"
                path = os.path.join(self.directory, label + ".fits")
                writeFITS(path, data, -32, wcs + keywords + [("CHECKSUM", "n4oQq3mNn3mNn3mN"),
                                                             ("DATASUM", "375578418")], extension=extension)
                original = self.load(path)
                self.assertIsNotNone(original, label)
                self.assertEqual(original.GetAstroVolumeDisplayNode().GetWCSStatus(), 0, label)
                savedPath = os.path.join(self.directory, label + "_saved.fits")
                self.assertTrue(slicer.util.saveNode(original, savedPath), label)
                saved = self.load(savedPath)
                self.assertIsNotNone(saved, label)
                self.assertVoxels(saved, data, rtol=0.0)
                self.assertEqual(saved.GetAttribute("SlicerAstro.CTYPE3"),
                                 original.GetAttribute("SlicerAstro.CTYPE3"), label)
                for ijk in corners:
                    before, after = self.world(original, ijk), self.world(saved, ijk)
                    self.assertLess(separationMilliarcsec(before[:2], after[:2]), 0.01, f"{label} {ijk}")
                    self.assertAlmostEqual(after[2], before[2], delta=1.e-6 * max(1.0, abs(before[2])),
                                           msg=f"{label} {ijk}: spectral {before[2]} -> {after[2]}")
                for key in ("CDELT1", "CDELT2", "CDELT3"):
                    self.assertAlmostEqual(float(saved.GetAttribute("SlicerAstro." + key)),
                                           float(original.GetAttribute("SlicerAstro." + key)), places=12,
                                           msg=f"{label}: {key}")
                cards = readHeaderCards(savedPath)
                # strings stay strings, integers and logicals as they were
                with open(savedPath, "rb") as f:
                    header = f.read(2880 * 4).decode("ascii", "replace")
                headerCards = [header[start:start + 80] for start in range(0, len(header), 80)]
                card = lambda key: next(c for c in headerCards if c[:8].strip() == key)
                quoted = lambda key: card(key)[10:].split("'")[1].strip()
                self.assertEqual(quoted("BUNIT"), "10**(-20)*erg/s/cm**2/Angstrom", label)
                self.assertEqual(cards["TELESCOP"], "0.9 m", label)
                self.assertEqual(card("PROPID")[10:].split("/")[0].strip(), "'12345   '", label)
                self.assertEqual(cards["NITERS"], "1334907", label)
                self.assertEqual(cards["FLAGGED"], "T", label)
                # structure and checksums of the original HDU; CD with PC; CROTA with PC
                for key in ("XTENSION", "PCOUNT", "GCOUNT", "CHECKSUM", "DATASUM", "DSS", "CROTA1", "CROTA2",
                            "CD1_1", "CD2_2", "CD3_3"):
                    self.assertNotIn(key, cards, f"{label}: {key}")
                # defaults of the reader: not in the file
                for key in ("CELLSCAL", "DATE-OBS", "BTYPE"):
                    self.assertNotIn(key, cards, f"{label}: {key}")
                if name == "rotatedcd":
                    self.assertNotIn("EQUINOX", cards, label)
                    self.assertEqual(cards["RADESYS"], "ICRS", label)
                if name == "ncp":
                    self.assertEqual(cards["CTYPE2"], "DEC--SIN", label)
                    self.assertAlmostEqual(float(cards["PV2_2"]), 1.0 / math.tan(math.radians(30.0)), places=12)
                if name == "musecd":
                    self.assertEqual(cards["CTYPE3"], "AWAV", label)
                    self.assertAlmostEqual(float(cards["CDELT3"]), 1.25, places=12)
                    self.assertAlmostEqual(float(cards["PC3_3"]), 1.0, places=12)
        self.delayDisplay("Test passed")

    def test_DataRange(self):
        """DATAMIN and DATAMAX are the range of the data, exactly, whatever
        the header says (stale keywords, e.g. written before the data were
        processed), and are saved as the same values (no rounding: a DATAMAX
        below the maximum would exclude it from the default thresholds)."""
        self.delayDisplay("Data range")
        # the strings of the values: the shortest that read back the same
        # (header attributes, parameters of the operations)
        toString = slicer.vtkMRMLAstroVolumeNode.DoubleToString
        for value, text in ((0.3, "0.3"), (0.1 + 0.2, "0.30000000000000004"), (-70.25, "-70.25"),
                            (1420405751.7667, "1420405751.7667"), (float(np.float32(10.12341)), "10.12341022491455"),
                            (1e-300, "1e-300")):
            self.assertEqual(toString(value), text)
            self.assertEqual(float(toString(value)), value)
        for bitpix, dtype in ((-32, np.float32), (-64, np.float64)):
            data = cubeData(dtype=dtype) * dtype(0.001)
            # a maximum that 6 significant digits round down (10.1234)
            data[1, 2, 3] = dtype(10.12341)
            data[0, 1, 2] = np.nan
            dataMin, dataMax = float(np.nanmin(data)), float(np.nanmax(data))
            path = os.path.join(self.directory, f"datarange{bitpix}.fits")
            writeFITS(path, data, bitpix, celestialWCS() + radioVelocityWCS() + beamCards()
                      + [("DATAMIN", -50.0), ("DATAMAX", 3.0)])
            node = self.load(path)
            self.assertIsNotNone(node)
            self.assertEqual(float(node.GetAttribute("SlicerAstro.DATAMIN")), dataMin, bitpix)
            self.assertEqual(float(node.GetAttribute("SlicerAstro.DATAMAX")), dataMax, bitpix)
            savedPath = os.path.join(self.directory, f"datarange{bitpix}_saved.fits")
            self.assertTrue(slicer.util.saveNode(node, savedPath))
            cards = readHeaderCards(savedPath)
            self.assertEqual(float(cards["DATAMIN"]), dataMin, bitpix)
            self.assertEqual(float(cards["DATAMAX"]), dataMax, bitpix)
            saved = self.load(savedPath)
            self.assertEqual(float(saved.GetAttribute("SlicerAstro.DATAMAX")), dataMax, bitpix)
        self.delayDisplay("Test passed")

    def test_RoundTrip(self):
        """Saved and loaded again (.fits and .fits.gz, float and double): same voxels and header."""
        self.delayDisplay("Save and load")
        keys = ("SlicerAstro.CTYPE1", "SlicerAstro.CTYPE2", "SlicerAstro.CTYPE3", "SlicerAstro.CRVAL1",
                "SlicerAstro.CRVAL2", "SlicerAstro.CRVAL3", "SlicerAstro.CDELT1", "SlicerAstro.CDELT3",
                "SlicerAstro.CRPIX1", "SlicerAstro.CRPIX3", "SlicerAstro.BUNIT", "SlicerAstro.BMAJ",
                "SlicerAstro.BMIN", "SlicerAstro.BPA", "SlicerAstro.OBJECT")
        for bitpix, dtype in ((-32, np.float32), (-64, np.float64)):
            data = cubeData(dtype=dtype)
            data[0, 1, 2] = np.nan
            path = os.path.join(self.directory, f"original{bitpix}.fits")
            writeFITS(path, data, bitpix,
                      celestialWCS() + radioVelocityWCS() + beamCards() + [("OBJECT", "SYNTHETIC")])
            original = self.load(path)
            self.assertIsNotNone(original)
            self.assertVoxels(original, data, rtol=0.0)
            for fileName in (f"saved{bitpix}.fits", f"saved{bitpix}.fits.gz"):
                savedPath = os.path.join(self.directory, fileName)
                self.assertTrue(slicer.util.saveNode(original, savedPath))
                self.assertTrue(os.path.isfile(savedPath), fileName)
                saved = self.load(savedPath)
                self.assertIsNotNone(saved, fileName)
                self.assertEqual(saved.GetImageData().GetScalarType(), original.GetImageData().GetScalarType())
                self.assertVoxels(saved, data, rtol=0.0)
                for key in keys:
                    originalValue, savedValue = original.GetAttribute(key), saved.GetAttribute(key)
                    try:
                        self.assertAlmostEqual(float(savedValue), float(originalValue), places=9,
                                               msg=f"{fileName}: {key}")
                    except (TypeError, ValueError):
                        self.assertEqual(savedValue, originalValue, f"{fileName}: {key}")
                for ijk in ((0, 0, 0), (5, 4, 3)):
                    for axis, value in enumerate(self.world(saved, ijk)):
                        self.assertAlmostEqual(value, self.world(original, ijk)[axis], places=9)
        self.delayDisplay("Test passed")
