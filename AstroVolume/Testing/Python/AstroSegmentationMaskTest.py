import os

import numpy as np
import vtk

import slicer
from slicer.ScriptedLoadableModule import (
    ScriptedLoadableModule,
    ScriptedLoadableModuleLogic,
    ScriptedLoadableModuleTest,
    ScriptedLoadableModuleWidget,
)


class AstroSegmentationMaskTest(ScriptedLoadableModule):
    def __init__(self, parent):
        ScriptedLoadableModule.__init__(self, parent)
        self.parent.title = "Astro Segmentation Mask Test"
        self.parent.categories = ["Testing.TestCases"]
        self.parent.dependencies = ["AstroVolume"]
        self.parent.contributors = ["Davide Punzo (Kapteyn Astronomical Institute)"]
        self.parent.helpText = """
Test of FITS masks as segmentations: a SoFiA-like mask is loaded directly as
a segmentation (one segment per source, names from the SoFiA catalogue),
edited and saved back as a FITS mask without label map volumes; masks loaded
or saved on their own and used as inputs of the modules on a cube.
"""
        self.parent.hidden = True


class AstroSegmentationMaskTestWidget(ScriptedLoadableModuleWidget):
    pass


class AstroSegmentationMaskTestLogic(ScriptedLoadableModuleLogic):
    pass


#
# Minimal FITS input/output (independent of vtkFits)
#

def fitsCard(key, value=None):
    if key in ("HISTORY", "COMMENT"):
        return f"{key:8s}{value}"[:80].ljust(80)
    if isinstance(value, bool):
        text = ("T" if value else "F").rjust(20)
    elif isinstance(value, int):
        text = str(value).rjust(20)
    elif isinstance(value, float):
        text = repr(value).upper().rjust(20)
    else:
        text = ("'" + value.ljust(8) + "'").ljust(20)
    return f"{key:8s}= {text}"[:80].ljust(80)


def writeFITS(path, data, cards, bitpix=32):
    """Write a 3D array (z, y, x) as a FITS primary image."""
    nz, ny, nx = data.shape
    header = [fitsCard("SIMPLE", True), fitsCard("BITPIX", bitpix), fitsCard("NAXIS", 3),
              fitsCard("NAXIS1", nx), fitsCard("NAXIS2", ny), fitsCard("NAXIS3", nz)]
    header += [fitsCard(key, value) for key, value in cards]
    header.append("END".ljust(80))
    text = "".join(header)
    text += " " * (-len(text) % 2880)
    payload = data.astype({8: ">u1", 16: ">i2", 32: ">i4", -32: ">f4"}[bitpix]).tobytes()
    payload += b"\0" * (-len(payload) % 2880)
    with open(path, "wb") as f:
        f.write(text.encode("ascii") + payload)


def readFITS(path):
    """Return (header dict, data array (z, y, x)) of a FITS primary image."""
    with open(path, "rb") as f:
        raw = f.read()
    header = {}
    offset = 0
    while True:
        card = raw[offset:offset + 80].decode("ascii")
        offset += 80
        key = card[:8].strip()
        if key == "END":
            break
        if key == "HIERARCH" and "=" in card:
            # HIERARCH convention for keywords longer than 8 characters
            key, text = card[9:].split("=", 1)
            key = key.strip()
        elif card[8:10] == "= ":
            text = card[10:]
        else:
            continue
        header[key] = text.split("'")[1].strip() if "'" in text else text.split("/")[0].strip()
    offset += -offset % 2880
    bitpix = int(header["BITPIX"])
    dtype = {8: ">u1", 16: ">i2", 32: ">i4", -32: ">f4", -64: ">f8"}[bitpix]
    shape = tuple(int(header["NAXIS%d" % axis]) for axis in range(int(header["NAXIS"]), 0, -1))
    count = int(np.prod(shape))
    data = np.frombuffer(raw, dtype=dtype, count=count, offset=offset).reshape(shape)
    return header, data


WCS_CARDS = [
    ("BUNIT", " "),
    ("CTYPE1", "RA---SIN"), ("CRVAL1", 180.0), ("CDELT1", -0.001), ("CRPIX1", 10.0), ("CUNIT1", "deg"),
    ("CTYPE2", "DEC--SIN"), ("CRVAL2", 30.0), ("CDELT2", 0.001), ("CRPIX2", 8.0), ("CUNIT2", "deg"),
    ("CTYPE3", "FREQ"), ("CRVAL3", 1.42e9), ("CDELT3", -1.0e5), ("CRPIX3", 1.0), ("CUNIT3", "Hz"),
    ("EQUINOX", 2000.0), ("RADESYS", "FK5"), ("SPECSYS", "BARYCENT"), ("RESTFRQ", 1.420405752e9),
    ("HISTORY", "SoFiA control parameters"),
    ("HISTORY", "input.data = cube.fits"),
]

SOURCES = {
    # source ID: (name, (z0, z1, y0, y1, x0, x1))
    1: ("SoFiA J120000.00+300000.0", (1, 4, 2, 6, 3, 8)),
    2: ("SoFiA J120001.00+300010.0", (6, 9, 9, 13, 2, 5)),
    5: ("SoFiA J115959.00+295950.0", (2, 10, 10, 14, 12, 18)),
    40000: ("SoFiA J115958.00+300020.0", (0, 2, 0, 3, 15, 20)),
}


def syntheticMask():
    data = np.zeros((12, 16, 20), dtype=np.int32)
    for sourceID, (name, (z0, z1, y0, y1, x0, x1)) in SOURCES.items():
        data[z0:z1, y0:y1, x0:x1] = sourceID
    return data


def writeCatalog(path):
    lines = [
        "# SoFiA source catalogue",
        "#",
        "#                               1         2         3",
        "#                            name        id         x",
        "#                               -         -       pix",
        "#",
    ]
    for sourceID, (name, extent) in SOURCES.items():
        lines.append(f'  "{name}" {sourceID:9d} {float(extent[4]):9.3f}')
    with open(path, "w") as f:
        f.write("\n".join(lines) + "\n")


def sourceIDTag(segment):
    value = vtk.reference("")
    return str(value) if segment.GetTag("SlicerAstro.SourceID", value) else None


