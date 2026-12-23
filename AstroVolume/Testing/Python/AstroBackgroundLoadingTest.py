import gzip
import os
import shutil
import time

import numpy as np
import qt
import slicer
import vtk
from slicer.ScriptedLoadableModule import (
    ScriptedLoadableModule,
    ScriptedLoadableModuleTest,
    ScriptedLoadableModuleWidget,
)

from AstroFITSIOTest import (
    celestialWCS,
    cubeData,
    fitsHeader,
    imageCards,
    radioVelocityWCS,
    voxelArray,
    writeFITS,
    writeTileCompressedFITS,
)


#
# AstroBackgroundLoadingTest: FITS cubes and masks read in a worker thread
# (qSlicerAstroFileLoader) are the same as those loaded directly; they are
# saved in a worker thread without a risk for the existing files
#

class AstroBackgroundLoadingTest(ScriptedLoadableModule):
    def __init__(self, parent):
        ScriptedLoadableModule.__init__(self, parent)
        self.parent.title = "AstroBackgroundLoadingTest"
        self.parent.categories = ["Testing.TestCases"]
        self.parent.dependencies = ["AstroVolume", "AstroFITSIOTest"]
        self.parent.contributors = ["Davide Punzo (Kapteyn Astronomical Institute)"]
        self.parent.helpText = "Loading of FITS files in the background: results, progress, cancel, errors, closed scene."
        self.parent.acknowledgementText = ""


class AstroBackgroundLoadingTestWidget(ScriptedLoadableModuleWidget):
    pass


