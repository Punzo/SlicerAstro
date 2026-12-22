import math

import numpy as np
import qt
import vtk

import slicer
from slicer.ScriptedLoadableModule import (
    ScriptedLoadableModule,
    ScriptedLoadableModuleLogic,
    ScriptedLoadableModuleTest,
    ScriptedLoadableModuleWidget,
)


class AstroCloudLassoTest(ScriptedLoadableModule):
    def __init__(self, parent):
        ScriptedLoadableModule.__init__(self, parent)
        self.parent.title = "Astro Cloud Lasso Test"
        self.parent.categories = ["Testing.TestCases"]
        self.parent.dependencies = ["AstroVolume"]
        self.parent.contributors = ["Davide Punzo (Kapteyn Astronomical Institute)"]
        self.parent.helpText = """
Test of the Cloud Lasso segment editor effect: lassos drawn (simulated mouse
events) in a slice view and in the 3D view fill the voxels in the threshold
range, the automatic threshold updating applies the lasso again, erasing
removes the voxels inside the lasso.
"""
        self.parent.hidden = True


class AstroCloudLassoTestWidget(ScriptedLoadableModuleWidget):
    pass


class AstroCloudLassoTestLogic(ScriptedLoadableModuleLogic):
    pass


class AstroCloudLassoTestTest(ScriptedLoadableModuleTest):
    def setUp(self):
        slicer.mrmlScene.Clear(0)

    def runTest(self):
        self.setUp()
        self.test_CloudLasso()
        self.setUp()
        self.test_KeyboardShortcuts()
        self.setUp()
        self.test_UpdateWithOtherSegments()

    def drawLasso(self, view, center, radius, steps=24, beforeRelease=None):
        """Left-drag along a circle in a view (display coordinates);
        beforeRelease: called while the lasso is drawn (button down)."""
        interactor = view.interactor()
        points = [(int(center[0] + radius * math.cos(2 * math.pi * i / steps)),
                   int(center[1] + radius * math.sin(2 * math.pi * i / steps))) for i in range(steps + 1)]
        interactor.SetEventInformation(points[0][0], points[0][1], 0, 0, chr(0), 0, None)
        interactor.MouseMoveEvent()
        interactor.LeftButtonPressEvent()
        for x, y in points[1:]:
            interactor.SetEventInformation(x, y, 0, 0, chr(0), 0, None)
            interactor.MouseMoveEvent()
        if beforeRelease:
            beforeRelease()
        interactor.LeftButtonReleaseEvent()
        slicer.app.processEvents()

    def segmentVoxels(self, segmentationNode, segmentID, volumeNode):
        return slicer.util.arrayFromSegmentBinaryLabelmap(segmentationNode, segmentID, volumeNode)

    def volumeVoxels(self, volumeNode):
        from vtk.util.numpy_support import vtk_to_numpy

        dims = volumeNode.GetImageData().GetDimensions()
        return vtk_to_numpy(volumeNode.GetImageData().GetPointData().GetScalars()).reshape(dims[2], dims[1], dims[0])

    def test_CloudLasso(self):
        import AstroSampleData

        volumeNode = AstroSampleData.AstroSampleDataLogic().downloadSample("WEIN069")
        self.assertIsNotNone(volumeNode)
        layoutManager = slicer.app.layoutManager()
        layoutManager.setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutFourUpView)
        slicer.app.processEvents()
        data = self.volumeVoxels(volumeNode)

        segmentationNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentationNode")
        segmentationNode.CreateDefaultDisplayNodes()
        segmentationNode.SetReferenceImageGeometryParameterFromVolumeNode(volumeNode)
        segmentID = segmentationNode.GetSegmentation().AddEmptySegment("", "Galaxy")

        editorWidget = slicer.qMRMLSegmentEditorWidget()
        editorWidget.setMRMLScene(slicer.mrmlScene)
        editorNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentEditorNode")
        editorWidget.setMRMLSegmentEditorNode(editorNode)
        editorWidget.setSegmentationNode(segmentationNode)
        editorWidget.setSourceVolumeNode(volumeNode)
        editorWidget.setCurrentSegmentID(segmentID)
        editorWidget.setupViewObservations()
        editorWidget.setActiveEffectByName("AstroCloudLasso")
        effect = editorWidget.activeEffect()
        self.assertIsNotNone(effect)
        self.assertEqual(effect.parameter("Operation"), "FillInside")
        # no slice cut options

        texts = {"Slice cut:", "Unlimited", "Positive", "Negative", "Symmetric"}
        frame = effect.optionsFrame()
        for widget in frame.findChildren(qt.QRadioButton) + frame.findChildren(qt.QLabel):
            if widget.text in texts:
                self.assertFalse(widget.visible, widget.text)
        for spinBox in frame.findChildren("qMRMLSpinBox"):
            if spinBox.quantity == "length":
                self.assertFalse(spinBox.visible, "slice cut depth")
        self.assertEqual(effect.parameter("SliceCutMode"), "Symmetric")
        labels = [label.text for label in frame.findChildren(qt.QLabel)]
        self.assertIn("Apply to all visible segments:", labels)
        self.assertNotIn("Apply to visible segments:", labels)

        # editable intensity range (Masking): from 3 times the noise to the maximum
        noise3 = 3.0 * float(volumeNode.GetAttribute("SlicerAstro.DisplayThreshold"))
        self.assertTrue(editorNode.GetSourceVolumeIntensityMask())
        self.assertAlmostEqual(editorNode.GetSourceVolumeIntensityMaskRange()[0], noise3, places=6)
        self.assertAlmostEqual(editorNode.GetSourceVolumeIntensityMaskRange()[1],
                               float(volumeNode.GetAttribute("SlicerAstro.DATAMAX")), places=6)
        # decimals and unit of the data in the Masking range widget
        rangeWidget = slicer.util.findChild(editorWidget, "SourceVolumeIntensityMaskRangeWidget")
        self.assertGreaterEqual(rangeWidget.decimals, 4)
        self.assertIn(volumeNode.GetAttribute("SlicerAstro.BUNIT"), rangeWidget.suffix)

        # Lasso in the red slice view: only voxels in the threshold range
        redView = layoutManager.sliceWidget("Red").sliceView()
        redRenderer = redView.renderWindow().GetRenderers().GetFirstRenderer()
        reslice = layoutManager.sliceWidget("Red").sliceLogic().GetBackgroundLayer().GetReslice()

        def previews():
            actors = redRenderer.GetActors2D()
            return [actors.GetItemAsObject(index) for index in range(actors.GetNumberOfItems())
                    if isinstance(actors.GetItemAsObject(index).GetMapper(), vtk.vtkImageMapper)]

        def checkPreview():
            # while drawing: the emission the lasso selects (the voxels of
            # the slice in the intensity range), in the colour of the segment
            from vtk.util.numpy_support import vtk_to_numpy

            # (the segments are shown with image mappers too)
            shown = [actor for actor in previews() if actor.GetVisibility() and
                     actor.GetMapper().GetInput().GetNumberOfScalarComponents() == 4 and
                     165 in vtk_to_numpy(actor.GetMapper().GetInput().GetPointData().GetScalars()).reshape(-1, 4)[:, 3]]
            self.assertEqual(len(shown), 1)
            previewActors.append(shown[0])
            image = shown[0].GetMapper().GetInput()
            rgba = vtk_to_numpy(image.GetPointData().GetScalars()).reshape(-1, 4)
            chosen = rgba[:, 3] > 0
            self.assertGreater(np.count_nonzero(chosen), 0)
            values = vtk_to_numpy(reslice.GetOutput().GetPointData().GetScalars())
            self.assertGreaterEqual(float(values[chosen].min()), noise3 - 1e-6)
            color = segmentationNode.GetSegmentation().GetSegment(segmentID).GetColor()
            inner = rgba[rgba[:, 3] == 165]
            self.assertGreater(len(inner), 0)
            self.assertAlmostEqual(inner[0, 0] / 255.0, color[0], delta=0.01)

        previewActors = []
        self.drawLasso(redView, (redView.width // 2, redView.height // 2), min(redView.width, redView.height) // 3,
                       beforeRelease=checkPreview)
        slicer.app.processEvents()
        # the lasso applied: no preview
        self.assertEqual(len(previewActors), 1)
        self.assertFalse(previewActors[0].GetVisibility())
        voxels = self.segmentVoxels(segmentationNode, segmentID, volumeNode)
        selected = voxels != 0
        self.assertGreater(np.count_nonzero(selected), 0)
        self.assertGreaterEqual(float(np.nanmin(data[selected])), noise3 - 1e-6)
        countSlice = np.count_nonzero(selected)
        # in a slice view: only the current slice (red: XY plane, one channel)
        self.assertEqual(len(np.unique(np.nonzero(selected)[0])), 1)

        # Automatic threshold updating: the last lasso with a higher minimum
        effect.setParameter("AutomaticThresholdUpdating", "1")
        checkBox = [box for box in effect.optionsFrame().findChildren(qt.QCheckBox)
                    if box.text == "Update the last lasso with the intensity range"]
        self.assertEqual(len(checkBox), 1)
        self.assertTrue(checkBox[0].checked)
        higherMinimum = noise3 * 2.0
        editorNode.SetSourceVolumeIntensityMaskRange(higherMinimum, editorNode.GetSourceVolumeIntensityMaskRange()[1])
        slicer.app.processEvents()
        voxels = self.segmentVoxels(segmentationNode, segmentID, volumeNode)
        selected = voxels != 0
        self.assertGreater(np.count_nonzero(selected), 0)
        self.assertLess(np.count_nonzero(selected), countSlice)
        self.assertGreaterEqual(float(np.nanmin(data[selected])), higherMinimum - 1e-6)
        countHigher = np.count_nonzero(selected)
        editorNode.SetSourceVolumeIntensityMaskRange(noise3, editorNode.GetSourceVolumeIntensityMaskRange()[1])
        slicer.app.processEvents()
        self.assertEqual(np.count_nonzero(self.segmentVoxels(segmentationNode, segmentID, volumeNode)), countSlice)
        editorNode.SetSourceVolumeIntensityMaskRange(higherMinimum, editorNode.GetSourceVolumeIntensityMaskRange()[1])
        slicer.app.processEvents()
        self.assertEqual(np.count_nonzero(self.segmentVoxels(segmentationNode, segmentID, volumeNode)), countHigher)
        effect.setParameter("AutomaticThresholdUpdating", "0")

        # Lasso in the 3D view (through the whole cube)
        # the 3D widget shown in the layout (not a hidden one of a previous
        # layout), rendered before the lasso (late under load)
        threeDWidget = [layoutManager.threeDWidget(index) for index in range(layoutManager.threeDViewCount)
                        if layoutManager.threeDWidget(index).isVisible()][0]
        threeDView = threeDWidget.threeDView()
        threeDWidget.threeDController().resetFocalPoint()
        slicer.app.processEvents()
        threeDView.forceRender()
        slicer.app.processEvents()
        before = np.count_nonzero(self.segmentVoxels(segmentationNode, segmentID, volumeNode))
        self.drawLasso(threeDView, (threeDView.width // 2, threeDView.height // 2),
                       min(threeDView.width, threeDView.height) // 3)
        after = np.count_nonzero(self.segmentVoxels(segmentationNode, segmentID, volumeNode))
        self.assertGreater(after, before)

        # Erase: all the voxels inside the lasso
        effect.setParameter("Operation", "EraseInside")
        self.drawLasso(redView, (redView.width // 2, redView.height // 2), min(redView.width, redView.height) // 3)
        erased = np.count_nonzero(self.segmentVoxels(segmentationNode, segmentID, volumeNode))
        self.assertLess(erased, after)
        # the intensity mask is restored after erasing
        self.assertTrue(editorNode.GetSourceVolumeIntensityMask())

        print(f"Cloud Lasso voxels: slice lasso {countSlice}, higher threshold {np.count_nonzero(selected)}, "
              f"3D lasso {before} -> {after}, after erasing {erased}")
        # deactivated: the editable intensity range is enabled as before the effect
        editorWidget.setActiveEffect(None)
        self.assertFalse(editorNode.GetSourceVolumeIntensityMask())
        self.delayDisplay("Test passed")

    def test_UpdateWithOtherSegments(self):
        """A lasso in the 3D view on a mask with other segments (a SoFiA
        mask: one shared labelmap), then the automatic threshold updating:
        the last lasso is applied again on the segmentation as it was before
        it, so a higher minimum selects fewer voxels, the other segments are
        as with the lasso drawn with that range, and the first range gives
        back the first result."""
        import AstroSampleData

        volumeNode = AstroSampleData.AstroSampleDataLogic().downloadSample("WEIN069")
        AstroSampleData.AstroSampleDataLogic().downloadSample("WEIN069_MASK")
        segmentationNode = slicer.modules.astrovolume.logic().GetMaskSegmentationForVolume(volumeNode, False)
        self.assertIsNotNone(segmentationNode)
        segmentation = segmentationNode.GetSegmentation()
        sofiaIDs = [segmentation.GetNthSegmentID(index) for index in range(segmentation.GetNumberOfSegments())]
        self.assertGreater(len(sofiaIDs), 0)
        layoutManager = slicer.app.layoutManager()
        layoutManager.setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutFourUpView)
        slicer.app.processEvents()
        segmentID = segmentation.AddEmptySegment("", "Lasso")

        def counts():
            return {ID: int(np.count_nonzero(self.segmentVoxels(segmentationNode, ID, volumeNode)))
                    for ID in sofiaIDs + [segmentID]}

        editorWidget = slicer.qMRMLSegmentEditorWidget()
        editorWidget.setMRMLScene(slicer.mrmlScene)
        editorNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentEditorNode")
        editorWidget.setMRMLSegmentEditorNode(editorNode)
        editorWidget.setSegmentationNode(segmentationNode)
        editorWidget.setSourceVolumeNode(volumeNode)
        editorWidget.setCurrentSegmentID(segmentID)
        editorWidget.setupViewObservations()
        editorWidget.setActiveEffectByName("AstroCloudLasso")
        effect = editorWidget.activeEffect()

        threeDWidget = [layoutManager.threeDWidget(index) for index in range(layoutManager.threeDViewCount)
                        if layoutManager.threeDWidget(index).isVisible()][0]
        threeDView = threeDWidget.threeDView()
        threeDWidget.threeDController().resetFocalPoint()
        slicer.app.processEvents()
        threeDView.forceRender()
        slicer.app.processEvents()
        lasso = (threeDView, (threeDView.width // 2, threeDView.height // 2),
                 min(threeDView.width, threeDView.height) // 3)
        editorWidget.setMaximumNumberOfUndoStates(10)
        before = counts()
        self.drawLasso(*lasso)
        first = counts()
        self.assertGreater(first[segmentID], 0)

        effect.setParameter("AutomaticThresholdUpdating", "1")
        low, high = editorNode.GetSourceVolumeIntensityMaskRange()
        editorNode.SetSourceVolumeIntensityMaskRange(2.0 * low, high)
        slicer.app.processEvents()
        higher = counts()
        print(f"Cloud Lasso with a SoFiA mask: first {first}, higher minimum {higher}")
        self.assertGreater(higher[segmentID], 0)
        self.assertLess(higher[segmentID], first[segmentID])
        # the other segments lose only what the lasso takes (overwrite)
        for ID in sofiaIDs:
            self.assertGreaterEqual(higher[ID], first[ID])
        editorNode.SetSourceVolumeIntensityMaskRange(low, high)
        slicer.app.processEvents()
        self.assertEqual(counts(), first)

        # the voxels the lasso took from the other segments are back when the
        # range selects nothing (the lasso clears nothing else)
        maximum = float(self.volumeVoxels(volumeNode).max())
        editorNode.SetSourceVolumeIntensityMaskRange(2.0 * maximum, 3.0 * maximum)
        slicer.app.processEvents()
        self.assertEqual(counts(), before)
        editorNode.SetSourceVolumeIntensityMaskRange(low, high)
        slicer.app.processEvents()
        self.assertEqual(counts(), first)

        # an undone lasso stays undone when the range changes
        editorWidget.undo()
        slicer.app.processEvents()
        undone = counts()
        self.assertLess(undone[segmentID], first[segmentID])
        editorNode.SetSourceVolumeIntensityMaskRange(1.5 * low, high)
        slicer.app.processEvents()
        self.assertEqual(counts(), undone)

        # an erased lasso does not depend on the range either: nothing filled
        # again, nothing back
        editorNode.SetSourceVolumeIntensityMaskRange(low, high)
        effect.setParameter("Operation", "FillInside")
        self.drawLasso(*lasso)
        self.assertGreater(counts()[segmentID], 0)
        effect.setParameter("Operation", "EraseInside")
        self.drawLasso(*lasso)
        erased = counts()
        self.assertLess(erased[segmentID], first[segmentID])
        editorNode.SetSourceVolumeIntensityMaskRange(1.5 * low, high)
        slicer.app.processEvents()
        self.assertEqual(counts(), erased)
        effect.setParameter("Operation", "FillInside")
        effect.setParameter("AutomaticThresholdUpdating", "0")
        editorWidget.setActiveEffect(None)

    def activateMainWindow(self):
        """Window shortcuts need the active window: activation is asynchronous
        under Xvfb, and another application on the same display (tests run in
        parallel) can take it."""
        import time
        import qt

        mainWindow = slicer.util.mainWindow()

        def active():
            # the shortcuts are matched in the focus window of Qt GUI, which
            # follows the window system later than the active window of the
            # widgets (late under load)
            return (qt.QApplication.activeWindow() == mainWindow
                    and qt.QGuiApplication.focusWindow() == mainWindow.windowHandle())

        mainWindow.activateWindow()
        timeout = time.time() + 10.0
        while not active() and time.time() < timeout:
            mainWindow.activateWindow()
            slicer.app.processEvents()
            time.sleep(0.05)
        if qt.QApplication.activeWindow() != mainWindow and hasattr(qt.QApplication, "setActiveWindow"):
            # Qt 6 on X11 without a window manager (Xvfb in CI) does not
            # activate windows: make it the active window of the application
            qt.QApplication.setActiveWindow(mainWindow)
            slicer.app.processEvents()
        self.assertEqual(qt.QApplication.activeWindow(), mainWindow)

    def pressKey(self, widget, key, text):
        import qt

        self.activateMainWindow()
        for eventType in (qt.QEvent.KeyPress, qt.QEvent.KeyRelease):
            slicer.app.sendEvent(widget, qt.QKeyEvent(eventType, key, qt.Qt.NoModifier, text))
        slicer.app.processEvents()

    def test_KeyboardShortcuts(self):
        """Shortcuts work also when an option of the effect has the focus."""
        import qt
        import AstroSampleData

        volumeNode = AstroSampleData.AstroSampleDataLogic().downloadSample("WEIN069")
        segmentationNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentationNode")
        segmentationNode.CreateDefaultDisplayNodes()
        segmentationNode.SetReferenceImageGeometryParameterFromVolumeNode(volumeNode)
        segmentationNode.GetSegmentation().AddEmptySegment("", "Galaxy")

        mainWindow = slicer.util.mainWindow()
        slicer.util.selectModule("SegmentEditor")
        editor = slicer.modules.segmenteditor.widgetRepresentation().self().editor
        editor.setSegmentationNode(segmentationNode)
        editor.setSourceVolumeNode(volumeNode)
        # Scissors is replaced by the Cloud Lasso
        shownEffects = [editor.effectByIndex(index).name for index in range(editor.effectCount())
                        if editor.effectByIndex(index)]
        self.assertIn("AstroCloudLasso", shownEffects)
        self.assertNotIn("Scissors", shownEffects)
        self.assertIn("Paint", shownEffects)

        editor.setActiveEffectByName("AstroCloudLasso")
        effect = editor.activeEffect()
        self.assertIsNotNone(effect)
        # window shortcuts need the active window
        self.activateMainWindow()

        # select Erase inside, then Fill inside: the focus is on the option
        buttons = {button.text: button for button in effect.optionsFrame().findChildren(qt.QRadioButton)}
        for text in ("Erase inside", "Fill inside"):
            buttons[text].setFocus()
            buttons[text].click()
            slicer.app.processEvents()
        self.assertEqual(effect.parameter("Operation"), "FillInside")
        focusWidget = qt.QApplication.focusWidget() or buttons["Fill inside"]

        editorNode = editor.mrmlSegmentEditorNode()
        minimum = editorNode.GetSourceVolumeIntensityMaskRange()[0]
        self.pressKey(focusWidget, qt.Qt.Key_M, "m")
        self.assertGreater(editorNode.GetSourceVolumeIntensityMaskRange()[0], minimum)
        self.pressKey(focusWidget, qt.Qt.Key_N, "n")
        self.assertAlmostEqual(editorNode.GetSourceVolumeIntensityMaskRange()[0], minimum, places=9)

        maximum = editorNode.GetSourceVolumeIntensityMaskRange()[1]
        self.pressKey(focusWidget, qt.Qt.Key_K, "k")
        self.assertLess(editorNode.GetSourceVolumeIntensityMaskRange()[1], maximum)

        self.pressKey(focusWidget, qt.Qt.Key_X, "x")
        self.assertEqual(effect.parameter("Operation"), "EraseInside")
        self.pressKey(focusWidget, qt.Qt.Key_X, "x")
        self.assertEqual(effect.parameter("Operation"), "FillInside")

        automatic = effect.integerParameter("AutomaticThresholdUpdating")
        self.pressKey(focusWidget, qt.Qt.Key_C, "c")
        self.assertNotEqual(effect.integerParameter("AutomaticThresholdUpdating"), automatic)

        # a second editor on the same editor node: one set of shortcuts (a set
        # per effect made every key ambiguous: none worked)
        second = slicer.qMRMLSegmentEditorWidget()
        second.setMRMLScene(slicer.mrmlScene)
        second.setMRMLSegmentEditorNode(editorNode)
        second.setActiveEffectByName("AstroCloudLasso")
        slicer.app.processEvents()
        self.assertIsNotNone(second.activeEffect())
        enabled = [shortcut for shortcut in mainWindow.findChildren(qt.QShortcut)
                   if shortcut.objectName.startswith("AstroCloudLassoShortcut") and shortcut.enabled]
        self.assertEqual(len(enabled), 6)
        operation = effect.parameter("Operation")
        self.pressKey(focusWidget, qt.Qt.Key_X, "x")
        self.assertNotEqual(effect.parameter("Operation"), operation)
        self.pressKey(focusWidget, qt.Qt.Key_X, "x")
        self.assertEqual(effect.parameter("Operation"), operation)
        second.setActiveEffect(None)
        second.setMRMLSegmentEditorNode(None)
        slicer.app.processEvents()

        # no shortcuts once the effect is deactivated
        editor.setActiveEffect(None)
        slicer.app.processEvents()
        shortcuts = [shortcut for shortcut in mainWindow.findChildren(qt.QShortcut)
                     if shortcut.objectName.startswith("AstroCloudLassoShortcut") and shortcut.enabled]
        self.assertEqual(shortcuts, [])
        self.delayDisplay("Test passed")