class AstroSegmentationMaskTestTest(ScriptedLoadableModuleTest):
    def setUp(self):
        slicer.mrmlScene.Clear(0)
        self.directory = os.path.join(slicer.app.temporaryPath, "AstroSegmentationMaskTest")
        os.makedirs(self.directory, exist_ok=True)

    def runTest(self):
        self.setUp()
        self.test_SoFiAMaskRoundTrip()
        self.setUp()
        self.test_SmallestMaskType()
        self.setUp()
        self.test_UndoAndNewSegmentWhenTypeIsFull()
        self.setUp()
        self.test_ClickOnIslandInSliceView()
        self.setUp()
        self.test_RemoveSourceAndMask()
        self.setUp()
        self.test_SegmentationOnAstroVolume()
        self.setUp()
        self.test_VolumeSaveKeepsHeader()
        self.setUp()
        self.test_SaveButtonEnabled()
        self.setUp()
        self.test_NewSegmentationDefaultStorage()
        self.setUp()
        self.test_MasksWithoutLabelMaps()
        self.setUp()
        self.test_AttachByWCS()
        self.setUp()
        self.test_MaskOfRemovedVolumeSaved()

    def sourceArray(self, segmentationNode, segmentID):
        """Voxels of a segment in the geometry of the mask (z, y, x)."""
        segment = segmentationNode.GetSegmentation().GetSegment(segmentID)
        labelmap = segment.GetRepresentation(slicer.vtkSegmentationConverter.GetBinaryLabelmapRepresentationName())
        from vtk.util.numpy_support import vtk_to_numpy

        dims = labelmap.GetDimensions()
        values = vtk_to_numpy(labelmap.GetPointData().GetScalars()).reshape(dims[2], dims[1], dims[0])
        return labelmap, values == segment.GetLabelValue()

    def test_SoFiAMaskRoundTrip(self):
        maskPath = os.path.join(self.directory, "survey_mask.fits")
        original = syntheticMask()
        writeFITS(maskPath, original, WCS_CARDS)
        writeCatalog(os.path.join(self.directory, "survey_cat.txt"))

        # The mask is recognized and loaded as a segmentation
        self.assertEqual(slicer.app.coreIOManager().fileType(maskPath), "SegmentationFile")
        segmentationNode = slicer.util.loadSegmentation(maskPath)
        self.assertIsNotNone(segmentationNode)
        self.assertTrue(segmentationNode.IsA("vtkMRMLSegmentationNode"))
        storageNode = segmentationNode.GetStorageNode()
        self.assertEqual(storageNode.GetClassName(), "vtkMRMLAstroSegmentationStorageNode")

        segmentation = segmentationNode.GetSegmentation()
        self.assertEqual(segmentation.GetNumberOfSegments(), len(SOURCES))
        for sourceID, (name, extent) in SOURCES.items():
            segmentID = "Source_%d" % sourceID
            segment = segmentation.GetSegment(segmentID)
            self.assertIsNotNone(segment, segmentID)
            self.assertEqual(segment.GetName(), name)
            self.assertEqual(sourceIDTag(segment), str(sourceID))
            labelmap, inside = self.sourceArray(segmentationNode, segmentID)
            self.assertEqual(labelmap.GetDimensions(), (20, 16, 12))
            np.testing.assert_array_equal(inside, original == sourceID)
        # All the segments share the voxels of the file
        labelmaps = {segmentation.GetSegment(segmentID).GetRepresentation(
            slicer.vtkSegmentationConverter.GetBinaryLabelmapRepresentationName())
            for segmentID in segmentation.GetSegmentIDs()}
        self.assertEqual(len(labelmaps), 1)

        # Saving writes the FITS mask, with the header of the original mask
        savedPath = os.path.join(self.directory, "saved.fits")
        self.assertTrue(slicer.util.saveNode(segmentationNode, savedPath))
        header, data = readFITS(savedPath)
        np.testing.assert_array_equal(data, original)
        self.assertEqual(header["BITPIX"], "32")
        self.assertEqual(header["DATAMODEL"], "MASK")
        self.assertEqual(header["CTYPE1"], "RA---SIN")
        self.assertEqual(header["CTYPE3"], "FREQ")
        self.assertAlmostEqual(float(header["CRVAL1"]), 180.0)
        self.assertAlmostEqual(float(header["CDELT3"]), -1.0e5)
        self.assertNotIn("BLANK", header)
        self.assertNotIn("BSCALE", header)

        # Edit: remove a source, add a new one; then save again
        segmentation.RemoveSegment("Source_2")
        labelmap, _ = self.sourceArray(segmentationNode, "Source_1")
        newLabelmap = slicer.vtkOrientedImageData()
        newLabelmap.SetExtent(labelmap.GetExtent())
        matrix = vtk.vtkMatrix4x4()
        labelmap.GetImageToWorldMatrix(matrix)
        newLabelmap.SetImageToWorldMatrix(matrix)
        newLabelmap.AllocateScalars(vtk.VTK_UNSIGNED_CHAR, 1)
        from vtk.util.numpy_support import vtk_to_numpy

        newVoxels = vtk_to_numpy(newLabelmap.GetPointData().GetScalars()).reshape(12, 16, 20)
        newVoxels[:] = 0
        newVoxels[8:11, 1:4, 1:4] = 1
        newSegment = slicer.vtkSegment()
        newSegment.SetName("New source")
        newSegment.AddRepresentation(slicer.vtkSegmentationConverter.GetBinaryLabelmapRepresentationName(), newLabelmap)
        segmentation.AddSegment(newSegment, "NewSource")

        # the display opacity is saved with the mask (SEGOPAC)
        segmentationNode.GetDisplayNode().SetOpacity(0.45)
        editedPath = os.path.join(self.directory, "edited.fits")
        self.assertTrue(slicer.util.saveNode(segmentationNode, editedPath))
        _, edited = readFITS(editedPath)
        expected = original.copy()
        expected[expected == 2] = 0
        expected[8:11, 1:4, 1:4] = 40001  # new IDs follow the largest one
        np.testing.assert_array_equal(edited, expected)

        # Reload: recognized as a mask from DATAMODEL (the name has no "mask")
        self.assertEqual(slicer.app.coreIOManager().fileType(editedPath), "SegmentationFile")
        reloaded = slicer.util.loadSegmentation(editedPath)
        ids = sorted(int(sourceIDTag(reloaded.GetSegmentation().GetSegment(segmentID)))
                     for segmentID in reloaded.GetSegmentation().GetSegmentIDs())
        self.assertEqual(ids, [1, 5, 40000, 40001])
        self.assertAlmostEqual(reloaded.GetDisplayNode().GetOpacity(), 0.45)

    def test_SmallestMaskType(self):
        """The voxels of a mask are kept in the smallest type that holds its
        source IDs, whatever the type in the file, and written with it."""
        blocks = [block for _, block in SOURCES.values()]
        for lastID, fileTypes, scalarType, savedBitpix in (
                (255, (16, 32, -32), vtk.VTK_UNSIGNED_CHAR, "8"),
                (256, (16, 32, -32), vtk.VTK_SHORT, "16"),
                (32767, (16, 32), vtk.VTK_SHORT, "16"),
                (32768, (32, -32), vtk.VTK_INT, "32")):
            sourceIDs = (1, 2, 5, lastID)
            original = np.zeros((12, 16, 20), dtype=np.int32)
            for sourceID, (z0, z1, y0, y1, x0, x1) in zip(sourceIDs, blocks):
                original[z0:z1, y0:y1, x0:x1] = sourceID
            for bitpix in fileTypes:
                message = f"last source {lastID}, BITPIX {bitpix}"
                path = os.path.join(self.directory, f"type_{lastID}_{abs(bitpix)}_mask.fits")
                writeFITS(path, original, WCS_CARDS, bitpix)
                segmentationNode = slicer.util.loadSegmentation(path)
                self.assertEqual(segmentationNode.GetSegmentation().GetNumberOfSegments(), len(sourceIDs), message)
                for sourceID in sourceIDs:
                    labelmap, inside = self.sourceArray(segmentationNode, f"Source_{sourceID}")
                    self.assertEqual(labelmap.GetScalarType(), scalarType, message)
                    np.testing.assert_array_equal(inside, original == sourceID, err_msg=message)
                savedPath = os.path.join(self.directory, f"type_{lastID}_{abs(bitpix)}_saved.fits")
                self.assertTrue(slicer.util.saveNode(segmentationNode, savedPath), message)
                header, data = readFITS(savedPath)
                self.assertEqual(header["BITPIX"], savedBitpix, message)
                np.testing.assert_array_equal(data, original, err_msg=message)
                slicer.mrmlScene.Clear(0)

        # A file shorter than its header says is an error, not a mask with missing sources
        path = os.path.join(self.directory, "truncated_mask.fits")
        writeFITS(path, syntheticMask(), WCS_CARDS)
        with open(path, "r+b") as f:
            f.truncate(os.path.getsize(path) - 2 * 2880)
        with self.assertRaises(RuntimeError):
            slicer.util.loadSegmentation(path)
        self.assertEqual(slicer.mrmlScene.GetNumberOfNodesByClass("vtkMRMLSegmentationNode"), 0)
        self.delayDisplay("Test passed")

    def test_RemoveSourceAndMask(self):
        """A source removed from the data tree leaves the others as they are; a
        mask removed from the scene is not erased source by source, which takes
        long in the mask of a large cube (in SlicerAstroApp: a change of its
        3D Slicer)."""
        path = os.path.join(self.directory, "removed_mask.fits")
        original = syntheticMask()
        writeFITS(path, original, WCS_CARDS)
        segmentationNode = slicer.util.loadSegmentation(path)
        segmentation = segmentationNode.GetSegmentation()
        numberOfSources = segmentation.GetNumberOfSegments()
        self.assertGreater(numberOfSources, 1)
        shNode = slicer.mrmlScene.GetSubjectHierarchyNode()
        segmentationItem = shNode.GetItemByDataNode(segmentationNode)
        items = vtk.vtkIdList()
        shNode.GetItemChildren(segmentationItem, items)
        self.assertEqual(items.GetNumberOfIds(), numberOfSources)

        removedID = shNode.GetItemAttribute(items.GetId(0), slicer.vtkMRMLSegmentationNode.GetSegmentIDAttributeName())
        removedSource = int(sourceIDTag(segmentation.GetSegment(removedID)))
        shNode.RemoveItem(items.GetId(0))
        self.assertIsNone(segmentation.GetSegment(removedID))
        self.assertEqual(segmentation.GetNumberOfSegments(), numberOfSources - 1)
        labelmap, _ = self.sourceArray(segmentationNode, segmentation.GetNthSegmentID(0))
        from vtk.util.numpy_support import vtk_to_numpy

        voxels = vtk_to_numpy(labelmap.GetPointData().GetScalars()).reshape(original.shape)
        np.testing.assert_array_equal(voxels, np.where(original == removedSource, 0, original))

        modifiedTime = labelmap.GetMTime()
        slicer.mrmlScene.RemoveNode(segmentationNode)
        self.assertEqual(shNode.GetItemByDataNode(segmentationNode), shNode.GetInvalidItemID())
        if slicer.app.mainApplicationName == "SlicerAstro":
            self.assertEqual(segmentation.GetNumberOfSegments(), numberOfSources - 1)
            self.assertEqual(labelmap.GetMTime(), modifiedTime, "the mask was erased source by source")

    def test_UndoAndNewSegmentWhenTypeIsFull(self):
        """A mask that uses all the values of its type (255 sources, 1 byte):
        a new segment gets a new value, the others keep their voxels, and undo
        and redo restore each voxel."""
        original = np.zeros((12, 16, 20), dtype=np.int32)
        original.flat[:255 * 3:3] = np.arange(1, 256)
        path = os.path.join(self.directory, "full_mask.fits")
        writeFITS(path, original, WCS_CARDS)
        segmentationNode = slicer.util.loadSegmentation(path)
        segmentation = segmentationNode.GetSegmentation()
        self.assertEqual(segmentation.GetNumberOfSegments(), 255)

        def sourceMap():
            """Voxels of all the segments: source ID of each (256: the new segment)."""
            result = np.zeros(original.shape, dtype=np.int32)
            for segmentID in segmentation.GetSegmentIDs():
                if segmentation.GetSegment(segmentID).GetRepresentation("Binary labelmap").IsEmpty():
                    continue
                labelmap, inside = self.sourceArray(segmentationNode, segmentID)
                x0, _, y0, _, z0, _ = labelmap.GetExtent()
                z, y, x = np.nonzero(inside)
                sourceID = 256 if segmentID == newID else int(sourceIDTag(segmentation.GetSegment(segmentID)))
                self.assertFalse(result[z + z0, y + y0, x + x0].any(), "voxels in two segments")
                result[z + z0, y + y0, x + x0] = sourceID
            return result

        editorWidget = slicer.qMRMLSegmentEditorWidget()
        editorWidget.setMRMLScene(slicer.mrmlScene)
        editorNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentEditorNode")
        editorWidget.setMRMLSegmentEditorNode(editorNode)
        editorWidget.setSegmentationNode(segmentationNode)
        newID = segmentation.AddEmptySegment("", "New source")
        before = sourceMap()
        np.testing.assert_array_equal(before, original)

        editorWidget.saveStateForUndo()
        labelmap, _ = self.sourceArray(segmentationNode, "Source_1")
        modifier = slicer.vtkOrientedImageData()
        modifier.DeepCopy(labelmap)
        modifier.AllocateScalars(vtk.VTK_UNSIGNED_CHAR, 1)
        from vtk.util.numpy_support import vtk_to_numpy

        voxels = vtk_to_numpy(modifier.GetPointData().GetScalars()).reshape(original.shape)
        voxels[:] = 0
        voxels[8:11, 1:4, 1:4] = 1
        slicer.vtkSlicerSegmentationsModuleLogic.SetBinaryLabelmapToSegment(modifier, segmentationNode, newID)
        edited = original.copy()
        edited[8:11, 1:4, 1:4] = 256
        np.testing.assert_array_equal(sourceMap(), edited)

        for _ in range(2):
            editorWidget.undo()
            np.testing.assert_array_equal(sourceMap(), original)
            editorWidget.redo()
            np.testing.assert_array_equal(sourceMap(), edited)
        # all the segments share one labelmap after undo and redo too
        self.assertEqual(segmentation.GetNumberOfLayers(), 1)
        editorWidget.setSegmentationNode(None)
        self.delayDisplay("Test passed")

    def test_ClickOnIslandInSliceView(self):
        """The tools of Slicer written in Python receive the clicks in the
        slice views of SlicerAstro (derived from those of Slicer): Islands
        keeps or removes the island clicked."""
        import AstroSampleData

        volumeNode = AstroSampleData.AstroSampleDataLogic().downloadSample("WEIN069")
        slicer.app.layoutManager().setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutFourUpView)
        slicer.app.processEvents()
        dims = volumeNode.GetImageData().GetDimensions()
        segmentationNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentationNode")
        segmentationNode.CreateDefaultDisplayNodes()
        segmentationNode.SetReferenceImageGeometryParameterFromVolumeNode(volumeNode)
        segmentID = segmentationNode.GetSegmentation().AddEmptySegment("", "Islands")
        z = dims[2] // 2
        first, second = np.zeros(dims[::-1], dtype=np.uint8), np.zeros(dims[::-1], dtype=np.uint8)
        first[z - 2:z + 3, 20:35, 30:50] = 1
        second[z - 2:z + 3, 42:55, 80:100] = 1
        slicer.util.updateSegmentBinaryLabelmapFromArray(first + second, segmentationNode, segmentID, volumeNode)

        editorWidget = slicer.qMRMLSegmentEditorWidget()
        editorWidget.setMRMLScene(slicer.mrmlScene)
        editorNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentEditorNode")
        editorWidget.setMRMLSegmentEditorNode(editorNode)
        editorWidget.setSegmentationNode(segmentationNode)
        editorWidget.setSourceVolumeNode(volumeNode)
        editorWidget.setCurrentSegmentID(segmentID)
        editorWidget.setupViewObservations()
        editorWidget.setActiveEffectByName("Islands")
        effect = editorWidget.activeEffect()

        # click in the middle of the first island
        ijkToRAS = vtk.vtkMatrix4x4()
        volumeNode.GetIJKToRASMatrix(ijkToRAS)
        ras = ijkToRAS.MultiplyPoint((40, 27, z, 1))
        slicer.vtkMRMLSliceNode.JumpAllSlices(slicer.mrmlScene, *ras[:3], slicer.vtkMRMLSliceNode.CenteredJumpSlice)
        slicer.app.processEvents()
        sliceWidget = slicer.app.layoutManager().sliceWidget("Red")
        for operation, expected in (("KEEP_SELECTED_ISLAND", first), ("REMOVE_SELECTED_ISLAND", second)):
            effect.setParameter("Operation", operation)
            # (the size of the view can still change after the first click)
            rasToXY = vtk.vtkMatrix4x4()
            vtk.vtkMatrix4x4.Invert(sliceWidget.mrmlSliceNode().GetXYToRAS(), rasToXY)
            x, y = (round(value) for value in rasToXY.MultiplyPoint(ras)[:2])
            slicer.util.clickAndDrag(sliceWidget, start=(x, y), end=(x, y), steps=1)
            slicer.app.processEvents()
            result = slicer.util.arrayFromSegmentBinaryLabelmap(segmentationNode, segmentID, volumeNode)
            np.testing.assert_array_equal(result != 0, expected != 0, err_msg=operation)
            editorWidget.undo()
        editorWidget.setActiveEffectByName("")
        editorWidget.removeViewObservations()
        editorWidget.setSegmentationNode(None)
        self.delayDisplay("Test passed")

    def test_SegmentationOnAstroVolume(self):
        import AstroSampleData

        volumeNode = AstroSampleData.AstroSampleDataLogic().downloadSample("WEIN069")
        self.assertIsNotNone(volumeNode)
        dims = volumeNode.GetImageData().GetDimensions()
        volumeFile = os.path.join(self.directory, "WEIN069_original.fits")
        slicer.util.saveNode(volumeNode, volumeFile)  # file of the sample (cache): written with its header
        originalHeader, _ = readFITS(volumeFile)

        # A segmentation drawn in Slicer on the cube: FITS mask storage by default
        segmentationNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentationNode")
        segmentationNode.SetReferenceImageGeometryParameterFromVolumeNode(volumeNode)
        self.assertEqual(segmentationNode.GetStorageNode().GetClassName(), "vtkMRMLAstroSegmentationStorageNode")
        segmentID = segmentationNode.GetSegmentation().AddEmptySegment("", "Galaxy")
        segmentationNode.GetSegmentation().GetSegment(segmentID).SetColor(1.0, 0.5, 0.0)
        voxels = np.zeros((dims[2], dims[1], dims[0]), dtype=np.uint8)
        voxels[10:20, 30:40, 20:35] = 1
        slicer.util.updateSegmentBinaryLabelmapFromArray(voxels, segmentationNode, segmentID, volumeNode)

        # Saved (as from the Save dialog) as a FITS mask with the header of the cube
        path = os.path.join(self.directory, "WEIN069_galaxy.fits")
        self.assertTrue(slicer.util.saveNode(segmentationNode, path))
        header, data = readFITS(path)
        self.assertEqual(data.shape, (dims[2], dims[1], dims[0]))
        np.testing.assert_array_equal(data != 0, voxels != 0)
        self.assertEqual(set(np.unique(data)), {0, 1})
        self.assertEqual(header["DATAMODEL"], "MASK")
        self.assertEqual(header["CTYPE1"], originalHeader["CTYPE1"])
        # spectral axis of the file of the cube (not the converted one)
        self.assertEqual(header["CTYPE3"], originalHeader["CTYPE3"])
        self.assertAlmostEqual(float(header["CRVAL3"]), float(originalHeader["CRVAL3"]))
        self.assertEqual(header["SEGNAM1"], "Galaxy")
        self.assertEqual(header["SEGCOL1"], "#ff8000")

        # Names and colors are read back
        reloaded = slicer.util.loadSegmentation(path)
        segment = reloaded.GetSegmentation().GetSegment("Source_1")
        self.assertEqual(segment.GetName(), "Galaxy")
        np.testing.assert_allclose(segment.GetColor(), (1.0, 128 / 255.0, 0.0), atol=1e-6)

        # Segments with only closed surfaces (e.g. contours saved by older versions)
        # are converted to labelmaps when written, without warnings
        surfaceNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentationNode")
        surfaceNode.SetReferenceImageGeometryParameterFromVolumeNode(volumeNode)
        surfaceID = surfaceNode.GetSegmentation().AddEmptySegment("", "Contour")
        slicer.util.updateSegmentBinaryLabelmapFromArray(voxels, surfaceNode, surfaceID, volumeNode)
        surfaceNode.GetSegmentation().CreateRepresentation(
            slicer.vtkSegmentationConverter.GetClosedSurfaceRepresentationName())
        surfaceNode.GetSegmentation().SetSourceRepresentationName(
            slicer.vtkSegmentationConverter.GetClosedSurfaceRepresentationName())
        surfaceNode.GetSegmentation().RemoveRepresentation(
            slicer.vtkSegmentationConverter.GetBinaryLabelmapRepresentationName())
        surfacePath = os.path.join(self.directory, "WEIN069_contour.fits")
        storageNode = surfaceNode.GetStorageNode()
        storageNode.SetFileName(surfacePath)
        storageNode.GetUserMessages().ClearMessages()
        self.assertTrue(storageNode.WriteData(surfaceNode))
        self.assertEqual(storageNode.GetUserMessages().GetNumberOfMessages(), 0,
                         storageNode.GetUserMessages().GetAllMessagesAsString())
        _, surfaceData = readFITS(surfacePath)
        overlap = np.count_nonzero((surfaceData != 0) & (voxels != 0)) / np.count_nonzero(voxels)
        self.assertGreater(overlap, 0.5)
        # the segmentation is not modified by writing it
        self.assertFalse(surfaceNode.GetSegmentation().ContainsRepresentation(
            slicer.vtkSegmentationConverter.GetBinaryLabelmapRepresentationName()))

        # The storage node removed (e.g. by Sample Data): FITS mask storage again
        storageNode = reloaded.GetStorageNode()
        reloaded.SetAndObserveStorageNodeID(None)
        slicer.mrmlScene.RemoveNode(storageNode)
        self.assertEqual(reloaded.GetStorageNode().GetClassName(), "vtkMRMLAstroSegmentationStorageNode")
        self.delayDisplay("Test passed")

    def test_MasksWithoutLabelMaps(self):
        """SlicerAstro has no label map volumes: a FITS mask is a segmentation
        (also when asked as label map: refused), loaded or saved on its own,
        and used directly as the input mask of the modules on its cube."""
        maskPath = os.path.join(self.directory, "cube_mask.fits")
        original = syntheticMask()
        writeFITS(maskPath, original, WCS_CARDS)
        cubeCards = [(key, "JY/BEAM") if key == "BUNIT" else (key, value) for key, value in WCS_CARDS
                     if key != "HISTORY"]
        cubePath = os.path.join(self.directory, "cube.fits")
        cube = (np.arange(original.size, dtype=np.float32).reshape(original.shape) * 0.01).astype(np.float32)
        from AstroFITSIOTest import writeFITS as writeFloatFITS
        writeFloatFITS(cubePath, cube, -32, cubeCards + [("BMAJ", 0.003), ("BMIN", 0.003), ("BPA", 0.)])

        # no label map volume classes
        for className in ("vtkMRMLAstroLabelMapVolumeNode", "vtkMRMLAstroLabelMapVolumeDisplayNode"):
            self.assertIsNone(slicer.mrmlScene.CreateNodeByClass(className), className)

        # a mask asked as a label map volume: nothing is loaded, the user is told
        numberOfNodes = slicer.mrmlScene.GetNumberOfNodes()
        with self.assertRaises(RuntimeError):
            slicer.util.loadVolume(maskPath, {"labelmap": True})
        self.assertEqual(slicer.mrmlScene.GetNumberOfNodes(), numberOfNodes)
        self.assertEqual(slicer.mrmlScene.GetNumberOfNodesByClass("vtkMRMLLabelMapVolumeNode"), 0)

        # the mask on its own (no cube yet): a segmentation with the grid of the file
        self.assertEqual(slicer.app.coreIOManager().fileType(maskPath), "SegmentationFile")
        maskNode = slicer.util.loadSegmentation(maskPath)
        self.assertIsNotNone(maskNode)
        self.assertEqual(slicer.mrmlScene.GetNumberOfNodesByClass("vtkMRMLAstroVolumeNode"), 0)
        self.assertEqual(maskNode.GetSegmentation().GetNumberOfSegments(), len(SOURCES))

        # saved on its own and loaded again: same sources and header
        savedPath = os.path.join(self.directory, "cube_mask_saved.fits")
        self.assertTrue(slicer.util.saveNode(maskNode, savedPath))
        header, data = readFITS(savedPath)
        np.testing.assert_array_equal(data, original)
        self.assertEqual(header["CTYPE3"], "FREQ")
        self.assertAlmostEqual(float(header["CRPIX1"]), 10.0)
        reloadedNode = slicer.util.loadSegmentation(savedPath)
        self.assertEqual(sorted(reloadedNode.GetSegmentation().GetSegmentIDs()),
                         sorted(maskNode.GetSegmentation().GetSegmentIDs()))

        # the cube loaded afterwards: the segments of the mask are its input masks
        # centered, as with the Add Data dialog, the sample data and the FITS masks
        cubeNode = slicer.util.loadVolume(cubePath, {"center": True})
        self.assertTrue(cubeNode.IsA("vtkMRMLAstroVolumeNode"))
        from AstroVolumeLogicTest import segmentMask
        for node in (maskNode, reloadedNode):
            for sourceID in SOURCES:
                mask = segmentMask(node, "Source_%d" % sourceID, cubeNode)
                self.assertIsNotNone(mask)
                np.testing.assert_array_equal(mask, (original == sourceID).astype(np.uint8),
                                              err_msg=f"{node.GetName()} source {sourceID}")
        self.assertEqual(slicer.mrmlScene.GetNumberOfNodesByClass("vtkMRMLLabelMapVolumeNode"), 0)
        self.delayDisplay("Test passed")

    def cards(self, crpix=None, cdMatrix=False, scale=1.0, mask=True):
        """WCS_CARDS for a mask (SoFiA history) or a cube: other reference
        pixel (cutout), CD matrix instead of CDELT, pixels scale times larger."""
        cards = []
        for key, value in WCS_CARDS:
            if key == "HISTORY" and not mask:
                continue
            if crpix and key in ("CRPIX1", "CRPIX2", "CRPIX3"):
                value = crpix[int(key[-1]) - 1]
            if key in ("CDELT1", "CDELT2"):
                value = value * scale
                if cdMatrix:
                    key = "CD%s_%s" % (key[-1], key[-1])
            if key == "CDELT3" and cdMatrix:
                key = "CD3_3"
            cards.append((key, value))
        return cards

    def writeCube(self, name, shape, cards):
        from AstroFITSIOTest import writeFITS as writeFloatFITS
        path = os.path.join(self.directory, name + ".fits")
        cubeCards = [(key, "JY/BEAM") if key == "BUNIT" else (key, value) for key, value in cards]
        writeFloatFITS(path, np.ones(shape, dtype=np.float32), -32, cubeCards)
        return path

    def test_AttachByWCS(self):
        """FITS masks are attached to the data cube on the same voxel lattice
        (WCS), in both orders of loading, also the mask of a part of the cube
        (offset), with another form of the header (CD matrix); not to data on
        another grid. All the data are centered on their voxel grid."""
        from AstroVolumeLogicTest import segmentMask
        logic = slicer.modules.astrovolume.logic()
        role = slicer.vtkMRMLSegmentationNode.GetReferenceImageGeometryReferenceRole()
        original = syntheticMask()
        shape = original.shape
        cubePath = self.writeCube("attach_cube", shape, self.cards(mask=False))
        maskPath = os.path.join(self.directory, "attach_mask.fits")
        writeFITS(maskPath, original, WCS_CARDS)
        # cutout of the mask: voxels [2:10, 3:13, 4:16] (z, y, x)
        cutout = original[2:10, 3:13, 4:16]
        cutoutPath = os.path.join(self.directory, "attach_cutout_mask.fits")
        writeFITS(cutoutPath, cutout, self.cards(crpix=(10.0 - 4, 8.0 - 3, 1.0 - 2)))
        cdPath = os.path.join(self.directory, "attach_cd_mask.fits")
        writeFITS(cdPath, original, self.cards(cdMatrix=True))
        otherPath = os.path.join(self.directory, "attach_other_mask.fits")
        writeFITS(otherPath, original, self.cards(scale=2.0))

        def assertAttached(maskNode, cubeNode, expected):
            self.assertEqual(maskNode.GetNodeReferenceID(role), cubeNode.GetID(), maskNode.GetName())
            for sourceID in SOURCES:
                segmentID = "Source_%d" % sourceID
                if not maskNode.GetSegmentation().GetSegment(segmentID):
                    continue
                np.testing.assert_array_equal(segmentMask(maskNode, segmentID, cubeNode),
                                              (expected == sourceID).astype(np.uint8),
                                              err_msg=f"{maskNode.GetName()} {segmentID}")

        # cubes always centered (also when not asked)
        cube = slicer.util.loadVolume(cubePath, {"center": False})
        ijkToRAS = vtk.vtkMatrix4x4()
        cube.GetIJKToRASMatrix(ijkToRAS)
        center = [ijkToRAS.MultiplyPoint([(n - 1) / 2. for n in reversed(shape)] + [1.])[axis] for axis in range(3)]
        np.testing.assert_allclose(center, [0., 0., 0.], atol=1e-9)

        # cube, then the masks
        # (one mask per cube: each mask is attached on its own, the previous
        # one removed; loading into a mask with segments merges or replaces)
        mask = slicer.util.loadSegmentation(maskPath)
        assertAttached(mask, cube, original)
        self.assertEqual(cube.GetNodeReference(logic.GetMaskReferenceRole()), mask)
        slicer.mrmlScene.RemoveNode(mask)
        cdMask = slicer.util.loadSegmentation(cdPath)
        assertAttached(cdMask, cube, original)
        slicer.mrmlScene.RemoveNode(cdMask)
        cutoutMask = slicer.util.loadSegmentation(cutoutPath)
        expected = np.zeros(shape, dtype=original.dtype)
        expected[2:10, 3:13, 4:16] = cutout
        assertAttached(cutoutMask, cube, expected)
        # the cutout mask is still saved on its own grid
        savedPath = os.path.join(self.directory, "attach_cutout_saved.fits")
        self.assertTrue(slicer.util.saveNode(cutoutMask, savedPath))
        header, data = readFITS(savedPath)
        np.testing.assert_array_equal(data, cutout)
        self.assertAlmostEqual(float(header["CRPIX1"]), 6.0)
        self.assertAlmostEqual(float(header["CRPIX3"]), -1.0)
        # another grid: not attached
        otherMask = slicer.util.loadSegmentation(otherPath)
        self.assertIsNone(otherMask.GetNodeReference(role))

        # the masks, then the cube (the one on the same lattice)
        slicer.mrmlScene.Clear(0)
        cutoutMask = slicer.util.loadSegmentation(cutoutPath)
        otherMask = slicer.util.loadSegmentation(otherPath)
        self.assertIsNone(cutoutMask.GetNodeReference(role))
        cube = slicer.util.loadVolume(cubePath)
        assertAttached(cutoutMask, cube, expected)
        self.assertIsNone(otherMask.GetNodeReference(role))

        # two cubes on the same lattice: the active one
        slicer.mrmlScene.Clear(0)
        first = slicer.util.loadVolume(cubePath, {"name": "first"})
        second = slicer.util.loadVolume(cubePath, {"name": "second"})
        slicer.app.applicationLogic().GetSelectionNode().SetActiveVolumeID(first.GetID())
        mask = slicer.util.loadSegmentation(maskPath)
        assertAttached(mask, first, original)
        # used on the other cube through the WCS (same lattice)
        np.testing.assert_array_equal(segmentMask(mask, "Source_1", second), (original == 1).astype(np.uint8))
        self.assertEqual(slicer.mrmlScene.GetNumberOfNodesByClass("vtkMRMLLabelMapVolumeNode"), 0)
        self.delayDisplay("Test passed")

    def test_VolumeSaveKeepsHeader(self):
        """Saved cubes keep the spectral axis of the file, .fits is not compressed, .fits.gz is."""
        import gzip

        sourceFile = os.path.join(self.directory, "cube_source.fits")
        data = (np.arange(12 * 16 * 20, dtype=np.float32).reshape(12, 16, 20) % 97) * 1e-4
        cards = [("BUNIT", "JY/BEAM"), ("BMAJ", 0.01), ("BMIN", 0.008), ("BPA", 30.0)] + \
            [card for card in WCS_CARDS if card[0] not in ("BUNIT", "HISTORY", "RESTFRQ")]
        nz, ny, nx = data.shape
        text = "".join([fitsCard("SIMPLE", True), fitsCard("BITPIX", -32), fitsCard("NAXIS", 3),
                        fitsCard("NAXIS1", nx), fitsCard("NAXIS2", ny), fitsCard("NAXIS3", nz)] +
                       [fitsCard(k, v) for k, v in cards] + ["END".ljust(80)])
        text += " " * (-len(text) % 2880)
        payload = data.astype(">f4").tobytes()
        payload += b"\0" * (-len(payload) % 2880)
        with open(sourceFile, "wb") as f:
            f.write(text.encode("ascii") + payload)

        volumeNode = slicer.util.loadVolume(sourceFile, {"center": True})
        self.assertTrue(volumeNode.IsA("vtkMRMLAstroVolumeNode"))
        # converted in memory
        self.assertNotEqual(volumeNode.GetAttribute("SlicerAstro.CTYPE3"), "FREQ")

        savedFile = os.path.join(self.directory, "cube_saved.fits")
        self.assertTrue(slicer.util.saveNode(volumeNode, savedFile))
        self.assertTrue(os.path.exists(savedFile))
        self.assertFalse(os.path.exists(savedFile + ".gz"))
        header, saved = readFITS(savedFile)
        np.testing.assert_allclose(saved, data, rtol=1e-6)
        self.assertEqual(header["CTYPE3"], "FREQ")
        self.assertEqual(header["CUNIT3"], "Hz")
        self.assertAlmostEqual(float(header["CRVAL3"]), 1.42e9)
        self.assertAlmostEqual(float(header["CDELT3"]), -1.0e5)
        # keywords only assumed by the reader are not added
        for key in ("RESTFREQ", "RESTFRQ", "DRVAL3", "DUNIT3", "BLANK", "BSCALE", "BZERO"):
            self.assertNotIn(key, header)

        compressedFile = os.path.join(self.directory, "cube_saved_gz.fits.gz")
        self.assertTrue(slicer.util.saveNode(volumeNode, compressedFile))
        with open(compressedFile, "rb") as f:
            self.assertEqual(f.read(2), b"\x1f\x8b")
        with gzip.open(compressedFile) as f:
            self.assertTrue(f.read(6) == b"SIMPLE")
        reloaded = slicer.util.loadVolume(compressedFile, {"center": True})
        self.assertEqual(reloaded.GetImageData().GetDimensions(), (20, 16, 12))
        self.delayDisplay("Test passed")

    def test_MaskOfRemovedVolumeSaved(self):
        """The mask of a removed cube keeps its FITS header: the scene is still
        saved (an orphan mask without header failed the whole save)."""
        import AstroSampleData

        logic = slicer.modules.astrovolume.logic()
        volumeNode = AstroSampleData.AstroSampleDataLogic().downloadSample("WEIN069")
        slicer.app.processEvents()
        maskNode = logic.GetMaskSegmentationForVolume(volumeNode, True)
        self.assertIsNotNone(maskNode)
        naxis1 = volumeNode.GetAttribute("SlicerAstro.NAXIS1")
        self.assertIsNone(maskNode.GetAttribute("SlicerAstro.NAXIS1"))
        slicer.mrmlScene.RemoveNode(volumeNode)
        slicer.app.processEvents()
        self.assertIsNone(maskNode.GetNodeReference(
            slicer.vtkMRMLSegmentationNode.GetReferenceImageGeometryReferenceRole()))
        self.assertEqual(maskNode.GetAttribute("SlicerAstro.NAXIS1"), naxis1)
        path = os.path.join(self.directory, "removed_cube.mrb")
        self.assertTrue(slicer.util.saveScene(path))
        self.assertTrue(os.path.exists(path))

    def waitForButtonUpdate(self):
        import time

        for _ in range(10):
            slicer.app.processEvents()
            time.sleep(0.05)

    def test_SaveButtonEnabled(self):
        """Save as FITS mask is enabled only for masks with voxels."""
        import AstroSampleData

        volumeNode = AstroSampleData.AstroSampleDataLogic().downloadSample("WEIN069")
        dims = volumeNode.GetImageData().GetDimensions()
        slicer.util.selectModule("AstroVolume")
        widget = slicer.modules.astrovolume.widgetRepresentation().masksSection()
        saveButton = slicer.util.findChild(widget, "MasksSave")

        segmentationNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentationNode")
        segmentationNode.CreateDefaultDisplayNodes()
        segmentationNode.SetReferenceImageGeometryParameterFromVolumeNode(volumeNode)
        widget.setMaskNode(segmentationNode)
        self.waitForButtonUpdate()
        self.assertFalse(saveButton.enabled)  # no segments

        segmentID = segmentationNode.GetSegmentation().AddEmptySegment("", "Galaxy")
        self.waitForButtonUpdate()
        self.assertFalse(saveButton.enabled)  # empty segment

        voxels = np.zeros((dims[2], dims[1], dims[0]), dtype=np.uint8)
        voxels[10:12, 30:32, 20:22] = 1
        slicer.util.updateSegmentBinaryLabelmapFromArray(voxels, segmentationNode, segmentID, volumeNode)
        self.waitForButtonUpdate()
        self.assertTrue(saveButton.enabled)

        segmentationNode.GetSegmentation().RemoveSegment(segmentID)
        self.waitForButtonUpdate()
        self.assertFalse(saveButton.enabled)
        self.delayDisplay("Test passed")

    def assertShownIn3D(self, segmentationNode):
        """Binary labelmap in 2D and 3D, with "Show 3D" of the Segment Editor on."""
        labelmapName = slicer.vtkSegmentationConverter.GetBinaryLabelmapRepresentationName()
        displayNode = segmentationNode.GetDisplayNode()
        self.assertEqual(displayNode.GetPreferredDisplayRepresentationName2D(), labelmapName)
        self.assertEqual(displayNode.GetPreferredDisplayRepresentationName3D(), labelmapName)
        self.assertTrue(displayNode.GetVisibility3D())
        segmentationNode.GetSegmentation().AddEmptySegment("", "Show3DCheck")
        show3DButton = slicer.qMRMLSegmentationShow3DButton()
        show3DButton.setSegmentationNode(segmentationNode)
        self.assertTrue(show3DButton.checked)
        segmentationNode.GetSegmentation().RemoveSegment("Show3DCheck")

    def test_NewSegmentationDefaultStorage(self):
        """New segmentations are FITS masks by default (not the contours, not
        segmentations of non-astronomical volumes)."""
        import AstroSampleData

        # AstroVolume opened before loading the data: no mask without data;
        # the loaded cube gets its mask (a FITS mask), shown by the module
        slicer.util.selectModule("Data")
        slicer.util.selectModule("AstroVolume")
        widget = slicer.modules.astrovolume.widgetRepresentation().masksSection()
        referenceRole = slicer.vtkMRMLSegmentationNode.GetReferenceImageGeometryReferenceRole()
        slicer.app.processEvents()
        self.assertIsNone(slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLAstroVolumeNode"))

        volumeNode = AstroSampleData.AstroSampleDataLogic().downloadSample("WEIN069")
        slicer.app.applicationLogic().GetSelectionNode().SetActiveVolumeID(volumeNode.GetID())
        slicer.app.processEvents()
        moduleMask = widget.maskNode()
        self.assertIsNotNone(moduleMask)
        self.assertIs(moduleMask, slicer.modules.astrovolume.logic().GetMaskSegmentationForVolume(volumeNode, False))
        self.assertIs(moduleMask.GetNodeReference(referenceRole), volumeNode)
        self.assertEqual(moduleMask.GetName(), "WEIN069_mask")
        self.assertShownIn3D(moduleMask)

        # Edit: the Segment Editor of the Masks section edits the mask with the
        # active cube as source volume
        slicer.app.applicationLogic().GetSelectionNode().SetActiveVolumeID(volumeNode.GetID())
        slicer.util.findChild(widget, "MasksEdit").click()
        slicer.app.processEvents()
        editor = widget.segmentEditor()
        self.assertIsNotNone(editor)
        self.assertIs(editor.segmentationNode(), moduleMask)
        self.assertIs(editor.sourceVolumeNode(), volumeNode)
        widget.setEditing(False)
        self.assertEqual(moduleMask.GetStorageNode().GetClassName(), "vtkMRMLAstroSegmentationStorageNode")

        # a new segmentation given to the Masks section: a mask of the active cube
        slicer.app.applicationLogic().GetSelectionNode().SetActiveVolumeID(volumeNode.GetID())
        maskNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentationNode")
        maskNode.CreateDefaultDisplayNodes()
        widget.setMaskNode(maskNode)
        slicer.app.processEvents()
        self.assertIs(maskNode.GetNodeReference(referenceRole), volumeNode)
        self.assertEqual(maskNode.GetName(), "WEIN069_mask_1")  # unique name
        # names given by the user are kept
        namedNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentationNode", "Galaxy core")
        namedNode.SetReferenceImageGeometryParameterFromVolumeNode(volumeNode)
        self.assertEqual(namedNode.GetName(), "Galaxy core")
        self.assertEqual(maskNode.GetStorageNode().GetClassName(), "vtkMRMLAstroSegmentationStorageNode")

        # Any new segmentation (e.g. Segment Editor) before a source volume is set
        segmentationNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentationNode")
        self.assertIsNone(segmentationNode.GetNodeReference(referenceRole))
        self.assertEqual(segmentationNode.GetStorageNode().GetClassName(), "vtkMRMLAstroSegmentationStorageNode")
        defaultStorageID = segmentationNode.GetStorageNodeID()
        # display node created afterwards: binary labelmap in 2D and 3D, shown in 3D
        segmentationNode.CreateDefaultDisplayNodes()
        self.assertShownIn3D(segmentationNode)

        # ... whose reference volume then is not astronomical: Slicer's default storage
        imageData = vtk.vtkImageData()
        imageData.SetDimensions(4, 4, 4)
        imageData.AllocateScalars(vtk.VTK_SHORT, 1)
        scalarVolume = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLScalarVolumeNode")
        scalarVolume.SetAndObserveImageData(imageData)
        segmentationNode.SetReferenceImageGeometryParameterFromVolumeNode(scalarVolume)
        self.assertIs(segmentationNode.GetNodeReference(referenceRole), scalarVolume)
        self.assertIsNone(segmentationNode.GetStorageNode())
        self.assertIsNone(slicer.mrmlScene.GetNodeByID(defaultStorageID))

        # Contours: never FITS masks
        contoursNode = slicer.mrmlScene.CreateNodeByClass("vtkMRMLSegmentationNode")
        contoursNode.UnRegister(None)
        contoursNode.SetAttribute("AstroContours", "true")
        slicer.mrmlScene.AddNode(contoursNode)
        self.assertIsNone(contoursNode.GetStorageNode())
        self.delayDisplay("Test passed")