class AstroBackgroundLoadingTestTest(ScriptedLoadableModuleTest):
    def setUp(self):
        slicer.mrmlScene.Clear(0)
        self.loader = slicer.app.property("SlicerAstroFileLoader")
        self.assertIsNotNone(self.loader)
        self.assertEqual(self.loader.runningJobs(), 0)
        self.directory = os.path.join(slicer.app.temporaryPath, "AstroBackgroundLoadingTest")
        shutil.rmtree(self.directory, ignore_errors=True)
        os.makedirs(self.directory)
        self.finished = []
        self.results = {}
        self.loader.connect("jobFinished(int,QString,QStringList,QString)", self.onFinished)

    def tearDown(self):
        self.loader.disconnect("jobFinished(int,QString,QStringList,QString)", self.onFinished)
        for job in self.loader.jobs():
            self.loader.cancel(job["id"])
        self.loader.waitForLoads(60000)
        slicer.mrmlScene.Clear(0)
        shutil.rmtree(self.directory, ignore_errors=True)

    def onFinished(self, jobId, result, nodeIDs, error):
        self.results[jobId] = result
        self.finished.append((jobId, list(nodeIDs), error))

    def runTest(self):
        for name in sorted(dir(self)):
            if name.startswith("test_"):
                self.setUp()
                try:
                    getattr(self, name)()
                finally:
                    self.tearDown()

    # helpers

    def path(self, name):
        # (the storage nodes have the paths of Qt, with / on Windows too)
        return os.path.join(self.directory, name).replace(os.sep, "/")

    def writeCube(self, name="cube.fits", shape=(12, 20, 24), extension=False):
        writeFITS(self.path(name), cubeData(shape), -32, celestialWCS() + radioVelocityWCS(), extension=extension)
        return self.path(name)

    def writeLargeCube(self, name="large.fits", shape=(192, 512, 512)):
        """200 MB: long enough to act on it while it is read."""
        rng = np.random.default_rng(1)
        plane = rng.normal(size=shape[1:]).astype(np.float32)
        writeFITS(self.path(name), np.broadcast_to(plane, shape), -32, celestialWCS() + radioVelocityWCS())
        return self.path(name)

    def writeSlowCube(self, name="slow.fits.gz", shape=(128, 512, 512), blocks=16):
        """128 MB of noise compressed (blocks compressed once, one after the
        other): reading it takes several reports of the progress (one each
        0.1 s) on any computer, unlike a file that is not compressed."""
        header = fitsHeader(imageCards(np.broadcast_to(np.float32(0), shape), -32, celestialWCS() + radioVelocityWCS()))
        voxels = np.random.default_rng(1).normal(size=(shape[0] // blocks, *shape[1:])).astype(">f4").tobytes()
        block = gzip.compress(voxels, 1)
        with open(self.path(name), "wb") as target:
            target.write(gzip.compress(header))
            for _ in range(blocks):
                target.write(block)
            target.write(gzip.compress(b"\0" * (-len(voxels) * blocks % 2880)))
        return self.path(name)

    def writeMask(self, name="cube_mask.fits", shape=(12, 20, 24)):
        labels = np.zeros(shape, np.int16)
        labels[2:5, 3:8, 4:9] = 1
        labels[7:9, 10:15, 12:20] = 3
        writeFITS(self.path(name), labels, 16, celestialWCS() + radioVelocityWCS())
        return self.path(name)

    def background(self, fileType, path, **properties):
        """Nodes of a file loaded in the background."""
        jobId = self.loader.load(fileType, dict(properties, fileName=path))
        self.assertGreater(jobId, 0)
        self.assertTrue(self.loader.waitForLoads(60000))
        done = [item for item in self.finished if item[0] == jobId]
        self.assertEqual(len(done), 1)
        self.assertEqual(done[0][2], "")
        self.assertEqual(self.results[jobId], "done")
        return [slicer.mrmlScene.GetNodeByID(nodeID) for nodeID in done[0][1]]

    def direct(self, fileType, path, **properties):
        return slicer.util.loadNodeFromFile(path, fileType, properties)

    def attributes(self, node):
        return {name: node.GetAttribute(name) for name in node.GetAttributeNames()}

    def assertSameVolume(self, a, b, msg=None):
        self.assertIsNot(a, b)
        np.testing.assert_array_equal(voxelArray(a), voxelArray(b))
        self.assertEqual(self.attributes(a), self.attributes(b), msg)
        for index, function in ((3, "GetSpacing"), (3, "GetOrigin")):
            self.assertEqual(getattr(a, function)(), getattr(b, function)(), msg)
        self.assertEqual(a.GetImageData().GetScalarRange(), b.GetImageData().GetScalarRange())
        da, db = a.GetDisplayNode(), b.GetDisplayNode()
        self.assertEqual((da.GetWindow(), da.GetLevel(), da.GetAutoWindowLevel()),
                         (db.GetWindow(), db.GetLevel(), db.GetAutoWindowLevel()), msg)
        sa, sb = a.GetStorageNode(), b.GetStorageNode()
        self.assertEqual(sa.GetClassName(), sb.GetClassName())
        self.assertEqual((sa.GetFileName(), sa.GetHDUNumber(), sa.GetSubExtent()),
                         (sb.GetFileName(), sb.GetHDUNumber(), sb.GetSubExtent()))
        self.assertEqual(a.GetModifiedSinceRead(), b.GetModifiedSinceRead(), msg)

    # tests

    def test_SameAsDirect(self):
        """Voxels, attributes, display and storage node: as loaded directly."""
        cube = self.writeCube()
        extension = self.writeCube("extension.fits", extension=True)
        tiles = self.path("tiles.fits.fz")
        writeTileCompressedFITS(tiles, cubeData((12, 20, 24)), celestialWCS() + radioVelocityWCS())
        zipped = self.path("zipped.fits.gz")
        with open(cube, "rb") as source, gzip.open(zipped, "wb") as target:
            shutil.copyfileobj(source, target)
        cases = [(cube, {}), (extension, {}), (tiles, {}), (zipped, {}),
                 (cube, {"subExtent": [2, 11, 3, 12, 1, 8]}), (cube, {"center": True})]
        for path, properties in cases:
            nodes = self.background("AstroVolumeFile", path, **properties)
            self.assertEqual(len(nodes), 1, path)
            direct = self.direct("AstroVolumeFile", path, **properties)
            self.assertSameVolume(nodes[0], direct, f"{path} {properties}")
        self.delayDisplay("Test passed")

    def test_SameMaskAsDirect(self):
        """Segments of a mask attached to its cube: as loaded directly."""
        def describe(segmentationNode):
            segmentation = segmentationNode.GetSegmentation()
            result = []
            for index in range(segmentation.GetNumberOfSegments()):
                segmentId = segmentation.GetNthSegmentID(index)
                segment = segmentation.GetSegment(segmentId)
                voxels = slicer.util.arrayFromSegmentBinaryLabelmap(segmentationNode, segmentId)
                result.append((segment.GetName(), segment.GetColor(), segment.GetLabelValue(), int((voxels > 0).sum())))
            return result, segmentationNode.GetNodeReferenceID("referenceImageGeometryRef")

        cube, mask = self.writeCube(), self.writeMask()
        self.background("AstroVolumeFile", cube)
        background = self.background("SegmentationFile", mask)
        self.assertEqual(len(background), 1)
        first = describe(background[0])
        self.assertEqual([item[3] for item in first[0]], [75, 80])
        slicer.mrmlScene.Clear(0)
        self.direct("AstroVolumeFile", cube)
        self.assertEqual(first, describe(self.direct("SegmentationFile", mask)))
        self.delayDisplay("Test passed")

    def test_Responsive(self):
        """The events are processed while the voxels are read, the progress
        grows; loadVolume still returns the node."""
        path = self.writeSlowCube()
        beats, progress = [], []
        timer = qt.QTimer()
        timer.setInterval(10)
        timer.connect("timeout()", lambda: beats.append((time.monotonic(), self.loader.jobs()[0]["state"] if self.loader.jobs() else "")))
        onProgress = lambda jobId, value: progress.append(value)
        self.loader.connect("progressChanged(int,double)", onProgress)
        timer.start()
        nodes = self.background("AstroVolumeFile", path)
        timer.stop()
        self.loader.disconnect("progressChanged(int,double)", onProgress)
        self.assertEqual(nodes[0].GetImageData().GetDimensions(), (512, 512, 128))
        reading = [moment for moment, state in beats if state == "reading"]
        self.assertGreater(len(reading), 5)
        self.assertGreater(len(progress), 1)
        self.assertEqual(progress, sorted(progress))
        self.assertTrue(0. < progress[-1] <= 1.)
        self.assertEqual(self.loader.jobs(), ())
        volume = slicer.util.loadVolume(self.writeCube())
        self.assertIsNotNone(volume)
        self.assertEqual(self.loader.runningJobs(), 0)
        self.delayDisplay("Test passed")

    def test_Order(self):
        """Files are added in the order they are given, each state is told."""
        cube, mask = self.writeCube(), self.writeMask()
        ids = [self.loader.load("AstroVolumeFile", {"fileName": cube}),
               self.loader.load("SegmentationFile", {"fileName": mask}),
               self.loader.load("AstroVolumeFile", {"fileName": self.writeCube("second.fits")})]
        self.assertEqual([job["id"] for job in self.loader.jobs()], ids)
        self.assertEqual({job["state"] for job in self.loader.jobs()}, {"waiting"})
        self.assertTrue(self.loader.waitForLoads(60000))
        self.assertEqual([item[0] for item in self.finished], ids)
        self.assertEqual([item[2] for item in self.finished], ["", "", ""])
        self.assertEqual(slicer.mrmlScene.GetNumberOfNodesByClass("vtkMRMLAstroVolumeNode"), 2)
        self.delayDisplay("Test passed")

    def test_Cancel(self):
        """The file being read and a waiting one: nothing is added, and it is no
        error."""
        errors = []
        observer = vtk.vtkOutputWindow.GetInstance().AddObserver(
            vtk.vtkCommand.ErrorEvent, lambda *_: errors.append("VTK error"))
        self.addCleanup(vtk.vtkOutputWindow.GetInstance().RemoveObserver, observer)
        large = self.writeLargeCube()
        cube = self.writeCube()
        nodes = slicer.mrmlScene.GetNumberOfNodes()
        reading = self.loader.load("AstroVolumeFile", {"fileName": large})
        waiting = self.loader.load("AstroVolumeFile", {"fileName": cube})
        kept = self.loader.load("AstroVolumeFile", {"fileName": cube})
        end = time.monotonic() + 30.
        while self.loader.jobs()[0]["state"] != "reading" and time.monotonic() < end:
            slicer.app.processEvents()
        self.assertEqual(self.loader.jobs()[0]["state"], "reading")
        self.loader.cancel(waiting)
        self.loader.cancel(reading)
        self.assertEqual(self.loader.jobs()[0]["state"], "cancelling")
        self.assertTrue(self.loader.waitForLoads(60000))
        results = {item[0]: item[1:] for item in self.finished}
        self.assertEqual(results[reading], ([], ""))
        self.assertEqual(results[waiting], ([], ""))
        self.assertEqual([self.results[jobId] for jobId in (reading, waiting, kept)], ["cancelled", "cancelled", "done"])
        self.assertEqual(len(results[kept][0]), 1)
        self.assertEqual(slicer.mrmlScene.GetNumberOfNodesByClass("vtkMRMLAstroVolumeNode"), 1)
        self.assertGreater(slicer.mrmlScene.GetNumberOfNodes(), nodes)
        self.assertEqual(errors, [])
        self.delayDisplay("Test passed")

    def test_ReadIntoNewNode(self):
        """A node made by a script, with a storage node only: the reading makes
        the display node, that has the world coordinates."""
        path = self.writeCube()
        expected = self.direct("AstroVolumeFile", path)
        cube = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLAstroVolumeNode", "cube")
        cube.AddDefaultStorageNode()
        self.assertIsNone(cube.GetDisplayNode())
        cube.GetStorageNode().SetFileName(path)
        self.assertTrue(cube.GetStorageNode().ReadData(cube))
        np.testing.assert_array_equal(voxelArray(cube), voxelArray(expected))
        self.assertEqual(cube.GetAstroVolumeDisplayNode().GetSpace(), expected.GetAstroVolumeDisplayNode().GetSpace())
        # not in a scene: an error
        alone = slicer.vtkMRMLAstroVolumeNode()
        storage = slicer.vtkMRMLAstroVolumeStorageNode()
        storage.SetFileName(path)
        self.assertFalse(storage.ReadData(alone))
        self.delayDisplay("Test passed")

    def test_Errors(self):
        """Truncated and missing files: an error, nothing in the scene; the
        next file is loaded. The same for a direct loading."""
        cube = self.writeCube()
        truncated = self.path("truncated.fits")
        with open(cube, "rb") as source:
            content = source.read()
        with open(truncated, "wb") as target:
            target.write(content[:len(content) // 2880 * 2880 // 2])
        bad = self.loader.load("AstroVolumeFile", {"fileName": truncated})
        missing = self.loader.load("AstroVolumeFile", {"fileName": self.path("missing.fits")})
        good = self.loader.load("AstroVolumeFile", {"fileName": cube})
        self.assertTrue(self.loader.waitForLoads(60000))
        results = {item[0]: item[1:] for item in self.finished}
        for jobId in (bad, missing):
            self.assertEqual(results[jobId][0], [])
            self.assertNotEqual(results[jobId][1], "")
            self.assertEqual(self.results[jobId], "failed")
        self.assertEqual(results[bad][1], "truncated.fits could not be loaded: the file is not complete or it is damaged.")
        self.assertEqual(len(results[good][0]), 1)
        self.assertEqual(slicer.mrmlScene.GetNumberOfNodesByClass("vtkMRMLAstroVolumeNode"), 1)
        # failed files stay listed until dismissed
        self.assertEqual([(job["id"], job["state"]) for job in self.loader.jobs()], [(bad, "failed"), (missing, "failed")])
        self.loader.cancel(bad)
        self.loader.cancel(missing)
        self.assertEqual(len(self.loader.jobs()), 0)
        with self.assertRaises(RuntimeError):
            self.direct("AstroVolumeFile", truncated)
        self.assertEqual(slicer.mrmlScene.GetNumberOfNodesByClass("vtkMRMLAstroVolumeNode"), 1)
        self.delayDisplay("Test passed")

    def test_CloseScene(self):
        """The scene is closed while a file is read: it is not added to the
        next scene."""
        path = self.writeLargeCube()
        self.loader.load("AstroVolumeFile", {"fileName": path})
        self.loader.load("AstroVolumeFile", {"fileName": self.writeCube()})
        end = time.monotonic() + 30.
        while self.loader.jobs()[0]["state"] != "reading" and time.monotonic() < end:
            slicer.app.processEvents()
        slicer.mrmlScene.Clear(0)
        # (it does not wait for the worker thread)
        self.assertEqual([job["state"] for job in self.loader.jobs()], ["cancelling"])
        self.assertTrue(self.loader.waitForLoads(60000))
        self.assertEqual(len(self.loader.jobs()), 0)
        self.assertEqual([item[1:] for item in self.finished], [([], "")] * 2)
        self.assertEqual(set(self.results.values()), {"cancelled"})
        for _ in range(20):
            slicer.app.processEvents()
            time.sleep(0.02)
        self.assertEqual(slicer.mrmlScene.GetNumberOfNodesByClass("vtkMRMLAstroVolumeNode"), 0)
        self.delayDisplay("Test passed")

    def test_AccentedPath(self):
        """A path that is not ASCII."""
        path = self.path("cub\u00e9 \u6e2c.fits")
        shutil.copy(self.writeCube(), path)
        nodes = self.background("AstroVolumeFile", path)
        self.assertSameVolume(nodes[0], self.direct("AstroVolumeFile", path))
        self.delayDisplay("Test passed")

    def test_ShownVolume(self):
        """Files opened by the user: the first data are made active and shown,
        the next ones are only added; the data chosen meanwhile stay. A script
        shows them as it likes."""
        selection = slicer.app.applicationLogic().GetSelectionNode()
        compositeNode = slicer.app.applicationLogic().GetSliceLogicByLayoutName("Red").GetSliceCompositeNode()

        def shown():
            names = []
            for nodeID in (selection.GetActiveVolumeID(), compositeNode.GetBackgroundVolumeID()):
                node = slicer.mrmlScene.GetNodeByID(nodeID) if nodeID else None
                names.append(node.GetName() if node else None)
            self.assertEqual(names[0], names[1])
            return names[0]

        paths = [self.writeCube(name) for name in ("first.fits", "second.fits", "third.fits")]
        host = slicer.app.property("SlicerAstroPageHost")
        enabled = self.loader.isEnabled()
        self.loader.setEnabled(True)
        try:
            host.openFiles(paths)
            self.assertEqual(len(self.loader.jobs()), 3)
            self.assertTrue(self.loader.waitForLoads(60000))
            self.assertEqual(slicer.mrmlScene.GetNumberOfNodesByClass("vtkMRMLAstroVolumeNode"), 3)
            self.assertEqual(shown(), "first")
            # opened one after the other: the last one
            for name in ("fourth.fits", "fifth.fits"):
                host.openFiles([self.writeCube(name)])
            self.assertTrue(self.loader.waitForLoads(60000))
            self.assertEqual(shown(), "fifth")
            # other data chosen meanwhile
            host.openFiles([self.writeCube("sixth.fits")])
            selection.SetActiveVolumeID(slicer.util.getNode("second").GetID())
            slicer.app.applicationLogic().PropagateVolumeSelection()
            self.assertTrue(self.loader.waitForLoads(60000))
            self.assertIsNotNone(slicer.util.getNode("sixth"))
            self.assertEqual(shown(), "second")
        finally:
            self.loader.setEnabled(enabled)
        # by a script
        self.background("AstroVolumeFile", self.writeCube("seventh.fits"))
        self.assertEqual(shown(), "second")
        self.background("AstroVolumeFile", self.writeCube("eighth.fits"), show=True)
        self.assertEqual(shown(), "eighth")
        slicer.util.loadVolume(self.writeCube("ninth.fits"), {"show": False})
        self.assertEqual(shown(), "eighth")
        slicer.util.loadVolume(self.writeCube("tenth.fits"))
        self.assertEqual(shown(), "tenth")
        self.delayDisplay("Test passed")

    def test_CompressedExtensions(self):
        """A compressed file with several extensions: each of them as in the file
        that is not compressed, its header read without decompressing all the
        data in the user interface."""
        shape = (96, 512, 512)
        rng = np.random.default_rng(2)
        plane = rng.normal(size=shape[1:]).astype(np.float32)
        plain = self.path("extensions.fits")
        with open(plain, "wb") as target:
            for index, values in enumerate((np.broadcast_to(plane, shape), cubeData((12, 20, 24)))):
                name = self.path(f"part{index}.fits")
                writeFITS(name, values, -32, celestialWCS() + radioVelocityWCS(), extension=True)
                with open(name, "rb") as source:
                    content = source.read()
                # (the empty primary HDU of the first one only)
                target.write(content if index == 0 else content[content.index(b"XTENSION="):])
        zipped = self.path("extensions.fits.gz")
        with open(plain, "rb") as source, gzip.open(zipped, "wb", compresslevel=1) as target:
            shutil.copyfileobj(source, target)

        # the panel of the extensions: the first one at once, the others when they are found
        widget = slicer.qSlicerAstroSubCubeWidget()
        extension = slicer.util.findChild(widget, "SubCubeExtension")
        searching = slicer.util.findChild(widget, "SubCubeSearching")
        self.assertTrue(widget.setFile(zipped))
        self.assertEqual((extension.count, widget.hduNumber(), widget.isWhole()), (1, 2, True))
        self.assertFalse(searching.isHidden())
        widget.setSubExtent(1, 3, 0, 2, 1, 3)
        end = time.monotonic() + 60.
        while extension.count < 2 and time.monotonic() < end:
            slicer.app.processEvents()
        self.assertEqual((extension.count, widget.hduNumber(), widget.defaultHDUNumber()), (2, 2, 2))
        self.assertTrue(searching.isHidden())
        # (the part chosen meanwhile is kept)
        self.assertEqual(list(widget.subExtent()), [1, 3, 0, 2, 1, 3])
        extension.setCurrentIndex(1)
        self.assertEqual((widget.hduNumber(), list(widget.subExtent())), (3, [0, 23, 0, 19, 0, 11]))
        widget.deleteLater()

        # (a new file: nothing is known about it)
        again = self.path("again.fits.gz")
        shutil.copy(zipped, again)
        for path, hdu in ((zipped, 3), (again, 3), (again, 2), (again, 0)):
            node = self.background("AstroVolumeFile", path, hdu=hdu)[0]
            expected = self.direct("AstroVolumeFile", plain, hdu=hdu)
            np.testing.assert_array_equal(voxelArray(node), voxelArray(expected))
            attributes, expectedAttributes = self.attributes(node), self.attributes(expected)
            # (the noise: a sum of many voxels in parallel, the last digits vary)
            noise = [float(values.pop("SlicerAstro.DisplayThreshold")) for values in (attributes, expectedAttributes)]
            self.assertAlmostEqual(noise[0], noise[1], delta=1e-9 * noise[1])
            self.assertEqual(attributes, expectedAttributes)
            self.assertEqual("HDU" in node.GetName(), "HDU" in expected.GetName())
            slicer.mrmlScene.Clear(0)
        # cancelled while the second extension is searched
        third = self.path("third.fits.gz")
        shutil.copy(zipped, third)
        jobId = self.loader.load("AstroVolumeFile", {"fileName": third, "hdu": 3})
        while self.loader.jobs()[0]["state"] == "waiting":
            slicer.app.processEvents()
        self.loader.cancel(jobId)
        self.assertTrue(self.loader.waitForLoads(60000))
        self.assertEqual(self.results[jobId], "cancelled")
        # an extension that is not there
        jobId = self.loader.load("AstroVolumeFile", {"fileName": third, "hdu": 7})
        self.assertTrue(self.loader.waitForLoads(60000))
        self.assertEqual(self.results[jobId], "failed")
        self.loader.cancel(jobId)
        self.delayDisplay("Test passed")

    def test_StatusBar(self):
        """The progress, Cancel and the error in the status bar of 3D Slicer
        (without the Workbench)."""
        cube = self.writeLargeCube()
        truncated = self.path("truncated.fits")
        with open(cube, "rb") as source, open(truncated, "wb") as target:
            target.write(source.read(2880 * 40))
        failing = self.loader.load("AstroVolumeFile", {"fileName": truncated})
        reading = self.loader.load("AstroVolumeFile", {"fileName": cube})
        waiting = self.loader.load("AstroVolumeFile", {"fileName": cube})
        bar = slicer.util.findChild(slicer.util.mainWindow().statusBar(), "SlicerAstroFileLoaderBar")
        text, error, cancel, close = (slicer.util.findChild(bar, "FileLoader" + name)
                                      for name in ("Text", "Error", "CancelButton", "CloseButton"))
        self.assertFalse(bar.isHidden())
        self.assertIn("truncated.fits", text.text)
        self.assertIn("(2 waiting)", text.text)
        end = time.monotonic() + 60.
        while self.loader.jobs()[1]["state"] != "reading" and time.monotonic() < end:
            slicer.app.processEvents()
        self.assertIn("truncated.fits could not be loaded: the file is not complete or it is damaged.", error.toolTip)
        self.assertIn("large.fits", text.text)
        cancel.click()
        self.assertIn("Cancelling", text.text)
        self.assertFalse(cancel.enabled)
        self.loader.cancel(waiting)
        self.assertTrue(self.loader.waitForLoads(60000))
        self.assertEqual(self.results, {failing: "failed", reading: "cancelled", waiting: "cancelled"})
        self.assertTrue(text.parentWidget().isHidden())
        self.assertFalse(error.parentWidget().isHidden())
        close.click()
        self.assertEqual(self.loader.jobs(), ())
        self.assertTrue(bar.isHidden())
        self.delayDisplay("Test passed")

    # saving

    def loadCubeAndMask(self):
        cube = self.direct("AstroVolumeFile", self.writeCube())
        return cube, self.direct("SegmentationFile", self.writeMask())

    def save(self, node, path):
        jobId = self.loader.save(node, path)
        self.assertGreater(jobId, 0, self.loader.saveError())
        self.assertTrue(self.loader.jobs()[-1]["save"])
        return jobId

    def result(self, jobId):
        self.assertTrue(self.loader.waitForLoads(60000))
        return [item[1:] for item in self.finished if item[0] == jobId][0]

    def files(self):
        return sorted(os.listdir(self.directory))

    def content(self, name):
        with open(self.path(name), "rb") as source:
            return source.read()

    def test_SaveSameAsDirect(self):
        """The files saved in the background: those of a direct saving."""
        for node, name in zip(self.loadCubeAndMask(), ("saved_cube.fits", "saved_mask.fits")):
            self.assertEqual(self.result(self.save(node, self.path(name))), ([node.GetID()], ""))
            self.assertEqual(node.GetStorageNode().GetFileName(), self.path(name))
            self.assertFalse(node.GetModifiedSinceRead())
            self.assertTrue(slicer.util.saveNode(node, self.path("direct_" + name)))
            self.assertEqual(self.content(name), self.content("direct_" + name))
            zipped = name + ".gz"
            self.assertEqual(self.result(self.save(node, self.path(zipped)))[1], "")
            self.assertEqual(gzip.decompress(self.content(zipped)), self.content(name))
        self.assertEqual([name for name in self.files() if "saving" in name], [])
        self.delayDisplay("Test passed")

    def test_EditMaskWhileSaved(self):
        """The file has the mask of the moment of the saving; the mask edited
        meanwhile is still modified."""
        _, mask = self.loadCubeAndMask()
        before = self.path("before.fits")
        self.assertTrue(slicer.util.saveNode(mask, before))
        jobId = self.save(mask, self.path("saved.fits"))
        segmentation = mask.GetSegmentation()
        segmentId = segmentation.GetNthSegmentID(0)
        labels = slicer.util.arrayFromSegmentBinaryLabelmap(mask, segmentId)
        labels[:3] = 0
        slicer.util.updateSegmentBinaryLabelmapFromArray(labels, mask, segmentId)
        segmentation.GetSegment(segmentId).SetName("edited")
        self.assertEqual(self.result(jobId)[1], "")
        self.assertEqual(self.content("saved.fits"), self.content("before.fits"))
        self.assertTrue(mask.GetModifiedSinceRead())
        self.delayDisplay("Test passed")

    def test_FailedSave(self):
        """A saving that fails, is cancelled or whose data change leaves the
        existing file as it was, and the node with its own file."""
        path = self.writeLargeCube()
        cube = self.direct("AstroVolumeFile", path)
        existing = self.path("existing.fits")
        with open(existing, "wb") as target:
            target.write(b"precious")
        node = lambda: (cube.GetStorageNode().GetFileName(), self.content("existing.fits"))
        unchanged = (path, b"precious")
        # cancelled
        jobId = self.save(cube, existing)
        end = time.monotonic() + 30.
        while self.loader.jobs()[0]["state"] != "writing" and time.monotonic() < end:
            slicer.app.processEvents()
        self.loader.cancel(jobId)
        self.assertEqual(self.result(jobId), ([], ""))
        self.assertEqual(node(), unchanged)
        # changed by a script meanwhile
        jobId = self.save(cube, existing)
        cube.GetImageData().GetPointData().GetScalars().Modified()
        self.assertIn("changed while", self.result(jobId)[1])
        self.assertEqual(self.loader.jobs()[0]["state"], "failed")
        self.loader.cancel(jobId)
        self.assertEqual(node(), unchanged)
        # no such directory
        jobId = self.save(cube, os.path.join(self.directory, "missing", "cube.fits"))
        self.assertIn("cannot be created", self.result(jobId)[1])
        self.loader.cancel(jobId)
        # a folder, or a pipe (as a device, e.g. /dev/null, not to be replaced
        # by a file): not touched
        folder = os.path.join(self.directory, "folder.fits")
        os.mkdir(folder)
        others = [folder]
        if hasattr(os, "mkfifo"):
            others.append(os.path.join(self.directory, "pipe.fits"))
            os.mkfifo(others[1])
        for other in others:
            mode = os.stat(other).st_mode
            jobId = self.save(cube, other)
            self.assertIn("not the name of a file", self.result(jobId)[1])
            self.loader.cancel(jobId)
            self.assertEqual(os.stat(other).st_mode, mode)
        self.assertEqual(node(), unchanged)
        self.assertEqual([name for name in self.files() if "saving" in name], [])
        # the disk is full (here: a limit to the size of the files), also for a
        # direct saving
        try:
            import resource
            import signal
        except ImportError:
            resource = None  # Windows
        if resource is not None:
            handler = signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
            limits = resource.getrlimit(resource.RLIMIT_FSIZE)
            resource.setrlimit(resource.RLIMIT_FSIZE, (20 << 20, limits[1]))
            try:
                jobId = self.save(cube, existing)
                self.assertIn("could not be completed", self.result(jobId)[1])
                self.loader.cancel(jobId)
                storageNode = cube.GetStorageNode()
                storageNode.SetFileName(existing)
                self.assertEqual(storageNode.WriteData(cube), 0)
                storageNode.SetFileName(path)
            finally:
                resource.setrlimit(resource.RLIMIT_FSIZE, limits)
                signal.signal(signal.SIGXFSZ, handler)
            self.assertEqual(node(), unchanged)
            self.assertEqual([name for name in self.files() if "saving" in name], [])
        # then it works
        jobId = self.save(cube, existing)
        self.assertEqual(self.result(jobId)[1], "")
        self.assertEqual(self.content("existing.fits")[:6], b"SIMPLE")
        self.assertEqual(cube.GetStorageNode().GetFileName(), existing)
        self.delayDisplay("Test passed")

    def test_SaveDialogWaits(self):
        """What saves with the storage nodes (the Save data dialog of 3D
        Slicer, scenes) gets the result when the file is written, and the
        window is alive meanwhile: it shows the progress, and Cancel leaves
        the existing file as it was."""
        cube = self.direct("AstroVolumeFile", self.writeSlowCube(shape=(96, 512, 512), blocks=12))
        original = cube.GetStorageNode().GetFileName()
        dialogs, beats = [], []
        cancel = [False]

        def beat():
            beats.append(time.monotonic())
            # (the dialog is there from the start of the writing, and shown after
            # half a second: a fast computer may have written the file by then)
            for dialog in slicer.util.mainWindow().findChildren("QProgressDialog"):
                if dialog.labelText.startswith("Saving"):
                    dialogs.append(dialog.labelText)
                    if cancel[0]:
                        cancel[0] = False
                        # (the button: cancel() of the dialog only hides it)
                        dialog.findChildren("QPushButton")[0].click()
        timer = qt.QTimer()
        timer.setInterval(10)
        timer.connect("timeout()", beat)
        timer.start()
        enabled = self.loader.isEnabled()
        try:
            # a script, or not in the background: written at once
            self.loader.setEnabled(False)
            self.assertTrue(slicer.util.saveNode(cube, self.path("direct.fits.gz")))
            self.assertEqual(beats, [])
            # in the application
            self.loader.setEnabled(True)
            self.assertTrue(slicer.util.saveNode(cube, self.path("saved.fits.gz")))
            self.assertEqual(cube.GetStorageNode().GetFileName(), self.path("saved.fits.gz"))
            self.assertFalse(cube.GetModifiedSinceRead())
            self.assertEqual(gzip.decompress(self.content("saved.fits.gz")),
                             gzip.decompress(self.content("direct.fits.gz")))
            self.assertGreater(len(beats), 5)
            self.assertIn("Saving saved.fits.gz...", dialogs)
            # cancelled (3D Slicer tries all the writers of the type of the
            # node until one succeeds: there is only the one of the cubes)
            self.assertEqual(slicer.app.coreIOManager().fileWriterFileType(cube), "AstroVolumeFile")
            before = self.content("saved.fits.gz")
            cancel[0] = True
            self.assertFalse(slicer.util.saveNode(cube, self.path("saved.fits.gz")))
            self.assertFalse(cancel[0])
            self.assertIn("was cancelled", cube.GetStorageNode().GetUserMessages().GetAllMessagesAsString())
            self.assertEqual(self.content("saved.fits.gz"), before)
            # it fails (the name of a folder; 3D Slicer creates the missing
            # folders): the reason is in the messages the dialog shows
            os.mkdir(self.path("folder.fits"))
            self.assertFalse(slicer.util.saveNode(cube, self.path("folder.fits")))
            self.assertIn("could not be saved", cube.GetStorageNode().GetUserMessages().GetAllMessagesAsString())
        finally:
            timer.stop()
            self.loader.setEnabled(enabled)
        self.assertEqual([name for name in self.files() if "saving" in name], [])
        self.assertTrue(os.path.isfile(original))
        self.delayDisplay("Test passed")

    def test_CloseSceneWhileSaved(self):
        """The scene is closed while a file is saved: the file is complete.
        The same file loaded at once: after the saving."""
        path = self.writeLargeCube()
        cube = self.direct("AstroVolumeFile", path)
        voxels = np.array(voxelArray(cube)[::16])
        jobId = self.save(cube, self.path("saved.fits"))
        loading = self.loader.load("AstroVolumeFile", {"fileName": path})
        cube = None
        slicer.mrmlScene.Clear(0)
        # (the loading belongs to the scene closed)
        self.assertEqual([job["id"] for job in self.loader.jobs()], [jobId])
        self.assertIn((loading, [], ""), self.finished)
        again = self.loader.load("AstroVolumeFile", {"fileName": self.path("saved.fits")})
        nodeIDs, error = self.result(again)
        self.assertEqual(error, "")
        self.assertEqual([item[1:] for item in self.finished if item[0] == jobId], [([], "")])
        np.testing.assert_array_equal(voxelArray(slicer.mrmlScene.GetNodeByID(nodeIDs[0]))[::16], voxels)
        self.delayDisplay("Test passed")

    def test_ExportMask(self):
        """Save as FITS mask of the masks section, in the background."""
        cube, mask = self.loadCubeAndMask()
        section = slicer.qSlicerAstroMasksSection()
        section.setVolumeNode(cube)
        slicer.app.processEvents()
        enabled = self.loader.isEnabled()
        self.loader.setEnabled(True)
        try:
            self.assertTrue(section.saveMask(self.path("exported")), section.status())
            self.assertIn("Saving", section.status())
            self.assertEqual([job["name"] for job in self.loader.jobs()], ["exported.fits"])
            self.assertTrue(self.loader.waitForLoads(60000))
            self.assertIn("Saved", section.status())
            self.assertIn("exported.fits", self.files())
            # an error is told in the section
            self.assertTrue(section.saveMask(os.path.join(self.directory, "missing", "mask.fits")))
            self.assertTrue(self.loader.waitForLoads(60000))
            self.assertIn("could not be saved", section.status())
            self.assertEqual(mask.GetStorageNode().GetFileName(), self.path("exported.fits"))
            # the mask is removed meanwhile: its file is written, and the section says so
            self.assertTrue(section.saveMask(self.path("removed.fits")))
            slicer.mrmlScene.RemoveNode(mask)
            self.assertTrue(self.loader.waitForLoads(60000))
            self.assertIn("Saved", section.status())
            self.assertIn("removed.fits", self.files())
        finally:
            self.loader.setEnabled(enabled)
            section.deleteLater()
        self.delayDisplay("Test passed")
