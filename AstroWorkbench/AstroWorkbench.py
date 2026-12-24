import json
import logging
import math
import os
import re
import shutil
import subprocess
import zlib

import qt

import slicer
from slicer.ScriptedLoadableModule import (
    ScriptedLoadableModule,
    ScriptedLoadableModuleLogic,
    ScriptedLoadableModuleTest,
    ScriptedLoadableModuleWidget,
)

SHORTCUT = "Ctrl+Shift+W"

# name of the application SlicerAstroApp (3D Slicer: "Slicer"); its behaviour
# (theme of the whole application, the Workbench at startup) is in the
# extension, the application only adds its splash screen and branding
APPLICATION_NAME = "SlicerAstro"


def workbench():
    """The Workbench of the main window (one per application)."""
    from AstroWorkbenchLib.Workbench import Workbench
    if getattr(slicer.modules, "astroWorkbenchInstance", None) is None:
        slicer.modules.astroWorkbenchInstance = Workbench()
    return slicer.modules.astroWorkbenchInstance


#
# AstroWorkbench
#


def layoutThreeDWidget():
    """The 3D view of the layout (the tests): with SlicerVirtualReality the
    layout manager also holds the view of the headset, out of the layout, and
    threeDWidget(0) can be that one."""
    layoutManager = slicer.app.layoutManager()
    return layoutManager.threeDWidget(int(workbench().threeDKey()[2:]))


class AstroWorkbench(ScriptedLoadableModule):
    def __init__(self, parent):
        ScriptedLoadableModule.__init__(self, parent)
        self.parent.title = "Astro Workbench"
        self.parent.categories = ["Astronomy"]
        self.parent.dependencies = ["AstroVolume", "AstroMomentMaps"]
        self.parent.contributors = ["Davide Punzo (Kapteyn Astronomical Institute)"]
        self.parent.helpText = f"""
A workbench for spectral cubes around the views: the datasets with previews
computed from the data (moment-0 map and integrated spectrum) and their
products, a scrubber of the spectral axis over the integrated spectrum, an
inspector with the processing pipeline (smoothing, masks, moment maps,
profiles, PV diagrams) and 3DBarolo, and the sky
coordinates under the cursor.<br>
Open it from this module or with {SHORTCUT}; the full Slicer button (or
{SHORTCUT}) goes back to the Slicer interface, the developer button shows the
Python console.
"""
        self.parent.acknowledgementText = """
This module was developed by Davide Punzo. <br>
This work was supported by ERC grant nr. 291531 and the Slicer Community.
"""
        slicer.app.connect("startupCompleted()", installShortcut)
        slicer.app.connect("startupCompleted()", startInApplication)


def inSlicerAstroApp():
    """Whether SlicerAstro runs in SlicerAstroApp (not in 3D Slicer)."""
    return slicer.app.mainApplicationName == APPLICATION_NAME


def startInApplication(testing=None):
    """In SlicerAstroApp: the SlicerAstro theme on the whole application
    (menus, dialogs, all the module panels) and the Workbench open at
    startup. Not with --testing (the tests run in the interface of 3D Slicer)
    unless testing is False."""
    if testing is None:
        testing = slicer.app.testingEnabled()
    if not inSlicerAstroApp() or slicer.util.mainWindow() is None or testing:
        return False
    slicer.app.property("SlicerAstroTheme").applyToApplication()
    workbench().enter()
    return True


def showAbout():
    from AstroWorkbenchLib import About
    About.showAbout()


def installShortcut():
    """Ctrl+Shift+W (Workbench) and Help > About SlicerAstro."""
    mainWindow = slicer.util.mainWindow()
    if mainWindow is None or mainWindow.findChild("QShortcut", "AstroWorkbenchShortcut") is not None:
        return
    helpMenu = mainWindow.findChild("QMenu", "HelpMenu")
    if helpMenu is not None:
        action = helpMenu.addAction("About SlicerAstro")
        action.setObjectName("AboutSlicerAstroAction")
        action.connect("triggered()", showAbout)
    shortcut = qt.QShortcut(qt.QKeySequence(SHORTCUT), mainWindow)
    shortcut.setObjectName("AstroWorkbenchShortcut")
    shortcut.setContext(qt.Qt.ApplicationShortcut)
    shortcut.connect("activated()", lambda: workbench().toggle())
    # the application quits with the Workbench open: it is left before the
    # modules are unloaded (the module panels it entered are exited and its
    # widgets removed while the modules still exist)
    factoryManager = slicer.app.moduleManager().factoryManager()
    factoryManager.connect("modulesAboutToBeUnloaded(QStringList)", lambda names: workbench().exit())


#
# AstroWorkbenchWidget
#


class AstroWorkbenchWidget(ScriptedLoadableModuleWidget):
    def setup(self):
        ScriptedLoadableModuleWidget.setup(self)
        theme = slicer.app.property("SlicerAstroTheme")
        panel = qt.QWidget()
        layout = qt.QVBoxLayout(panel)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(0)
        header = slicer.qSlicerAstroPanelHeader()
        header.title = "Workbench"
        header.iconName = "module-workbench"
        layout.addWidget(header)
        body = qt.QWidget()
        bodyLayout = qt.QVBoxLayout(body)
        bodyLayout.setContentsMargins(12, 12, 12, 14)
        bodyLayout.setSpacing(12)
        text = qt.QLabel(
            "A workbench for spectral cubes: your datasets with previews and their products, the views "
            "with a scrubber of the spectral axis, the processing pipeline and the sky coordinates under "
            "the cursor. Slicer's menus and panels are hidden while it is open.")
        text.wordWrap = True
        text.setProperty("astroRole", "label")
        bodyLayout.addWidget(text)
        self.openButton = slicer.qSlicerAstroRunButton()
        self.openButton.setObjectName("OpenWorkbenchButton")
        self.openButton.text = "Open the Workbench"
        self.openButton.connect("clicked()", lambda: workbench().enter())
        bodyLayout.addWidget(self.openButton)
        hint = qt.QLabel(f"{SHORTCUT} opens and closes it from anywhere.")
        hint.setProperty("astroRole", "note")
        bodyLayout.addWidget(hint)
        layout.addWidget(body)
        theme.applyTo(panel)
        self.layout.addWidget(panel)
        self.layout.addStretch(1)
        installShortcut()


#
# AstroWorkbenchLogic
#


class AstroWorkbenchLogic(ScriptedLoadableModuleLogic):
    pass


#
# AstroWorkbenchTest
#


class AstroWorkbenchTest(ScriptedLoadableModuleTest):
    def setUp(self):
        workbench().exit()
        slicer.mrmlScene.Clear(0)

    def tearDown(self):
        workbench().exit()

    def runTest(self):
        self.setUp()
        self.test_EnterExit()
        self.setUp()
        self.test_DatasetsAndScrubber()
        self.setUp()
        self.test_ViewBarsAndScenes()
        self.setUp()
        self.test_LargeCubeRendering()
        self.setUp()
        self.test_OutOfCoreRendering()
        self.setUp()
        self.test_SegmentationOverBricks()
        self.setUp()
        self.test_CubeMemory()
        self.setUp()
        self.test_ScrollAreasFit()
        self.setUp()
        self.test_HeaderTools()
        self.setUp()
        self.test_LayoutsAndPlot()
        self.setUp()
        self.test_InspectorWidth()
        self.setUp()
        self.test_InspectTabs()
        self.setUp()
        self.test_MaskEditing()
        self.setUp()
        self.test_LoadingInBackground()
        self.setUp()
        self.test_DeleteDatasetWithEverything()
        self.setUp()
        self.test_Theme()
        self.setUp()
        self.test_ViewsInteraction()
        self.setUp()
        self.test_ColorBar()
        self.setUp()
        self.test_Figures()
        self.setUp()
        self.test_WCSAxesSettings()
        self.setUp()
        self.test_ExportViews()
        self.setUp()
        self.test_ExportMovies()
        self.setUp()
        self.test_ExportMovieStopped()
        self.setUp()
        self.test_ExportMask()
        self.setUp()
        self.test_About()
        self.setUp()
        self.test_Tooltips()
        self.setUp()
        self.test_HIContours()
        self.setUp()
        self.test_Sources()
        self.setUp()
        self.test_Measure()
        self.setUp()
        self.test_Home()
        self.setUp()
        self.test_ProductsKeepViews()
        self.setUp()
        self.test_ResultsShown()
        self.setUp()
        self.test_ProductsOfProducts()
        self.setUp()
        self.test_ProductActions()
        self.setUp()
        self.test_ProductsArrow()
        self.setUp()
        self.test_DraggedOntoEveryView()
        self.setUp()
        self.test_DeletedAndLoadedAgain()
        self.setUp()
        self.test_MaskDeletedCatalogueKept()
        self.setUp()
        self.test_GalacticCoordinates()
        self.tearDown()

    def cube(self):
        import SampleData
        return SampleData.downloadSample("WEIN069")

    def process(self, count=20):
        for _ in range(count):
            slicer.app.processEvents()

    def waitUntil(self, condition, timeout=5.0):
        """Events processed until condition() is true or the timeout."""
        import time
        end = time.time() + timeout
        while not condition() and time.time() < end:
            slicer.app.processEvents()
            time.sleep(0.01)

    def wait(self, seconds=0.5):
        """Events processed for a while (the refresh of the Workbench is
        delayed by its timer)."""
        import time
        end = time.time() + seconds
        while time.time() < end:
            slicer.app.processEvents()
            time.sleep(0.01)

    def test_StartInApplication(self):
        """In SlicerAstroApp the theme covers the whole application and the
        Workbench opens at startup; nothing changes in 3D Slicer, nor with
        --testing."""
        self.assertFalse(startInApplication())  # --testing
        started = startInApplication(testing=False)
        self.assertEqual(started, inSlicerAstroApp())
        self.assertEqual(inSlicerAstroApp(), slicer.app.mainApplicationName == "SlicerAstro")
        self.assertEqual(workbench().active, started)
        if started:
            theme = slicer.app.property("SlicerAstroTheme")
            self.assertEqual(slicer.app.styleSheet, theme.styleSheet())
            self.assertTrue(theme.isAppliedToApplication())
            # the sheet of the application only (a switch of the theme
            # polishes the widgets once): the rules of the main window of the
            # Workbench are in it
            mainWindow = slicer.util.mainWindow()
            self.assertTrue(mainWindow.property("astroWorkbench"))
            self.assertEqual(mainWindow.styleSheet, "")
            self.assertEqual([widget.objectName for widget in mainWindow.findChildren("QWidget")
                              if widget.property("astroPanel") and widget.styleSheet], [])
            workbench().exit()
            self.assertFalse(mainWindow.property("astroWorkbench"))

    def test_EnterExit(self):
        """The chrome of Slicer is hidden and restored."""
        mainWindow = slicer.util.mainWindow()
        panel = mainWindow.findChild("QDockWidget", "PanelDockWidget")
        menuVisible = mainWindow.menuBar().visible
        panelVisible = panel.visible
        toolbars = {bar.objectName: bar.visible for bar in mainWindow.findChildren("QToolBar")}
        layoutManager = slicer.app.layoutManager()
        redWidget = layoutManager.sliceWidget("Red")
        viewNode = layoutThreeDWidget().mrmlViewNode()
        boxVisible = viewNode.GetBoxVisible()
        sliderOrientation = redWidget.sliceOffsetSliderOrientation
        workbench().enter()
        self.process()
        self.assertTrue(workbench().active)
        # views: bars of the Workbench, vertical slice sliders, no 3D box
        bars = [bar for bar in mainWindow.findChildren("QFrame") if bar.objectName == "AstroViewBar"]
        self.assertGreaterEqual(len(bars), 2)
        self.assertEqual(redWidget.sliceOffsetSliderOrientation, qt.Qt.Vertical)
        self.assertIn("QMainWindow::separator", mainWindow.styleSheet)
        self.assertFalse(redWidget.sliceController().visible)
        self.assertFalse(viewNode.GetBoxVisible())
        self.assertFalse(mainWindow.menuBar().visible)
        self.assertFalse(panel.visible)
        self.assertIsNotNone(mainWindow.findChild("QDockWidget", "WorkbenchDatasets"))
        self.assertIsNotNone(mainWindow.findChild("QToolBar", "WorkbenchHeaderBar"))
        slicer.util.findChild(mainWindow, "FullSlicerButton").click()
        self.process()
        self.assertFalse(workbench().active)
        self.assertEqual(mainWindow.menuBar().visible, menuVisible)
        self.assertEqual(panel.visible, panelVisible)
        for bar in mainWindow.findChildren("QToolBar"):
            if bar.objectName in toolbars:
                self.assertEqual(bar.visible, toolbars[bar.objectName], bar.objectName)
        self.process()
        self.assertIsNone(mainWindow.findChild("QToolBar", "WorkbenchHeaderBar"))
        self.assertEqual(redWidget.sliceOffsetSliderOrientation, sliderOrientation)
        self.assertNotIn("QMainWindow::separator", mainWindow.styleSheet)
        self.assertTrue(redWidget.sliceController().visible)
        self.assertEqual(viewNode.GetBoxVisible(), boxVisible)
        self.assertEqual([bar for bar in mainWindow.findChildren("QFrame") if bar.objectName == "AstroViewBar"], [])

    def axes3DManager(self, view):
        return view.displayableManagerByClassName("vtkMRMLAstroThreeDAxesDisplayableManager")

    def test_DatasetsAndScrubber(self):
        """A card per dataset (preview from the data, chips), the moment
        maps as its products, the scrubber moves the XY view."""
        import numpy as np
        volume = self.cube()
        selection = slicer.app.applicationLogic().GetSelectionNode()
        selection.SetActiveVolumeID(volume.GetID())
        slicer.app.applicationLogic().PropagateVolumeSelection(0)
        workbench().enter()
        self.process(30)
        mainWindow = slicer.util.mainWindow()
        card = slicer.util.findChild(mainWindow, f"DatasetCard_{volume.GetID()}")
        self.assertTrue(card.active)
        self.assertEqual(card.kind, "cube")
        # the channel width as the cube is shown (WEIN069: frequencies, as in the file)
        self.assertTrue(any(chip.endswith("MHz") for chip in card.chips), card.chips)
        thumbnail = slicer.qSlicerAstroThumbnails().image(volume, 76, 58)
        self.assertFalse(thumbnail.isNull())
        spectrum = slicer.qSlicerAstroThumbnails().integratedSpectrum(volume)
        self.assertEqual(len(spectrum), volume.GetImageData().GetDimensions()[2])

        # the integrated spectrum of the scrubber is the sum of each channel
        from vtk.util.numpy_support import vtk_to_numpy
        dims = volume.GetImageData().GetDimensions()
        cube = vtk_to_numpy(volume.GetImageData().GetPointData().GetScalars()).reshape(dims[2], dims[1], dims[0])
        np.testing.assert_allclose(np.array(spectrum), np.nansum(cube, axis=(1, 2)), rtol=1e-5)

        scrubber = slicer.util.findChild(mainWindow, "AxisScrubber")
        self.assertEqual(scrubber.count(), dims[2])
        redNode = slicer.mrmlScene.GetNodeByID("vtkMRMLSliceNodeRed")
        from AstroWorkbenchLib import Astro
        for channel in (3, dims[2] // 2, dims[2] - 2):
            scrubber.setCurrentIndex(channel)
            self.process()
            self.assertEqual(Astro.channelOfSlice(volume, redNode), channel)
        # the scrubber follows the view
        Astro.setSliceToChannel(volume, redNode, 5)
        self.process()
        self.assertEqual(scrubber.currentIndex, 5)
        # the spectral axis of the cube (Inspect > Info): as in the file,
        # frequencies (WEIN069: FREQ, no SPECSYS); radio and optical
        # velocities: the scrubber shows the values of the new axis and its
        # label, not only the axes of the views; back to the file
        D = slicer.vtkMRMLAstroVolumeDisplayNode
        spectralAxis = slicer.util.findChild(workbench().inspector, "InfoSpectralAxis")
        self.assertEqual(spectralAxis.currentData, D.SpectralAxisFrequency)
        self.assertIn("FREQ", Astro.spectralLabel(volume))
        self.assertEqual(Astro.spectralUnit(volume), "MHz")
        frequency = scrubber.currentValue()
        self.assertGreater(frequency, 1000.0)

        # the same axis in the slice views with it (XZ, ZY) and in the 3D
        # view: title and letters
        # (a button for each 3D view of the layouts)
        threeD = next(button for button in slicer.util.findChildren(mainWindow, "View3DWcsAxes")
                      if button.isVisible())
        layoutManager = slicer.app.layoutManager()
        view3D = next(widget.threeDView() for widget in map(layoutManager.threeDWidget,
                                                            range(layoutManager.threeDViewCount))
                      if widget.mrmlViewNode().GetLayoutName() == "1")
        viewNode = view3D.mrmlViewNode()
        self.waitUntil(lambda: threeD.enabled)
        self.assertTrue(threeD.enabled, threeD.toolTip)
        if not threeD.checked:
            threeD.click()
        camera = view3D.cameraNode().GetCamera()
        camera.Azimuth(40.0)
        camera.Elevation(20.0)
        camera.OrthogonalizeViewUp()

        def assertThirdAxis(unit, letter, spectralType):
            axes3D = self.axes3DManager(view3D)
            title = f"{spectralType} ({unit})"
            self.waitUntil(lambda: view3D.forceRender() or axes3D.GetTitle(2) == title)
            self.assertEqual(axes3D.GetTitle(2), title)
            self.assertEqual({viewNode.GetAxisLabel(index) for index in range(6)},
                             {"N", "S", "E", "W", "-" + letter, "+" + letter})
            for name in layoutManager.sliceViewNames():
                sliceView = layoutManager.sliceWidget(name).sliceView()
                if sliceView.mrmlSliceNode().GetOrientation() not in ("XZ", "ZY") or not sliceView.isVisible():
                    continue
                axes2D = sliceView.displayableManagerByClassName("vtkMRMLAstroTwoDAxesDisplayableManager")
                sliceView.forceRender()
                actors = axes2D.vtkMarkerRenderer().GetViewProps()
                texts = [actors.GetItemAsObject(index).GetInput() for index in range(actors.GetNumberOfItems())
                         if actors.GetItemAsObject(index).IsA("vtkTextActor")
                         and actors.GetItemAsObject(index).GetVisibility()]
                self.assertTrue(any(text.endswith(unit) for text in texts), f"{name}: {texts}")

        assertThirdAxis("MHz", "f", "FREQ")

        def select(option):
            spectralAxis.setCurrentIndex(spectralAxis.findData(option))

        select(D.SpectralAxisRadioVelocity)
        self.waitUntil(lambda: "VRAD" in Astro.spectralLabel(volume))
        self.process()
        radio = scrubber.currentValue()
        self.assertEqual(Astro.spectralUnit(volume), "km/s")
        self.assertEqual(scrubber.currentIndex, 5)
        assertThirdAxis("km/s", "v", "VRAD")
        select(D.SpectralAxisOpticalVelocity)
        self.waitUntil(lambda: abs(scrubber.currentValue() - radio) > 1e-3)
        # positive velocities: optical (c z) above radio (c z / (1 + z))
        self.assertGreater(scrubber.currentValue(), radio + 1.0)
        self.assertIn("VOPT", Astro.spectralLabel(volume))
        self.assertEqual(scrubber.currentIndex, 5)
        assertThirdAxis("km/s", "v", "VOPT")
        optical = scrubber.currentValue()
        logic = slicer.modules.astrovolume.logic()
        self.assertTrue(logic.IsOpticalVelocityDefinition(volume))
        # the options belong to each cube: optical for WEIN069; another cube
        # made active shows its own (NGC2403: a VELO-HEL axis, optical
        # velocities as in the file), set to radio there, and WEIN069 again
        # its optical velocities (the Info lists, the scrubber and its label
        # follow the active cube)
        import SampleData
        other = SampleData.downloadSample("NGC2403")
        workbench().activate(other)
        self.wait(1.0)
        self.assertTrue(logic.IsOpticalVelocityDefinition(other))
        self.assertEqual(other.GetAstroVolumeDisplayNode().GetDisplaySpectralAxis(), D.SpectralAxisAsInFile)
        self.assertEqual(spectralAxis.currentData, D.SpectralAxisOpticalVelocity)
        self.assertIn("VOPT", Astro.spectralLabel(other))
        self.assertEqual(scrubber.count(), other.GetImageData().GetDimensions()[2])
        self.assertAlmostEqual(scrubber.currentValue(),
                               Astro.channelVelocities(other)[scrubber.currentIndex], places=6)
        select(D.SpectralAxisRadioVelocity)
        self.waitUntil(lambda: "VRAD" in Astro.spectralLabel(other))
        self.waitUntil(lambda: abs(scrubber.currentValue()
                                   - Astro.channelVelocities(other)[scrubber.currentIndex]) < 1e-6)
        self.assertFalse(logic.IsOpticalVelocityDefinition(other))
        self.assertTrue(logic.IsOpticalVelocityDefinition(volume))
        workbench().activate(volume)
        self.wait(1.0)
        self.assertTrue(logic.IsOpticalVelocityDefinition(volume))
        self.assertFalse(logic.IsOpticalVelocityDefinition(other))
        self.assertEqual(spectralAxis.currentData, D.SpectralAxisOpticalVelocity)
        self.assertIn("VOPT", Astro.spectralLabel(volume))
        self.assertEqual(scrubber.count(), dims[2])
        self.assertAlmostEqual(scrubber.currentValue(),
                               Astro.channelVelocities(volume)[scrubber.currentIndex], places=6)
        scrubber.setCurrentIndex(5)
        self.process()
        self.assertAlmostEqual(scrubber.currentValue(), optical, places=6)
        # back to the file (frequencies, radio velocities for the modules) and
        # one cube, as the rest of the test expects
        select(D.SpectralAxisFrequency)
        self.waitUntil(lambda: abs(scrubber.currentValue() - frequency) < 1e-6)
        self.assertEqual(volume.GetAstroVolumeDisplayNode().GetDisplaySpectralAxis(), D.SpectralAxisAsInFile)
        self.assertFalse(logic.IsOpticalVelocityDefinition(volume))
        # the sky frame of the panel, in the 3D view too, and back
        axes3D = self.axes3DManager(view3D)
        skyFrame = slicer.util.findChild(workbench().inspector, "InfoSkyFrame")
        frame = skyFrame.currentIndex
        for index, names in ((skyFrame.findText("Galactic"), {"GLON", "GLAT"}), (frame, {"RA", "Dec"})):
            skyFrame.setCurrentIndex(index)
            self.waitUntil(lambda: view3D.forceRender() or {axes3D.GetTitle(0), axes3D.GetTitle(1)} == names)
            self.assertEqual({axes3D.GetTitle(0), axes3D.GetTitle(1)}, names)
        slicer.mrmlScene.RemoveNode(other)
        self.wait(1.0)

        # Inspect > Display: histogram of the data (counts per bin), window of
        # the 2D colours (fields, percentages), noise σ of the 3D colours,
        # colour table options
        inspector = workbench().inspector
        display = inspector.displayWidget
        histogram = slicer.util.findChild(inspector, "DisplayHistogram")
        counts = np.array(histogram.binCounts())
        self.assertEqual(len(counts), 180)
        values = cube[np.isfinite(cube)]
        self.assertEqual(int(counts.sum()), values.size)
        noise = volume.GetDisplayThreshold()
        display.setWindow(-1.0 * noise, 12.0 * noise)
        self.process()
        displayNode = volume.GetDisplayNode()
        self.assertAlmostEqual(displayNode.GetWindow() / noise, 13.0, places=3)
        self.assertAlmostEqual(displayNode.GetLevel() / noise, 5.5, places=3)
        self.assertIn("12.0σ", slicer.util.findChild(inspector, "DisplayWindowLabel").text)
        self.assertAlmostEqual(histogram.windowMaximum / noise, 12.0, places=3)
        # 99%: 99% of the negative and of the positive values in the window
        slicer.util.findChild(inspector, "DisplayPercentages").setCurrentIndex(2)
        self.process()
        low, high = displayNode.GetLevel() - displayNode.GetWindow() / 2, displayNode.GetLevel() + displayNode.GetWindow() / 2
        positive, negative = values[values > 0], values[values < 0]
        self.assertAlmostEqual(np.mean(positive <= high), 0.99, delta=0.002)
        self.assertAlmostEqual(np.mean(negative >= low), 0.99, delta=0.002)
        # noise σ of the 3D colour functions
        display.setNoise(1.5 * noise)
        self.process()
        self.assertAlmostEqual(volume.GetDisplayThreshold(), 1.5 * noise, places=9)
        self.assertAlmostEqual(histogram.noise, 1.5 * noise, places=9)
        display.setNoise(noise)
        # colour table options
        slicer.util.findChild(inspector, "DisplayReverse").click()
        self.process()
        self.assertTrue(slicer.vtkSlicerAstroVolumeLogic.GetColorFunctionOption(displayNode.GetColorNode(), "Reverse"))
        slicer.util.findChild(inspector, "DisplayReverse").click()
        self.assertFalse(slicer.vtkSlicerAstroVolumeLogic.GetColorFunctionOption(displayNode.GetColorNode(), "Reverse"))
        self.assertGreater(slicer.util.findChild(inspector, "DisplayColourTable").count, 1)

        # four views, no moment-0 map yet: position-velocity along
        # declination in the yellow view (along right ascension in green)
        workbench().setViewLayout(2)
        self.process()
        layoutManager = slicer.app.layoutManager()
        self.assertEqual(layoutManager.sliceWidget("Yellow").mrmlSliceNode().GetOrientation(), "ZY")
        self.assertEqual(layoutManager.sliceWidget("Yellow").mrmlSliceCompositeNode().GetBackgroundVolumeID(),
                         volume.GetID())
        self.assertEqual(layoutManager.sliceWidget("Green").mrmlSliceNode().GetOrientation(), "XZ")

        # Process › PV slice: its line on the moment-0 map, computed for it: a
        # product of the cube, but the Moments step stays ready (done by
        # Moment maps only)
        products = slicer.util.findChild(mainWindow, f"DatasetCard_{volume.GetID()}").productCount()
        inspector.tabs["Process"].click()
        inspector.stepGroup.button(4).click()
        self.process(30)
        self.assertTrue(slicer.util.findChild(inspector, "PipelinePanel_AstroPVSlice").visible)
        workbench().refresh()
        self.process()
        pvMap = slicer.vtkSlicerAstroVolumeLogic.GetMomentMap(volume, 0)
        self.assertIsNotNone(pvMap)
        self.assertEqual(pvMap.GetAttribute(
            slicer.vtkSlicerAstroVolumeLogic.GetMomentMapMadeByAttributeName()), "AstroPVSlice")
        card = slicer.util.findChild(mainWindow, f"DatasetCard_{volume.GetID()}")
        self.assertEqual(card.productCount(), products + 1)
        self.assertIsNotNone(slicer.util.findChild(card, f"Product_{pvMap.GetID()}"))
        self.assertEqual(slicer.util.findChild(inspector, "StepState_Moments").text, "ready")
        self.assertEqual(slicer.util.findChild(inspector, "StepState_PV slice").text, "ready")
        workbench().onDatasetClicked(volume)
        self.process()

        # Process: moment maps from the pipeline panel, listed as products
        inspector.tabs["Process"].click()
        inspector.stepGroup.button(2).click()
        self.process(10)
        momentsPanel = slicer.util.findChild(inspector, "PipelinePanel_AstroMomentMaps")
        self.assertTrue(momentsPanel.visible)
        slicer.util.findChild(momentsPanel, "ApplyButton").click()
        slicer.qSlicerAstroBackgroundRunner().waitForJobs()
        self.process(30)
        workbench().refresh()
        self.process()
        card = slicer.util.findChild(mainWindow, f"DatasetCard_{volume.GetID()}")
        self.assertGreaterEqual(card.productCount(), 3)
        self.assertEqual(slicer.util.findChild(inspector, "StepState_Moments").text, "done")
        # one moment map per order and per cube, shared by the modules: a
        # second run replaces them
        logic = slicer.vtkSlicerAstroVolumeLogic
        mom0 = logic.GetMomentMap(volume, 0)
        self.assertIsNotNone(mom0)
        self.assertEqual(mom0.GetName(), volume.GetName() + "_mom0")
        products = card.productCount()
        slicer.util.findChild(momentsPanel, "ApplyButton").click()
        slicer.qSlicerAstroBackgroundRunner().waitForJobs()
        self.process(30)
        workbench().refresh()
        self.process()
        card = slicer.util.findChild(mainWindow, f"DatasetCard_{volume.GetID()}")
        self.assertEqual(card.productCount(), products)
        self.assertEqual(len([node for node in slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode")
                              if node.GetName() == volume.GetName() + "_mom0"]), 1)

        # the three maps computed: each in a 2D view of the four views; the
        # Show buttons of the panel and the rows of the card follow the views
        wb = workbench()
        maps = [logic.GetMomentMap(volume, order) for order in range(3)]
        self.assertTrue(all(maps))
        layoutManager = slicer.app.layoutManager()
        self.assertTrue(wb.fourViews())
        backgrounds = lambda: {key: layoutManager.sliceWidget(key).mrmlSliceCompositeNode().GetBackgroundVolumeID()
                               for key in ("Red", "Yellow", "Green")}
        self.assertEqual(backgrounds(), {"Red": maps[0].GetID(), "Yellow": maps[1].GetID(),
                                         "Green": maps[2].GetID()})
        results = [slicer.util.findChild(momentsPanel, name)
                   for name in ("ZeroMomentResult", "FirstMomentResult", "SecondMomentResult")]
        self.waitUntil(lambda: all(result.showButton().text == "Hide" for result in results))
        self.assertEqual([result.showButton().text for result in results], ["Hide"] * 3)
        card = slicer.util.findChild(mainWindow, f"DatasetCard_{volume.GetID()}")
        self.waitUntil(lambda: all(card.isProductShown(node.GetID()) for node in maps))
        self.assertTrue(all(card.isProductShown(node.GetID()) for node in maps))
        # its row on the card clicked: the cube back in its view, the panel
        # says Show
        slicer.util.findChild(card, f"Product_{maps[1].GetID()}").click()
        self.waitUntil(lambda: results[1].showButton().text == "Show")
        self.assertEqual(results[1].showButton().text, "Show")
        self.assertEqual(backgrounds()["Yellow"], volume.GetID())
        card = slicer.util.findChild(mainWindow, f"DatasetCard_{volume.GetID()}")
        self.waitUntil(lambda: not card.isProductShown(maps[1].GetID()))
        self.assertFalse(card.isProductShown(maps[1].GetID()))
        # Show of the panel: in place of the cube, the row of the card follows
        results[1].showButton().click()
        self.process()
        self.assertEqual(results[1].showButton().text, "Hide")
        self.waitUntil(lambda: slicer.util.findChild(
            mainWindow, f"DatasetCard_{volume.GetID()}").isProductShown(maps[1].GetID()))
        card = slicer.util.findChild(mainWindow, f"DatasetCard_{volume.GetID()}")
        self.assertTrue(card.isProductShown(maps[1].GetID()))
        # Hide of the panel: hidden, the row of the card follows
        results[1].showButton().click()
        self.process()
        self.waitUntil(lambda: not slicer.util.findChild(
            mainWindow, f"DatasetCard_{volume.GetID()}").isProductShown(maps[1].GetID()))
        self.assertEqual(results[1].showButton().text, "Show")
        card = slicer.util.findChild(mainWindow, f"DatasetCard_{volume.GetID()}")
        self.assertFalse(card.isProductShown(maps[1].GetID()))
        # the card clicked: the cube in every view (no moment map), the
        # bottom right view position-velocity along declination
        wb.onDatasetClicked(volume)
        self.process()
        self.assertEqual(backgrounds(), {key: volume.GetID() for key in ("Red", "Yellow", "Green")})
        self.assertEqual(layoutManager.sliceWidget("Yellow").mrmlSliceNode().GetOrientation(), "ZY")
        self.assertEqual(layoutManager.sliceWidget("Green").mrmlSliceNode().GetOrientation(), "XZ")
        self.waitUntil(lambda: not any(slicer.util.findChild(
            mainWindow, f"DatasetCard_{volume.GetID()}").isProductShown(node.GetID()) for node in maps))
        self.assertEqual([result.showButton().text for result in results], ["Show"] * 3)

        # Reproject step: done once data reprojected from the dataset exist
        # (not counted as smoothed data)
        from AstroWorkbenchLib import Inspector
        self.assertEqual(slicer.util.findChild(inspector, "StepState_Reproject").text, "ready")
        reproject = slicer.vtkMRMLAstroReprojectParametersNode()
        reproject.SetInputVolumeNodeIDs(volume.GetID())
        reproject.SetInputVolumeNodeID(volume.GetID())
        reproject.SetSpatialGridMode(reproject.SpatialResample)
        reproject.SetSpatialResampleFactor(2.)
        reprojectLogic = slicer.modules.astroreproject.logic()
        self.assertTrue(reprojectLogic.Reproject(reproject), reprojectLogic.GetLastError())
        reprojected = slicer.mrmlScene.GetNodeByID(reproject.GetOutputVolumeNodeID())
        workbench().refresh()
        self.process()
        self.assertEqual(slicer.util.findChild(inspector, "StepState_Reproject").text, "done")
        smoothStep = [step for step in Inspector.STEPS if step.name == "Smooth"][0]
        self.assertFalse(smoothStep.isDone(volume))
        slicer.mrmlScene.RemoveNode(reprojected)
        workbench().refresh()
        self.process()

        # Crop / blank step: a mask loaded with the cube does not mark it
        # done; a cropped cube does (not counted as smoothed data)
        mask = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentationNode", volume.GetName() + "_mask")
        mask.SetReferenceImageGeometryParameterFromVolumeNode(volume)
        mask.GetSegmentation().AddEmptySegment("Source 1")
        self.assertTrue(logic.IsMaskSegmentation(mask))
        workbench().refresh()
        self.process()
        self.assertEqual(slicer.util.findChild(inspector, "StepState_Crop / blank").text, "ready")
        cropped = slicer.modules.volumes.logic().CloneVolume(slicer.mrmlScene, volume, volume.GetName() + "_Crop_1")
        workbench().refresh()
        self.process()
        self.assertEqual(slicer.util.findChild(inspector, "StepState_Crop / blank").text, "done")
        self.assertFalse(smoothStep.isDone(volume))
        for node in (mask, cropped):
            slicer.mrmlScene.RemoveNode(node)
        workbench().refresh()
        self.process()

        # a product click shows a map in the sky plane; a second click hides it
        mom0 = logic.GetMomentMap(volume, 0)
        for name in ("Red", "Yellow", "Green"):
            composite = slicer.mrmlScene.GetNodeByID(f"vtkMRMLSliceCompositeNode{name}")
            if composite.GetBackgroundVolumeID() == mom0.GetID():
                composite.SetBackgroundVolumeID(volume.GetID())
        workbench().showProduct(mom0.GetID())
        self.process()
        composites = [slicer.mrmlScene.GetNodeByID(f"vtkMRMLSliceCompositeNode{name}") for name in ("Red", "Yellow")]
        shown = [composite for composite in composites if composite.GetBackgroundVolumeID() == mom0.GetID()]
        self.assertEqual(len(shown), 1)
        sliceNode = slicer.mrmlScene.GetNodeByID(shown[0].GetID().replace("CompositeNode", "Node"))
        self.assertEqual(sliceNode.GetOrientation(), "XY",
                         f"{shown[0].GetID()} layout {workbench().layoutIndex()}")
        workbench().showProduct(mom0.GetID())
        self.process()
        self.assertNotEqual(shown[0].GetBackgroundVolumeID(), mom0.GetID())

        # product names: elided to the card, the full name in the tooltip
        button = slicer.util.findChild(card, f"Product_{mom0.GetID()}")
        self.assertIn(mom0.GetName(), button.toolTip)

        # dataset deleted with its products
        mapIDs = [logic.GetMomentMap(volume, order).GetID() for order in (0, 1, 2) if logic.GetMomentMap(volume, order)]
        self.assertTrue(workbench().drawer.deleteDataset(volume, ask=False, withProducts=True))
        self.process()
        self.assertIsNone(volume.GetScene())
        for mapID in mapIDs:
            self.assertIsNone(slicer.mrmlScene.GetNodeByID(mapID))

    def test_ViewBarsAndScenes(self):
        """View bars: WCS axes and slice in 3D. Scenes: saved with a
        preview, listed, renamed, opened and deleted."""
        import tempfile
        from AstroWorkbenchLib import Scenes
        volume = self.cube()
        workbench().enter()
        self.process(30)
        mainWindow = slicer.util.mainWindow()
        redNode = slicer.mrmlScene.GetNodeByID("vtkMRMLSliceNodeRed")
        axes = slicer.util.findChild(mainWindow, "ViewAxes_Red")
        axes.checked = False
        self.assertEqual(redNode.GetRulerType(), slicer.vtkMRMLAbstractViewNode.RulerTypeNone)
        axes.checked = True
        self.assertNotEqual(redNode.GetRulerType(), slicer.vtkMRMLAbstractViewNode.RulerTypeNone)
        slice3D = slicer.util.findChild(mainWindow, "ViewSliceIn3D_Red")
        slice3D.checked = True
        self.assertTrue(redNode.GetSliceVisible())
        slice3D.checked = False
        self.assertFalse(redNode.GetSliceVisible())
        self.assertEqual(len(slicer.util.findChildren(mainWindow, "ViewLink_Red")), 0)

        # beam button: in the views of the sky plane, enabled when the data
        # have a beam (WEIN069 has none: BMAJ = -1), hidden in the
        # position-velocity views
        beam = slicer.util.findChild(mainWindow, "ViewBeam_Red")
        self.assertEqual(redNode.GetOrientation(), "XY")
        self.assertFalse(beam.isHidden())
        self.assertFalse(beam.enabled)
        self.assertIn("BMAJ", beam.toolTip)
        attributes = {key: volume.GetAttribute(f"SlicerAstro.{key}") for key in ("BMAJ", "BMIN", "BPA")}
        # a beam entered in the Info section: the button enabled (the volume
        # observed, the view not changed)
        info = workbench().inspector.infoWidget
        info.setVolumeNode(volume)
        for key, value in (("BMAJ", 43.2), ("BMIN", 21.6), ("BPA", 30.)):
            slicer.util.findChild(info, f"InfoBeam_{key}").value = value
        slicer.util.findChild(info, "InfoApplyBeam").click()
        self.assertAlmostEqual(float(volume.GetAttribute("SlicerAstro.BMAJ")), 0.012)
        self.process()
        self.assertTrue(beam.enabled)
        self.assertTrue(beam.checked)  # the Workbench shows the beam
        beam.click()
        self.assertEqual(redNode.GetAttribute("SlicerAstro.Beam"), "off")
        beam.click()
        self.assertEqual(redNode.GetAttribute("SlicerAstro.Beam"), "on")
        redNode.SetOrientation("XZ")
        self.process()
        self.assertTrue(beam.isHidden())
        redNode.SetOrientation("ZY")
        redNode.SetOrientation("XY")
        self.process()
        self.assertFalse(beam.isHidden())
        volume.StartModify()
        for key, value in attributes.items():
            volume.SetAttribute(f"SlicerAstro.{key}", value)
        volume.EndModify(False)
        self.process()
        self.assertFalse(beam.enabled)

        directory = tempfile.mkdtemp(prefix="AstroScenes")
        folder = Scenes.saveScene("Test WEIN069", "a note", directory)
        self.assertTrue(os.path.isfile(os.path.join(folder, Scenes.SCENE_FILE)))
        self.assertTrue(os.path.isfile(os.path.join(folder, Scenes.PREVIEW_FILE)))
        listed = Scenes.listScenes(directory)
        self.assertEqual([entry["name"] for entry in listed], ["Test WEIN069"])
        # datasets by name; their objects (FITS OBJECT, e.g. PP08AB for
        # WEIN069) only for the filter
        self.assertEqual(listed[0]["datasets"], ["WEIN069"])
        self.assertEqual(listed[0]["objects"], [volume.GetAttribute("SlicerAstro.OBJECT").strip()])
        self.assertEqual(Scenes.dateGroup(listed[0]["modified"]), "Today")
        with self.assertRaises(FileExistsError):
            Scenes.saveScene("Test WEIN069", "", directory)
        folder = Scenes.renameScene(folder, "Renamed")
        self.assertEqual(Scenes.listScenes(directory)[0]["name"], "Renamed")
        self.assertTrue(Scenes.setSceneNotes(folder, "other notes"))
        self.assertEqual(Scenes.listScenes(directory)[0]["notes"], "other notes")
        # exported as a zip: the folder with the scene, preview and description
        import zipfile
        archivePath = os.path.join(tempfile.mkdtemp(prefix="AstroSceneZip"), "renamed.zip")
        self.assertEqual(Scenes.exportScene(folder, archivePath), archivePath)
        with zipfile.ZipFile(archivePath) as archive:
            self.assertEqual(sorted(archive.namelist()),
                             sorted(f"Renamed/{name}" for name in (Scenes.SCENE_FILE, Scenes.PREVIEW_FILE,
                                                                   Scenes.DESCRIPTION_FILE)))
        os.remove(archivePath)
        os.rmdir(os.path.dirname(archivePath))
        # the card of the page: name and notes edited in place
        page = Scenes.ScenesPage(workbench())
        entry = Scenes.SceneEntry(page, Scenes.readDescription(folder))
        self.assertEqual(len(slicer.util.findChildren(entry, "SceneRename")), 0)
        self.assertEqual(len(slicer.util.findChildren(entry, "SceneExport")), 1)
        # notes: a fixed height (the card does not move while typing)
        height = entry.notesEdit.maximumHeight
        entry.notesEdit.setPlainText("edited in the card\nsecond line")
        self.process()
        self.assertEqual(entry.notesEdit.maximumHeight, height)
        entry.onNotesEdited()
        self.assertEqual(Scenes.readDescription(folder)["notes"], "edited in the card\nsecond line")
        # a long name: elided in the card, the full name in the tooltip
        entry.titleEdit.resize(120, 24)
        entry.titleEdit.setFullText("A very long scene name that does not fit in the card")
        self.assertTrue(entry.titleEdit.text.endswith("…"))
        entry.onTitleEdited("Renamed in the card")
        folder = entry.description["folder"]
        self.assertEqual(Scenes.readDescription(folder)["name"], "Renamed in the card")
        # the logbook refresh scheduled by the rename runs; the widgets are
        # released by Python (a deleteLater would run only at the exit of
        # the application, after Python)
        self.process()
        entry = None
        page = None
        # opening a scene replaces the scene: other data loaded meanwhile
        # are removed, the data of the scene are there once
        import SampleData
        other = SampleData.downloadSample("NGC2403")
        self.assertIsNotNone(other)
        self.assertTrue(Scenes.loadScene(folder))
        self.process()
        names = [node.GetName() for node in slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode")]
        self.assertEqual(names.count("WEIN069"), 1, names)
        self.assertNotIn("NGC2403", names)
        self.assertTrue(Scenes.deleteScene(folder))
        self.assertEqual(Scenes.listScenes(directory), [])
        os.rmdir(directory)

    def assertScrollAreasFit(self, root, where):
        """No visible scroll area clips its contents (the vertical scroll bar
        never covers them)."""
        for scrollArea in root.findChildren("QScrollArea"):
            contents = scrollArea.widget()
            if contents is None or not scrollArea.isVisible() or not contents.isVisible():
                continue
            viewport = scrollArea.viewport()
            self.assertLessEqual(contents.width, viewport.width,
                                 f"{where}: {scrollArea.objectName or scrollArea.className()} clips its contents "
                                 f"({contents.width} > {viewport.width} px)")

    def test_LargeCubeRendering(self):
        """A cube larger than the graphics card is rendered from bricks in
        memory (out of core): its state in the bar of the 3D view, without a
        pop-up."""
        volume = self.cube()
        workbench().enter()
        self.process(30)
        bar = workbench().views.bars.get(workbench().threeDKey())
        self.assertIsNotNone(bar)
        rendering = bar.renderingDisplayNode()
        self.assertIsNotNone(rendering)
        rendering.SetVisibility(True)
        self.process(20)

        # the texts of the states
        class Mapper:
            active, building, progress, pending, memory = True, True, 0.42, True, 12 * 2**30
            finest, coarsest = 1, 3

            def GetOutOfCoreFinestDrawnLevel(self):
                return self.finest

            def GetOutOfCoreCoarsestDrawnLevel(self):
                return self.coarsest

            def GetOutOfCoreActive(self):
                return self.active

            def GetOutOfCoreBuilding(self):
                return self.building

            def GetOutOfCoreBuildProgress(self):
                return self.progress

            def GetOutOfCoreRefinementPending(self):
                return self.pending

            def GetGPUMemoryInBytes(self):
                return self.memory

        mapper = Mapper()
        text, toolTip = bar.renderingStateOf(mapper)
        self.assertEqual(text, "preparing bricks 42%")
        self.assertIn("12.0 GB", toolTip)
        mapper.building = False
        text, toolTip = bar.renderingStateOf(mapper)
        self.assertEqual(text, "refining, 1/2 to 1/8 resolution")
        self.assertIn("zoom in for finer bricks", toolTip)
        mapper.pending, mapper.memory = False, 0
        mapper.finest = mapper.coarsest = 0
        text, toolTip = bar.renderingStateOf(mapper)
        self.assertEqual(text, "bricks, full resolution")
        self.assertIn("not reported", toolTip)
        mapper.finest, mapper.coarsest = 0, 2
        self.assertEqual(bar.renderingStateOf(mapper)[0], "bricks, full to 1/4 resolution")
        mapper.finest = mapper.coarsest = 2
        self.assertEqual(bar.renderingStateOf(mapper)[0], "bricks, 1/4 resolution")
        # no brick drawn yet: no resolution
        mapper.finest = mapper.coarsest = -1
        text, toolTip = bar.renderingStateOf(mapper)
        self.assertEqual(text, "bricks")
        self.assertNotIn("Resolution shown", toolTip)
        # the coarser levels do not fit in the memory (not told by the older
        # VTK of the mapper above)
        mapper.GetOutOfCoreBuildFailed = lambda: True
        text, toolTip = bar.renderingStateOf(mapper)
        self.assertEqual(text, "not enough RAM for 3D")
        self.assertIn("open a part of it", toolTip)
        # still drawn, from the levels of the previous blend mode
        mapper.finest, mapper.coarsest = 1, 2
        text, toolTip = bar.renderingStateOf(mapper)
        self.assertEqual(text, "bricks, 1/2 to 1/4 resolution")
        self.assertIn("previous kind", toolTip)
        mapper.active = False
        self.assertEqual(bar.renderingStateOf(mapper), ("", ""))
        self.assertEqual(bar.renderingStateOf(None), ("", ""))

        # the time left of the preparation of the bricks: from the rate since
        # its start, nothing before 3% and 1 s
        from AstroWorkbenchLib.Views import RemainingTime
        now = [100.]
        remaining = RemainingTime(clock=lambda: now[0])
        self.assertIsNone(remaining.update(0.))
        now[0] += 0.5
        self.assertIsNone(remaining.update(0.10))
        now[0] += 1.5
        self.assertAlmostEqual(remaining.update(0.20), 8.0)  # 0.20 in 2 s: 0.80 in 8 s
        self.assertEqual(RemainingTime.text(8.0), "about 10 s left")
        self.assertEqual(RemainingTime.text(None), "estimating the time left")
        self.assertEqual(RemainingTime.text(3), "a few seconds left")
        self.assertEqual(RemainingTime.text(83), "about 1 min 20 s left")
        self.assertEqual(RemainingTime.text(118), "about 2 min left")
        self.assertEqual(RemainingTime.text(1500), "about 25 min left")
        # a new preparation (lower progress) starts a new estimate
        self.assertIsNone(remaining.update(0.05))

        # the label of the bar in a narrow view: the state is always readable
        from AstroWorkbenchLib.Views import ElidedLabel

        label = ElidedLabel()
        versions = ["Survey_v1.2 · Surface · bricks, full to 1/2 resolution", "Survey_v1.2 · bricks, full to 1/2 resolution",
                    "Survey_v1.2 · bricks, full to 1/2", "bricks, full to 1/2"]
        label.setVersions(versions, "Survey_v1.2")
        self.assertEqual(label.text, versions[0])
        metrics = label.fontMetrics()

        def fitting(text):
            return next(width for width in range(1, 2000)
                        if metrics.elidedText(text, qt.Qt.ElideRight, width) == text)
        for version, longer in zip(versions[:3], [None] + versions[:2]):
            self.assertEqual(label.textForWidth(fitting(version)), version)
            if longer:
                self.assertEqual(label.textForWidth(fitting(longer) - 1), version)
        text = label.textForWidth(fitting(versions[2]) - 5)
        self.assertRegex(text, "^Surv.*\u2026 · bricks, full to 1/2$")
        self.assertEqual(label.textForWidth(fitting(versions[3])), versions[3])
        # another text set: the versions are not used any more
        label.text = "no data"
        self.assertEqual(label.textForWidth(2000), "no data")

        # the ring of the 3D view bar: shown while the bricks of the shown
        # cube are prepared, with the part done and the time left
        mapper = Mapper()
        mapper.progress = 0.25
        bar.volumeMapper = lambda: mapper
        try:
            bar.updateRenderingState()
            self.assertFalse(bar.progressRing.isHidden())
            self.assertAlmostEqual(bar.progressRing.fraction, 0.25)
            self.assertIn("25%", bar.progressRing.shownToolTip)
            self.assertIn("estimating the time left", bar.progressRing.shownToolTip)
            self.assertIn("preparing bricks 25%", bar.detail.text)
            mapper.progress = 0.5
            bar.updateRenderingState()
            self.assertAlmostEqual(bar.progressRing.fraction, 0.5)
            # hidden with the rendering, shown again with it
            rendering.SetVisibility(False)
            self.process(5)
            bar.refresh()
            self.assertTrue(bar.progressRing.isHidden())
            rendering.SetVisibility(True)
            self.process(5)
            bar.refresh()
            self.assertFalse(bar.progressRing.isHidden())
            # done: no ring
            mapper.building = False
            bar.updateRenderingState()
            self.assertTrue(bar.progressRing.isHidden())
            self.assertIsNone(bar.buildProgress)
        finally:
            del bar.volumeMapper
            bar.updateRenderingState()
        self.assertTrue(bar.progressRing.isHidden())

        # the cube rendered out of core by the GPU ray casting (not with the
        # CPU ray casting, e.g. without a graphics card)
        mapper = bar.volumeMapper()
        if mapper is None:
            return
        # Auto (the displayable manager): the small cube stays in core
        self.assertEqual(mapper.GetOutOfCoreMode(), mapper.OutOfCoreAuto)
        view = bar.threeDWidget.threeDView()
        view.forceRender()
        self.process(5)
        self.assertFalse(mapper.GetOutOfCoreActive())
        self.assertNotIn("bricks", bar.detail.text)
        mapper.SetOutOfCoreMode(mapper.OutOfCoreOn)

        def settled():
            view.forceRender()
            self.process(2)
            # the last part of the bar: "bricks, full resolution" (not
            # preparing, not refining)
            return bar.detail.text.split(" · ")[-1].startswith("bricks")
        self.waitUntil(settled, 30.0)
        state = bar.detail.text.split(" · ")[-1]
        self.assertTrue(state.startswith("bricks"), bar.detail.text)
        # the resolution shown is that of the bricks drawn
        self.assertEqual(state, "bricks, " + bar.resolutionText(mapper.GetOutOfCoreFinestDrawnLevel(),
                                                                mapper.GetOutOfCoreCoarsestDrawnLevel()))
        self.assertTrue(bar.detail.text.startswith(volume.GetName()))
        self.assertIn("Graphics card memory", bar.detail.toolTip)
        self.assertEqual(len(slicer.util.findChildren(slicer.util.mainWindow(), className="QMessageBox")), 0)

        # back in core: the state and its tooltip cleared
        mapper.SetOutOfCoreMode(mapper.OutOfCoreAuto)
        view.forceRender()
        self.process(5)
        self.assertNotIn("bricks", bar.detail.text)
        self.assertNotIn("Graphics card memory", bar.detail.toolTip)

    def test_OutOfCoreRendering(self):
        """A cube twice the memory set for the graphics card (Settings > 3D
        views > Graphics card memory) is rendered from bricks by itself
        (out-of-core Auto, not forced), without a pop-up and without blocking
        the interface while the bricks are prepared, and it looks as the
        same cube rendered whole.

        The memory set is SLICERASTRO_TEST_OUT_OF_CORE_MB (default 128 MB, a
        cube of 256 MB; 1024 for a cube of 2 GB, on a machine with the memory
        for it). Skipped without the GPU ray casting (e.g. macOS without a
        graphics card: the CPU ray casting)."""
        import time

        import numpy as np
        from vtk.util.numpy_support import vtk_to_numpy

        memory = int(os.environ.get("SLICERASTRO_TEST_OUT_OF_CORE_MB", "128"))
        # a spectral cube of twice that memory, float: (channels, y, x)
        scale = (memory / 128.) ** (1. / 3.)
        nx = int(round(512 * scale / 8)) * 8
        nz = 2 * memory * 2**20 // (4 * nx * nx)
        settings = qt.QSettings()
        keys = ("SlicerAstro/GPUMemoryMegabytes", "SlicerAstro/GPUMemorySetMegabytes",
                "VolumeRendering/GPUMemorySize")
        saved = {key: settings.value(key) for key in keys}
        directory = os.path.join(slicer.app.temporaryPath, "AstroWorkbenchOutOfCore")
        os.makedirs(directory, exist_ok=True)
        path = os.path.join(directory, f"outofcore_{nx}x{nx}x{nz}.fits")
        page = slicer.qSlicerAstroSettingsPage()
        try:
            page.setGPUMemoryMegabytes(memory)
            self.writeRotatingDisk(path, nx, nz)
            workbench().enter()
            self.process(30)
            # the interface while the bricks are prepared: the longest time
            # the events wait (a timer of 20 ms), from before the cube is
            # loaded: the Workbench, open, shows it by itself
            gaps, last = [], [time.perf_counter()]
            wasBuilding = [False]

            def isBuilding():
                shown = workbench().views.bars.get(workbench().threeDKey())
                current = shown.volumeMapper() if shown is not None else None
                return current is not None and bool(current.GetOutOfCoreBuilding())

            def tick():
                now, building = time.perf_counter(), isBuilding()
                # (a wait that began before is that of a cube shown, whole or
                # from bricks: the views and the panels updated; one in which
                # the preparation ends has the first drawing from the bricks,
                # timed below)
                if wasBuilding[0] and building:
                    gaps.append(now - last[0])
                wasBuilding[0] = building
                last[0] = now
            timer = qt.QTimer()
            timer.setInterval(20)
            timer.timeout.connect(tick)
            timer.start()
            # the renders too, with the one that starts the preparation
            window = workbench().views.bars.get(workbench().threeDKey()).threeDWidget.threeDView().renderWindow()
            renderStart, renders, ending = [time.perf_counter(), False], [], []

            def renderStarted(caller, event):
                renderStart[:] = [time.perf_counter(), isBuilding()]

            def renderEnded(caller, event):
                seconds = time.perf_counter() - renderStart[0]
                if isBuilding():
                    renders.append(seconds)
                elif renderStart[1]:
                    # the preparation ended in this one: the first drawing
                    # from the bricks; and the wait before it
                    ending.append(seconds)
                    if wasBuilding[0]:
                        gaps.append(renderStart[0] - last[0])
            tags = [window.AddObserver("StartEvent", renderStarted, 100.), window.AddObserver("EndEvent", renderEnded, 100.)]
            start = time.perf_counter()
            volume = slicer.util.loadVolume(path)
            self.assertIsNotNone(volume)
            self.assertEqual(volume.GetImageData().GetDimensions(), (nx, nx, nz))
            self.process(30)
            bar = workbench().views.bars.get(workbench().threeDKey())
            view = bar.threeDWidget.threeDView()
            rendering = bar.renderingDisplayNode()
            self.assertIsNotNone(rendering)
            rendering.SetVisibility(True)
            self.process(20)
            mapper = bar.volumeMapper()
            if mapper is None:
                timer.stop()
                self.skipTest("no GPU ray casting in this 3D view (the CPU ray casting is used)")
            view.forceRender()

            def complete():
                self.process(1)
                return bar.detail.text.split(" \u00b7 ")[-1].startswith("bricks")
            self.waitUntil(complete, 600.0)
            timer.stop()
            for tag in tags:
                window.RemoveObserver(tag)
            outOfCoreSeconds = time.perf_counter() - start
            self.assertTrue(bar.detail.text.split(" \u00b7 ")[-1].startswith("bricks"), bar.detail.text)
            # by itself, from the memory set
            self.assertEqual(mapper.GetOutOfCoreMode(), mapper.OutOfCoreAuto)
            self.assertTrue(mapper.GetOutOfCoreActive())
            self.assertEqual(mapper.GetMaxMemoryInBytes(), memory * 2**20)
            self.assertEqual(len(slicer.util.findChildren(slicer.util.mainWindow(), className="QMessageBox")), 0)
            self.assertGreater(len(renders), 0, "the preparation of the bricks was not seen: nothing was timed")
            longest = max(gaps + renders)
            # the first drawing from the bricks: what it takes more than the
            # next ones (the software OpenGL of the CI: a drawing takes
            # tenths of a second)
            drawings = []
            for _ in range(3):
                drawingStart = time.perf_counter()
                view.forceRender()
                drawings.append(time.perf_counter() - drawingStart)
            self.assertEqual(len(ending), 1, "the end of the preparation was not seen")
            first = ending[0]
            # the renderer that ran the test (a graphics card, or the
            # software OpenGL of the CI) and the memory its driver reports
            logging.info(f"Out of core: OpenGL renderer {slicer.qSlicerAstroSettingsPage.openGLRenderer()!r}, "
                         f"{slicer.qSlicerAstroSettingsPage.reportedGPUMemoryMegabytes():.0f} MB reported "
                         "by the driver (0: not reported)")
            logging.info(f"Out of core: {nx}x{nx}x{nz} ({2 * memory} MB) with {memory} MB set, complete in "
                         f"{outOfCoreSeconds:.1f} s; events waited {1000 * longest:.0f} ms at most "
                         f"({len(gaps)} ticks and {len(renders)} renders while the bricks were prepared); first "
                         f"drawing from the bricks {1000 * first:.0f} ms, the next {1000 * min(drawings):.0f} ms")
            self.assertLess(longest, self.OUT_OF_CORE_LONGEST_WAIT)
            self.assertLess(first - min(drawings), self.OUT_OF_CORE_LONGEST_WAIT)
            bricks = self.viewImage(view, vtk_to_numpy)

            # without shading too: for the comparison with the whole cube
            volumeProperty = rendering.GetVolumePropertyNode().GetVolumeProperty()

            def unshadedImage(ready):
                shade = volumeProperty.GetShade()
                volumeProperty.ShadeOff()
                view.forceRender()
                self.waitUntil(ready, 120.0)
                image = self.viewImage(view, vtk_to_numpy)
                volumeProperty.SetShade(shade)
                view.forceRender()
                self.waitUntil(ready, 120.0)
                return image
            unshadedBricks = unshadedImage(complete)

            # hidden, the cube leaves the memory of the graphics card to the
            # others; shown again, its bricks are sent again, not prepared again
            texture = mapper.GetVolumeTexture()
            self.assertGreater(texture.GetOutOfCoreResidentBytes(), 0)
            rendering.SetVisibility(False)
            self.process(5)
            self.assertEqual(texture.GetOutOfCoreResidentBytes(), 0)
            rendering.SetVisibility(True)
            view.forceRender()
            self.assertFalse(mapper.GetOutOfCoreBuilding(), "the bricks are prepared again")
            self.waitUntil(complete, 120.0)
            self.assertGreater(texture.GetOutOfCoreResidentBytes(), 0)
            again = self.viewImage(view, vtk_to_numpy)
            self.assertLess(np.abs(again.astype(np.int16) - bricks).mean(), 0.1)

            # the same cube whole: memory for it
            page.setGPUMemoryMegabytes(8 * memory)
            view.forceRender()
            self.process(5)

            def inCore():
                view.forceRender()
                self.process(2)
                return not mapper.GetOutOfCoreActive() and "bricks" not in bar.detail.text
            inCoreStart = time.perf_counter()
            self.waitUntil(inCore, 120.0)
            self.assertFalse(mapper.GetOutOfCoreActive())
            logging.info(f"Out of core: the same cube whole in {time.perf_counter() - inCoreStart:.1f} s")
            whole = self.viewImage(view, vtk_to_numpy)
            unshadedWhole = unshadedImage(inCore)

            # the view without the cube
            rendering.SetVisibility(False)
            self.process(5)
            empty = self.viewImage(view, vtk_to_numpy).astype(np.int16)

            # The cube is drawn, and the two agree at the resolution of the
            # screen. Bricks are averaged where a pixel covers several voxels,
            # so the noise of single voxels in the shading differs: the cube is
            # compared in blocks of 4 x 4 pixels.
            bricks, whole = bricks.astype(np.int16), whole.astype(np.int16)
            drawn = np.abs(whole - empty).max(axis=-1) > 2
            self.assertGreater(drawn.mean(), 0.01, "nothing drawn")
            self.assertLess(drawn.mean(), 0.9)
            # the empty sky stays empty: no haze of the noise
            haze = np.abs((bricks - empty)[~drawn].mean(axis=0)).max()

            def blocks(image):
                rows, columns = image.shape[0] // 4 * 4, image.shape[1] // 4 * 4
                return image[:rows, :columns].reshape(rows // 4, 4, columns // 4, 4, -1).mean(axis=(1, 3))
            difference = np.abs(blocks(bricks) - blocks(whole)).max(axis=-1)
            cube = blocks(drawn[..., None].astype(float))[..., 0] > 0.5
            mean = difference[cube].mean()
            p99 = np.percentile(difference[cube], 99)
            logging.info(f"Out of core against whole (0-255): haze on the sky {haze:.2f}, cube mean {mean:.2f}, "
                         f"99th percentile {p99:.1f}; {100 * drawn.mean():.0f}% of the view drawn")
            self.assertLess(haze, self.OUT_OF_CORE_HAZE)
            self.assertLess(mean, self.OUT_OF_CORE_MEAN_DIFFERENCE)
            self.assertLess(p99, self.OUT_OF_CORE_P99_DIFFERENCE)
            # without shading: the opacity, the colors and the position
            difference = np.abs(blocks(unshadedBricks) - blocks(unshadedWhole)).max(axis=-1)[cube]
            mean, p99 = difference.mean(), np.percentile(difference, 99)
            logging.info(f"Out of core against whole, without shading: cube mean {mean:.2f}, 99th percentile {p99:.1f}")
            self.assertLess(mean, self.OUT_OF_CORE_UNSHADED_MEAN_DIFFERENCE)
            self.assertLess(p99, self.OUT_OF_CORE_UNSHADED_P99_DIFFERENCE)
        finally:
            for key, value in saved.items():
                if value is None:
                    settings.remove(key)
                else:
                    settings.setValue(key, value)
            slicer.qSlicerAstroSettingsPage.applySettings()
            slicer.mrmlScene.Clear(0)
            if os.path.exists(path):
                os.remove(path)

    # Limits of test_OutOfCoreRendering, from the measures the test logs with
    # software OpenGL: haze 0.01 (3.2 with the noise of the voxels instead of
    # that of the values the rays sample), cube 24 and 56. The noise of the
    # cube is independent in each voxel, the worst case: whole, it roughens
    # the shading of the surfaces; bricks average it and look smoother.
    OUT_OF_CORE_LONGEST_WAIT = 0.5  # s
    OUT_OF_CORE_HAZE = 0.5
    OUT_OF_CORE_MEAN_DIFFERENCE = 32.
    OUT_OF_CORE_P99_DIFFERENCE = 75.
    # Without shading that difference is gone: 8 and 24. The bricks 2 pixels
    # off give 17 and 85, 20% less opacity 29 and 44, half of the cube missing
    # 73 and 196.
    OUT_OF_CORE_UNSHADED_MEAN_DIFFERENCE = 13.
    OUT_OF_CORE_UNSHADED_P99_DIFFERENCE = 36.

    def test_CubeMemory(self):
        """The segment editor reads the cube it edits without a copy: the
        aligned source volume of Slicer shares the voxels of a cube aligned
        with its segmentation, and resamples a cube that is not (here: moved
        by a transform). The copy doubled the memory of a cube from the
        moment it was the active dataset (the Masks section of the Workbench
        follows the active dataset; its threshold effect reads the range of
        the source volume). On Linux, the memory of the process does not
        grow when the editor reads a cube of 512 MB. This is a change of the
        3D Slicer of SlicerAstroApp: in 3D Slicer the editor reads a copy,
        with the same values."""
        import numpy as np
        import vtk
        from vtk.util.numpy_support import vtk_to_numpy

        def address(imageData):
            return vtk_to_numpy(imageData.GetPointData().GetScalars()).__array_interface__["data"][0]

        def residentMegabytes():
            try:
                with open("/proc/self/status") as f:
                    for line in f:
                        if line.startswith("VmRSS:"):
                            return int(line.split()[1]) / 1024.
            except OSError:
                pass
            return None

        nx, nz = 512, 512
        directory = os.path.join(slicer.app.temporaryPath, "AstroWorkbenchMemory")
        os.makedirs(directory, exist_ok=True)
        path = os.path.join(directory, f"memory_{nx}x{nx}x{nz}.fits")
        editor = None
        try:
            self.writeRotatingDisk(path, nx, nz)
            volume = slicer.util.loadVolume(path, properties={"show": False})
            self.assertIsNotNone(volume)
            cubeMegabytes = volume.GetImageData().GetActualMemorySize() / 1024.
            self.process(5)
            before = residentMegabytes()

            # the editor of a segmentation of the cube, with the threshold
            # effect (it reads the range of the source volume)
            segmentationNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentationNode")
            segmentationNode.SetReferenceImageGeometryParameterFromVolumeNode(volume)
            segmentationNode.GetSegmentation().AddEmptySegment("source")
            editorNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentEditorNode")
            editor = slicer.qMRMLSegmentEditorWidget()
            editor.setMRMLScene(slicer.mrmlScene)
            editor.setMRMLSegmentEditorNode(editorNode)
            editor.setSegmentationNode(segmentationNode)
            editor.setSourceVolumeNode(volume)
            editor.setActiveEffectByName("Threshold")
            effect = editor.activeEffect()
            self.assertIsNotNone(effect)
            source = effect.sourceVolumeImageData()
            self.process(5)
            after = residentMegabytes()
            if before is not None:
                logging.info(f"Segment editor on a cube of {cubeMegabytes:.0f} MB: the process grew by "
                             f"{after - before:.0f} MB")
            # the cube itself
            self.assertEqual(source.GetDimensions(), volume.GetImageData().GetDimensions())
            if inSlicerAstroApp():
                self.assertEqual(address(source), address(volume.GetImageData()))
                if before is not None:
                    self.assertLess(after - before, 0.25 * cubeMegabytes)
            else:
                np.testing.assert_array_equal(vtk_to_numpy(source.GetPointData().GetScalars()),
                                              vtk_to_numpy(volume.GetImageData().GetPointData().GetScalars()))

            # moved by a transform: resampled into the geometry of the
            # segmentation (a new image), with the values of the cube
            transform = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLLinearTransformNode")
            matrix = vtk.vtkMatrix4x4()
            matrix.SetElement(0, 3, 2 * volume.GetSpacing()[0])
            transform.SetMatrixTransformToParent(matrix)
            volume.SetAndObserveTransformNodeID(transform.GetID())
            self.process(5)
            moved = effect.sourceVolumeImageData()
            self.assertNotEqual(address(moved), address(volume.GetImageData()))
            values = vtk_to_numpy(volume.GetImageData().GetPointData().GetScalars())
            movedValues = vtk_to_numpy(moved.GetPointData().GetScalars())
            self.assertEqual(movedValues.shape, values.shape)
            self.assertAlmostEqual(float(np.nanmax(movedValues)), float(np.nanmax(values)), places=3)
        finally:
            if editor is not None:
                editor.setActiveEffect(None)
                editor.setMRMLSegmentEditorNode(None)
                editor.deleteLater()
            slicer.mrmlScene.Clear(0)
            if os.path.exists(path):
                os.remove(path)

    def writeRotatingDisk(self, path, nx, nz):
        """A float FITS cube (nz channels of nx x nx) of an inclined rotating
        HI disk in noise (sigma 1 mJy/beam), with a blank (NaN) strip on the
        left edge (the edge of a primary beam)."""
        import numpy as np

        rng = np.random.default_rng(1)
        y, x = np.mgrid[0:nx, 0:nx].astype(np.float32)
        x = (x - nx / 2) / (nx / 2)
        y = (y - nx / 2) / (nx / 2)
        inclination, angle = np.radians(60.), np.radians(30.)
        xr = x * np.cos(angle) + y * np.sin(angle)
        yr = (-x * np.sin(angle) + y * np.cos(angle)) / np.cos(inclination)
        radius = np.hypot(xr, yr)
        # flat rotation curve beyond 0.15 of the field, 200 km/s
        rotation = 200. * np.minimum(radius / 0.15, 1.)
        velocity = rotation * np.sin(inclination) * np.divide(xr, radius, out=np.zeros_like(xr), where=radius > 0)
        surface = np.where(radius < 0.8, np.exp(-radius / 0.4), 0.).astype(np.float32)
        channels = np.linspace(-250., 250., nz, dtype=np.float32)
        blank = slice(0, nx // 8)
        cards = [("CTYPE1", "RA---SIN"), ("CRVAL1", 180.), ("CDELT1", -0.0005), ("CRPIX1", nx / 2), ("CUNIT1", "deg"),
                 ("CTYPE2", "DEC--SIN"), ("CRVAL2", 30.), ("CDELT2", 0.0005), ("CRPIX2", nx / 2), ("CUNIT2", "deg"),
                 ("CTYPE3", "VRAD"), ("CRVAL3", float(channels[0]) * 1000.),
                 ("CDELT3", float(channels[1] - channels[0]) * 1000.), ("CRPIX3", 1.), ("CUNIT3", "m/s"),
                 ("RESTFREQ", 1.420405752E9), ("SPECSYS", "BARYCENT"), ("RADESYS", "FK5"), ("EQUINOX", 2000.),
                 ("BUNIT", "JY/BEAM"), ("BMAJ", 0.0015), ("BMIN", 0.0015), ("BPA", 0.), ("OBJECT", "OUTOFCORE")]

        def card(key, value):
            if isinstance(value, bool):
                text = ("T" if value else "F").rjust(20)
            elif isinstance(value, float):
                text = repr(value).upper().rjust(20)
            elif isinstance(value, int):
                text = str(value).rjust(20)
            else:
                text = ("'" + value.ljust(8) + "'").ljust(20)
            return f"{key:8s}= {text}"[:80].ljust(80)
        header = [("SIMPLE", True), ("BITPIX", -32), ("NAXIS", 3), ("NAXIS1", nx), ("NAXIS2", nx), ("NAXIS3", nz)]
        text = "".join(card(*c) for c in header + cards) + "END".ljust(80)
        text += " " * (-len(text) % 2880)
        written = 0
        with open(path, "wb") as f:
            f.write(text.encode("ascii"))
            for k in range(nz):
                plane = rng.normal(0., 0.001, (nx, nx)).astype(np.float32)
                # line of 15 km/s dispersion, 20 mJy/beam peak
                plane += 0.02 * surface * np.exp(-0.5 * ((velocity - channels[k]) / 15.) ** 2)
                plane[:, blank] = np.nan
                payload = plane.astype(">f4").tobytes()
                f.write(payload)
                written += len(payload)
            f.write(b"\0" * (-written % 2880))

    def test_SegmentationOverBricks(self):
        """The surfaces of a mask over its cube rendered from bricks (out of
        core): as over the cube rendered whole, opaque and translucent, zoomed
        in and after an edit of a segment; the edit does not prepare the
        bricks again, and picking finds the same surface."""
        import AstroSampleData
        import numpy as np
        import vtk
        from vtk.util.numpy_support import vtk_to_numpy

        logic = AstroSampleData.AstroSampleDataLogic()
        workbench().enter()
        self.process()
        cube = logic.downloadSample("WEIN069")
        logic.downloadSample("WEIN069_MASK")
        mask = slicer.util.getFirstNodeByClassByName("vtkMRMLSegmentationNode", "WEIN069_mask")
        self.assertIsNotNone(mask)
        slicer.util.selectModule("AstroWorkbench")
        workbench().activate(cube)
        self.process(30)
        bar = workbench().views.bars.get(workbench().threeDKey())
        bar.renderingDisplayNode().SetVisibility(True)
        self.process(20)
        mapper = bar.volumeMapper()
        if mapper is None:
            self.skipTest("no GPU ray casting in this 3D view (the CPU ray casting is used)")
        view = bar.threeDWidget.threeDView()
        mask.CreateClosedSurfaceRepresentation()
        display = mask.GetDisplayNode()
        display.SetVisibility(True)

        def bricks():
            view.forceRender()
            self.process(1)
            return (mapper.GetOutOfCoreActive() and not mapper.GetOutOfCoreBuilding()
                    and not mapper.GetOutOfCoreRefinementPending())

        def images():
            """The view with the cube whole and from bricks, and the depth of
            the surface in the middle of the segments (picking)."""
            mapper.SetOutOfCoreMode(mapper.OutOfCoreOff)
            whole = self.viewImage(view, vtk_to_numpy).astype(np.int16)
            self.assertFalse(mapper.GetOutOfCoreActive())
            wholeDepth = depths()
            mapper.SetOutOfCoreMode(mapper.OutOfCoreOn)
            self.waitUntil(bricks, 60.0)
            self.assertTrue(bricks(), "the bricks are not complete")
            drawn = self.viewImage(view, vtk_to_numpy).astype(np.int16)
            return whole, drawn, wholeDepth, depths()

        def depths():
            """The depth buffer, which picking reads."""
            window = view.renderWindow()
            width, height = window.GetSize()
            values = vtk.vtkFloatArray()
            window.GetZbufferData(0, 0, width - 1, height - 1, values)
            return vtk_to_numpy(values).copy()

        def compare(name):
            whole, drawn, wholeDepth, drawnDepth = images()
            difference = np.abs(whole - drawn)
            surface = wholeDepth < 1.0
            logging.info(f"Segments over bricks, {name}: difference per channel (0-255) mean "
                         f"{difference.mean():.4f}, max {difference.max()}; surfaces on "
                         f"{100 * surface.mean():.1f}% of the view, depth {np.abs(wholeDepth - drawnDepth).max():.2e}")
            self.assertLess(difference.mean(), 0.1, name)
            self.assertLess(np.percentile(difference, 99.9), 8, name)
            self.assertLess(np.abs(wholeDepth - drawnDepth).max(), 1e-4, name)
            return drawn, surface

        try:
            display.SetVisibility3D(False)
            self.process(5)
            without, frame = compare("cube only")
            display.SetVisibility3D(True)
            self.process(5)
            display.SetOpacity3D(1.0)
            opaque, surface = compare("opacity 1")
            # (the box and the axes have a depth too)
            self.assertGreater(surface.mean(), frame.mean() + 0.005, "no surface drawn")
            display.SetOpacity3D(0.5)
            translucent, _ = compare("opacity 0.5")
            # the surfaces are seen, and the cube through the translucent ones
            self.assertGreater(np.abs(opaque - without).mean(), 0.1)
            self.assertGreater(np.abs(translucent - without).mean(), 0.05)
            self.assertGreater(np.abs(translucent - opaque).mean(), 0.05)

            camera = slicer.modules.cameras.logic().GetViewActiveCameraNode(view.mrmlViewNode())
            camera.GetCamera().Zoom(2.5)
            camera.Modified()
            compare("opacity 0.5, zoomed in")
            camera.GetCamera().Zoom(1 / 2.5)
            camera.Modified()

            # half of the first segment erased: its surface follows
            segmentId = mask.GetSegmentation().GetNthSegmentID(0)

            def points():
                surface = vtk.vtkPolyData()
                mask.GetClosedSurfaceRepresentation(segmentId, surface)
                return surface.GetNumberOfPoints()
            before = points()
            labels = slicer.util.arrayFromSegmentBinaryLabelmap(mask, segmentId, cube)
            labels[:, :, :int(np.median(np.nonzero(labels)[2]))] = 0
            slicer.util.updateSegmentBinaryLabelmapFromArray(labels, mask, segmentId, cube)
            mask.CreateClosedSurfaceRepresentation()
            for _ in range(10):
                view.forceRender()
                self.assertFalse(mapper.GetOutOfCoreBuilding(), "the bricks are prepared again")
                self.assertTrue(mapper.GetOutOfCoreActive())
                self.process(2)
            self.assertLess(points(), 0.8 * before)
            edited, _ = compare("edited, opacity 0.5")
            self.assertGreater(np.abs(edited - translucent).mean(), 0.01)
        finally:
            mapper.SetOutOfCoreMode(mapper.OutOfCoreAuto)

    def viewImage(self, view, vtk_to_numpy):
        """The pixels of a 3D view (rows, columns, RGB)."""
        import vtk

        view.forceRender()
        grab = vtk.vtkWindowToImageFilter()
        grab.SetInput(view.renderWindow())
        grab.SetInputBufferTypeToRGB()
        grab.ReadFrontBufferOff()
        grab.Update()
        image = grab.GetOutput()
        width, height, _ = image.GetDimensions()
        return vtk_to_numpy(image.GetPointData().GetScalars()).reshape(height, width, 3).copy()

    def test_ScrollAreasFit(self):
        """On a short window (vertical scroll bars shown), the scroll areas of
        the Workbench and of the SlicerAstro module panels are wide enough for
        their contents and the scroll bar."""
        volume = self.cube()
        mainWindow = slicer.util.mainWindow()
        size = mainWindow.size
        mainWindow.resize(1400, 600)
        try:
            # classic Slicer: the module panels
            for module in ("AstroVolume", "AstroSmoothing", "AstroMasking", "AstroMomentMaps", "AstroProfiles",
                           "AstroStatistics", "AstroPVSlice", "AstroPVDiagram", "AstroReproject"):
                slicer.util.selectModule(module)
                self.process(10)
                panel = mainWindow.findChild("QDockWidget", "PanelDockWidget")
                self.assertScrollAreasFit(panel, module)
            workbench().enter()
            self.process(30)
            for page in ("data", "scenes"):
                workbench().rail.buttons[page].click()
                self.process(10)
                self.assertScrollAreasFit(mainWindow, f"drawer {page}")
            workbench().rail.buttons["data"].click()
            inspector = workbench().inspector
            for index, name in enumerate(("Inspect", "Display", "3D", "Contours", "Mask", "Sources", "Process", "Model")):
                inspector.tabs[name].click()
                self.process(10)
                self.assertScrollAreasFit(inspector, f"inspector {name}")
            inspector.tabs["Process"].click()
            for index, button in enumerate(inspector.stepButtons):
                button.click()
                self.process(10)
                self.assertScrollAreasFit(inspector, f"process step {index}")
        finally:
            mainWindow.resize(size)

    def test_LayoutsAndPlot(self):
        """The layout buttons of the header (one checked, following the
        layout); the layout with a plot shows the profiles of the cube (none
        before one is computed) in a plot view with a view bar and the dark
        view colours, restored when leaving the Workbench."""
        volume = self.cube()
        slicer.app.applicationLogic().GetSelectionNode().SetActiveVolumeID(volume.GetID())
        workbench().enter()
        self.process(30)
        switch = workbench().header.layoutButton
        layoutManager = slicer.app.layoutManager()
        layouts = workbench().layouts()
        self.assertEqual(switch.count(), 6)
        self.assertEqual(layouts[4], slicer.vtkMRMLLayoutNode.SlicerLayoutConventionalView)
        self.assertEqual(layouts[5], slicer.vtkMRMLLayoutNode.SlicerLayoutDual3DView)
        for index in range(switch.count()):
            switch.button(index).click()
            self.process(20)
            self.assertEqual(layoutManager.layoutLogic().GetLayoutNode().GetViewArrangement(), layouts[index])
            self.assertEqual(switch.currentIndex, index)
            self.assertEqual([button.checked for button in switch.buttons],
                             [i == index for i in range(switch.count())])
        # a layout changed by another module (e.g. the 3D view above three
        # slice views of Moment maps): its button is checked; a layout not
        # in the switch: none
        layoutManager.setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutFourUpView)
        self.process(20)
        self.assertEqual(switch.currentIndex, 2)
        layoutManager.setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutConventionalView)
        self.process(20)
        self.assertEqual(switch.currentIndex, 4)
        self.assertTrue(switch.button(4).checked)
        self.assertTrue(workbench().fourViews())
        layoutManager.setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutOneUpGreenSliceView)
        self.process(20)
        self.assertEqual(switch.currentIndex, -1)
        self.assertFalse(any(button.checked for button in switch.buttons))
        switch.button(3).click()
        self.process(20)
        self.assertEqual(layoutManager.layoutLogic().GetLayoutNode().GetViewArrangement(), layouts[3])
        # the plot: empty (the view colour of the theme) until a profile of
        # the cube is computed
        plotWidget = layoutManager.plotWidget(0)
        self.assertIsNotNone(plotWidget)
        self.assertFalse(plotWidget.plotController().visible)
        self.assertIn("Plot0", workbench().views.bars)
        self.assertFalse(plotWidget.mrmlPlotViewNode().GetPlotChartNodeID())
        renderer = plotWidget.plotView().chart().GetScene().GetRenderer()
        from AstroWorkbenchLib.Views import viewColor
        viewColour = qt.QColor(viewColor("view"))
        self.assertEqual(tuple(round(value * 255) for value in renderer.GetBackground()),
                         (viewColour.red(), viewColour.green(), viewColour.blue()))
        # a profile computed in Profiles: in the plot view
        slicer.util.selectModule("AstroProfiles")
        profiles = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLAstroProfilesParametersNode")
        profiles.SetInputVolumeNodeID(volume.GetID())
        panel = slicer.modules.astroprofiles.widgetRepresentation()
        slicer.util.findChild(panel, "ApplyButton").click()
        slicer.qSlicerAstroBackgroundRunner().waitForJobs()
        self.wait()
        chart = slicer.mrmlScene.GetNodeByID(plotWidget.mrmlPlotViewNode().GetPlotChartNodeID() or "")
        self.assertIsNotNone(chart)
        self.assertEqual(chart.GetName(), "ProfileChart")
        background = plotWidget.plotView().chart().GetBackgroundBrush().GetColorObject()
        self.assertEqual((background.GetRed(), background.GetGreen(), background.GetBlue()),
                         (viewColour.red(), viewColour.green(), viewColour.blue()))
        # another chart in the plot view (e.g. the rings of Modeling) is kept
        # by the Workbench (not replaced by the profiles or by nothing)
        other = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLPlotChartNode", "OtherChart")
        plotWidget.mrmlPlotViewNode().SetPlotChartNodeID(other.GetID())
        workbench().refresh()
        self.process(20)
        self.assertEqual(plotWidget.mrmlPlotViewNode().GetPlotChartNodeID(), other.GetID())
        plotWidget.mrmlPlotViewNode().SetPlotChartNodeID(chart.GetID())
        slicer.mrmlScene.RemoveNode(other)
        # "Open in plot view" of Profiles: the layout with a plot (3 views)
        layoutManager.setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutFourUpView)
        self.process(20)
        slicer.util.findChild(panel, "PlotViewButton").click()
        self.process(20)
        self.assertEqual(layoutManager.layoutLogic().GetLayoutNode().GetViewArrangement(), workbench().PLOT_VIEWS)
        self.assertEqual(switch.currentIndex, 3)
        # a layout set elsewhere (maximized plot): no button checked; back
        layoutManager.setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutOneUpPlotView)
        self.process(20)
        self.assertEqual(switch.currentIndex, -1)
        self.assertFalse(any(button.checked for button in switch.buttons))
        layoutManager.setLayout(workbench().PLOT_VIEWS)
        self.process(20)
        self.assertEqual(switch.currentIndex, 3)
        # leaving the Workbench: Slicer's plot colours and controller
        workbench().exit()
        self.process(20)
        background = plotWidget.plotView().chart().GetBackgroundBrush().GetColorObject()
        self.assertNotEqual((background.GetRed(), background.GetGreen(), background.GetBlue()), (7, 10, 18))
        self.assertTrue(plotWidget.plotController().visible)

    def test_InspectorWidth(self):
        """Every tab of the inspector fits its minimum width (nothing clipped
        on the right) and the dataset card fits the drawer."""
        self.cube()
        workbench().enter()
        self.process(30)
        mainWindow = slicer.util.mainWindow()
        inspector = workbench().inspector
        right = mainWindow.findChild("QDockWidget", "WorkbenchInspector")
        mainWindow.resizeDocks([right], [inspector.minimumWidth], qt.Qt.Horizontal)
        self.process(20)
        self.assertEqual(len(inspector.tabs), 10)
        for name in inspector.tabs:
            inspector.tabs[name].click()
            self.process(30)
            self.assertLessEqual(inspector.minimumSizeHint.width(), inspector.minimumWidth + 1, name)
            self.assertLessEqual(right.width, inspector.minimumWidth + 1, name)
            # (the name of the open tab is not cut)
            for button in inspector.tabs.values():
                self.assertGreaterEqual(button.width, button.sizeHint.width(), name)
            for scroll in inspector.findChildren("QScrollArea"):
                if scroll.isVisibleTo(inspector) and scroll.widget() is not None:
                    self.assertLessEqual(scroll.widget().width, scroll.viewport().width + 1, name)

    def test_InspectTabs(self):
        """Inspect (the facts and the header), Display, 3D and Contours are
        tabs of their own, each with its section; the selector of the
        inspected data is above their pages only; the 3D tab of a 2D map
        says it is for cubes."""
        volume = self.cube()
        workbench().enter()
        self.process(30)
        inspector = workbench().inspector
        # 2D Display and 3D Display: the long names when there is room, else
        # 2D and 3D; the tabs fit the bar
        inspector.tabs["Display"].click()
        self.process(5)
        self.assertIn(inspector.tabs["Display"].text, ("2D Display", "2D"))
        self.assertIn(inspector.tabs["3D"].text, ("3D Display", "3D"))
        # (the tooltips are wrapped in a paragraph, to break their lines)
        self.assertIn("3D Display: ", inspector.tabs["3D"].toolTip)
        tabsLayout = inspector.tabBar.layout()
        margins = tabsLayout.contentsMargins  # a method with Qt 5
        margins = margins() if callable(margins) else margins
        needed = (sum(button.sizeHint.width() for button in inspector.tabs.values())
                  + tabsLayout.spacing * (len(inspector.tabs) - 1))
        self.assertLessEqual(needed, inspector.tabBar.width - margins.left() - margins.right())
        sections = {"Inspect": inspector.infoWidget, "Display": inspector.displayWidget,
                    "3D": inspector.renderingWidget, "Contours": inspector.contoursWidget}
        for name, section in sections.items():
            inspector.tabs[name].click()
            self.process(5)
            self.assertTrue(section.isVisible(), name)
            for other, otherSection in sections.items():
                if other != name:
                    self.assertFalse(otherSection.isVisible(), f"{other} in {name}")
        # the selector of the data: above Inspect, Display, 3D and Contours,
        # when the dataset has products
        inspector.inspectFamily = 2
        for name in sections:
            inspector.tabs[name].click()
            self.process(2)
            self.assertTrue(inspector.inspectHeader.isVisible(), name)
        inspector.tabs["Mask"].click()
        self.process(2)
        self.assertFalse(inspector.inspectHeader.isVisible())
        inspector.inspectFamily = 1
        # a 2D map: no 3D rendering, a note
        image = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLAstroVolumeNode", "map_tabs")
        image.SetAttribute("SlicerAstro.NAXIS", "2")
        # the refresh scheduled by the new node first: it inspects the dataset
        # again (on a slow machine it came after the map was inspected)
        self.waitUntil(lambda: not workbench().refreshTimer.isActive())
        self.process(5)
        inspector.inspect(image)
        inspector.tabs["3D"].click()
        self.process(5)
        self.assertFalse(inspector.renderingWidget.isVisible())
        self.assertTrue(inspector.renderingEmpty.isVisible())
        self.assertIn("data cubes", inspector.renderingEmpty.text)
        inspector.inspect(volume)
        self.process(5)
        self.assertTrue(inspector.renderingWidget.isVisible())
        self.assertFalse(inspector.renderingEmpty.isVisible())
        slicer.mrmlScene.RemoveNode(image)
        workbench().exit()

    def checkEditAndUndo(self, masks, segmentID):
        """A lasso drawn with the mouse in a slice view is an edit of the Mask
        tab: its Undo and Redo take it back and do it again. The editor of the
        Segment Editor module, which exists too (hidden), keeps the mask but
        not the effect: with the effect it took the mouse events first, and
        the edits were in its undo history (Undo of the Mask tab: disabled)."""
        import time

        editor = masks.segmentEditor()
        module = slicer.modules.segmenteditor.widgetRepresentation().self().editor
        self.assertNotEqual(module.mrmlSegmentEditorNode(), editor.mrmlSegmentEditorNode())
        self.assertEqual(module.mrmlSegmentEditorNode().GetSegmentationNode(), masks.maskNode())
        undo, redo = (slicer.util.findChild(masks, name) for name in ("UndoButton", "RedoButton"))
        layoutManager = slicer.app.layoutManager()
        view = next(layoutManager.sliceWidget(name).sliceView() for name in layoutManager.sliceViewNames()
                    if layoutManager.sliceWidget(name).isVisible())
        volume = editor.sourceVolumeNode()

        def voxels():
            return int((slicer.util.arrayFromSegmentBinaryLabelmap(masks.maskNode(), segmentID, volume) != 0).sum())

        editor.setActiveEffectByName("AstroCloudLasso")
        self.process(5)
        self.assertIsNotNone(editor.activeEffect())
        self.assertIsNone(module.activeEffect())
        editor.mrmlSegmentEditorNode().SetSourceVolumeIntensityMask(False)
        before = voxels()
        interactor = view.interactorStyle().GetInteractor()
        width, height = view.renderWindow().GetSize()
        radius = min(width, height) / 4
        points = [(int(width / 2 + radius * math.cos(math.pi * i / 12)),
                   int(height / 2 + radius * math.sin(math.pi * i / 12))) for i in range(25)]
        interactor.SetEventInformation(points[0][0], points[0][1], 0, 0, chr(0), 0, None)
        interactor.MouseMoveEvent()
        interactor.LeftButtonPressEvent()
        for x, y in points[1:]:
            interactor.SetEventInformation(x, y, 0, 0, chr(0), 0, None)
            interactor.MouseMoveEvent()
        interactor.LeftButtonReleaseEvent()
        self.process(5)
        after = voxels()
        self.assertGreater(after, before)
        self.assertTrue(undo.isEnabled())
        undo.click()
        self.process(5)
        self.assertEqual(voxels(), before)
        self.assertTrue(redo.isEnabled())
        redo.click()
        self.process(5)
        self.assertEqual(voxels(), after)
        # their keys, also when a view has the focus
        mainWindow = slicer.util.mainWindow()
        for key, modifier, expected in ((qt.Qt.Key_Z, qt.Qt.ControlModifier, before),
                                        (qt.Qt.Key_Y, qt.Qt.NoModifier, after),
                                        (qt.Qt.Key_Z, qt.Qt.NoModifier, before)):
            # (the window active: it is late under Xvfb)
            end = time.monotonic() + 10.
            while (qt.QGuiApplication.focusWindow() != mainWindow.windowHandle()
                   or qt.QApplication.activeWindow() != mainWindow) and time.monotonic() < end:
                mainWindow.activateWindow()
                self.process(5)
            if qt.QApplication.activeWindow() != mainWindow and hasattr(qt.QApplication, "setActiveWindow"):
                # the system gives the focus to no window of the application
                # (tests run in the background, e.g. on the Macs of the
                # dashboard): the active window for the application only
                qt.QApplication.setActiveWindow(mainWindow)
                self.process(5)
            self.assertEqual(qt.QApplication.activeWindow(), mainWindow)
            for eventType in (qt.QEvent.KeyPress, qt.QEvent.KeyRelease):
                slicer.app.sendEvent(view, qt.QKeyEvent(eventType, key, modifier))
            self.process(5)
            self.assertEqual(voxels(), expected)
        redo.click()
        self.process(5)
        editor.setActiveEffect(None)
        self.process(5)

    def test_MaskEditing(self):
        """The Mask tab shows the Masks section (always there); Edit shows the
        Segment Editor with the effects in a bar of the section and the
        segments of the section only; an effect widens the panel for its
        options and the width comes back without effect; leaving the tab
        ends the editing."""
        volume = self.cube()
        workbench().enter()
        self.process(30)
        mainWindow = slicer.util.mainWindow()
        inspector = workbench().inspector
        dock = mainWindow.findChild("QDockWidget", "WorkbenchInspector")
        mainWindow.resizeDocks([dock], [inspector.minimumWidth], qt.Qt.Horizontal)
        self.process(20)
        width = dock.width
        masks = inspector.masksWidget
        self.assertFalse(inspector.tabs["Mask"].isHidden())
        inspector.tabs["Mask"].click()
        self.process(10)
        self.assertEqual(inspector.stack.currentIndex, 3)
        self.assertTrue(inspector.stack.currentWidget().isAncestorOf(masks))
        # the copy to other data is hidden for now
        self.assertTrue(slicer.util.findChild(masks, "MasksCopyRow").isHidden())
        # the list does not measure all its rows at each signal of a segment
        # (seconds to hide a mask of many sources): rows of one height
        table = slicer.util.findChild(masks, "MasksTable").tableWidget()
        rows = table.verticalHeader()
        self.assertEqual(rows.sectionResizeMode(0), qt.QHeaderView.Fixed)
        self.assertEqual(table.horizontalHeader().resizeContentsPrecision(), 0)
        slicer.util.findChild(masks, "MasksEdit").click()
        self.process(20)
        self.assertTrue(masks.isEditing())
        editor = masks.segmentEditor()
        effects = slicer.util.findChild(masks, "MasksEffects")
        self.assertFalse(effects.isHidden())
        # (the effect buttons are moved from the editor to the bar of the section)
        self.assertTrue(effects.isAncestorOf(slicer.util.findChild(masks, "EffectsGroupBox")))
        # Undo and Redo of the editor, labelled, in the title row of the effects
        for name, text in (("UndoButton", "Undo"), ("RedoButton", "Redo")):
            button = slicer.util.findChild(masks, name)
            self.assertTrue(effects.isAncestorOf(button))
            self.assertTrue(button.isVisibleTo(effects))
            self.assertEqual(button.text, text)
            self.assertEqual(button.toolButtonStyle, qt.Qt.ToolButtonTextBesideIcon)
        self.assertLess(slicer.util.findChild(masks, "UndoButton").mapTo(effects, qt.QPoint(0, 0)).y(),
                        slicer.util.findChild(masks, "EffectsGroupBox").mapTo(effects, qt.QPoint(0, 0)).y())
        self.assertTrue(slicer.util.findChild(editor, "SegmentsTableResizableFrame").isHidden())
        # effects of no use on masks are not offered; Threshold without the
        # local histogram; Margin and Hollow in pixels
        order = list(editor.effectNameOrder())
        for name in ("Scissors", "Mask volume", "Level tracing"):
            self.assertNotIn(name, order)
        self.assertIn("Paint", order)
        thresholdOptions = editor.effectByName("Threshold").optionsFrame()
        histogram = thresholdOptions.findChildren("ctkTransferFunctionView")[0]
        self.assertFalse(histogram.isVisibleTo(thresholdOptions))
        self.assertGreaterEqual(thresholdOptions.findChildren("ctkRangeWidget")[0].decimals, 2)
        for name, parameter in (("Margin", "MarginSizeMm"), ("Hollow", "ShellThicknessMm"),
                                ("Smoothing", "KernelSizeMm"), ("Smoothing", "GaussianStandardDeviationMm")):
            spinBox = slicer.util.findChild(editor.effectByName(name).optionsFrame(), f"AstroPixels_{parameter}")
            self.assertEqual(spinBox.suffix, " px", name)
            spinBox.value = 4
            self.assertAlmostEqual(editor.effectByName(name).doubleParameter(parameter), 4.0)
        # Paint and Erase: a sphere brush 2 px across (absolute), in the 3D
        # views too; its diameter in pixels
        paint = editor.effectByName("Paint")
        self.assertEqual(paint.integerParameter("BrushDiameterIsRelative"), 0)
        self.assertAlmostEqual(paint.doubleParameter("BrushAbsoluteDiameter"), 2.0)
        self.assertEqual(paint.integerParameter("BrushSphere"), 1)
        self.assertEqual(paint.integerParameter("EditIn3DViews"), 1)
        # "Color smudge": off until it is turned on, in a row of its own of
        # the options of Paint, with a hint while it is on
        self.assertEqual(paint.integerParameter("ColorSmudge"), 0)
        smudge = slicer.util.findChild(paint.optionsFrame(), "AstroColorSmudge")
        hint = slicer.util.findChild(paint.optionsFrame(), "AstroColorSmudgeHint")
        self.assertFalse(smudge.checked)
        self.assertTrue(hint.isHidden())
        self.assertIn("On empty sky", smudge.toolTip)
        for on in (True, False):
            smudge.click()
            self.process()
            self.assertEqual(paint.integerParameter("ColorSmudge"), int(on))
            self.assertEqual(smudge.checked, on)
            self.assertEqual(hint.isHidden(), not on)
        # (the same brush for both: the two sliders are always the same)
        sliders = [slicer.util.findChild(editor.effectByName(name).optionsFrame(), "AstroPixels_BrushAbsoluteDiameter")
                   for name in ("Paint", "Erase")]
        for name, slider, diameter in zip(("Paint", "Erase"), sliders, (6.0, 4.0)):
            options = editor.effectByName(name).optionsFrame()
            self.assertEqual(slider.suffix, " px", name)
            self.assertAlmostEqual(slider.value, 2.0 if name == "Paint" else 6.0)
            self.assertFalse(options.findChildren("qMRMLSliderWidget")[0].isVisibleTo(options))
            slider.value = diameter
            self.assertAlmostEqual(paint.doubleParameter("BrushAbsoluteDiameter"), diameter)
            self.assertEqual([other.value for other in sliders], [diameter, diameter])
            self.assertEqual(editor.effectByName("Erase").integerParameter("BrushDiameterIsRelative"), 0)
        # resized elsewhere (Shift + the mouse wheel): the sliders follow
        paint.setCommonParameter("BrushAbsoluteDiameter", 3.0)
        editor.mrmlSegmentEditorNode().Modified()
        for name in ("Paint", "Erase"):
            slider = slicer.util.findChild(editor.effectByName(name).optionsFrame(), "AstroPixels_BrushAbsoluteDiameter")
            self.assertAlmostEqual(slider.value, 3.0)
        paint.setCommonParameter("BrushAbsoluteDiameter", 2.0)
        for name in ("Draw",):
            self.assertNotIn(name, order)
        # a segment added by the section is the one edited
        segmentID = masks.addSegment()
        self.process(10)
        self.assertEqual(editor.currentSegmentID(), segmentID)
        # new segments: the colours of the theme palette, the first one not
        # used yet; a colour chosen by the user is kept
        segmentation = editor.segmentationNode().GetSegmentation()
        palette = [(c.red(), c.green(), c.blue()) for c in slicer.app.property("SlicerAstroTheme").segmentColors()]

        def rgb(segmentID):
            return tuple(round(255 * v) for v in segmentation.GetSegment(segmentID).GetColor())

        self.assertIn(rgb(segmentID), palette)
        segmentation.GetSegment(segmentID).SetColor(51 / 255., 102 / 255., 153 / 255.)
        second = masks.addSegment()
        third = masks.addSegment()
        self.process(10)
        self.assertEqual(rgb(segmentID), (51, 102, 153))
        self.assertIn(rgb(second), palette)
        self.assertIn(rgb(third), palette)
        self.assertNotEqual(rgb(second), rgb(third))
        # (the height of the rows of the list, one for all: as Slicer measures it)
        self.assertEqual(table.model().rowCount(), 3)
        self.assertEqual({table.rowHeight(row) for row in range(3)},
                         {max(table.sizeHintForRow(0), rows.sectionSizeHint(0))})
        for added in (second, third):
            segmentation.RemoveSegment(added)
        editor.setCurrentSegmentID(segmentID)
        # an effect with options wider than the panel widens it (Paint fits
        # the minimum width of the panel: at least not narrower)
        editor.setActiveEffectByName("Paint")
        self.process(30)
        self.assertGreaterEqual(dock.width, width)
        editor.setActiveEffectByName("")
        self.process(30)
        self.assertLessEqual(abs(dock.width - width), 4)
        self.checkEditAndUndo(masks, segmentID)
        # leaving the tab ends the editing
        inspector.tabs["Inspect"].click()
        self.process(10)
        self.assertFalse(masks.isEditing())
        self.assertFalse(inspector.tabs["Mask"].isHidden())

        # the eye of a 3D view bar hides the volume rendering, not the mask
        bar = workbench().views.bars.get(workbench().threeDKey())
        rendering = bar.renderingDisplayNode() if bar is not None else None
        self.assertIsNotNone(rendering)
        rendering.SetVisibility(True)
        self.process(20)
        maskDisplay = slicer.modules.astrovolume.logic().GetMaskSegmentationForVolume(volume, False).GetDisplayNode()
        viewID = bar.viewNode.GetID()
        self.assertIn(viewID, list(maskDisplay.GetViewNodeIDs()))
        bar.visibilityButton.click()
        self.process(20)
        self.assertFalse(rendering.GetVisibility())
        self.assertIn(viewID, list(maskDisplay.GetViewNodeIDs()))
        bar.visibilityButton.click()
        self.process(20)
        self.assertTrue(rendering.GetVisibility())

    def test_TwoThreeDViews(self):
        """Two 3D views (a layout of Slicer): the bar of each one tells what
        its own view shows; the eye shows the cube there too."""
        volume = self.cube()
        workbench().enter()
        self.process(30)
        layoutNode = slicer.app.layoutManager().layoutLogic().GetLayoutNode()
        arrangement = layoutNode.GetViewArrangement()
        errors = []
        command = lambda caller, event: errors.append(event)
        managers = []
        try:
            layoutNode.SetViewArrangement(slicer.vtkMRMLLayoutNode.SlicerLayoutDual3DView)
            self.process(30)
            bars = [workbench().views.bars[key] for key in workbench().threeDKeys()]
            self.assertEqual(len(bars), 2)
            first, second = bars[:2]
            for bar in (first, second):
                manager = bar.threeDWidget.threeDView().displayableManagerByClassName(
                    "vtkMRMLVolumeRenderingDisplayableManager")
                managers.append((manager, manager.AddObserver("ErrorEvent", command)))
            viewIDs = [bar.viewNode.GetID() for bar in (first, second)]
            workbench().visibility.renderInView(volume, viewIDs[0])
            rendering = first.renderingDisplayNode()
            rendering.SetViewNodeIDs(viewIDs[:1])
            workbench().visibility.update()
            self.process(20)
            for bar, shown in ((first, True), (second, False)):
                self.assertEqual(rendering.IsDisplayableInView(bar.viewNode.GetID()), shown)
                bar.threeDWidget.threeDView().forceRender()
                bar.refresh()
                self.assertEqual(bar.isRenderedHere(), shown)
                self.assertEqual(bar.visibilityButton.checked, shown)
            self.assertIsNone(second.volumeMapper())
            # a view that does not draw the cube is not asked for its mapper
            self.assertEqual(errors, [])

            second.visibilityButton.click()
            self.process(20)
            for bar in (first, second):
                self.assertTrue(rendering.IsDisplayableInView(bar.viewNode.GetID()))
                self.assertTrue(bar.isRenderedHere())
                self.assertTrue(bar.visibilityButton.checked)
            self.assertEqual(errors, [])
        finally:
            for manager, tag in managers:
                manager.RemoveObserver(tag)
            layoutNode.SetViewArrangement(arrangement)
            self.process(20)

    def test_DualThreeDLayout(self):
        """The layout with two 3D views: the active cube in both; the second
        view keeps the cube dropped there; the camera, the eye and the
        maximize button of a view act on that view only."""
        volume = self.cube()
        wb = workbench()
        wb.enter()
        self.process(30)
        layoutNode = slicer.app.layoutManager().layoutLogic().GetLayoutNode()
        arrangement = layoutNode.GetViewArrangement()
        logic = slicer.vtkSlicerAstroVolumeLogic

        def bars():
            return [wb.views.bars[key] for key in wb.threeDKeys()]

        def position(bar):
            return tuple(logic.GetThreeDViewCameraNode(slicer.mrmlScene, bar.viewNode.GetID()).GetPosition())

        try:
            # the camera of the 3D view turned by the user, then the layout
            wb.setViewLayout(2)
            self.process(20)
            camera = logic.GetThreeDViewCameraNode(slicer.mrmlScene, bars()[0].viewNode.GetID())
            camera.GetCamera().Azimuth(40)
            turned = tuple(camera.GetPosition())
            wb.header.layoutButton.button(5).click()
            self.process(30)
            self.assertTrue(wb.fourViews())
            first, second = bars()
            self.assertEqual([first.viewNode.GetLayoutName(), second.viewNode.GetLayoutName()], ["1", "2"])
            for bar in (first, second):
                self.assertTrue(bar.isRenderedHere())
                self.assertTrue(bar.visibilityButton.checked)
                self.assertFalse(bar.threeDWidget.threeDController().visible)
            # the letters of the axes around the cube in both views
            for bar in (first, second):
                renderer = bar.threeDWidget.threeDView().renderWindow().GetRenderers().GetFirstRenderer()
                actors = [renderer.GetActors().GetItemAsObject(index)
                          for index in range(renderer.GetActors().GetNumberOfItems())]
                letters = [actor for actor in actors if actor.IsA("vtkFollower")]
                self.assertEqual(len(letters), 6)
                bounds = [0.0] * 6
                volume.GetRASBounds(bounds)
                size = max(bounds[1] - bounds[0], bounds[3] - bounds[2], bounds[5] - bounds[4])
                for letter in letters:
                    self.assertAlmostEqual(letter.GetScale()[0], size * bar.viewNode.GetLetterSize(), places=3)
            for value, expected in zip(position(first), turned):
                self.assertAlmostEqual(value, expected, places=3)
            self.assertNotAlmostEqual(position(second)[0], turned[0], places=3)

            # the eye: this view only; the masks of the cube stay in the view
            second.visibilityButton.click()
            self.process(20)
            self.assertEqual([first.isRenderedHere(), second.isRenderedHere()], [True, False])
            self.assertIs(second.shownVolume(), volume)
            self.assertIn(second.viewNode.GetID(), wb.visibility.viewsShowing()[volume.GetID()])
            first.visibilityButton.click()
            self.process(20)
            self.assertEqual([first.isRenderedHere(), second.isRenderedHere()], [False, False])
            before = position(second)
            second.visibilityButton.click()
            self.process(20)
            self.assertEqual([first.isRenderedHere(), second.isRenderedHere()], [False, True])
            self.assertEqual(position(second), before)
            first.visibilityButton.click()
            self.process(20)
            self.assertEqual([first.isRenderedHere(), second.isRenderedHere()], [True, True])

            # another cube dropped on the second view: there only, and kept
            # when the active dataset is arranged again
            other = slicer.modules.volumes.logic().CloneVolume(slicer.mrmlScene, volume, "OtherCube")
            wb.dropNode(wb.threeDKeys()[1], other.GetID())
            self.process(20)
            self.assertIs(first.shownVolume(), volume)
            self.assertIs(second.shownVolume(), other)
            wb.arrangeViews()
            self.process(20)
            self.assertIs(first.shownVolume(), volume)
            self.assertIs(second.shownVolume(), other)

            # maximized: the second view alone, then the layout again
            second.maximizeButton.click()
            self.process(20)
            self.assertEqual([bar.viewNode.GetLayoutName() for bar in bars()], ["2"])
            bars()[0].maximizeButton.click()
            self.process(20)
            self.assertEqual(layoutNode.GetViewArrangement(), slicer.vtkMRMLLayoutNode.SlicerLayoutDual3DView)
            self.assertEqual([bar.viewNode.GetLayoutName() for bar in bars()], ["1", "2"])
            # each view as it was; the first one is still the first (the order
            # of the widgets of Slicer changes)
            self.assertEqual([bar.shownVolume() for bar in bars()], [volume, other])
            wb.arrangeViews()
            self.process(20)
            self.assertEqual([bar.shownVolume() for bar in bars()], [volume, other])

            # the card of the second cube: active, the 3D views as they are;
            # clicked again: the cube back in every view
            wb.onDatasetClicked(other)
            self.process(20)
            self.assertIs(wb.activeVolume(), other)
            self.assertEqual([bar.shownVolume() for bar in bars()], [volume, other])
            wb.onDatasetClicked(other)
            self.process(20)
            self.assertEqual([bar.shownVolume() for bar in bars()], [other, other])
        finally:
            layoutNode.SetViewArrangement(arrangement)
            self.process(20)

    def test_HeaderTools(self):
        """Placement tools: clicked again, placement ends; placement ended in
        the views (right click), navigation is checked again. The crosshair:
        the small basic one. Slice intersections: a tool exclusive with the
        others, off at the start, shown not interactive while checked,
        Slicer's settings back at the exit. The developer button follows the
        Python console. No toolbar menu on a right click."""
        self.cube()
        logic = slicer.app.applicationLogic()
        visibility = slicer.vtkMRMLApplicationLogic.IntersectingSlicesVisibility
        interactive = slicer.vtkMRMLApplicationLogic.IntersectingSlicesInteractive
        logic.SetIntersectingSlicesEnabled(interactive, True)
        logic.SetIntersectingSlicesEnabled(visibility, True)
        workbench().enter()
        self.process()
        header = workbench().header
        interaction = slicer.app.applicationLogic().GetInteractionNode()
        crosshair = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLCrosshairNode")
        self.assertFalse(logic.GetIntersectingSlicesEnabled(visibility))
        self.assertFalse(header.intersectionsButton.checked)
        self.assertIn(header.intersectionsButton, header.toolGroup.buttons())
        header.intersectionsButton.click()
        self.process()
        self.assertTrue(logic.GetIntersectingSlicesEnabled(visibility))
        self.assertFalse(logic.GetIntersectingSlicesEnabled(interactive))
        self.assertFalse(header.navigateButton.checked)
        self.assertEqual(interaction.GetCurrentInteractionMode(), interaction.ViewTransform)
        header.crosshairButton.click()
        self.process()
        self.assertEqual(crosshair.GetCrosshairMode(), slicer.vtkMRMLCrosshairNode.ShowSmallBasic)
        self.assertFalse(header.intersectionsButton.checked)
        self.assertFalse(logic.GetIntersectingSlicesEnabled(visibility))
        header.intersectionsButton.click()
        self.process()
        self.assertEqual(crosshair.GetCrosshairMode(), slicer.vtkMRMLCrosshairNode.NoCrosshair)
        self.assertFalse(header.crosshairButton.checked)
        header.colorFunctionButton.click()
        self.process()
        self.assertFalse(header.intersectionsButton.checked)
        self.assertFalse(logic.GetIntersectingSlicesEnabled(visibility))
        header.intersectionsButton.click()
        header.navigateButton.click()
        self.process()
        self.assertFalse(logic.GetIntersectingSlicesEnabled(visibility))
        for button in (header.pointsButton, header.lineButton, header.closedCurveButton):
            button.click()
            self.process()
            self.assertEqual(interaction.GetCurrentInteractionMode(), interaction.Place)
            self.assertTrue(button.checked)
            button.click()
            self.process()
            self.assertEqual(interaction.GetCurrentInteractionMode(), interaction.ViewTransform)
            self.assertTrue(header.navigateButton.checked)
        header.curveButton.click()
        self.process()
        # placement ended in a view (right click switches to navigation)
        interaction.SetCurrentInteractionMode(interaction.ViewTransform)
        self.process()
        self.assertTrue(header.navigateButton.checked)
        self.assertFalse(header.curveButton.checked)
        self.assertEqual(slicer.app.applicationLogic().GetSelectionNode().GetActivePlaceNodeClassName(),
                         "vtkMRMLMarkupsCurveNode")
        mainWindow = slicer.util.mainWindow()
        self.assertEqual(mainWindow.contextMenuPolicy, qt.Qt.PreventContextMenu)
        self.checkColorFunctionTool(header, interaction)
        console = mainWindow.findChild("QDockWidget", "PythonConsoleDockWidget")
        if console is not None:
            header.developerButton.click()
            self.process()
            self.assertTrue(console.visible)
            console.close()
            self.process()
            self.assertFalse(header.developerButton.checked)
        workbench().exit()
        self.process()
        self.assertNotEqual(mainWindow.contextMenuPolicy, qt.Qt.PreventContextMenu)
        self.assertTrue(logic.GetIntersectingSlicesEnabled(visibility))
        self.assertTrue(logic.GetIntersectingSlicesEnabled(interactive))
        logic.SetIntersectingSlicesEnabled(visibility, False)

    def checkColorFunctionTool(self, header, interaction):
        """Colour-function tool: window/level of Slicer in the 2D views; a
        drag in the 3D view moves the 3D colour function (shift left-right,
        opacity up-down) without moving the camera, and Inspect follows."""
        volume = workbench().activeVolume()
        self.assertIsNotNone(volume)
        logic = slicer.modules.astrovolume.logic()
        logic.PrepareVolumeRendering(volume)
        logic.SetVolumeRenderingVisibility(volume, True, True)
        self.process()
        header.colorFunctionButton.click()
        self.process()
        self.assertTrue(header.colorFunctionButton.checked)
        self.assertEqual(interaction.GetCurrentInteractionMode(), interaction.AdjustWindowLevel)
        layoutManager = slicer.app.layoutManager()
        # the 3D view shown (not a hidden one of a previous layout), rendered
        # before the drag (late under load)
        view = [layoutManager.threeDWidget(index) for index in range(layoutManager.threeDViewCount)
                if layoutManager.threeDWidget(index).isVisible()][0].threeDView()
        view.forceRender()
        self.process()
        camera = view.cameraNode()
        position = list(camera.GetPosition())
        displayNode = volume.GetAstroVolumeDisplayNode()
        shift, opacity = displayNode.GetPresetOffset(), displayNode.GetOpacityShift()
        width, height = view.renderWindow().GetSize()
        interactor = view.interactor()
        x, y = width // 2, height // 2
        interactor.SetEventInformation(x, y)
        interactor.InvokeEvent("LeftButtonPressEvent")
        interactor.SetEventInformation(x + width // 4, y + height // 10)
        interactor.InvokeEvent("MouseMoveEvent")
        interactor.InvokeEvent("LeftButtonReleaseEvent")
        self.process()
        dataRange = (float(volume.GetAttribute("SlicerAstro.DATAMAX")) -
                     float(volume.GetAttribute("SlicerAstro.DATAMIN")))
        self.assertAlmostEqual(displayNode.GetPresetOffset() - shift, 0.25 * dataRange, delta=0.02 * dataRange)
        self.assertAlmostEqual(displayNode.GetOpacityShift() - opacity, 0.1, delta=0.02)
        for a, b in zip(camera.GetPosition(), position):
            self.assertAlmostEqual(a, b, places=3)
        # Inspect follows (3D section of the dataset)
        shiftSlider = slicer.util.findChild(workbench().inspector, "RenderingShift")
        self.assertAlmostEqual(shiftSlider.value, displayNode.GetPresetOffset(), delta=0.01 * dataRange)
        # back to navigation: Slicer's window/level mode is off
        header.navigateButton.click()
        self.process()
        self.assertEqual(interaction.GetCurrentInteractionMode(), interaction.ViewTransform)
        self.assertEqual(workbench().colorFunctionDrag.observers, [])

    def test_LoadingInBackground(self):
        """The files loaded in the background have a card in the Datasets
        drawer: progress, Cancel, the error until it is closed."""
        import gzip
        import os
        import numpy as np
        loader = slicer.app.property("SlicerAstroFileLoader")
        # noise, compressed (a block of channels compressed once, several times
        # one after the other): the reading takes several reports of the
        # progress on any computer
        shape, blocks = (128, 512, 512), 16
        cards = ["SIMPLE  =                    T", "BITPIX  =                  -32", "NAXIS   =                    3"]
        cards += [f"NAXIS{axis + 1}  = {size:20d}" for axis, size in enumerate(reversed(shape))]
        header = "".join(card.ljust(80) for card in cards + ["END"])
        header = header.ljust(-(-len(header) // 2880) * 2880).encode()
        noise = np.random.default_rng(1).normal(size=(shape[0] // blocks, *shape[1:])).astype(">f4").tobytes()
        block = gzip.compress(noise, 1)
        path = os.path.join(slicer.app.temporaryPath, "loading_cube.fits.gz")
        with open(path, "wb") as target:
            target.write(gzip.compress(header))
            for _ in range(blocks):
                target.write(block)
            target.write(gzip.compress(b"\0" * (-len(noise) * blocks % 2880)))
        truncated = os.path.join(slicer.app.temporaryPath, "loading_truncated.fits")
        with open(truncated, "wb") as target:
            target.write(header + noise[:2880 * 400])

        workbench().enter()
        self.process()
        drawer = workbench().drawer
        self.assertFalse(drawer.loadingWidget.visible)
        ids = [loader.load("AstroVolumeFile", {"fileName": name}) for name in (path, path, truncated)]
        self.assertEqual(list(drawer.loadingCards), ids)
        # the drawer is shown, also from the start page
        self.process()
        self.assertFalse(workbench().page)
        self.assertTrue(drawer.loadingWidget.visible)
        self.assertFalse(drawer.emptyLabel.visible)
        first, second, third = (drawer.loadingCards[jobId] for jobId in ids)
        self.assertEqual(second.stateLabel.text, "Waiting")
        self.assertTrue(second.button.visible)
        second.button.click()
        self.assertEqual(list(drawer.loadingCards), [ids[0], ids[2]])
        fractions = []

        def loaded():
            fractions.append(first.ring.fraction)
            return ids[0] not in drawer.loadingCards
        self.waitUntil(loaded, 60.)
        self.assertGreater(len(set(fractions)), 1)
        self.waitUntil(lambda: third.state == "failed", 60.)
        self.assertIn("loading_truncated.fits", third.stateLabel.text)
        self.assertFalse(third.ring.visible)
        self.assertEqual(third.button.text, "Close")
        self.assertEqual(slicer.mrmlScene.GetNumberOfNodesByClass("vtkMRMLAstroVolumeNode"), 1)
        third.button.click()
        self.assertEqual(drawer.loadingCards, {})
        self.assertFalse(drawer.loadingWidget.visible)
        self.wait(1.)
        self.assertEqual(len(drawer.cards), 1)
        # the loader is not connected to a drawer that is deleted
        workbench().exit()
        self.process()
        loader.load("AstroVolumeFile", {"fileName": truncated})
        self.assertTrue(loader.waitForLoads(60000))
        loader.cancelAll()
        os.remove(path)
        os.remove(truncated)

    def test_DeleteDatasetWithEverything(self):
        """A dataset with a SoFiA catalogue (points), a profile (table, plot
        series), a PV diagram and its base mask (listed once it has a
        segment), deleted with its products: nothing made from it is left
        and the application keeps working."""
        import AstroSampleData
        sampleData = AstroSampleData.AstroSampleDataLogic()
        volume = sampleData.downloadSample("WEIN069")
        sampleData.downloadSample("WEIN069_MASK")
        selection = slicer.app.applicationLogic().GetSelectionNode()
        selection.SetActiveVolumeID(volume.GetID())
        workbench().enter()
        self.process(30)
        from AstroWorkbenchLib import Astro
        # the base mask of the cube: a product once it has a segment
        baseMask = slicer.modules.astrovolume.logic().GetMaskSegmentationForVolume(volume, True)
        self.assertIsNotNone(baseMask)
        baseMask.GetSegmentation().AddEmptySegment("tail")
        self.process(30)
        workbench().refresh()
        card = slicer.util.findChild(slicer.util.mainWindow(), f"DatasetCard_{volume.GetID()}")
        self.assertIsNotNone(slicer.util.findChild(card, f"Product_{baseMask.GetID()}"))
        # profile and PV diagram
        slicer.util.selectModule("AstroProfiles")
        profiles = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLAstroProfilesParametersNode")
        profiles.SetInputVolumeNodeID(volume.GetID())
        slicer.util.findChild(slicer.modules.astroprofiles.widgetRepresentation(), "ApplyButton").click()
        slicer.qSlicerAstroBackgroundRunner().waitForJobs()
        self.process(20)
        slicer.util.selectModule("AstroPVDiagram")
        line = slicer.util.getNode("PVDiagramLine")
        line.AddControlPoint(0, 0, 0)
        line.AddControlPoint(30, 0, 0)
        line.AddControlPoint(30, 0, 40)
        self.process(20)
        # results of Modeling made from the cube (rings table, points of the
        # rotation curves, data and model contours, model cube)
        slicer.util.selectModule("AstroModeling")
        self.process(20)
        modeling = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLAstroModelingParametersNode")
        modeling.SetInputVolumeNodeID(volume.GetID())
        self.process(10)
        # the results of a model (made by the operations of the module)
        rings = slicer.modules.astromodeling.logic().EnsureParamsTable(modeling)
        self.assertIsNotNone(rings)
        rings.GetTable().SetNumberOfRows(3)
        rings.Modified()
        majorPoints = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLMarkupsFiducialNode", "MarkupsFiducialsMajor")
        majorPoints.AddControlPoint(1, 2, 3)
        modelContours = slicer.mrmlScene.GetFirstNodeByName("AstroModelingContoursSeg")
        if modelContours is None:
            modelContours = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentationNode", "AstroModelingContoursSeg")
        modelContours.GetSegmentation().AddEmptySegment("DataContours")
        model = slicer.modules.volumes.logic().CloneVolume(slicer.mrmlScene, volume, volume.GetName() + "_model_1")
        self.process(10)
        derived = Astro.derivedNodes(volume, slicer.mrmlScene)
        self.assertIn(model, derived)
        classes = {node.GetClassName() for node in derived}
        self.assertIn("vtkMRMLMarkupsFiducialNode", classes)
        self.assertIn("vtkMRMLPlotSeriesNode", classes)
        self.assertIn("vtkMRMLTableNode", classes)
        derivedIDs = [node.GetID() for node in derived]
        workbench().enter()
        self.process()
        self.assertTrue(workbench().drawer.deleteDataset(volume, ask=False, withProducts=True))
        self.process(30)
        self.assertIsNone(volume.GetScene())
        for nodeID in derivedIDs:
            self.assertIsNone(slicer.mrmlScene.GetNodeByID(nodeID), nodeID)
        self.assertEqual(slicer.mrmlScene.GetNumberOfNodesByClass("vtkMRMLAstroVolumeNode"), 0)
        # the results of Modeling cleared
        self.assertEqual(rings.GetTable().GetNumberOfRows(), 0)
        self.assertEqual(majorPoints.GetNumberOfControlPoints(), 0)
        self.assertTrue(modelContours.GetScene() is None or modelContours.GetSegmentation().GetNumberOfSegments() == 0)
        # the plot of the Profiles panel cleared
        plot = slicer.util.findChild(slicer.modules.astroprofiles.widgetRepresentation(), "SpectrumPlot")
        self.assertEqual(len(plot.spectrumY()), 0)
        # the application keeps working: new data
        other = sampleData.downloadSample("WEIN069")
        self.assertIsNotNone(other)
        self.process(20)

    def test_ProductsKeepViews(self):
        """A product on the voxels of the dataset (e.g. its smoothed copy),
        clicked or dropped on a view: the views keep their zoom, channel and
        camera, the dataset stays active and the channel maps stay linked."""
        from AstroWorkbenchLib import Astro
        volume = self.cube()
        selection = slicer.app.applicationLogic().GetSelectionNode()
        selection.SetActiveVolumeID(volume.GetID())
        smoothed = slicer.modules.volumes.logic().CloneVolume(slicer.mrmlScene, volume,
                                                              volume.GetName() + "_Filtered_Box_1")
        self.assertTrue(Astro.sameGrid(volume, smoothed))
        wb = workbench()
        wb.enter()
        wb.setViewLayout(2)
        self.wait(0.6)
        layoutManager = slicer.app.layoutManager()
        red = layoutManager.sliceWidget("Red").mrmlSliceNode()
        yellow = layoutManager.sliceWidget("Yellow").mrmlSliceNode()
        wb.setActiveView("Red")
        wb.scrubberBar.scrubber.currentIndex = 20
        self.process()
        fov = list(red.GetFieldOfView())
        red.SetFieldOfView(fov[0] / 2, fov[1] / 2, fov[2])
        camera = layoutThreeDWidget().threeDView().cameraNode()
        camera.GetCamera().Azimuth(50)
        camera.Modified()
        self.process()
        position = list(camera.GetPosition())
        redFOV = list(red.GetFieldOfView())

        # click: in place of the dataset in all the views showing it (channel
        # maps, position-velocity, 3D); zoom, channel and camera kept; the
        # dataset stays active
        logic = slicer.modules.astrovolume.logic()
        showing = [name for name in layoutManager.sliceViewNames()
                   if layoutManager.sliceWidget(name).mrmlSliceCompositeNode().GetBackgroundVolumeID() == volume.GetID()]
        self.assertGreaterEqual(len(showing), 2, showing)

        def checkViews(shown):
            for name in showing:
                self.assertEqual(layoutManager.sliceWidget(name).mrmlSliceCompositeNode().GetBackgroundVolumeID(),
                                 shown.GetID(), name)
            # the zoom: the height of the field of view (its width follows the
            # shape of the view, e.g. while the window is laid out)
            self.assertAlmostEqual(red.GetFieldOfView()[1], redFOV[1], places=3)
            self.assertEqual(Astro.channelOfSlice(shown, red), 20)
            for a, b in zip(camera.GetPosition(), position):
                self.assertAlmostEqual(a, b, places=3)
            other = volume if shown is smoothed else smoothed
            self.assertTrue(logic.GetVolumeRenderingDisplayNode(shown, False).GetVisibility())
            otherRendering = logic.GetVolumeRenderingDisplayNode(other, False)
            self.assertTrue(otherRendering is None or not otherRendering.GetVisibility())
            self.assertIs(wb.activeVolume(), volume)

        wb.showProduct(smoothed.GetID())
        self.wait(0.4)
        checkViews(smoothed)
        self.assertTrue(logic.IsProductShownInViews(smoothed))
        bar = wb.views.bars[workbench().threeDKey()]
        bar.refresh()
        self.assertIn(smoothed.GetName(), bar.detail.text)
        # the dataset card clicked: the dataset back in all its views, the
        # views fitted to it (the channel kept)
        wb.onDatasetClicked(volume)
        self.wait(0.4)
        for name in showing:
            self.assertEqual(layoutManager.sliceWidget(name).mrmlSliceCompositeNode().GetBackgroundVolumeID(),
                             volume.GetID(), name)
        # (the fitted zoom depends on the size of the view: not the kept one)
        self.assertGreater(abs(red.GetFieldOfView()[1] / redFOV[1] - 1), 0.05)
        self.assertEqual(Astro.channelOfSlice(volume, red), 20)
        # fitted: a fit now changes nothing
        fitted = list(red.GetFieldOfView())
        offset = red.GetSliceOffset()
        layoutManager.sliceWidget("Red").sliceLogic().FitSliceToAll()
        self.assertAlmostEqual(red.GetFieldOfView()[1], fitted[1], places=3)
        red.SetSliceOffset(offset)
        self.process()
        self.assertFalse(logic.IsProductShownInViews(smoothed))
        self.assertIs(wb.activeVolume(), volume)
        # zoom and camera of the fitted views, kept from now on
        redFOV = list(red.GetFieldOfView())
        position = list(camera.GetPosition())
        # the product clicked twice: shown, then the dataset back (the Show
        # buttons of the panels toggle the same way)
        wb.showProduct(smoothed.GetID())
        self.wait(0.3)
        checkViews(smoothed)
        logic.ToggleProductInViews(smoothed, volume)
        self.wait(0.3)
        checkViews(volume)

        # dropped on the red view: zoom and channel kept, dataset active
        wb.dropNode("Red", smoothed.GetID())
        self.wait(0.4)
        composite = layoutManager.sliceWidget("Red").mrmlSliceCompositeNode()
        self.assertEqual(composite.GetBackgroundVolumeID(), smoothed.GetID())
        self.assertAlmostEqual(red.GetFieldOfView()[1], redFOV[1], places=3)
        self.assertEqual(Astro.channelOfSlice(smoothed, red), 20)
        self.assertIs(wb.activeVolume(), volume)
        # the channel maps are linked: the cube in yellow follows the
        # scrubber moving the red one
        yellowComposite = layoutManager.sliceWidget("Yellow").mrmlSliceCompositeNode()
        yellowComposite.SetBackgroundVolumeID(volume.GetID())
        yellow.SetOrientation("XY")
        wb.setActiveView("Red")
        wb.scrubberBar.scrubber.currentIndex = 30
        self.process()
        self.assertEqual(Astro.channelOfSlice(smoothed, red), 30)
        self.assertEqual(Astro.channelOfSlice(volume, yellow), 30)
        # the dataset card clicked: the dataset in every view again (also in
        # the view the product was dropped on), zoom and channel kept
        wb.onDatasetClicked(volume)
        self.wait(0.4)
        self.assertEqual(composite.GetBackgroundVolumeID(), volume.GetID())
        self.assertAlmostEqual(red.GetFieldOfView()[1], redFOV[1], places=3)
        self.assertEqual(Astro.channelOfSlice(volume, red), 30)

        # Inspect: the dataset or one of its products, chosen in its selector
        inspector = wb.inspector
        wb.refresh()
        self.wait(0.4)
        selector = inspector.inspectSelector
        self.assertFalse(selector.isHidden())
        self.assertEqual(sorted(selector.nodeIDFilter()), sorted([volume.GetID(), smoothed.GetID()]))
        selector.setCurrentNode(smoothed)
        self.process()
        self.assertIs(inspector.inspected, smoothed)
        self.assertIs(wb.activeVolume(), volume)
        # kept by the refreshes of the Workbench
        wb.refresh()
        self.wait(0.4)
        self.assertIs(inspector.inspected, smoothed)

    def test_ResultsShown(self):
        """The result of a tool is in the views when it is computed, in place
        of the dataset, which stays the active one: blanked, cropped,
        smoothed and reprojected cube, a single moment map. Computed again:
        the new result; hidden or deleted: the dataset back, also in 3D. A
        blanked cube keeps the noise and the colours of the dataset."""
        import numpy as np
        from vtk.util.numpy_support import vtk_to_numpy
        volume = self.cube()
        slicer.app.applicationLogic().GetSelectionNode().SetActiveVolumeID(volume.GetID())
        wb = workbench()
        wb.enter()
        wb.setViewLayout(2)
        self.wait(0.6)
        logic = slicer.modules.astrovolume.logic()
        layoutManager = slicer.app.layoutManager()
        inspector = wb.inspector
        inspector.tabs["Process"].click()

        def rendered(node):
            rendering = logic.GetVolumeRenderingDisplayNode(node, False)
            return bool(rendering is not None and rendering.GetVisibility())

        def checkViews(shown, step):
            self.wait(0.4)
            for name in ("Red", "Yellow", "Green"):
                node = slicer.mrmlScene.GetNodeByID(
                    layoutManager.sliceWidget(name).mrmlSliceCompositeNode().GetBackgroundVolumeID() or "")
                self.assertIs(node, shown, f"{step}, {name}: {node.GetName() if node else None}")
                # (also after a map in that view, in the plane of the sky)
                self.assertEqual(layoutManager.sliceWidget(name).mrmlSliceNode().GetOrientation(),
                                 {"Red": "XY", "Yellow": "ZY", "Green": "XZ"}[name], step)
            for node in slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode"):
                self.assertEqual(rendered(node), node is shown, f"{step}, 3D: {node.GetName()}")
            self.assertIs(wb.activeVolume(), volume)

        def open_(step, module):
            inspector.stepGroup.button(step).click()
            self.process(30)
            panel = slicer.util.findChild(inspector, f"PipelinePanel_{module}")
            self.assertTrue(panel.visible)
            return panel, slicer.mrmlScene.GetFirstNodeByClass(f"vtkMRML{module}ParametersNode")

        def run(panel, parameters):
            slicer.util.findChild(panel, "ApplyButton").click()
            slicer.qSlicerAstroBackgroundRunner().waitForJobs()
            self.wait(0.3)
            return slicer.mrmlScene.GetNodeByID(parameters.GetOutputVolumeNodeID() or "")

        def voxels(node):
            image = node.GetImageData()
            return vtk_to_numpy(image.GetPointData().GetScalars()).reshape(image.GetDimensions()[::-1])

        checkViews(volume, "loaded")

        # Crop / blank with a segment of the mask of the dataset, twice
        threshold = 5.0 * volume.GetDisplayThreshold()
        segmentation = slicer.vtkSlicerAstroVolumeLogic.GetMaskForVolume(slicer.mrmlScene, volume, None)
        self.assertIsNotNone(segmentation)
        segmentID = segmentation.GetSegmentation().AddEmptySegment("Source", "Source")
        source = voxels(volume) > threshold
        slicer.util.updateSegmentBinaryLabelmapFromArray(source.astype(np.uint8), segmentation, segmentID, volume)
        volume.GetDisplayNode().SetWindowLevel(0.004, 0.0015)
        panel, masking = open_(1, "AstroMasking")
        masking.SetOperation("Blank")
        masking.SetBlankRegion("Outside")
        masking.SetBlankValue("NaN")
        slicer.util.findChild(panel, "RegionButton").setCurrentIndex(1)
        self.process()
        slicer.util.findChild(panel, "SegmentsTableView").setSelectedSegmentIDs([segmentID])
        self.process()
        first = run(panel, masking)
        checkViews(first, "blanked")
        np.testing.assert_array_equal(np.isnan(voxels(first)), ~source)
        self.assertEqual(first.GetDisplayThreshold(), volume.GetDisplayThreshold())
        self.assertAlmostEqual(first.GetDisplayNode().GetWindow(), 0.004)
        self.assertAlmostEqual(first.GetDisplayNode().GetLevel(), 0.0015)
        second = run(panel, masking)
        # (the ID of a removed node may be used again)
        self.assertIsNone(first.GetScene())
        self.assertIsNot(second, first)
        checkViews(second, "blanked again")
        # Hide of the card of the result
        logic.ToggleProductInViews(second, volume)
        checkViews(volume, "hidden")
        logic.ToggleProductInViews(second, volume)
        checkViews(second, "shown")
        # deleted (any way) while it is in the views
        slicer.mrmlScene.RemoveNode(second)
        checkViews(volume, "deleted")

        masking.SetOperation("Crop")
        checkViews(run(panel, masking), "cropped")

        # another tool: its result in place of the cropped cube
        panel, smoothing = open_(0, "AstroSmoothing")
        smoothing.SetFilter(0)
        smoothed = run(panel, smoothing)
        checkViews(smoothed, "smoothed")
        # the noise of a smoothed cube is measured on it (lower)
        self.assertLess(smoothed.GetDisplayThreshold(), 0.8 * volume.GetDisplayThreshold())

        # one moment map: in one view, the cube in the others
        logic.HideProductsInViews(volume)
        checkViews(volume, "smoothed hidden")
        panel, moments = open_(2, "AstroMomentMaps")
        moments.SetInputVolumeNodeID(volume.GetID())
        moments.SetGenerateZero(True)
        moments.SetGenerateFirst(False)
        moments.SetGenerateSecond(False)
        slicer.util.findChild(panel, "ApplyButton").click()
        slicer.qSlicerAstroBackgroundRunner().waitForJobs()
        self.wait()
        mom0 = slicer.vtkSlicerAstroVolumeLogic.GetMomentMap(volume, 0)
        backgrounds = [layoutManager.sliceWidget(name).mrmlSliceCompositeNode().GetBackgroundVolumeID()
                       for name in ("Red", "Yellow", "Green")]
        self.assertEqual(backgrounds.count(mom0.GetID()), 1, backgrounds)
        self.assertEqual(backgrounds.count(volume.GetID()), 2, backgrounds)

        yellow = layoutManager.sliceWidget("Yellow")
        logic.HideProductsInViews(volume)
        checkViews(volume, "map hidden")
        offset = yellow.sliceLogic().GetSliceOffset()
        logic.ShowProductInViews(mom0, volume)
        self.wait()
        self.assertEqual(yellow.mrmlSliceNode().GetOrientation(), "XY")
        slicer.mrmlScene.RemoveNode(mom0)
        checkViews(volume, "map deleted")
        self.assertAlmostEqual(yellow.sliceLogic().GetSliceOffset(), offset)

        # the three maps in the three views, then a cube
        for generate in (moments.SetGenerateFirst, moments.SetGenerateSecond):
            generate(True)
        slicer.util.findChild(panel, "ApplyButton").click()
        slicer.qSlicerAstroBackgroundRunner().waitForJobs()
        self.wait()
        self.assertEqual({layoutManager.sliceWidget(name).mrmlSliceNode().GetOrientation()
                          for name in ("Red", "Yellow", "Green")}, {"XY"})
        panel, smoothing = open_(0, "AstroSmoothing")
        smoothed = run(panel, smoothing)
        checkViews(smoothed, "smoothed after the maps")

        # other data opened while a tool runs: the views stay on them
        logic.HideProductsInViews(volume)
        other = slicer.modules.volumes.logic().CloneVolume(slicer.mrmlScene, volume, "OtherCube")
        wasInViews = logic.IsDatasetInViews(volume)
        self.assertTrue(wasInViews)
        wb.onDatasetClicked(other)
        self.wait(0.4)
        self.assertFalse(logic.IsDatasetInViews(volume))
        self.assertFalse(logic.ShowResultInViews(smoothed, volume, wasInViews))
        self.assertEqual(layoutManager.sliceWidget("Red").mrmlSliceCompositeNode().GetBackgroundVolumeID(),
                         other.GetID())

    def test_ProductsOfProducts(self):
        """Products made from a product (the moment maps and the profile of a
        smoothed cube): listed under it on the card of the dataset, the
        dataset stays active (header, card, pipeline) while a panel makes
        the smoothed cube its input, the steps are done, the scrubber and
        the readout follow the cube shown in the views."""
        import vtk
        from AstroWorkbenchLib import Astro
        volume = self.cube()
        selection = slicer.app.applicationLogic().GetSelectionNode()
        selection.SetActiveVolumeID(volume.GetID())
        clone = slicer.modules.volumes.logic().CloneVolume
        smoothed = clone(slicer.mrmlScene, volume, volume.GetName() + "_Filtered_Gaussian_1")
        blanked = clone(slicer.mrmlScene, volume, volume.GetName() + "_Blank_1")
        blanked.GetImageData().GetPointData().GetScalars().Fill(0)
        blanked.GetImageData().Modified()
        wb = workbench()
        wb.enter()
        wb.setViewLayout(2)
        self.wait(0.6)
        # the moment maps and a profile of the smoothed cube, computed with
        # the smoothed cube as input (the panels make it the active volume)
        mom0 = clone(slicer.mrmlScene, smoothed, smoothed.GetName() + "_mom0")
        mom0.SetAttribute("SlicerAstro.DATAMODEL", "ZEROMOMENTMAP")
        mom0.SetAttribute("SlicerAstro.NAXIS", "2")
        profile = clone(slicer.mrmlScene, smoothed, smoothed.GetName() + "_Profile_1")
        profile.SetAttribute("SlicerAstro.DATAMODEL", "PROFILE")
        profile.SetAttribute("SlicerAstro.NAXIS", "1")
        selection.SetActiveVolumeID(smoothed.GetID())
        wb.refresh()
        self.wait(0.4)

        # the dataset stays the active one
        self.assertIs(wb.activeVolume(), volume)
        self.assertEqual(wb.activeVolumeID(), volume.GetID())
        self.assertEqual(wb.header.contextLabel.text, volume.GetName())
        self.assertEqual([Astro.sourceOf(node) for node in (smoothed, mom0, profile)], [volume] * 3)
        card = slicer.util.findChild(wb.drawer, f"DatasetCard_{volume.GetID()}")
        self.assertTrue(card.active)
        self.assertEqual(len(wb.drawer.cards), 1)
        # the card: the products, those of the smoothed cube indented under
        # it with their short names, the profile too
        tree = Astro.productTree(volume, slicer.mrmlScene)
        self.assertEqual([(product[4], depth, parent) for product, depth, parent in tree],
                         [(smoothed, 0, volume), (mom0, 1, smoothed), (profile, 1, smoothed), (blanked, 0, volume)])
        self.assertEqual(card.productCount(), 4)
        mom0Button = slicer.util.findChild(card, f"Product_{mom0.GetID()}")
        self.assertEqual(mom0Button.property("productName"), "mom0")
        self.assertIn(f"Made from {smoothed.GetName()}", mom0Button.toolTip)
        profileButton = slicer.util.findChild(card, f"Product_{profile.GetID()}")
        self.assertEqual(profileButton.property("productName"), "Profile_1")
        # dragged: a map its preview, the profile the icon of its row (a tile
        # of 58 x 58)
        ratio = card.devicePixelRatioF()
        self.assertEqual(card.dragPixmap(mom0.GetID()).width(), round(76 * ratio))
        self.assertEqual(card.dragPixmap(profile.GetID()).width(), round(58 * ratio))
        smoothedButton = slicer.util.findChild(card, f"Product_{smoothed.GetID()}")
        self.assertEqual(smoothedButton.property("productName"), smoothed.GetName())
        # the pipeline of the dataset: smoothed, blanked, moments and profile
        # done; Inspect lists the data (not the profile)
        inspector = wb.inspector
        self.assertEqual(inspector.pipelineTitle.text, f"PIPELINE \u00B7 {volume.GetName().upper()}")
        states = {button.step.name: button.step.state(volume) for button in inspector.stepButtons}
        for name in ("Smooth", "Crop / blank", "Moments", "Profiles"):
            self.assertEqual(states[name], "done", name)
        self.assertEqual(states["PV diagram"], "ready")
        self.assertEqual(sorted(inspector.inspectSelector.nodeIDFilter()),
                         sorted(node.GetID() for node in (volume, smoothed, mom0, blanked)))

        # the scrubber follows the cube shown in the active view: the smoothed
        # cube in place of the dataset, then the dataset again
        layoutManager = slicer.app.layoutManager()
        red = layoutManager.sliceWidget("Red").mrmlSliceNode()
        wb.setActiveView("Red")
        wb.scrubberBar.scrubber.currentIndex = 25
        self.process()
        wb.showProduct(smoothed.GetID())
        self.wait(0.4)
        self.assertIs(wb.scrubberBar.volume, smoothed)
        self.assertIs(wb.scrubberBar.sliceNode, red)
        # shown in the views: the dot of its row on the card
        card = slicer.util.findChild(wb.drawer, f"DatasetCard_{volume.GetID()}")
        self.assertTrue(card.isProductShown(smoothed.GetID()))
        self.assertFalse(card.isProductShown(blanked.GetID()))
        self.assertEqual(wb.scrubberBar.scrubber.currentIndex, 25)
        wb.scrubberBar.scrubber.currentIndex = 30
        self.process()
        self.assertEqual(Astro.channelOfSlice(smoothed, red), 30)
        # the dataset dragged back onto each view: the smoothed cube is no more
        # shown in its place (its Show button of the panel says Show again)
        logic = slicer.modules.astrovolume.logic()
        self.assertTrue(logic.IsProductShownInViews(smoothed))
        for key in [key for key in wb.views.bars if not key.startswith("Plot")]:
            wb.dropNode(key, volume.GetID())
            self.wait(0.2)
        self.wait(0.3)
        self.assertFalse(logic.IsProductShownInViews(smoothed))
        # clicked again: in place of the dataset in every view, the 3D view too
        wb.showProduct(smoothed.GetID())
        self.wait(0.4)
        rendering = logic.GetVolumeRenderingDisplayNode(smoothed, False)
        self.assertTrue(rendering.GetVisibility())
        self.assertTrue(rendering.IsDisplayableInView(wb.viewNodeID(workbench().threeDKey())))
        self.assertEqual(layoutManager.sliceWidget("Red").mrmlSliceCompositeNode().GetBackgroundVolumeID(),
                         smoothed.GetID())
        wb.onDatasetClicked(volume)
        self.wait(0.4)
        self.assertIs(wb.scrubberBar.volume, volume)
        self.assertEqual(wb.scrubberBar.scrubber.currentIndex, 30)
        # a map dropped on the view of the scrubber: the scrubber keeps its
        # channel (no jump to the plane of the map)
        wb.dropNode("Red", mom0.GetID())
        self.wait(0.4)
        self.assertEqual(wb.scrubberBar.scrubber.currentIndex, 30)
        self.assertIs(Astro.sourceOf(wb.scrubberBar.volume), volume)
        wb.onDatasetClicked(volume)
        self.wait(0.4)
        self.assertEqual(Astro.channelOfSlice(volume, red), 30)

        # the readout: the data shown in the view under the cursor (the
        # blanked copy: 0), with its name
        wb.dropNode("Red", blanked.GetID())
        self.wait(0.4)
        sliceWidget = layoutManager.sliceWidget("Red")
        view = sliceWidget.sliceView()
        crosshair = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLCrosshairNode")
        centre = Astro._matrix(volume, True).MultiplyPoint([67, 35, 30, 1.0])[:3]
        xyToRAS = red.GetXYToRAS()
        rasToXY = vtk.vtkMatrix4x4()
        vtk.vtkMatrix4x4.Invert(xyToRAS, rasToXY)
        xyz = rasToXY.MultiplyPoint([centre[0], centre[1], centre[2], 1.0])[:3]
        crosshair.SetCursorPositionXYZ(xyz, red)
        self.process()
        status = wb.statusBar.labels
        self.assertEqual(status["volume"].text, blanked.GetName())
        self.assertIn(">0 ", status["value"].text)
        self.assertNotEqual(Astro.readout(volume, centre)["value"], 0.0)
        self.assertEqual(status["mask"].text, "")
        # a mask of the dataset, shown: its segment under the cursor
        labelmap = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLLabelMapVolumeNode")
        image = vtk.vtkImageData()
        image.SetDimensions(volume.GetImageData().GetDimensions())
        image.AllocateScalars(vtk.VTK_UNSIGNED_CHAR, 1)
        image.GetPointData().GetScalars().Fill(0)
        for i in range(62, 73):
            for j in range(30, 41):
                for k in range(25, 36):
                    image.SetScalarComponentFromDouble(i, j, k, 0, 7)
        labelmap.SetAndObserveImageData(image)
        ijkToRAS = vtk.vtkMatrix4x4()
        volume.GetIJKToRASMatrix(ijkToRAS)
        labelmap.SetIJKToRASMatrix(ijkToRAS)
        mask = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentationNode", volume.GetName() + "_mask")
        mask.SetReferenceImageGeometryParameterFromVolumeNode(volume)
        slicer.modules.segmentations.logic().ImportLabelmapToSegmentationNode(labelmap, mask)
        slicer.mrmlScene.RemoveNode(labelmap)
        mask.CreateDefaultDisplayNodes()
        segmentID = mask.GetSegmentation().GetNthSegmentID(0)
        self.assertEqual(Astro.segmentAt(mask, centre)[0], segmentID)
        self.assertIsNone(Astro.segmentAt(mask, Astro._matrix(volume, True).MultiplyPoint([5, 5, 5, 1.0])[:3]))
        wb.onDatasetClicked(volume)
        self.wait(0.4)
        crosshair.SetCursorPositionXYZ(xyz, red)
        self.process()
        self.assertEqual(status["volume"].text, volume.GetName())
        self.assertIn(mask.GetSegmentation().GetSegment(segmentID).GetName(), status["mask"].text)
        self.assertIn(f"({mask.GetName()})", status["mask"].text)

        # a profile clicked: the views with the plot, showing the profiles
        # of the smoothed cube (the profile here has no plot series: none)
        wb.showProduct(profile.GetID())
        self.wait(0.4)
        self.assertEqual(layoutManager.layoutLogic().GetLayoutNode().GetViewArrangement(), wb.PLOT_VIEWS)
        self.assertIs(wb.activeVolume(), volume)
        card = slicer.util.findChild(wb.drawer, f"DatasetCard_{volume.GetID()}")
        self.assertTrue(card.isProductShown(mask.GetID()))

        # a 3D view added by a module (e.g. while smoothing) shifts the
        # indices of the 3D views: one bar per view, keyed by its index now
        viewNode = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLViewNode")
        viewNode.SetLayoutName("AstroTestExtra")
        viewNode.SetLayoutLabel("E")
        self.process()
        wb.setViewLayout(2)
        self.wait(0.4)
        for index in range(layoutManager.threeDViewCount):
            widget = layoutManager.threeDWidget(index)
            bars = [child for child in widget.findChildren("QFrame") if child.objectName == "AstroViewBar"]
            self.assertLessEqual(len(bars), 1, widget.objectName)
            if f"3D{index}" in wb.views.bars:
                self.assertIs(wb.views.bars[f"3D{index}"].threeDWidget, widget)

    def test_CardsWithTwoThreeDViews(self):
        """The dots and the clicks of the cards with two 3D views: amber where
        the active view shows the data, green in another view, none if it is
        shown nowhere (e.g. hidden with the eyes); a product, a mask and the
        card of the dataset clicked."""
        volume = self.cube()
        clone = slicer.modules.volumes.logic().CloneVolume
        smoothed = clone(slicer.mrmlScene, volume, volume.GetName() + "_Filtered_Gaussian_1")
        other = clone(slicer.mrmlScene, volume, "OtherCube")
        wb = workbench()
        wb.enter()
        wb.activate(volume)
        layoutNode = slicer.app.layoutManager().layoutLogic().GetLayoutNode()
        arrangement = layoutNode.GetViewArrangement()
        Card = slicer.qSlicerAstroDatasetCard
        ACTIVE, OTHER, NOWHERE = Card.ShownInActiveView, Card.ShownInAView, Card.ShownNowhere

        def dots():
            """The dots drawn on the cards: the dataset, its smoothed copy
            and the other cube."""
            self.wait(0.3)
            self.waitUntil(wb.isSettled, 30.0)
            card = slicer.util.findChild(wb.drawer, f"DatasetCard_{volume.GetID()}")
            otherCard = slicer.util.findChild(wb.drawer, f"DatasetCard_{other.GetID()}")
            shown = wb.shownViews()
            self.assertEqual(card.shownState(), wb.shownState(volume.GetID(), shown))
            return [card.shownState(), wb.shownState(smoothed.GetID(), shown), otherCard.shownState()]

        def cubes():
            """The cube of each 3D view (one: two would be drawn one over the
            other)."""
            drawn = []
            for key in wb.threeDKeys():
                volumes = [displayNode.GetDisplayableNode()
                           for displayNode in slicer.util.getNodesByClass("vtkMRMLVolumeRenderingDisplayNode")
                           if displayNode.GetVisibility() and displayNode.IsDisplayableInView(wb.viewNodeID(key))]
                self.assertEqual(len(volumes), 1, [node.GetName() for node in volumes])
                drawn += volumes
            return drawn

        try:
            wb.setViewLayout(5)
            self.wait(0.6)
            first, second = wb.threeDKeys()
            self.assertEqual(cubes(), [volume, volume])
            for key in (first, second, "Red"):
                wb.setActiveView(key)
                self.assertEqual(dots(), [ACTIVE, NOWHERE, NOWHERE])

            # another cube on the second 3D view
            wb.dropNode(second, other.GetID())
            self.assertEqual(cubes(), [volume, other])
            self.assertEqual(dots(), [OTHER, NOWHERE, ACTIVE])
            wb.setActiveView(first)
            self.assertEqual(dots(), [ACTIVE, NOWHERE, OTHER])
            # hidden there with the eye: shown nowhere; shown again
            wb.views.bars[second].visibilityButton.click()
            self.assertEqual(dots(), [ACTIVE, NOWHERE, NOWHERE])
            wb.views.bars[second].visibilityButton.click()
            self.assertEqual(dots(), [ACTIVE, NOWHERE, OTHER])

            # the smoothed copy on the second view; a click on it: the
            # dataset back there; clicked again: in place of the dataset
            wb.dropNode(second, smoothed.GetID())
            self.assertEqual(cubes(), [volume, smoothed])
            self.assertEqual(dots(), [OTHER, ACTIVE, NOWHERE])
            wb.showProduct(smoothed.GetID())
            self.assertEqual(dots(), [ACTIVE, NOWHERE, NOWHERE])
            self.assertEqual(cubes(), [volume, volume])
            wb.showProduct(smoothed.GetID())
            self.assertEqual(dots(), [NOWHERE, ACTIVE, NOWHERE])
            self.assertEqual(cubes(), [smoothed, smoothed])
            wb.onDatasetClicked(volume)
            self.assertEqual(dots(), [ACTIVE, NOWHERE, NOWHERE])
            self.assertEqual(cubes(), [volume, volume])

            # the second view active, then a layout without it: another view
            # is the active one
            wb.setActiveView(second)
            slicer.app.layoutManager().setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutFourUpView)
            self.assertEqual(dots(), [ACTIVE, NOWHERE, NOWHERE])
            self.assertIn(wb.activeViewKey, wb.mappedViewKeys())
        finally:
            layoutNode.SetViewArrangement(arrangement)
            self.process(20)

    def test_ProductActions(self):
        """The dots of the cards (amber: shown in the active view, green: in
        another view; they follow the visibility), a cube dropped on a view
        (shown there only, the active dataset stays), a click on the card
        (views fitted, channel kept), products renamed and deleted from
        the card (still products of their data for the Workbench and the
        panels), profiles shown and hidden with a click, the outputs of the
        panels after a map removed."""
        import vtk
        from AstroWorkbenchLib import Astro
        volume = self.cube()
        selection = slicer.app.applicationLogic().GetSelectionNode()
        selection.SetActiveVolumeID(volume.GetID())
        clone = slicer.modules.volumes.logic().CloneVolume
        smoothed = clone(slicer.mrmlScene, volume, volume.GetName() + "_Filtered_Gaussian_1")
        other = clone(slicer.mrmlScene, volume, "OtherCube")
        mom0 = clone(slicer.mrmlScene, smoothed, smoothed.GetName() + "_mom0")
        mom0.SetAttribute("SlicerAstro.DATAMODEL", "ZEROMOMENTMAP")
        mom0.SetAttribute("SlicerAstro.NAXIS", "2")
        mom1 = clone(slicer.mrmlScene, smoothed, smoothed.GetName() + "_mom1")
        mom1.SetAttribute("SlicerAstro.DATAMODEL", "FIRSTMOMENTMAP")
        mom1.SetAttribute("SlicerAstro.NAXIS", "2")
        profile = clone(slicer.mrmlScene, smoothed, smoothed.GetName() + "_Profile_1")
        profile.SetAttribute("SlicerAstro.DATAMODEL", "PROFILE")
        profile.SetAttribute("SlicerAstro.NAXIS", "1")
        # the plot series of the profile, as the Profiles panel makes them
        table = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLTableNode", profile.GetName() + "_Table")
        for column in ("Velocity", "Flux"):
            array = vtk.vtkDoubleArray()
            array.SetName(column)
            array.SetNumberOfTuples(3)
            table.AddColumn(array)
        profile.SetNodeReferenceID(Astro.PROFILE_TABLE_ROLE, table.GetID())
        series = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLPlotSeriesNode", profile.GetName())
        series.SetAndObserveTableNodeID(table.GetID())
        series.SetXColumnName("Velocity")
        series.SetYColumnName("Flux")
        chart = slicer.util.getFirstNodeByClassByName("vtkMRMLPlotChartNode", Astro.PROFILE_CHART_NAME) or \
            slicer.mrmlScene.AddNewNodeByClass("vtkMRMLPlotChartNode", Astro.PROFILE_CHART_NAME)
        wb = workbench()
        wb.enter()
        wb.setViewLayout(2)
        wb.activate(volume)
        self.wait(0.6)
        layoutManager = slicer.app.layoutManager()
        logic = slicer.vtkSlicerAstroVolumeLogic
        card = lambda node: slicer.util.findChild(wb.drawer, f"DatasetCard_{node.GetID()}")
        ACTIVE, OTHER = slicer.qSlicerAstroDatasetCard.ShownInActiveView, slicer.qSlicerAstroDatasetCard.ShownInAView

        # the dot of the dataset: in the active view (amber)
        wb.setActiveView("Red")
        self.wait(0.3)
        self.assertEqual(card(volume).shownState(), ACTIVE)
        self.assertEqual(card(other).shownState(), slicer.qSlicerAstroDatasetCard.ShownNowhere)
        # another cube dropped on a view: shown there only, the active
        # dataset stays; the view dropped on is the active one
        wb.dropNode("Yellow", other.GetID())
        self.wait(0.4)
        self.assertIs(wb.activeVolume(), volume)
        self.assertEqual(layoutManager.sliceWidget("Yellow").mrmlSliceCompositeNode().GetBackgroundVolumeID(),
                         other.GetID())
        self.assertEqual(layoutManager.sliceWidget("Red").mrmlSliceCompositeNode().GetBackgroundVolumeID(),
                         volume.GetID())
        self.assertEqual(card(other).shownState(), ACTIVE)
        self.assertEqual(card(volume).shownState(), OTHER)
        wb.setActiveView("Red")
        self.wait(0.2)
        self.assertEqual(card(other).shownState(), OTHER)
        self.assertEqual(card(volume).shownState(), ACTIVE)
        # a click on the card: the dataset back in every view, the views
        # fitted (the channel kept)
        red = layoutManager.sliceWidget("Red").mrmlSliceNode()
        wb.scrubberBar.scrubber.currentIndex = 30
        self.process()
        fieldOfView = list(red.GetFieldOfView())
        red.SetFieldOfView(fieldOfView[0] * 0.2, fieldOfView[1] * 0.2, fieldOfView[2])
        wb.onDatasetClicked(volume)
        self.wait(0.4)
        self.assertGreater(red.GetFieldOfView()[0], fieldOfView[0] * 0.5)
        self.assertEqual(Astro.channelOfSlice(volume, red), 30)
        # the 3D view fitted to the data it shows (the cube), not to the
        # labels of the sky axes
        from AstroWorkbenchLib import Views
        threeD = layoutThreeDWidget()
        if wb.visibility.renderedVolume(threeD.mrmlViewNode().GetID()) is volume:
            cubeBounds = [0.0] * 6
            volume.GetRASBounds(cubeBounds)
            shownBounds = Views.visibleBoundsIn3DView(threeD.mrmlViewNode())
            for axis in range(6):
                self.assertAlmostEqual(shownBounds[axis], cubeBounds[axis], places=3)
            camera = threeD.threeDView().renderWindow().GetRenderers().GetFirstRenderer().GetActiveCamera()
            for axis in range(3):
                self.assertAlmostEqual(camera.GetFocalPoint()[axis],
                                       0.5 * (cubeBounds[2 * axis] + cubeBounds[2 * axis + 1]), places=2)
        self.assertEqual(card(other).shownState(), slicer.qSlicerAstroDatasetCard.ShownNowhere)

        # a mask: its dot follows its visibility
        mask = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentationNode", volume.GetName() + "_mask")
        mask.SetReferenceImageGeometryParameterFromVolumeNode(volume)
        mask.CreateDefaultDisplayNodes()
        mask.GetSegmentation().AddEmptySegment("Source1")
        wb.refresh()
        self.wait(0.6)
        self.assertTrue(logic.IsMaskSegmentation(mask))
        self.assertTrue(card(volume).isProductShown(mask.GetID()))
        mask.GetDisplayNode().SetVisibility(False)
        self.wait(0.4)
        self.assertFalse(card(volume).isProductShown(mask.GetID()))
        mask.GetDisplayNode().SetVisibility(True)
        self.wait(0.4)
        self.assertTrue(card(volume).isProductShown(mask.GetID()))
        # the mask dragged onto a view: also shown there (hidden: there
        # only; shown in every view of its cube: as it is), if the view
        # shows its cube (not on another cube: a message); clicked on the
        # card: in every view of its cube again
        redID, greenID = wb.viewNodeID("Red"), wb.viewNodeID("Green")
        wb.dropNode("Green", other.GetID())
        self.wait(0.3)
        wb.dropNode("Green", mask.GetID())
        self.wait(0.3)
        self.assertNotIn(greenID, list(mask.GetDisplayNode().GetViewNodeIDs()))
        self.assertIn(mask.GetName(), wb.statusBar.hint.text)
        everywhere = sorted(mask.GetDisplayNode().GetViewNodeIDs())
        self.assertGreater(len(everywhere), 1)
        wb.dropNode("Red", mask.GetID())
        self.wait(0.3)
        self.assertEqual(sorted(mask.GetDisplayNode().GetViewNodeIDs()), everywhere)
        wb.showProduct(mask.GetID())
        self.wait(0.3)
        self.assertFalse(wb.isMaskShown(mask))
        wb.dropNode("Red", mask.GetID())
        self.wait(0.3)
        self.assertTrue(wb.isMaskShown(mask))
        self.assertEqual(list(mask.GetDisplayNode().GetViewNodeIDs()), [redID])
        secondKey = next(key for key in ("Yellow", workbench().threeDKey(), "Green", "Slice4", "Slice5")
                         if wb.viewNodeID(key) in wb.visibility.allowedViews(mask) and key != "Red")
        wb.dropNode(secondKey, mask.GetID())
        self.wait(0.3)
        self.assertEqual(sorted(mask.GetDisplayNode().GetViewNodeIDs()), sorted([redID, wb.viewNodeID(secondKey)]))
        wb.showProduct(mask.GetID())
        self.wait(0.3)
        self.assertTrue(wb.isMaskShown(mask))
        self.assertGreater(len(mask.GetDisplayNode().GetViewNodeIDs()), 1)
        wb.onDatasetClicked(volume)
        self.wait(0.4)

        # a profile clicked: shown in the plot (in its own colour: another
        # profile in the chart has its colour), clicked again: hidden
        orange = (230 / 255., 159 / 255., 0.)
        series.SetColor(*orange)
        shownSeries = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLPlotSeriesNode", "OtherProfile")
        shownSeries.SetColor(*orange)
        chart.AddAndObservePlotSeriesNodeID(shownSeries.GetID())
        wb.showProduct(profile.GetID())
        self.wait(0.4)
        self.assertNotAlmostEqual(series.GetColor()[2], shownSeries.GetColor()[2], places=2)
        self.assertEqual(layoutManager.layoutLogic().GetLayoutNode().GetViewArrangement(), wb.PLOT_VIEWS)
        self.assertTrue(chart.HasPlotSeriesNodeID(series.GetID()))
        self.assertEqual(layoutManager.plotWidget(0).mrmlPlotViewNode().GetPlotChartNodeID(), chart.GetID())
        self.assertTrue(card(volume).isProductShown(profile.GetID()))
        wb.showProduct(profile.GetID())
        self.wait(0.4)
        self.assertFalse(chart.HasPlotSeriesNodeID(series.GetID()))
        self.assertFalse(card(volume).isProductShown(profile.GetID()))

        # renamed from the card (Enter in the field of its row)
        def rename(node, name):
            card(volume).startProductRename(node.GetID())
            edit = slicer.util.findChild(card(volume), "ProductRenameEdit")
            self.assertEqual(edit.text, node.GetName())
            edit.text = name
            edit.returnPressed()
            self.wait(0.4)
            self.assertEqual(node.GetName(), name)
        rename(mom0, "Total intensity")
        # still the moment-0 map of the smoothed cube: under it on the card,
        # the Moments step done
        tree = [(product[4], depth, parent) for product, depth, parent in Astro.productTree(volume, slicer.mrmlScene)]
        self.assertIn((mom0, 1, smoothed), tree)
        self.assertEqual(mom0.GetAttribute(Astro.PRODUCT_NAME_ATTRIBUTE), smoothed.GetName() + "_mom0")
        self.assertIs(mom0.GetNodeReference(Astro.PRODUCT_OF_ROLE), smoothed)
        states = {button.step.name: button.step.state(volume) for button in wb.inspector.stepButtons}
        self.assertEqual(states["Moments"], "done")
        # the smoothed cube renamed: its products stay under it, it stays
        # the smoothed copy (Smooth step done, the panels reuse it), the
        # profile stays a profile of it (Profiles panel)
        smoothedName = smoothed.GetName()
        rename(smoothed, "Smoothed WEIN069")
        tree = [(product[4], depth, parent) for product, depth, parent in Astro.productTree(volume, slicer.mrmlScene)]
        for node in (mom0, mom1, profile):
            self.assertIn((node, 1, smoothed), tree)
        self.assertIn((smoothed, 0, volume), tree)
        self.assertTrue(logic.HasProductToken(smoothed, "_Filtered_"))
        self.assertTrue(logic.IsProductOf(profile, smoothed, "_Profile_"))
        self.assertFalse(logic.IsProductOf(profile, volume, "_Profile_"))
        self.assertEqual(logic.GetProductName(smoothed), smoothedName)
        states = {button.step.name: button.step.state(volume) for button in wb.inspector.stepButtons}
        self.assertEqual(states["Smooth"], "done")
        self.assertEqual(states["Profiles"], "done")
        # a product made after the rename: named after the new name, under it
        mom2 = clone(slicer.mrmlScene, smoothed, smoothed.GetName() + "_mom2")
        mom2.SetAttribute("SlicerAstro.DATAMODEL", "SECONDMOMENTMAP")
        mom2.SetAttribute("SlicerAstro.NAXIS", "2")
        self.assertIs(Astro.parentOf(mom2, Astro.astroVolumes(slicer.mrmlScene)), smoothed)
        # the series of a renamed profile: the legend follows
        rename(profile, "Spectrum")
        self.assertEqual(series.GetName(), "Spectrum")
        # Escape: no rename
        card(volume).startProductRename(mom1.GetID())
        edit = slicer.util.findChild(card(volume), "ProductRenameEdit")
        edit.text = "nothing"
        card(volume).cancelProductEdits()
        self.process()
        self.assertNotEqual(mom1.GetName(), "nothing")
        self.assertTrue(slicer.util.findChild(card(volume), f"Product_{mom1.GetID()}").visible)

        # an output of the Moment maps panel removed: no other map takes its
        # place (the next computation makes a new one)
        panel = slicer.modules.astromomentmaps.widgetRepresentation()
        selector = slicer.util.findChild(panel, "ZeroMomentVolumeNodeSelector")
        selector.setCurrentNode(mom0)
        self.process()
        slicer.mrmlScene.RemoveNode(mom0)
        self.process()
        self.assertIsNone(selector.currentNode())

        # deleted from the card, confirmed in place: with its products
        wb.refresh()
        self.wait(0.4)
        card(volume).requestProductDelete(smoothed.GetID())
        confirm = slicer.util.findChild(card(volume), "ProductDeleteConfirm")
        self.assertIn("3 products made from it", slicer.util.findChild(confirm, "ProductDeleteMore").text)
        self.assertLessEqual(card(volume).width, wb.drawer.cardsLayout.parentWidget().width)
        slicer.util.findChild(confirm, "ProductDeleteCancel").click()
        self.process()
        self.assertIsNotNone(smoothed.GetScene())
        card(volume).requestProductDelete(smoothed.GetID())
        confirm = slicer.util.findChild(card(volume), "ProductDeleteConfirm")
        slicer.util.findChild(confirm, "ProductDeleteAccept").click()
        self.wait(0.4)
        for node in (smoothed, mom1, mom2, profile, table, series):
            self.assertIsNone(node.GetScene())
        self.assertIsNotNone(volume.GetScene())
        self.assertIsNotNone(other.GetScene())
        self.assertIs(wb.activeVolume(), volume)

    def test_Theme(self):
        """The theme switch restyles the Workbench."""
        theme = slicer.app.property("SlicerAstroTheme")
        mode = theme.mode
        workbench().enter()
        self.process()
        header = slicer.util.findChild(slicer.util.mainWindow(), "WorkbenchHeader")
        theme.setMode("dark")
        self.process()
        self.assertTrue(theme.dark)
        darkSheet = header.styleSheet
        theme.setMode("light")
        self.process()
        self.assertFalse(theme.dark)
        self.assertNotEqual(header.styleSheet, darkSheet)
        self.assertIn(theme.color("panel").name(), header.styleSheet.lower())
        # the views follow: light bars and slice backgrounds, Slicer's
        # gradient in the 3D views
        sliceView = slicer.app.layoutManager().sliceWidget("Red").sliceView()
        self.assertEqual(sliceView.backgroundColor.name(), theme.color("view").name())
        viewNode = layoutThreeDWidget().mrmlViewNode()
        self.assertAlmostEqual(viewNode.GetBackgroundColor()[2], 0.9098039215686275, places=6)
        self.assertAlmostEqual(viewNode.GetBackgroundColor2()[2], 0.7450980392156863, places=6)
        theme.setMode("dark")
        self.process()
        self.assertEqual(sliceView.backgroundColor.name(), "#070a12")
        self.assertAlmostEqual(viewNode.GetBackgroundColor2()[2], 18 / 255.0, places=6)
        # new markups take the theme colours (selected accent-ink, points
        # data, hovered ok) of the dark and the light mode
        for themeMode in ("light", "dark"):
            theme.setMode(themeMode)
            self.process()
            line = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLMarkupsLineNode")
            line.CreateDefaultDisplayNodes()
            display = line.GetDisplayNode()
            for value, token in ((display.GetSelectedColor(), "accent-ink"), (display.GetColor(), "data"),
                                 (display.GetActiveColor(), "ok")):
                expected = theme.color(token)
                for component, reference in zip(value, (expected.redF(), expected.greenF(), expected.blueF())):
                    self.assertAlmostEqual(component, reference, places=6, msg=f"{themeMode} {token}")
            slicer.mrmlScene.RemoveNode(line)
        # only the defaults follow the theme: the colours of existing markups
        # (e.g. changed by the user) are kept when the theme changes
        theme.setMode("dark")
        self.process()
        line = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLMarkupsLineNode")
        line.CreateDefaultDisplayNodes()
        display = line.GetDisplayNode()
        display.SetSelectedColor(0.1, 0.2, 0.3)
        unchanged = display.GetColor()
        theme.setMode("light")
        self.process()
        for component, reference in zip(display.GetSelectedColor(), (0.1, 0.2, 0.3)):
            self.assertAlmostEqual(component, reference, places=6)
        for component, reference in zip(display.GetColor(), unchanged):
            self.assertAlmostEqual(component, reference, places=6)
        slicer.mrmlScene.RemoveNode(line)
        theme.setMode(mode)

    def colorBar(self, view):
        """The displayable manager of the colour bar of a view, after a render."""
        view.forceRender()
        return view.displayableManagerByClassName("vtkMRMLAstroColorBarDisplayableManager")

    def test_ColorBar(self):
        """The colour bar of the 2D and 3D views: its buttons, the values in the
        unit that suits them, and the bar that follows the limits, the colours
        and the data."""
        import vtk
        volume = self.cube()
        wb = workbench()
        wb.enter()
        wb.header.layoutButton.setCurrentIndex(2)
        self.wait(0.6)
        sliceView = slicer.app.layoutManager().sliceWidget("Red").sliceView()
        view3D = layoutThreeDWidget().threeDView()
        # (each 3D view has its bar with a button of this name)
        buttons = [wb.views.bars[key].colorBar for key in ("Red", wb.threeDKey())]
        labels = lambda view: [float(text) for text in self.colorBar(view).GetLabels().split("|") if text]
        self.assertEqual(volume.GetAttribute("SlicerAstro.BUNIT").strip().upper(), "JY/BEAM")

        # off, until the button of the view is pressed; only in this view
        for view, button in zip((sliceView, view3D), buttons):
            button.checked = False
            self.assertFalse(self.colorBar(view).IsShown())
        buttons[0].click()
        self.assertTrue(self.colorBar(sliceView).IsShown())
        self.assertFalse(self.colorBar(view3D).IsShown())
        buttons[1].click()
        for view in (sliceView, view3D):
            bar = self.colorBar(view)
            self.assertTrue(bar.IsShown())
            self.assertEqual(bar.GetTitle(), "mJy/beam")
            self.assertGreaterEqual(len(labels(view)), 3)
            self.assertGreater(bar.GetNumberOfMinorTicks(), 0)
            # inside the view
            bounds = [0.0] * 4
            bar.GetBounds(bounds)
            size = view.renderWindow().GetSize()
            self.assertTrue(0 <= bounds[0] < bounds[1] <= size[0] and 0 <= bounds[2] < bounds[3] <= size[1], bounds)

        # the depth of the surfaces in the 3D view, which picking reads, is not
        # cleared, with the bar and without
        source = vtk.vtkSphereSource()
        source.SetRadius(10.0)
        source.SetCenter(view3D.cameraNode().GetCamera().GetFocalPoint())
        surface = vtk.vtkActor()
        surface.SetMapper(vtk.vtkPolyDataMapper())
        surface.GetMapper().SetInputConnection(source.GetOutputPort())
        renderer = view3D.renderWindow().GetRenderers().GetFirstRenderer()
        center = [size // 2 for size in view3D.renderWindow().GetSize()]
        for _ in range(2):
            depths = []
            for shown in (False, True):
                (renderer.AddActor if shown else renderer.RemoveActor)(surface)
                view3D.forceRender()
                values = vtk.vtkFloatArray()
                view3D.renderWindow().GetZbufferData(*center, *center, values)
                depths.append(values.GetValue(0))
            renderer.RemoveActor(surface)
            self.assertLess(depths[1], depths[0])
            buttons[1].click()
        self.assertTrue(self.colorBar(view3D).IsShown())

        # 2D: the limits and the unit follow the window
        display = volume.GetDisplayNode()
        display.AutoWindowLevelOff()
        before = labels(view3D)
        for low, high, unit, factor in ((-0.001, 0.003, "mJy/beam", 1.0e3), (0.0, 0.006, "mJy/beam", 1.0e3),
                                        (0.0, 2.0e-5, "\u00b5Jy/beam", 1.0e6), (0.0, 20.0, "Jy/beam", 1.0)):
            display.SetWindowLevelMinMax(low, high)
            bar = self.colorBar(sliceView)
            values = labels(sliceView)
            self.assertEqual(bar.GetTitle(), unit)
            self.assertGreaterEqual(values[0], low * factor - 1e-6)
            self.assertLessEqual(values[-1], high * factor * (1 + 1e-6))
            self.assertGreater(values[-1] - values[0], 0.5 * (high - low) * factor)
            # at least three digits in the largest value
            self.assertGreaterEqual(len(bar.GetLabels().split("|")[-1].replace(".", "").lstrip("0")), 3)
        self.assertEqual(labels(view3D), before)
        # the unit of the data, whatever its letters; no prefix with a power;
        # units without a brightness as they are
        display.SetWindowLevelMinMax(0.0, 0.05)
        unitOfData = volume.GetAttribute("SlicerAstro.BUNIT")
        for unit, title in (("jy/beam", "mJy/beam"), ("K", "mK"), ("JY/BEAM KM/S", "mJy/beam km/s"),
                            ("mJy/beam", "mJy/beam"), ("K^2", "K^2"), ("counts", "counts"), ("UNDEFINED", "")):
            volume.SetAttribute("SlicerAstro.BUNIT", unit)
            self.assertEqual(self.colorBar(sliceView).GetTitle(), title, unit)
        volume.SetAttribute("SlicerAstro.BUNIT", unitOfData)
        # a negative window (inverted colours): the same values; a range too
        # narrow for round values: no bar
        display.SetWindowLevelMinMax(0.0, 0.006)
        before = labels(sliceView)
        display.SetWindowLevel(-0.006, 0.003)
        self.assertEqual(labels(sliceView), before)
        display.SetWindowLevelMinMax(1420.4, 1420.4 + 5.0e-13)
        self.assertFalse(self.colorBar(sliceView).IsShown())
        display.SetWindowLevelMinMax(0.0, 0.006)
        self.assertTrue(self.colorBar(sliceView).IsShown())

        # 3D: they follow the colour function
        preset = slicer.util.findChild(wb.inspector, "RenderingPreset")
        shown = set()
        for index in range(3, 6):
            preset.setCurrentIndex(index)
            preset.activated(index)
            self.wait(0.4)
            shown.add(self.colorBar(view3D).GetLabels())
        self.assertGreater(len(shown), 1)
        rendering = slicer.modules.volumerendering.logic().GetFirstVolumeRenderingDisplayNode(volume)
        propertyNode = rendering.GetVolumePropertyNode()
        opacity = vtk.vtkPiecewiseFunction()
        for point in ((-1.0, 0.0), (0.004, 0.0), (0.005, 1.0), (1.0, 1.0)):
            opacity.AddPoint(*point)
        colors = vtk.vtkColorTransferFunction()
        colors.AddRGBPoint(0.0, 0, 0, 1)
        colors.AddRGBPoint(0.012, 1, 0, 0)
        propertyNode.SetScalarOpacity(opacity)
        propertyNode.SetColor(colors)
        self.assertEqual((labels(view3D)[0], labels(view3D)[-1]), (4.0, 12.0))

        # hidden with the rendering, without data, and with the button
        rendering.SetVisibility(False)
        self.assertFalse(self.colorBar(view3D).IsShown())
        rendering.SetVisibility(True)
        self.assertTrue(self.colorBar(view3D).IsShown())
        hierarchy = slicer.mrmlScene.GetSubjectHierarchyNode()
        folder = hierarchy.CreateFolderItem(hierarchy.GetSceneItemID(), "Hidden")
        hierarchy.SetItemParent(hierarchy.GetItemByDataNode(volume), folder)
        folderDisplay = slicer.vtkMRMLFolderDisplayNode.AddDisplayNodeForItem(hierarchy, folder)
        folderDisplay.SetVisibility(False)
        self.assertFalse(self.colorBar(view3D).IsShown())
        folderDisplay.SetVisibility(True)
        self.assertTrue(self.colorBar(view3D).IsShown())
        buttons[0].click()
        self.assertFalse(self.colorBar(sliceView).IsShown())
        buttons[0].click()
        self.assertTrue(self.colorBar(sliceView).IsShown())
        slicer.mrmlScene.RemoveNode(volume)
        self.process()
        for view, button in zip((sliceView, view3D), buttons):
            self.assertFalse(self.colorBar(view).IsShown())
            button.checked = False

    def openExport(self, kind):
        """The Export tab at a page (0: picture, 1: movie, 2: mask), its files
        in a new folder. The settings come back at the end of the test."""
        wb = workbench()
        wb.enter()
        wb.header.layoutButton.setCurrentIndex(2)
        self.wait(0.6)
        panel = wb.inspector.exportPanel
        settings = slicer.app.userSettings()
        keys = [key for key in settings.allKeys() if key.startswith("SlicerAstro/Export/")]
        saved = {key: settings.value(key) for key in keys}
        directory = panel.figureMaker.directory
        # (of this test: others run at the same time)
        root = os.path.join(slicer.app.temporaryPath, "AstroExportTest", self._testMethodName)

        def restore():
            for key in settings.allKeys():
                if key.startswith("SlicerAstro/Export/"):
                    settings.remove(key)
            for key, value in saved.items():
                settings.setValue(key, value)
            # (the panel is deleted when the Workbench is left)
            slicer.qSlicerAstroFigureMaker().directory = directory
            shutil.rmtree(root, ignore_errors=True)

        self.addCleanup(restore)
        self.addCleanup(lambda: self.assertIsNone(panel.views.viewWindow))
        shutil.rmtree(root, ignore_errors=True)
        panel.figureMaker.directory = root
        wb.inspector.tabs["Export"].click()
        panel.kind.setCurrentIndex(kind)
        self.process()
        return wb, panel, root

    @staticmethod
    def files(folder):
        return sorted(os.listdir(folder)) if os.path.isdir(folder) else []

    def test_WCSAxesSettings(self):
        """Astro settings: the WCS axes of the 2D and of the 3D views, each
        with its setting, in the present views, in the new ones and after the
        scene is closed; the button of a view changes that view only."""
        self.cube()
        wb = workbench()
        wb.enter()
        self.process(30)
        settings = slicer.app.userSettings()
        keys = {"vtkMRMLSliceNode": "SlicerAstro/WCSAxes2D", "vtkMRMLViewNode": "SlicerAstro/WCSAxes3D"}
        saved = {key: settings.value(key) for key in keys.values()}
        headset = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLVirtualRealityViewNode")
        page = slicer.app.property("SlicerAstroPageHost").showSettings(slicer.util.mainWindow())
        none = slicer.vtkMRMLAbstractViewNode.RulerTypeNone

        def shown(viewClass):
            # (the view of the headset has a class of its own)
            return {node.GetRulerType() != none for node in slicer.util.getNodesByClass(viewClass)
                    if node.GetClassName() == viewClass}
        boxes = {viewClass: slicer.util.findChild(page, f"Settings{key.split('/')[1]}CheckBox")
                 for viewClass, key in keys.items()}
        try:
            for viewClass, other in (tuple(keys), tuple(keys)[::-1]):
                before = shown(other)
                for visible in (False, True, False):
                    boxes[viewClass].checked = not visible
                    boxes[viewClass].checked = visible
                    self.assertEqual(settings.value(keys[viewClass]) in (True, "true"), visible)
                    self.assertEqual(shown(viewClass), {visible})
                    self.assertEqual(shown(other), before)
                    # (a new view of a layout)
                    node = slicer.mrmlScene.CreateNodeByClass(viewClass)
                    node.UnRegister(None)
                    self.assertEqual(node.GetRulerType() != none, visible)
                    # (in one colour in all the views)
                    if visible:
                        self.assertEqual(node.GetRulerColor(), slicer.vtkMRMLAbstractViewNode.RulerColorYellow)
            if headset is not None:
                boxes["vtkMRMLViewNode"].checked = True
                self.assertEqual(headset.GetRulerType(), none)
            # the buttons of the views follow, and change their view only
            boxes["vtkMRMLSliceNode"].checked = True
            boxes["vtkMRMLViewNode"].checked = True
            self.process()
            bars = wb.views.bars
            key = wb.threeDKey()
            self.assertTrue(bars["Red"].axesButton.checked)
            self.assertTrue(bars[key].wcsAxesButton.checked)
            bars["Red"].axesButton.click()
            self.assertEqual(shown("vtkMRMLSliceNode"), {True, False})
            # (a style chosen in a view is not changed)
            green = slicer.app.layoutManager().sliceWidget("Green").mrmlSliceNode()
            green.SetRulerType(slicer.vtkMRMLAbstractViewNode.RulerTypeThick)
            boxes["vtkMRMLSliceNode"].checked = False
            self.assertEqual(shown("vtkMRMLSliceNode"), {False})
            green.SetRulerType(slicer.vtkMRMLAbstractViewNode.RulerTypeThick)
            boxes["vtkMRMLSliceNode"].checked = True
            self.assertEqual(shown("vtkMRMLSliceNode"), {True})
            self.assertEqual(green.GetRulerType(), slicer.vtkMRMLAbstractViewNode.RulerTypeThick)
            self.assertTrue(boxes["vtkMRMLSliceNode"].checked)
            # a new scene: as in the settings
            slicer.mrmlScene.Clear(0)
            self.process()
            self.assertEqual(shown("vtkMRMLSliceNode"), {True})
            self.assertEqual(shown("vtkMRMLViewNode"), {True})
        finally:
            boxes["vtkMRMLSliceNode"].checked = True
            boxes["vtkMRMLViewNode"].checked = False
            for name, value in saved.items():
                if value is None:
                    settings.remove(name)
                else:
                    settings.setValue(name, value)
            page.close()

    def test_ExportViews(self):
        """Export tab: always one view chosen, the active one, in all the
        layouts; the options of the view; the picture is written."""
        self.cube()
        wb, panel, folder = self.openExport(0)
        names = {}
        for index in range(len(wb.header.layoutButton.LAYOUTS)):
            wb.header.layoutButton.setCurrentIndex(index)
            self.wait(0.4)
            keys = panel.views.keys
            self.assertEqual(sorted(keys), sorted(key for key in wb.mappedViewKeys() if not key.startswith("Plot")))
            chosen = [key for number, key in enumerate(keys) if panel.views.button(number).checked]
            self.assertEqual(chosen, [panel.views.key], index)
            self.assertEqual(panel.views.key, wb.activeViewKey)
            names[index] = [panel.views.button(number).text for number in range(len(keys))]
            self.assertEqual(len(set(names[index])), len(keys), names[index])
            # a click chooses the view here and in the layout; the options are
            # those of the view
            for number, key in enumerate(keys):
                panel.views.button(number).click()
                self.process(5)
                self.assertEqual((panel.views.key, wb.activeViewKey), (key, key))
                self.assertIsNotNone(panel.views.view())
                self.assertEqual(panel.rows["Background"][1].isVisibleTo(panel), key.startswith("3D"))
        self.assertIn(1, [len(texts) for texts in names.values()])
        self.assertTrue(any("3D 1" in texts and "3D 2" in texts for texts in names.values()), names)

        # one view maximised with its button, and back
        wb.header.layoutButton.setCurrentIndex(2)
        self.wait(0.4)
        count = len(panel.views.keys)
        maximize = wb.views.bars["Red"].maximizeButton
        def assertSizeOfView():
            size = panel.figureMaker.figureSize(panel.views.view())
            text = f"{size.width()} × {size.height()} pixels"
            self.waitUntil(lambda: panel.pictureSummary.text == text)
            self.assertEqual(panel.pictureSummary.text, text)

        maximize.click()
        self.wait(0.4)
        self.assertEqual((panel.views.keys, panel.views.key), (["Red"], "Red"))
        assertSizeOfView()
        maximize.click()
        self.wait(0.4)
        self.assertEqual(len(panel.views.keys), count)
        assertSizeOfView()

        # the folder is the one of the Astro settings
        field = slicer.util.findChild(panel.options.control("Folder"), "FigureFolderEdit")
        other = os.path.join(folder, "other")
        field.text = other
        field.editingFinished()
        self.assertEqual(os.path.abspath(slicer.qSlicerAstroFigureMaker().directory), os.path.abspath(other))
        panel.figureMaker.directory = folder
        self.assertEqual(os.path.abspath(field.text), os.path.abspath(folder))

        # the picture of the chosen view, with its icon in the page
        panel.pictureButton.pushButton().click()
        self.assertTrue(panel.figureMaker.waitForFiles(60000))
        self.waitUntil(lambda: panel.result.isVisibleTo(panel))
        self.assertEqual(len(self.files(folder)), 1)
        self.assertEqual(os.path.abspath(panel.result.path), os.path.abspath(os.path.join(folder, self.files(folder)[0])))
        self.assertFalse(panel.figureMaker.thumbnail().isNull())

    def movie(self, panel):
        """Presses "Make movie" and waits for the end."""
        self.assertTrue(panel.movieButton.enabled, panel.movieSummary.text)
        panel.movieButton.pushButton().click()
        self.assertTrue(panel.movieMaker.waitForFinished(120000))
        self.process()
        self.assertEqual(panel.message.text if panel.message.isVisibleTo(panel) else "", "")

    def test_ExportWithoutFFmpeg(self):
        """Export tab without FFmpeg: a message with its licence and a button
        that installs it; the images do not need it."""
        self.cube()
        wb, panel, folder = self.openExport(1)
        wb.setActiveView("Red")
        message, button = panel.ffmpeg, panel.movieButton
        shown = lambda: message.isVisibleTo(panel)
        action = lambda: message.findChild("QPushButton", "install")
        try:
            message.setSearchEnabled(False)
            panel.movieFormat.setCurrentIndex(0)
            self.process()
            self.assertTrue(shown())
            self.assertIn("GPL-3", message.text)
            self.assertRegex(message.text, r"\(\d+ MB to download\)")
            self.assertFalse(button.enabled)
            panel.movieFormat.setCurrentIndex(2)
            self.process()
            self.assertFalse(shown())
            self.assertTrue(button.enabled)
            panel.movieFormat.setCurrentIndex(1)
            self.process()
            # an installation that fails: why, and a new attempt
            message.setPackage(os.path.join(folder, "missing.whl"))
            action().click()
            self.assertTrue(message.isInstalling())
            self.assertIn("Installing", message.text)
            self.waitUntil(lambda: not message.isInstalling(), 60)
            self.process()
            self.assertEqual(message.kind, "error")
            self.assertIn("missing", message.text)
            self.assertIsNotNone(action())
            self.assertFalse(button.enabled)
        finally:
            message.setPackage("")
            message.setSearchEnabled(True)
        # found: no message
        self.process()
        self.assertEqual(shown(), not message.program())
        self.assertEqual(button.enabled, bool(message.program()))

    def test_FFmpegSettings(self):
        """Astro settings, Movies: the program found is written in the empty
        field, the one chosen is used and kept, one that does not exist is
        not; without any program the message to install it is there too."""
        import sys

        key = "SlicerAstro/FFmpeg/Path"
        settings = slicer.app.userSettings()
        workbench().enter()
        self.process(30)
        page = slicer.app.property("SlicerAstroPageHost").showSettings(slicer.util.mainWindow())
        field = slicer.util.findChild(page, "SettingsFFmpegEdit")
        message = next(widget for widget in page.findChildren(qt.QWidget)
                       if widget.className() == "qSlicerAstroFFmpegMessage")
        saved = settings.value(key)

        def choose(path):
            field.text = path
            field.editingFinished()
            self.process()

        def samePath(first, second):
            return os.path.normcase(os.path.abspath(first)) == os.path.normcase(os.path.abspath(second))
        try:
            choose("")
            self.assertFalse(settings.contains(key))
            found = message.program()
            self.assertTrue(samePath(field.placeholderText, found) if found else field.placeholderText == "Not found")
            self.assertEqual(message.isVisibleTo(page), not found)
            # (any program will do: it is not started)
            choose(sys.executable)
            self.assertTrue(samePath(settings.value(key), sys.executable))
            self.assertTrue(samePath(message.program(), sys.executable))
            self.assertFalse(message.isVisibleTo(page))
            choose(os.path.join(slicer.app.temporaryPath, "no ffmpeg here"))
            self.assertEqual(message.program(), found)
            if found:
                self.assertEqual(message.kind, "warning")
                self.assertIn("no ffmpeg here", message.text)
                self.assertIn(os.path.basename(found), message.text)
            choose("")
            self.assertEqual(message.program(), found)
            self.assertEqual(message.isVisibleTo(page), not found)
            # no program at all
            message.setSearchEnabled(False)
            self.process()
            self.assertEqual(field.placeholderText, "Not found")
            self.assertTrue(message.isVisibleTo(page))
            message.setSearchEnabled(True)
            self.process()
            self.assertEqual(message.isVisibleTo(page), not found)
        finally:
            message.setSearchEnabled(True)
            choose(saved or "")

    def test_ExportMovies(self):
        """Export tab: the movies of the slices and of the paths of the camera;
        the views as they were."""
        self.cube()
        wb, panel, folder = self.openExport(1)
        maker = panel.movieMaker
        panel.movieFormat.setCurrentIndex(2)  # images: also without FFmpeg
        panel.movieWidth.setCurrentIndex(3)  # as on the screen

        # 2D: some slices
        wb.setActiveView("Red")
        self.process()
        sliceNode = slicer.app.layoutManager().sliceWidget("Red").mrmlSliceNode()
        self.assertEqual(maker.numberOfFrames(panel.views.view()), maker.numberOfSlices(panel.views.view()))
        panel.firstSlice.value = 11
        panel.lastSlice.value = 14
        self.assertTrue(panel.movieSummary.text.startswith("4 slices"), panel.movieSummary.text)
        offset = sliceNode.GetSliceOffset()
        self.movie(panel)
        self.assertAlmostEqual(sliceNode.GetSliceOffset(), offset)
        images = self.files(panel.result.path)
        self.assertEqual(len(images), 4)
        contents = set()
        for name in images:
            with open(os.path.join(panel.result.path, name), "rb") as image:
                contents.add(image.read())
        self.assertEqual(len(contents), 4)
        # their size is the one written in the panel
        image = qt.QImage(os.path.join(panel.result.path, images[0]))
        size = maker.frameSize(panel.views.view())
        self.assertEqual((image.width(), image.height()), (size.width(), size.height()))
        self.assertIn(f"{image.width()} × {image.height()} pixels", panel.movieSummary.text)
        # the wrong order
        panel.firstSlice.value = 20
        self.assertFalse(panel.movieButton.enabled)
        self.assertIn("before", panel.movieSummary.text)

        # 3D: a duration for each path, slower for the longest one
        wb.setActiveView(wb.threeDKey())
        self.process()
        for index, seconds in enumerate((12, 12, 24)):
            panel.cameraPath.setCurrentIndex(index)
            self.assertEqual(panel.cameraTime.value, seconds)
            self.assertTrue(panel.movieSummary.text.startswith(f"{30 * seconds} frames"), panel.movieSummary.text)
        panel.frameRate.setCurrentIndex(0)
        self.assertTrue(panel.movieSummary.text.startswith("576 frames"), panel.movieSummary.text)
        # (a GIF has at most 50 frames in a second)
        panel.frameRate.setCurrentIndex(2)
        panel.movieFormat.setCurrentIndex(1)
        self.assertTrue(panel.movieSummary.text.startswith("1200 frames"), panel.movieSummary.text)
        panel.movieFormat.setCurrentIndex(2)
        camera = layoutThreeDWidget().threeDView().cameraNode().GetCamera()
        pose = lambda: camera.GetPosition() + camera.GetFocalPoint() + camera.GetViewUp() + (camera.GetParallelScale(),)
        for path in ("horizontal", "vertical", "cinematic"):
            before = pose()
            positions = []
            tag = camera.AddObserver("ModifiedEvent", lambda *_: positions.append(camera.GetPosition()))
            panel.updateState()
            maker.cameraPath = path
            maker.cameraDuration = 1.0
            maker.cameraFrameRate = 10.0
            maker.start(panel.views.view())
            self.assertTrue(maker.waitForFinished(120000))
            camera.RemoveObserver(tag)
            for value, reference in zip(pose(), before):
                self.assertAlmostEqual(value, reference, places=5, msg=path)
            self.assertGreaterEqual(len(set(positions)), 9, path)
            self.assertEqual(len(self.files(panel.result.path)), 10, path)
            self.assertFalse(panel.views.view().mrmlViewNode().GetAttribute("SlicerAstro.Recording"))

        # with FFmpeg: the files, complete
        if panel.ffmpeg.program():
            wb.setActiveView("Red")
            for index, start in ((0, b"ftyp"), (1, b"GIF89a")):
                panel.movieFormat.setCurrentIndex(index)
                panel.firstSlice.value = 11
                panel.lastSlice.value = 13
                self.movie(panel)
                with open(panel.result.path, "rb") as file:
                    self.assertIn(start, file.read(12))
                if index == 0:
                    # the colours are declared: the same in all the players
                    # (without an output FFmpeg only describes the file)
                    text = subprocess.run([panel.ffmpeg.program(), "-hide_banner", "-i", panel.result.path],
                                          env=slicer.util.startupEnvironment(), stdin=subprocess.DEVNULL,
                                          stderr=subprocess.PIPE).stderr.decode(errors="replace")
                    self.assertIn("yuv420p(tv, bt709", text)
                    self.assertNotIn("bt709/", text)
                    self.assertEqual(maker.encoder != "mpeg4", "Video: h264" in text, text)
                    self.assertEqual(panel.message.isVisibleTo(panel), maker.encoder == "mpeg4")
        self.assertFalse([name for name in self.files(folder) if name.endswith(".part")])

    def test_ExportMovieStopped(self):
        """Export tab: a movie cancelled, or without its data, its view or its
        scene: no file is left, the views are as they were, the reason is in
        the page."""
        volume = self.cube()
        wb, panel, folder = self.openExport(1)
        maker = panel.movieMaker
        panel.movieFormat.setCurrentIndex(2)
        panel.movieWidth.setCurrentIndex(3)
        wb.setActiveView("Red")
        self.process()
        sliceNode = slicer.app.layoutManager().sliceWidget("Red").mrmlSliceNode()
        offset = sliceNode.GetSliceOffset()

        def begin():
            panel.movieButton.pushButton().click()
            self.assertTrue(maker.running)
            self.waitUntil(lambda: sliceNode.GetSliceOffset() != offset or not maker.running)
            self.assertTrue(maker.running)

        # Cancel, and another movie at once
        begin()
        self.assertFalse(panel.movieFormat.enabled)
        maker.cancel()
        self.assertFalse(maker.running)
        self.assertAlmostEqual(sliceNode.GetSliceOffset(), offset)
        self.assertEqual(self.files(folder), [])
        panel.firstSlice.value = 11
        panel.lastSlice.value = 13
        self.movie(panel)
        self.assertEqual(len(self.files(panel.result.path)), 3)
        self.assertTrue(panel.movieFormat.enabled)
        shutil.rmtree(panel.result.path)

        # another view clicked meanwhile: chosen at the end
        begin()
        wb.setActiveView("Green")
        self.assertEqual(panel.views.key, "Red")
        maker.cancel()
        self.process()
        self.assertEqual(panel.views.key, "Green")
        wb.setActiveView("Red")
        self.process()

        # the scene saved: with the view of the user, and the movie goes on
        begin()
        slicer.mrmlScene.InvokeEvent(slicer.vtkMRMLScene.StartSaveEvent)
        self.assertAlmostEqual(sliceNode.GetSliceOffset(), offset)
        slicer.mrmlScene.InvokeEvent(slicer.vtkMRMLScene.EndSaveEvent)
        self.waitUntil(lambda: sliceNode.GetSliceOffset() != offset or not maker.running)
        self.assertTrue(maker.running)
        maker.cancel()
        self.assertAlmostEqual(sliceNode.GetSliceOffset(), offset)

        # the scene closed: the reason, and the views of the new scene are not
        # changed
        begin()
        slicer.mrmlScene.Clear(0)
        self.process()
        self.assertFalse(maker.running)
        self.assertTrue(panel.message.isVisibleTo(panel))
        self.assertIn("scene", panel.message.text)
        self.assertEqual(self.files(folder), [])
        wb.enter()
        self.process()

        # the scene closed after the last frame, while the file is completed: the
        # movie is not lost
        self.cube()
        self.process()
        wb.setActiveView("Red")
        panel.refresh()
        panel.firstSlice.value = 11
        panel.lastSlice.value = 13

        def close(progress):
            if progress == 100:
                slicer.mrmlScene.Clear(0)
        maker.connect("progress(int)", close)
        try:
            self.movie(panel)
        finally:
            maker.disconnect("progress(int)", close)
        self.assertEqual(slicer.mrmlScene.GetNumberOfNodesByClass("vtkMRMLAstroVolumeNode"), 0)
        self.assertEqual([len(self.files(os.path.join(folder, name))) for name in self.files(folder)], [3])
        wb.enter()
        self.process()

        # no data: nothing to press
        for key in ("Red", wb.threeDKey()):
            wb.setActiveView(key)
            panel.refresh()
            self.assertFalse(panel.movieButton.enabled, key)
            self.assertFalse(maker.start(panel.views.view()), key)

    def test_ExportMask(self):
        """Export tab: the segments as GLB and OBJ: names, colours, shape and
        orientation, hidden segments, no file replaced."""
        import json
        import struct
        import numpy as np
        volume = self.cube()
        wb, panel, folder = self.openExport(2)
        mask = panel.maskNode()
        self.assertFalse(panel.maskButton.enabled)
        shape = volume.GetImageData().GetDimensions()[::-1]
        segmentation = mask.GetSegmentation()
        colors = {"East source": (1.0, 0.0, 0.0), "Second": (0.0, 1.0, 0.0)}
        middle = [size // 2 for size in shape]
        for number, (name, color) in enumerate(colors.items()):
            segmentation.AddEmptySegment(name, name, color)
            values = np.zeros(shape, dtype=np.uint8)
            # (the first one towards the first columns, the East)
            column = middle[2] - 20 + 30 * number
            values[middle[0] - 3:middle[0] + 3, middle[1] - 5:middle[1] + 5, column - 5:column + 5] = 1
            slicer.util.updateSegmentBinaryLabelmapFromArray(values, mask, name, volume)
        self.process()
        panel.refresh()
        self.assertTrue(panel.maskButton.enabled)
        self.assertTrue(panel.maskSummary.text.startswith("2 segments"), panel.maskSummary.text)

        def glb(path):
            with open(path, "rb") as file:
                content = file.read()
            magic, version, length, size, kind = struct.unpack("<4sIII4s", content[:20])
            self.assertEqual((magic, version, length, kind), (b"glTF", 2, len(content), b"JSON"))
            return json.loads(content[20:20 + size])

        panel.maskFormat.setCurrentIndex(0)
        panel.maskButton.pushButton().click()
        document = glb(panel.result.path)
        self.assertEqual([mesh["name"] for mesh in document["meshes"]], list(colors))
        for material, color in zip(document["materials"], colors.values()):
            self.assertEqual(tuple(material["pbrMetallicRoughness"]["baseColorFactor"][:3]), color)
        # the East on the left of the viewer, about the size of the segments
        boxes = [document["accessors"][mesh["primitives"][0]["attributes"]["POSITION"]] for mesh in document["meshes"]]
        self.assertLess(boxes[0]["max"][0], boxes[1]["min"][0])
        spacing = volume.GetSpacing()
        for box in boxes:
            self.assertAlmostEqual(1000 * (box["max"][0] - box["min"][0]) / spacing[0], 10, delta=2)
            self.assertAlmostEqual(1000 * (box["max"][1] - box["min"][1]) / spacing[1], 10, delta=2)

        # hidden: a segment, the mask; or all of them
        display = mask.GetDisplayNode()
        display.SetSegmentVisibility("Second", False)
        panel.refresh()
        panel.maskButton.pushButton().click()
        self.assertEqual([mesh["name"] for mesh in glb(panel.result.path)["meshes"]], ["East source"])
        display.SetVisibility(False)
        panel.refresh()
        self.assertFalse(panel.maskButton.enabled)
        self.assertIn("hidden", panel.maskSummary.text)
        panel.maskSegments.setCurrentIndex(1)
        self.assertTrue(panel.maskSummary.text.startswith("2 segments"), panel.maskSummary.text)

        # OBJ: the colours in a file beside it; a file that has its name stays
        name = os.path.splitext(self.files(folder)[0])[0]
        with open(os.path.join(folder, name + ".mtl"), "w") as file:
            file.write("mine")
        panel.maskFormat.setCurrentIndex(1)
        panel.maskButton.pushButton().click()
        with open(os.path.join(folder, name + ".mtl")) as file:
            self.assertEqual(file.read(), "mine")
        with open(panel.result.path) as file:
            lines = file.read().splitlines()
        self.assertEqual([line for line in lines if line.startswith("o ")], ["o East_source", "o Second"])
        library = next(line.split(None, 1)[1] for line in lines if line.startswith("mtllib"))
        with open(os.path.join(folder, library)) as file:
            self.assertEqual(file.read().count("newmtl"), 2)
        points = sum(line.startswith("v ") for line in lines)
        faces = [int(corner.split("//")[0]) for line in lines if line.startswith("f ") for corner in line.split()[1:]]
        self.assertEqual((min(faces), max(faces)), (1, points))

    def test_Figures(self):
        """The camera button of the 2D and 3D views: the size and the format of
        the files, the views as they were, no file replaced, and the reason of
        a failure."""
        volume = self.cube()
        wb = workbench()
        wb.enter()
        wb.header.layoutButton.setCurrentIndex(2)
        self.wait(0.6)
        maker = slicer.qSlicerAstroFigureMaker()
        options = ("directory", "format", "widthMillimeters", "resolution", "quality", "whiteBackground")
        saved = {name: getattr(maker, name) for name in options}
        root = os.path.join(slicer.app.temporaryPath, "AstroFiguresTest")
        shutil.rmtree(root, ignore_errors=True)
        folder = os.path.join(root, "new", "Figures")
        sliceView = slicer.app.layoutManager().sliceWidget("Red").sliceView()
        view3D = layoutThreeDWidget().threeDView()
        try:
            maker.directory = folder
            maker.widthMillimeters = 88.0
            maker.resolution = 300
            maker.whiteBackground = False
            maker.format = "png"

            # one column at 300 pixels per inch; the shape of the view; the view
            # on the screen, the slice and the camera as they were
            width = round(88.0 / 25.4 * 300)
            sliceNode = sliceView.mrmlSliceNode()
            camera = view3D.cameraNode().GetCamera()
            state = lambda view: (tuple(view.renderWindow().GetSize()), view.renderWindow().GetDPI(),
                                  tuple(sliceNode.GetDimensions()), tuple(sliceNode.GetFieldOfView()),
                                  camera.GetPosition(), camera.GetFocalPoint(), camera.GetViewAngle())
            for view in (sliceView, view3D):
                before = state(view)
                size = maker.figureSize(view)
                self.assertLessEqual(abs(size.width() - width), 1)
                self.assertAlmostEqual(size.height() / size.width(), view.height / view.width, delta=0.01)
                image = maker.renderView(view)
                self.assertEqual((image.width(), image.height()), (size.width(), size.height()))
                self.assertTrue(maker.isComplete())
                self.assertEqual(state(view), before)
                # (not of one colour)
                colors = {image.pixel(x, y) for x in range(0, image.width(), 23) for y in range(0, image.height(), 23)}
                self.assertGreater(len(colors), 5)

            # white background: only in the 3D views, only in the figure
            maker.whiteBackground = True
            renderer = view3D.renderWindow().GetRenderers().GetFirstRenderer()
            background = renderer.GetBackground()
            corner = qt.QColor(maker.renderView(view3D).pixel(2, 2))
            self.assertEqual((corner.red(), corner.green(), corner.blue()), (255, 255, 255))
            self.assertEqual(renderer.GetBackground(), background)
            maker.whiteBackground = False

            # the files of all the formats, written in the background; two
            # clicks in the same second: two files
            starts = {"png": b"\x89PNG", "jpg": b"\xff\xd8\xff", "tif": (b"II*\0", b"MM\0*"), "pdf": b"%PDF",
                      "eps": b"%!PS-Adobe-3.0 EPSF"}
            for extension, start in starts.items():
                maker.format = extension
                paths = [maker.saveView(sliceView), maker.saveView(sliceView)]
                self.assertEqual(len(set(paths)), 2)
                self.assertTrue(maker.waitForFiles(60000))
                for path in paths:
                    self.assertEqual(os.path.dirname(os.path.abspath(path)), os.path.abspath(folder))
                    self.assertTrue(os.path.basename(path).startswith(volume.GetName()), path)
                    with open(path, "rb") as figure:
                        content = figure.read()
                    self.assertTrue(content.startswith(start), extension)
                if extension in ("png", "jpg"):
                    image = qt.QImage(paths[0])
                    self.assertLessEqual(abs(image.width() - width), 1)
                    self.assertLessEqual(abs(image.dotsPerMeterX() - 300 / 0.0254), 60)
                elif extension == "pdf":
                    # the picture fills the page: no white line at its sides
                    page = re.search(rb"/MediaBox *\[ *0 +0 +([0-9.]+) +([0-9.]+)", content)
                    page = [float(value) for value in page.groups()]
                    self.assertLessEqual(abs(page[0] - 88.0 / 25.4 * 72), 1.5)
                    drawing = next(text for text in self.pdfStreams(content) if re.search(rb"/Im\d+ +Do", text))
                    for side, column in ((0, 0), (1, 3)):
                        size = 1.0
                        for matrix in re.findall(rb"((?:[-0-9.]+ +){6})cm", drawing):
                            size *= abs(float(matrix.split()[column]))
                        self.assertAlmostEqual(size, page[side], delta=0.02)
                elif extension == "eps":
                    # the size in points: 88 mm
                    box = next(line for line in content.split(b"\n") if line.startswith(b"%%BoundingBox:"))
                    self.assertLessEqual(abs(int(box.split()[3]) - 88.0 / 25.4 * 72), 1.5)
            self.assertEqual(len(os.listdir(folder)), 2 * len(starts))

            # a name of the data that cannot be the name of a file
            maker.format = "png"
            name = volume.GetName()
            volume.SetName("a/b:c" + 60 * "\u6052\u661f")
            path = maker.saveView(sliceView)
            volume.SetName(name)
            self.assertTrue(maker.waitForFiles(60000))
            self.assertTrue(os.path.isfile(path), path)
            self.assertEqual(os.path.dirname(os.path.abspath(path)), os.path.abspath(folder))

            # the buttons of the bars: the same options, a click is a file
            count = len(os.listdir(folder))
            for objectName in ("ViewFigure_Red", "View3DFigure"):
                button = next(button for button in slicer.util.findChildren(slicer.util.mainWindow(), name=objectName)
                              if button.isVisible())
                button.click()
                self.assertTrue(button.figureMaker().waitForFiles(60000))
                self.process()
                count += 1
                self.assertEqual(len(os.listdir(folder)), count)
                self.assertIn(folder.replace("\\", "/"), button.toolTip.replace("\\", "/"))

            # a folder that cannot be made: the reason, no file
            blocked = os.path.join(root, "file")
            with open(blocked, "w") as target:
                target.write("not a folder")
            maker.directory = os.path.join(blocked, "Figures")
            reasons = []
            maker.connect("failed(QString,QString)", lambda path, reason: reasons.append(reason))
            self.assertEqual(maker.saveView(sliceView), "")
            self.assertEqual(len(reasons), 1)
            self.assertIn("folder", reasons[0])
        finally:
            for name, value in saved.items():
                setattr(maker, name, value)
            shutil.rmtree(root, ignore_errors=True)

    def test_ViewsInteraction(self):
        """Active view (frame), data dropped on views, masks shown only in
        the views showing their cube, the Python console of the developer
        button."""
        volume = self.cube()
        mask = slicer.modules.astrovolume.logic().GetMaskSegmentationForVolume(volume, True)
        selection = slicer.app.applicationLogic().GetSelectionNode()
        selection.SetActiveVolumeID(volume.GetID())
        workbench().enter()
        workbench().header.layoutButton.setCurrentIndex(2)
        self.process(30)
        mainWindow = slicer.util.mainWindow()
        layoutManager = slicer.app.layoutManager()
        frames = {name: slicer.util.findChild(mainWindow, f"AstroViewFrame_{name}") for name in ("Red", "Yellow", "Green")}
        self.assertTrue(frames["Red"].active)

        # a click in a view makes it the active view
        view = layoutManager.sliceWidget("Green").sliceView()
        center = qt.QPointF(view.width / 2, view.height / 2)
        # mapToGlobal of a QPoint: Qt 5 has no QPointF overload
        globalCenter = qt.QPointF(view.mapToGlobal(qt.QPoint(int(center.x()), int(center.y()))))
        for eventType in (qt.QEvent.MouseButtonPress, qt.QEvent.MouseButtonRelease):
            event = qt.QMouseEvent(eventType, center, globalCenter, qt.Qt.LeftButton,
                                   qt.Qt.LeftButton if eventType == qt.QEvent.MouseButtonPress else qt.Qt.NoButton,
                                   qt.Qt.NoModifier)
            slicer.app.sendEvent(view, event)
        self.process()
        self.assertTrue(frames["Green"].active)
        self.assertFalse(frames["Red"].active)

        # a dataset dropped on a view: shown there, the view becomes active
        target = layoutManager.sliceWidget("Yellow").sliceView()
        mime = qt.QMimeData()
        mime.setData("application/x-slicerastro-node-id", qt.QByteArray(volume.GetID().encode()))
        point = qt.QPointF(target.width / 2, target.height / 2)
        slicer.app.sendEvent(target, qt.QDragEnterEvent(point.toPoint(), qt.Qt.CopyAction, mime,
                                                          qt.Qt.LeftButton, qt.Qt.NoModifier))
        slicer.app.sendEvent(target, qt.QDropEvent(point, qt.Qt.CopyAction, mime, qt.Qt.LeftButton, qt.Qt.NoModifier))
        self.process(20)
        yellowComposite = layoutManager.sliceWidget("Yellow").mrmlSliceCompositeNode()
        self.assertEqual(yellowComposite.GetBackgroundVolumeID(), volume.GetID())
        self.assertTrue(frames["Yellow"].active)

        # the mask of the cube: in the views showing the cube only
        workbench().visibility.update()
        displayNode = mask.GetDisplayNode()
        self.assertFalse(displayNode.GetShowInAllViewsByDefault())
        greenComposite = layoutManager.sliceWidget("Green").mrmlSliceCompositeNode()
        greenComposite.SetBackgroundVolumeID(None)
        self.process(20)
        workbench().visibility.update()
        self.assertTrue(displayNode.IsDisplayableInView("vtkMRMLSliceNodeYellow"))
        self.assertFalse(displayNode.IsDisplayableInView("vtkMRMLSliceNodeGreen"))

        # compass of the sky view: from the WCS, with the button of the axes
        from AstroWorkbenchLib import Astro
        redNode = layoutManager.sliceWidget("Red").mrmlSliceNode()
        directions = Astro.skyDirections(volume, redNode)
        self.assertIsNotNone(directions)
        north, east = directions
        self.assertLess(abs(north[0]), 0.1)
        self.assertLess(north[1], -0.99)       # north up
        self.assertLess(east[0], -0.99)        # east left
        skyBar = workbench().views.bars["Red"]
        self.assertTrue(skyBar.frame.isCompassVisible())
        for visible in (False, True):
            skyBar.axesButton.click()
            self.wait(0.4)
            self.assertEqual(skyBar.axesButton.checked, visible)
            self.assertEqual(skyBar.frame.isCompassVisible(), visible)

        # Fit: zoomed and moved, the data back in the view, on the same channel;
        # a slice outside the data back on them
        redLogic = layoutManager.sliceWidget("Red").sliceLogic()
        scrubber = workbench().scrubberBar.scrubber
        last = scrubber.count() - 1
        self.assertGreater(last, 2)
        skyBar.fitButton.click()
        self.process()
        scrubber.currentIndex = last
        self.process()
        fitted, offset = redNode.GetFieldOfView()[0], redLogic.GetSliceOffset()
        redNode.SetFieldOfView(*(0.2 * size for size in redNode.GetFieldOfView()[:2]), redNode.GetFieldOfView()[2])
        skyBar.fitButton.click()
        self.process()
        self.assertAlmostEqual(redNode.GetFieldOfView()[0], fitted, delta=0.01 * fitted)
        self.assertAlmostEqual(redLogic.GetSliceOffset(), offset, 3)
        self.assertEqual(scrubber.currentIndex, last)
        bounds = [0.0] * 6
        redLogic.GetSliceBounds(bounds)
        redLogic.SetSliceOffset(bounds[5] + 10.0 * (bounds[5] - bounds[4]))
        skyBar.fitButton.click()
        self.process()
        self.assertTrue(bounds[4] <= redLogic.GetSliceOffset() <= bounds[5])

        # the cube dropped on the 3D view: rendered there
        threeD = layoutThreeDWidget()
        workbench().dropNode(workbench().threeDKey(), volume.GetID())
        rendering = slicer.modules.volumerendering.logic().GetFirstVolumeRenderingDisplayNode(volume)
        self.assertTrue(rendering.GetVisibility())
        self.assertTrue(rendering.IsDisplayableInView(threeD.mrmlViewNode().GetID()))

        # Look from: each side of the data turns the camera to its own
        # direction, without a warning in the error log
        bar = next(b for b in workbench().views.bars.values()
                   if getattr(b, "threeDWidget", None) is threeD)
        bar.fillAxesMenu()
        camera = slicer.modules.cameras.logic().GetViewActiveCameraNode(threeD.mrmlViewNode()).GetCamera()
        entries = slicer.app.errorLogModel().logEntryCount()
        directionsSeen = set()
        for action in bar.axesMenu.actions():
            action.trigger()
            self.process()
            directionsSeen.add(tuple(round(c) for c in camera.GetDirectionOfProjection()))
        self.assertEqual(len(directionsSeen), 6)
        newEntries = [slicer.app.errorLogModel().logEntryDescription(i)
                      for i in range(entries, slicer.app.errorLogModel().logEntryCount())]
        self.assertFalse([text for text in newEntries if "deprecated" in text])

        # developer button: the Python console
        developer = slicer.util.findChild(mainWindow, "DeveloperButton")
        console = mainWindow.findChild("QDockWidget", "PythonConsoleDockWidget")
        if console is not None:
            developer.click()
            self.process()
            self.assertTrue(console.visible)
            developer.click()
            self.process()
            self.assertFalse(console.visible)

        # error log button: the error log below the views, in the theme; a
        # new error while it is hidden colours the button, seen once shown
        errorLogButton = slicer.util.findChild(mainWindow, "ErrorLogButton")
        errorLog = mainWindow.findChild("QDockWidget", "ErrorLogDockWidget")
        if errorLog is not None:
            if errorLog.visible:
                errorLogButton.click()
                self.process()
            area = mainWindow.dockWidgetArea(errorLog)
            logging.error("AstroWorkbench test: an error for the error log button")
            self.process()
            self.assertEqual(workbench().errorLogAlert, "err")
            errorLogButton.click()
            self.process()
            self.assertTrue(errorLog.visible)
            self.assertTrue(errorLogButton.checked)
            self.assertIsNone(workbench().errorLogAlert)
            self.assertEqual(mainWindow.dockWidgetArea(errorLog), qt.Qt.BottomDockWidgetArea)
            clear = errorLog.findChild("QPushButton", "ClearButton")
            self.assertEqual(clear.text, "Clear")
            self.assertEqual(clear.property("astroRole"), "actionChip")
            # closed with its own button: the error log button follows
            errorLog.close()
            self.process()
            self.assertFalse(errorLogButton.checked)

        # leaving: the masks are shown in all the views again
        workbench().exit()
        self.process()
        self.assertTrue(displayNode.GetShowInAllViewsByDefault())
        self.assertTrue(displayNode.IsDisplayableInView("vtkMRMLSliceNodeGreen"))

    def test_Home(self):
        """The home page (the welcome page, wide): shown over the views when
        the Workbench starts without data, hidden when data are loaded,
        shown again from the rail; the same widget is the Welcome module."""
        mainWindow = slicer.util.mainWindow()
        workbench().enter()
        self.process()
        home = workbench().home
        self.assertTrue(home.visible)
        self.assertTrue(home.wide)
        self.assertTrue(slicer.util.findChild(mainWindow, "Rail_home").checked)
        self.assertEqual(home.geometry.size(), mainWindow.centralWidget().size)
        self.assertGreater(home.sampleCount(), 5)
        self.assertIn("NGC2403", home.sampleNames())
        # the Workbench card is replaced by Scenes
        self.assertTrue(slicer.util.findChild(home, "ScenesCard").visible)
        # only the rail with the home page: no drawer, inspector or scrubber;
        # no Samples entry (the samples are on the home page)
        self.assertFalse(workbench().drawer.visible)
        for name in ("WorkbenchInspector", "WorkbenchScrubber"):
            self.assertFalse(mainWindow.findChild("QDockWidget", name).visible, name)
        self.assertIsNone(mainWindow.findChild("QToolButton", "Rail_samples"))
        self.assertFalse(slicer.util.findChild(home, "WorkbenchCard").visible)
        self.assertTrue(slicer.util.findChild(home, "SkySearchCard").enabled)
        # the sky browser (AstroVO): a page of the rail, in place of the views
        # as the home page (not a window of its own)
        sky = slicer.util.findChild(mainWindow, "Rail_sky")
        self.assertTrue(sky.enabled)
        self.assertTrue(sky.checkable)
        browser = slicer.modules.astrovo.browser()
        self.assertEqual(browser.overlayTarget(), mainWindow.centralWidget())
        sky.click()
        slicer.app.processEvents()
        self.assertTrue(sky.checked)
        self.assertTrue(browser.visible)
        self.assertFalse(browser.isWindow())
        self.assertFalse(home.visible)
        self.assertFalse(workbench().drawer.visible)
        self.assertEqual(browser.size, mainWindow.centralWidget().size)
        # back home from the rail; the Python call shows the page too
        slicer.util.findChild(mainWindow, "Rail_home").click()
        slicer.app.processEvents()
        self.assertFalse(browser.visible)
        self.assertTrue(home.visible)
        slicer.modules.astrovo.showBrowser()
        slicer.app.processEvents()
        self.assertTrue(sky.checked)
        self.assertTrue(browser.visible)
        slicer.util.findChild(mainWindow, "Rail_home").click()
        slicer.app.processEvents()
        # the header: layouts first, then the tools and the markups; they act
        # on the views, disabled on the home page (theme, help... enabled)
        header = workbench().header
        headerLayout = header.layout()
        self.assertLess(headerLayout.indexOf(header.layoutButton), headerLayout.indexOf(header.navigateButton))
        self.assertLess(headerLayout.indexOf(header.navigateButton), headerLayout.indexOf(header.pointsButton))
        self.assertFalse(header.layoutButton.enabled)
        self.assertFalse(header.pointsButton.enabled)
        self.assertFalse(header.navigateButton.enabled)
        self.assertTrue(header.themeButton.enabled)
        # a sample from the home page (downloaded without blocking the
        # application: the end is signalled): the views
        loadedSamples = []
        home.connect("sampleLoaded(QString,bool)", lambda name, loaded: loadedSamples.append((name, loaded)))
        self.assertTrue(home.loadSample("WEIN069"))
        # one sample at a time
        self.assertFalse(home.loadSample("NGC2403"))
        self.waitUntil(lambda: loadedSamples, timeout=120.0)
        self.assertEqual(loadedSamples, [("WEIN069", True)])
        self.process()
        self.assertFalse(home.visible)
        self.assertTrue(header.layoutButton.enabled)
        self.assertTrue(header.pointsButton.enabled)
        self.assertFalse(slicer.util.findChild(mainWindow, "Rail_home").checked)
        self.assertIsNotNone(workbench().activeVolume())
        self.assertTrue(workbench().drawer.visible)
        self.assertTrue(mainWindow.findChild("QDockWidget", "WorkbenchInspector").visible)
        # a scene: listed in Recent with the files, newest first
        from AstroWorkbenchLib import Scenes
        directory = os.path.join(slicer.app.temporaryPath, "AstroWorkbenchHomeTest")
        if os.path.isdir(directory):
            shutil.rmtree(directory)
        Scenes.setScenesDirectory(directory, persistent=False)
        try:
            # (times are in seconds: saved after the file was loaded)
            import time
            time.sleep(1.1)
            self.assertIsNotNone(Scenes.saveScene("Home test"))
            # back from the rail; Data gives the views and the panels back
            slicer.util.findChild(mainWindow, "Rail_home").click()
            # (on a loaded machine the page can take more than a few events)
            self.waitUntil(lambda: home.visible)
            self.assertTrue(home.visible)
            self.assertFalse(workbench().drawer.visible)
            # newer than the sample loaded before (the load times are in the
            # settings of the user: tests running at the same time add theirs,
            # and one may load the sample again after the save)
            names = home.recentNames()
            self.assertIn("Home test", names)
            samples = [index for index, name in enumerate(names) if name.startswith("WEIN069")
                       and not name.endswith("_cat.txt")]
            loadTimes = qt.QSettings().value("SlicerAstro/Welcome/LoadTimes") or {}
            sampleTime = max((time for path, time in loadTimes.items()
                              if os.path.basename(path).startswith("WEIN069") and not path.endswith("_cat.txt")),
                             default="")
            sceneTime = next(entry["time"] for entry in json.loads(Scenes.recentJSON(limit=100))
                             if entry["name"] == "Home test")
            if samples and sampleTime < sceneTime:
                self.assertLess(names.index("Home test"), samples[0])
            clear = slicer.util.findChild(home, "ClearRecentButton")
            self.assertEqual(clear.text, "Clear history")
            self.assertIn("scenes", clear.toolTip)
            slicer.util.findChild(mainWindow, "Rail_data").click()
            self.process()
            self.assertFalse(home.visible)
            self.assertTrue(workbench().drawer.visible)
            self.assertTrue(mainWindow.findChild("QDockWidget", "WorkbenchScrubber").visible)
            # opening the scene from Recent
            slicer.util.findChild(mainWindow, "Rail_home").click()
            self.process()
            # (its entry: tests running at the same time add theirs to Recent)
            self.assertTrue(home.loadRecentFile(home.recentNames().index("Home test")))
            self.process()
            self.assertFalse(home.visible)
            self.assertEqual(len(slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode")), 1)
            # the views laid out in the window (the scene has the layout
            # shown: it was not set up again with 3D Slicer 5.13)
            layoutManager = slicer.app.layoutManager()
            viewport = layoutManager.viewport()
            self.assertIsNotNone(viewport.layout())
            for name in layoutManager.sliceViewNames():
                widget = layoutManager.sliceWidget(name)
                if widget.isVisible():
                    self.assertLessEqual(widget.geometry.right(), viewport.width, name)
            # clearing the history: no recent files or scenes (the
            # scene stays)
            slicer.util.findChild(mainWindow, "Rail_home").click()
            self.process()
            time.sleep(1.1)
            home.clearRecentFiles()
            self.process()
            self.assertEqual(home.recentFileCount(), 0)
            self.assertEqual(len(Scenes.listScenes()), 1)
        finally:
            Scenes.setScenesDirectory(None, persistent=False)
        # the settings button of the header: the SlicerAstro settings as a
        # page in place of the views (no dialog), the panels hidden; Back:
        # the page before it again
        slicer.util.findChild(mainWindow, "Rail_home").click()
        self.process()
        settingsButton = slicer.util.findChild(workbench().header, "SettingsButton")
        settingsButton.click()
        self.process()
        settings = slicer.util.findChild(mainWindow, "SlicerAstroSettings")
        self.assertTrue(settings.visible)
        self.assertFalse(settings.isWindow())
        self.assertFalse(home.visible)
        self.assertFalse(workbench().drawer.visible)
        self.assertEqual(settings.size, mainWindow.centralWidget().size)
        # the renderer in use: the one chosen, else the GPU (the CPU with an
        # OpenGL that interprets the shaders, as on the macOS runners)
        method = slicer.modules.astrovolume.logic().GetVolumeRenderingMethod()
        self.assertEqual(slicer.util.findChild(settings, "SettingsRendererButton").currentIndex,
                         1 if method == "CPU" else 0)
        slicer.util.findChild(settings, "AstroPageBack").click()
        self.process()
        self.assertFalse(settings.visible)
        self.assertTrue(home.visible)
        # the Scenes card opens the scenes
        slicer.util.findChild(mainWindow, "Rail_home").click()
        self.process()
        workbench().openScenes()
        self.process()
        self.assertFalse(home.visible)
        self.assertTrue(slicer.util.findChild(mainWindow, "Rail_scenes").checked)
        # theme from the page
        theme = slicer.app.property("SlicerAstroTheme")
        home.setThemeMode("light")
        self.assertEqual(theme.mode, "light")
        home.setThemeMode("dark")
        workbench().exit()
        self.process()
        self.assertIsNone(workbench().home)

        # the Welcome module: the narrow page
        slicer.util.selectModule("AstroWelcome")
        self.process()
        page = slicer.modules.astrowelcome.widgetRepresentation().welcomeWidget()
        self.assertFalse(page.wide)
        self.assertTrue(slicer.util.findChild(page, "WorkbenchCard").visible)
        self.assertGreater(page.sampleCount(), 5)
        for name in ("OpenDataCard", "WorkbenchCard", "SkySearchCard", "LearnCard", "AboutButton", "SettingsButton"):
            self.assertTrue(slicer.util.findChild(page, name).toolTip, name)

    def test_About(self):
        """The About window: versions, shortcuts, credits; the shortcuts of
        the Workbench."""
        from AstroWorkbenchLib import About
        dialog = About.AboutDialog()
        dialog.show()
        self.process()
        version = slicer.util.findChild(dialog, "AboutVersion_SlicerAstro")
        self.assertEqual(version.text, slicer.vtkSlicerAstroVolumeLogic.GetSlicerAstroVersion())
        # the version of 3D Slicer, not of the application (applicationVersion
        # is the one of SlicerAstroApp in the custom application)
        slicerVersion = f"{slicer.app.majorVersion}.{slicer.app.minorVersion}"
        self.assertEqual(About.slicerVersion(), slicerVersion)
        self.assertTrue(slicer.util.findChild(dialog, "AboutVersion_3DSlicer").text.startswith(slicerVersion + " ("))
        header = slicer.util.findChild(dialog, "AboutVersion").text
        self.assertTrue(header.endswith(f"3D Slicer {slicerVersion}"), header)
        self.assertTrue(slicer.util.findChild(dialog, "AboutVersion_CFITSIO").text)
        self.assertTrue(slicer.util.findChild(dialog, "AboutVersion_WCSLIB").text.startswith("8."))
        self.assertFalse(slicer.util.findChild(dialog, "AboutLogo").pixmap.isNull())
        for index in range(3):
            dialog.tabs.setCurrentIndex(index)
            self.process()
            self.assertEqual(dialog.stack.currentIndex, index)
        slicer.util.findChild(dialog, "AboutClose").click()
        self.process()
        self.assertFalse(dialog.visible)
        # Workbench shortcuts exist while it is open
        workbench().enter()
        self.process()
        mainWindow = slicer.util.mainWindow()
        for keys in (About.KEY_ABOUT, About.KEY_THEME, About.KEY_PLAY):
            self.assertIsNotNone(mainWindow.findChild("QShortcut", f"WorkbenchShortcut_{keys}"))
        # every shortcut registered by SlicerAstro is listed in About › Shortcuts
        listed = {token for _, entries in About.SHORTCUTS for keys, _ in entries for token in keys.split(" · ")}
        registered = [shortcut.key.toString() for shortcut in mainWindow.findChildren("QShortcut")
                      if shortcut.objectName.startswith(("WorkbenchShortcut_", "AstroWorkbenchShortcut"))]
        self.assertGreaterEqual(len(registered), 4)
        self.assertEqual(SHORTCUT, About.KEY_WORKBENCH)
        for keys in registered + list(About.CLOUD_LASSO_KEYS):
            self.assertIn(keys, listed)
        workbench().exit()
        self.process()
        self.assertIsNone(mainWindow.findChild("QShortcut", "WorkbenchShortcut_F1"))

    def pdfStreams(self, content):
        """The compressed parts of a PDF file, as text."""
        for match in re.finditer(rb"stream\r?\n", content):
            try:
                yield zlib.decompressobj().decompress(content[match.end():], 100000)
            except zlib.error:
                continue

    def missingTooltips(self, top):
        """The controls shown in top without a tooltip, also none on a near
        parent (Qt shows the tooltip of the parent of a widget without one);
        the parts of composite widgets (the spin box of a slider, the line
        edit of a combo box) are not counted."""
        interactive = ("QAbstractButton", "QComboBox", "QAbstractSpinBox", "QLineEdit", "QAbstractSlider",
                       "ctkSliderWidget", "ctkRangeWidget", "QListView", "QTableView", "QTreeView",
                       "QTextEdit", "QPlainTextEdit")
        composite = ("ctkSliderWidget", "ctkRangeWidget", "ctkDoubleRangeSlider", "ctkRangeSlider", "QComboBox",
                     "QAbstractSpinBox", "ctkSearchBox", "QTabBar", "ctkCoordinatesWidget", "ctkColorPickerButton")
        window = slicer.util.mainWindow()
        missing = []
        for widget in slicer.util.findChildren(top, className="*"):
            if not hasattr(widget, "isVisibleTo") or not any(widget.inherits(c) for c in interactive):
                continue
            if not widget.isVisibleTo(window) or widget.objectName.startswith("qt_") or widget.inherits("QScrollBar"):
                continue
            parent = widget.parentWidget()
            inside = False
            while parent is not None and parent is not top:
                if any(parent.inherits(c) for c in composite):
                    inside = True
                    break
                parent = parent.parentWidget()
            if inside:
                continue
            owner, depth = widget, 0
            while owner is not None and not owner.toolTip and depth < 3 and owner is not top:
                owner, depth = owner.parentWidget(), depth + 1
            if owner is None or not owner.toolTip:
                text = getattr(widget, "text", "")
                missing.append(f"{widget.className()} {widget.objectName} {text if isinstance(text, str) else ''}")
        return missing

    def test_Tooltips(self):
        """Every control of the Workbench explains itself on hover: the
        pages, the drawer, the tabs of the inspector, every step of Process
        and the options of every mask effect."""
        volume = self.cube()
        wb = workbench()
        wb.enter()
        self.wait(1.0)
        wb.activate(volume)
        self.wait(1.0)
        window = slicer.util.mainWindow()
        problems = {}

        def check(state, top):
            missing = self.missingTooltips(top)
            if missing:
                problems[state] = missing

        for page in ("home", "sky"):
            wb.setPage(page)
            self.wait(0.5)
            check(page, window)
        wb.setPage(None)
        for name in ("scenes", "data"):
            wb.showDrawerPage(name)
            self.wait(0.5)
            check("drawer " + name, window)
        inspector = wb.inspector
        dock = window.findChild("QDockWidget", "WorkbenchInspector")
        for name in list(inspector.tabs.keys()):
            inspector.tabs[name].click()
            self.wait(0.5)
            if name == "Process":
                for index, button in enumerate(inspector.stepButtons):
                    button.click()
                    self.wait(0.5)
                    check(f"Process step {index}", dock)
            elif name == "Mask":
                slicer.util.findChild(dock, "MasksEdit").click()
                self.wait(0.5)
                effects = slicer.util.findChild(dock, "MasksEffects")
                for button in slicer.util.findChildren(effects, className="QToolButton"):
                    if button.checkable and button.isVisibleTo(window) and \
                            button.objectName not in ("UndoButton", "RedoButton"):
                        button.click()
                        self.wait(0.3)
                        check(f"Mask effect {button.objectName}", dock)
            elif name == "Export":
                for index in range(3):
                    inspector.exportPanel.kind.setCurrentIndex(index)
                    self.wait(0.5)
                    check(f"Export page {index}", dock)
            else:
                check("tab " + name, dock)
        check("window", window)
        self.assertEqual(problems, {})

    def test_GalacticCoordinates(self):
        """Data in Galactic coordinates (WEIN069 reprojected): the longitude
        in degrees and the axes named l and b in the readout and the status
        bar; Inspect > Info shows its frame. WEIN069 keeps RA (hours) and Dec,
        and can be shown in Galactic coordinates."""
        from AstroWorkbenchLib import Astro
        volume = self.cube()
        P = slicer.vtkMRMLAstroReprojectParametersNode
        pnode = P()
        pnode.SetInputVolumeNodeIDs(volume.GetID())
        pnode.SetInputVolumeNodeID(volume.GetID())
        pnode.SetSpatialGridMode(P.SpatialUnion)
        pnode.SetCelestialFrame("GALACTIC")
        logic = slicer.modules.astroreproject.logic()
        self.assertTrue(logic.Reproject(pnode), logic.GetLastError())
        galactic = slicer.mrmlScene.GetNodeByID(pnode.GetOutputVolumeNodeID())
        self.assertTrue(galactic.GetAttribute("SlicerAstro.CTYPE1").startswith("GLON"))

        def centre(node):
            bounds = [0.0] * 6
            node.GetRASBounds(bounds)
            return [(bounds[0] + bounds[1]) / 2, (bounds[2] + bounds[3]) / 2, (bounds[4] + bounds[5]) / 2]

        # readout: WEIN069 at RA 5h 04m, Dec +43 deg 18'; l 163 deg 28', b 1 deg 12'
        equatorial = Astro.readout(volume, centre(volume))
        self.assertEqual((equatorial["longitudeName"], equatorial["latitudeName"]), ("RA", "Dec"))
        self.assertTrue(equatorial["ra"].startswith("5h"), equatorial["ra"])
        readout = Astro.readout(galactic, centre(galactic))
        self.assertEqual((readout["longitudeName"], readout["latitudeName"]), ("l", "b"))
        self.assertTrue(readout["ra"].startswith("163\u00B0 28'"), readout["ra"])
        self.assertTrue(readout["dec"].startswith("1\u00B0 1"), readout["dec"])

        # the status bar under the cursor
        wb = workbench()
        wb.enter()
        self.process()
        wb.activate(galactic)
        self.wait(0.5)
        crosshair = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLCrosshairNode")
        crosshair.SetCursorPositionRAS(centre(galactic))
        self.process()
        status = wb.statusBar.labels
        self.assertIn("l</span> 163\u00B0", status["ra"].text)
        self.assertIn("b</span> 1\u00B0", status["dec"].text)
        wb.activate(volume)
        self.wait(0.5)
        crosshair.SetCursorPositionRAS(centre(volume))
        self.process()
        self.assertIn("RA</span> 5h", status["ra"].text)

        # Inspect > Info: the frame of each dataset, its item selected; the
        # format in hours with a right ascension, degrees otherwise
        from vtkAstroCoordinatesPython import vtkAstroFrames as F
        D = slicer.vtkMRMLAstroVolumeDisplayNode
        info = slicer.qSlicerAstroInfoSection()
        skyFrame = slicer.util.findChild(info, "InfoSkyFrame")
        coordinateFormat = slicer.util.findChild(info, "InfoCoordinateFormat")
        info.setVolumeNode(volume)
        self.assertEqual(skyFrame.currentData, F.FK5)
        self.assertEqual(coordinateFormat.button(0).text, "hms")
        info.setVolumeNode(galactic)
        self.assertEqual(skyFrame.currentText, "Galactic")
        self.assertEqual(coordinateFormat.button(0).text, "dms")
        # WEIN069 shown in Galactic coordinates (not reprojected): l and b in
        # the readout and in the status bar; the reprojected cube keeps its own
        info.setVolumeNode(volume)
        skyFrame.setCurrentIndex(skyFrame.findData(F.Galactic))
        self.assertEqual(volume.GetAstroVolumeDisplayNode().GetDisplaySkyFrame(), F.Galactic)
        shown = Astro.readout(volume, centre(volume))
        self.assertEqual((shown["longitudeName"], shown["latitudeName"]), ("l", "b"))
        self.assertTrue(shown["ra"].startswith("163\u00B0"), shown["ra"])
        crosshair.SetCursorPositionRAS(centre(volume))
        self.process()
        self.assertIn("l</span> 163\u00B0", status["ra"].text)
        self.assertEqual(galactic.GetAstroVolumeDisplayNode().GetDisplaySkyFrame(), D.AsInFile)
        skyFrame.setCurrentIndex(skyFrame.findData(F.FK5))
        self.assertEqual(volume.GetAstroVolumeDisplayNode().GetDisplaySkyFrame(), D.AsInFile)
        self.assertEqual(Astro.readout(volume, centre(volume))["longitudeName"], "RA")

    def test_HIContours(self):
        """HI contours over an optical image: nothing is computed when the
        two are loaded (no moment map, no contours); the user draws them
        from the Contours section of the image (source: the HI cube); they
        are a product of the image card (click, drag onto a view, dot that
        follows the Contours tab, delete); contours in units of the noise of
        a cube over itself."""
        import AstroSampleData
        from AstroWorkbenchLib import Contours

        workbench().enter()
        self.process()
        logic = AstroSampleData.AstroSampleDataLogic()
        cube = logic.downloadSample("NGC2403")
        image = logic.downloadSample("NGC2403_DSS")
        workbench().refresh()
        self.process(30)
        astroLogic = slicer.modules.astrovolume.logic()

        # nothing automatic
        moments = [node for node in slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode")
                   if node.GetAttribute("SlicerAstro.DATAMODEL") == "ZEROMOMENTMAP"]
        self.assertEqual(moments, [])
        contours = astroLogic.GetContoursSegmentationForVolume(image, False)
        self.assertTrue(contours is None or contours.GetSegmentation().GetNumberOfSegments() == 0)

        # drawn by the user: the HI cube over the image
        workbench().activate(image)
        self.process()
        section = workbench().inspector.contoursWidget
        section.setSourceNode(cube)
        section.setLevels("3, 6", section.Sigma)
        self.assertEqual(section.drawContours(), 2)
        slicer.qSlicerAstroBackgroundRunner().waitForJobs()
        self.process(20)
        contours = astroLogic.GetContoursSegmentationForVolume(image, False)
        sources = Contours.contourSources(contours)
        self.assertEqual(len(sources), 1)
        sourceID = list(sources.keys())[0]
        source = slicer.mrmlScene.GetNodeByID(sourceID)
        self.assertTrue(Contours.isHIMap(source) or Contours.isHICube(source))

        # a product of the image card (a row, as its other products): a
        # click hides them, the dot of the row follows
        wb = workbench()
        wb.refresh()
        self.process()
        visible = lambda: slicer.vtkSlicerAstroVolumeLogic.GetContourSourceVisibility(contours, sourceID)
        card = slicer.util.findChild(wb.drawer, f"DatasetCard_{image.GetID()}")
        self.assertEqual(card.actionChipCount(), 0)
        productID = Contours.productID(image, sourceID)
        row = slicer.util.findChild(card, f"Product_{productID}")

        # the cards are made again when the views change: the state of the
        # row read on the card of now
        def currentCard():
            for _ in range(20):
                try:
                    current = slicer.util.findChild(wb.drawer, f"DatasetCard_{image.GetID()}")
                    current.objectName  # raises if destroyed meanwhile
                    return current
                except ValueError:
                    self.process()
            return slicer.util.findChild(wb.drawer, f"DatasetCard_{image.GetID()}")

        def shownState():
            try:
                return currentCard().productShownState(productID)
            except ValueError:
                return None

        def currentRow():
            return slicer.util.findChild(currentCard(), f"Product_{productID}")

        self.assertIn("HI contours", row.property("productFullName"))
        self.assertEqual(row.property("productDetail"), "2 levels")
        self.assertFalse(row.property("productRenamable"))
        self.assertTrue(visible())
        wb.updateShownProducts()
        self.waitUntil(lambda: shownState() not in (None, wb.SHOWN_NOWHERE))
        self.assertNotEqual(shownState(), wb.SHOWN_NOWHERE)
        currentRow().click()
        self.process()
        self.assertFalse(visible())
        self.waitUntil(lambda: shownState() == wb.SHOWN_NOWHERE)
        self.assertEqual(shownState(), wb.SHOWN_NOWHERE)

        # the eye of the Contours tab: the row of the card follows
        eye = slicer.util.findChild(section, f"ContoursSourceShow_{sourceID}")
        self.assertFalse(eye.checked)
        eye.click()
        self.assertTrue(visible())
        self.waitUntil(lambda: shownState() != wb.SHOWN_NOWHERE)
        self.assertNotEqual(shownState(), wb.SHOWN_NOWHERE)

        # dragged onto a view showing the image (hidden: in that view only),
        # a click: in all its views again; not on a view without the image
        currentRow().click()
        self.process()
        self.assertFalse(visible())
        keys = sorted(wb.shownViews().get(image.GetID(), set()))
        self.assertTrue(keys)
        viewNodeID = wb.viewNodeID(keys[0])
        wb.dropNode(keys[0], productID)
        self.process()
        self.assertTrue(visible())
        self.assertIn(viewNodeID, contours.GetDisplayNode().GetViewNodeIDs())
        if len(keys) > 1:
            self.assertEqual(wb.visibility.only.get(contours.GetID()), {viewNodeID})
        currentRow().click()
        self.process()
        self.assertTrue(visible())
        self.assertNotIn(contours.GetID(), wb.visibility.only)
        others = [key for key in wb.mappedViewKeys() if key not in wb.shownViews().get(image.GetID(), set())
                  and not key.startswith("Plot")]
        if others:
            wb.dropNode(others[0], productID)
            self.assertNotIn(wb.viewNodeID(others[0]), contours.GetDisplayNode().GetViewNodeIDs())
        self.assertFalse(contours.GetDisplayNode().GetVisibility3D())

        # dragged: the icon of its row (the data: their preview)
        card = slicer.util.findChild(wb.drawer, f"DatasetCard_{image.GetID()}")
        pixmap = card.dragPixmap(productID)
        self.assertFalse(pixmap.isNull())
        self.assertEqual(pixmap.width(), round(58 * pixmap.devicePixelRatio()))
        self.assertFalse(card.dragPixmap(image.GetID()).isNull())

        # deleted from its row (right-click): the contours of the cube go
        wb.deleteProduct(productID)
        self.process()
        self.assertEqual(Contours.contourSources(contours), {})
        card = slicer.util.findChild(wb.drawer, f"DatasetCard_{image.GetID()}")
        self.assertIsNone(slicer.util.findChildren(card, f"Product_{productID}") or None)

        # Contours section: 3, 6 sigma of the cube over itself
        workbench().activate(cube)
        self.process()
        section.setSourceNode(None)
        section.setLevels("3, 6", section.Sigma)
        # contours only in the slice views: never in 3D, not even while their
        # segments are added (a 3D view rendered then computes their surface)
        ownContours = astroLogic.GetContoursSegmentationForVolume(cube, True)
        in3D = []
        segmentation = ownContours.GetSegmentation()
        tag = segmentation.AddObserver(
            slicer.vtkSegmentation.SegmentAdded,
            lambda caller, event: in3D.append(bool(ownContours.GetDisplayNode().GetVisibility3D())))
        self.assertEqual(section.drawContours(), 2)
        segmentation.RemoveObserver(tag)
        self.assertEqual(in3D, [False, False])
        self.process()
        # dropped on a 3D view showing the cube: not accepted, they stay in
        # the slice views
        threeDKey = wb.threeDKey()
        self.waitUntil(lambda: threeDKey in wb.shownViews().get(cube.GetID(), set()))
        self.assertIn(threeDKey, wb.shownViews()[cube.GetID()])
        ownID = Contours.productID(cube, cube.GetID())
        wb.dropNode(threeDKey, ownID)
        self.process()
        self.assertNotIn(threeDKey, wb.shownViews()[ownID])
        self.assertNotIn(wb.viewNodeID(threeDKey), ownContours.GetDisplayNode().GetViewNodeIDs())
        own = Contours.contourSources(astroLogic.GetContoursSegmentationForVolume(cube, False))
        self.assertEqual(own.get(cube.GetID()), 2)
        self.assertIn("2 levels drawn", section.status())
        eye = slicer.util.findChild(section, f"ContoursSourceShow_{cube.GetID()}")
        self.assertTrue(eye.checked)
        eye.click()
        self.assertFalse(slicer.vtkSlicerAstroVolumeLogic.GetContourSourceVisibility(
            astroLogic.GetContoursSegmentationForVolume(cube, False), cube.GetID()))
        self.delayDisplay("Test passed")

    def test_Measure(self):
        """The Measure tab: its tools place markups (the tool of the header
        checked meanwhile), the list shows the markups of the views but not
        the points of the catalogues, the values of the selected markup are
        shown, Delete removes it (no dialog)."""
        import AstroSampleData
        import vtk

        workbench().enter()
        self.process()
        logic = AstroSampleData.AstroSampleDataLogic()
        cube = logic.downloadSample("WEIN069")
        logic.downloadSample("WEIN069_MASK")
        workbench().activate(cube)
        self.process(30)
        inspector = workbench().inspector
        inspector.tabs["Measure"].click()
        self.process()
        self.assertEqual(inspector.stack.currentIndex, 5)
        self.assertEqual(sorted(inspector.measureToolButtons.keys()),
                         sorted(mode for mode, *_ in inspector.MEASURE_TOOLS))
        # (the measurements panel of the Markups module: recent 3D Slicer)
        if inspector.measureWidget is not None:
            self.assertTrue(slicer.util.findChild(inspector.measureWidget, "createMarkupsGroupBox").isHidden())
            self.assertTrue(slicer.util.findChild(inspector.measureWidget, "measurementsGroupBox").isHidden())

        # a tool: a new markup placed in the views, the tool of the header
        # checked; placement stopped: navigation again
        interaction = slicer.app.applicationLogic().GetInteractionNode()
        selection = slicer.app.applicationLogic().GetSelectionNode()
        inspector.measureToolButtons["line"].click()
        self.process()
        self.assertEqual(interaction.GetCurrentInteractionMode(), interaction.Place)
        self.assertEqual(selection.GetActivePlaceNodeClassName(), "vtkMRMLMarkupsLineNode")
        self.assertTrue(workbench().header.lineButton.checked)
        interaction.SetCurrentInteractionMode(interaction.ViewTransform)
        self.process()
        self.assertTrue(workbench().header.navigateButton.checked)

        # a line on the sky: listed with its values; the catalogue points not
        # (voxels i, j in channel 41)
        ijkToRAS = vtk.vtkMatrix4x4()
        cube.GetIJKToRASMatrix(ijkToRAS)

        def ras(i, j, k=41):
            return ijkToRAS.MultiplyPoint([i, j, k, 1.0])[:3]

        line = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLMarkupsLineNode", "Separation")
        line.AddControlPoint(ras(40, 30))
        line.AddControlPoint(ras(70, 40))
        measureList = inspector.measureList
        self.assertIn(line, measureList.nodes())
        self.waitUntil(lambda: line.GetID() in measureList.rows)
        self.assertIn(line.GetID(), measureList.rows)
        self.assertTrue(measureList.empty.isHidden())
        catalogues = [node for node in slicer.util.getNodesByClass("vtkMRMLMarkupsFiducialNode")
                      if node.GetAttribute("SlicerAstro.SoFiACatalog")]
        self.assertGreater(len(catalogues), 0)
        for points in catalogues:
            self.assertNotIn(points.GetID(), measureList.rows)
        row = measureList.rows[line.GetID()]
        self.assertIn("'", row.valuesLabel.text)
        # moved: its values follow
        before = row.valuesLabel.text
        line.SetNthControlPointPosition(1, ras(90, 40))
        self.process()
        self.assertNotEqual(row.valuesLabel.text, before)
        # chosen: its values below
        measureList.select(line)
        self.process()
        self.assertIs(inspector.selectedMeasure(), line)
        self.assertIn("separation", inspector.measureValues.text)
        if inspector.measureWidget is not None:
            self.assertTrue(slicer.util.findChild(inspector.measureWidget,
                                                  "measurementSettingsCollapsibleGroupBox").isVisibleTo(inspector))
        # both points in one channel: a velocity difference of zero in the
        # panel (not defined for Slicer: not written in the views)
        velocity = line.GetMeasurement("velocity difference")
        self.assertTrue(velocity.GetEnabled())
        self.assertFalse(velocity.GetValueDefined())
        self.assertIn("velocity difference: 0 km/s", inspector.measureValues.text)
        self.assertIn("0 km/s", row.valuesLabel.text)
        # a path: arrows along it (its direction)
        path = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLMarkupsCurveNode", "Path")
        path.CreateDefaultDisplayNodes()
        for i in (40, 60, 80):
            path.AddControlPoint(ras(i, i // 2))
        self.waitUntil(lambda: path.GetDisplayNode().GetLineDirectionVisibility())
        self.assertTrue(path.GetDisplayNode().GetLineDirectionVisibility())
        slicer.mrmlScene.RemoveNode(path)
        # hidden and shown again
        slicer.util.findChild(row, "MeasureRowVisibility").click()
        self.assertFalse(line.GetDisplayNode().GetVisibility())
        slicer.util.findChild(row, "MeasureRowVisibility").click()
        self.assertTrue(line.GetDisplayNode().GetVisibility())

        # Delete: removed, no dialog
        slicer.util.findChild(row, "MeasureRowDelete").click()
        self.waitUntil(lambda: line.GetID() not in measureList.rows)
        self.assertIsNone(line.GetScene())
        self.assertNotIn(line.GetID(), measureList.rows)
        self.assertIsNone(slicer.app.activeModalWidget())
        self.delayDisplay("Test passed")

    def test_ProductsArrow(self):
        """The arrow of a card shows or hides its products without making
        the dataset active; by default only the active card lists them."""
        import AstroSampleData
        import SampleData
        from AstroWorkbenchLib import Astro

        workbench().enter()
        self.process()
        wb = workbench()
        logic = AstroSampleData.AstroSampleDataLogic()
        cube = logic.downloadSample("WEIN069")
        logic.downloadSample("WEIN069_MASK")
        other = SampleData.downloadSample("NGC2403")
        wb.activate(other)
        self.wait(0.6)

        def card(volume):
            return next(card for card in wb.drawer.cards if card.volumeID() == volume.GetID())

        products = slicer.util.findChild(card(cube), "DatasetProducts")
        self.assertTrue(products.visible)
        # the dot of the card shown or hidden: the card keeps its height
        heights = set()
        for state in (slicer.qSlicerAstroDatasetCard.ShownNowhere, slicer.qSlicerAstroDatasetCard.ShownInActiveView,
                      slicer.qSlicerAstroDatasetCard.ShownInAView):
            card(cube).setShown(state)
            self.process()
            heights.add(card(cube).sizeHint.height())
        self.assertEqual(len(heights), 1)
        self.assertFalse(card(cube).productsExpanded)
        self.assertFalse(card(cube).isProductsExpandedChosen())
        # their number and the arrow at the end of the chips (amber while
        # hidden); the chips elided, the card no wider than the drawer
        self.assertEqual(products.text, str(card(cube).productCount()))
        self.assertFalse(products.property("expanded"))
        chips = slicer.util.findChild(card(cube), "DatasetProducts").parentWidget()
        self.assertLessEqual(chips.minimumSizeHint.width(), card(cube).width)
        # shown with the arrow; the dataset not made active, the choice kept;
        # the card at its new height at once, its header in place (no
        # flashing)
        headerTop = card(cube).layout().itemAt(0).geometry().top()
        products.click()
        self.assertEqual(card(cube).height, card(cube).sizeHint.height())
        self.assertEqual(card(cube).layout().itemAt(0).geometry().top(), headerTop)
        self.process()
        self.assertTrue(card(cube).productsExpanded)
        self.assertTrue(products.property("expanded"))
        self.assertTrue(card(cube).parentWidget().updatesEnabled)
        self.assertIs(wb.activeVolume(), other)
        wb.drawer.refresh()
        self.process()
        self.assertTrue(card(cube).productsExpanded)
        self.assertTrue(slicer.util.findChild(card(cube), "Product_" + Astro.cataloguesOf(cube)[0].GetID()).visible)
        # the dataset made active, then no longer: the default again
        wb.onDatasetClicked(cube)
        self.wait(0.6)
        self.assertTrue(card(cube).productsExpanded)
        self.assertFalse(card(cube).isProductsExpandedChosen())
        # the active card: hidden with the arrow, shown again
        slicer.util.findChild(card(cube), "DatasetProducts").click()
        self.process()
        self.assertFalse(card(cube).productsExpanded)
        self.assertIs(wb.activeVolume(), cube)
        wb.onDatasetClicked(other)
        self.wait(0.6)
        self.assertFalse(card(cube).productsExpanded)
        self.assertFalse(card(cube).isProductsExpandedChosen())

    def test_DraggedOntoEveryView(self):
        """A product dragged onto every view, then clicked: recognised as
        shown in all the views (a mask and a catalogue are hidden, a cube
        gives the views back to the dataset)."""
        import AstroSampleData
        from AstroWorkbenchLib import Astro

        logic = AstroSampleData.AstroSampleDataLogic()
        volume = logic.downloadSample("WEIN069")
        logic.downloadSample("WEIN069_MASK")
        smoothed = slicer.modules.volumes.logic().CloneVolume(slicer.mrmlScene, volume,
                                                              volume.GetName() + "_Filtered_Box_1")
        wb = workbench()
        wb.enter()
        wb.activate(volume)
        wb.setViewLayout(2)
        self.wait(0.8)
        keys = sorted(wb.mappedViewKeys())
        self.assertGreaterEqual(len(keys), 4)

        # the catalogue: hidden, then dragged onto every view
        table = Astro.cataloguesOf(volume)[0]
        points = slicer.vtkSlicerAstroVolumeLogic.GetSourceCataloguePoints(table)
        wb.showProduct(table.GetID())
        self.process()
        self.assertFalse(wb.shownViews().get(table.GetID()))
        for key in keys:
            wb.dropNode(key, table.GetID())
            self.process()
        self.assertEqual(wb.shownViews().get(table.GetID()), set(keys))
        self.assertEqual(points.GetDisplayNode().GetNumberOfViewNodeIDs(), 0)
        wb.showProduct(table.GetID())
        self.process()
        self.assertFalse(wb.shownViews().get(table.GetID()))

        # the mask: hidden, then dragged onto every view showing the cube
        mask = slicer.modules.astrovolume.logic().GetMaskSegmentationForVolume(volume, False)
        self.assertIsNotNone(mask)
        if wb.isMaskShown(mask):
            wb.showProduct(mask.GetID())
            self.wait(0.3)
        self.assertFalse(wb.isMaskShown(mask))
        allowed = [key for key in keys if wb.viewNodeID(key) in wb.visibility.allowedViews(mask)]
        self.assertGreaterEqual(len(allowed), 2)
        for key in allowed:
            wb.dropNode(key, mask.GetID())
            self.wait(0.2)
        self.assertNotIn(mask.GetID(), wb.visibility.only)
        self.assertTrue(wb.isMaskShown(mask))
        wb.showProduct(mask.GetID())
        self.wait(0.3)
        self.assertFalse(wb.isMaskShown(mask))

        # the smoothed cube: dragged onto every view, the dataset in none;
        # a click gives the views back to the dataset
        # (the views are refreshed by the timer of the Workbench, the 3D views
        # rendered in software on the CI machines: waited for, not a fixed time)
        for key in keys:
            wb.dropNode(key, smoothed.GetID())
            self.wait(0.3)
        self.waitUntil(lambda: not wb.shownViews().get(volume.GetID()) and wb.shownViews().get(smoothed.GetID()), 15.0)
        shown = wb.shownViews()
        self.assertFalse(shown.get(volume.GetID()), shown)
        self.assertTrue(shown.get(smoothed.GetID()), shown)
        wb.showProduct(smoothed.GetID())
        self.waitUntil(lambda: wb.shownViews().get(volume.GetID()) and not wb.shownViews().get(smoothed.GetID()), 15.0)
        shown = wb.shownViews()
        self.assertTrue(shown.get(volume.GetID()), shown)
        self.assertFalse(shown.get(smoothed.GetID()), shown)
        self.assertIs(wb.activeVolume(), volume)

    def test_DeletedAndLoadedAgain(self):
        """A dataset deleted and loaded again (its node can get the ID of the
        deleted one): arranged in the views again, rendered in 3D, fitted.
        The views stay fitted while they are resized (e.g. laid out after
        the fit on a slow computer), until they are zoomed."""
        workbench().enter()
        self.process()
        wb = workbench()
        layoutManager = slicer.app.layoutManager()
        red = layoutManager.sliceWidget("Red").mrmlSliceNode()
        redLogic = layoutManager.sliceWidget("Red").sliceLogic()
        viewNode = layoutThreeDWidget().mrmlViewNode()

        def assertFitted(message):
            # fitted: a fit now changes nothing (the fitted zoom depends on
            # the size the view has)
            fieldOfView = red.GetFieldOfView()[1]
            offset = red.GetSliceOffset()
            redLogic.FitSliceToAll()
            red.SetSliceOffset(offset)
            self.assertAlmostEqual(red.GetFieldOfView()[1], fieldOfView, places=3, msg=message)

        def settled(cube):
            # arranged, rendered and fitted (the time it takes: the
            # computer, an instrumented build)
            rendered = wb.visibility.renderedVolume(viewNode.GetID())
            return wb.isSettled() and rendered is not None and rendered.GetID() == cube.GetID()

        cube = self.cube()
        self.waitUntil(lambda: settled(cube), 30.0)
        rendered = wb.visibility.renderedVolume(viewNode.GetID())
        self.assertIsNotNone(rendered)
        self.assertEqual(rendered.GetID(), cube.GetID())
        assertFitted("loaded")
        wb.drawer.deleteDataset(cube, ask=False, withProducts=True)
        self.wait(0.5)
        self.assertIsNone(wb.visibility.renderedVolume(viewNode.GetID()))
        zoomed = list(red.GetFieldOfView())
        red.SetFieldOfView(zoomed[0] / 3, zoomed[1] / 3, zoomed[2])
        cube = self.cube()
        self.waitUntil(lambda: settled(cube), 30.0)
        rendered = wb.visibility.renderedVolume(viewNode.GetID())
        self.assertIsNotNone(rendered)
        self.assertEqual(rendered.GetID(), cube.GetID())
        self.assertGreater(red.GetFieldOfView()[1], zoomed[1] / 2)
        assertFitted("loaded again")

        # the views resized (the inspector hidden, as by a page: room for the
        # views with any screen and fonts, also in a window at its minimum
        # width): fitted again
        inspector = slicer.util.mainWindow().findChild("QDockWidget", "WorkbenchInspector")
        dimensions = red.GetDimensions()[0]
        inspector.hide()
        self.wait(0.5)
        self.waitUntil(wb.isSettled, 30.0)
        self.assertGreater(red.GetDimensions()[0], dimensions, "the view resized")
        assertFitted("resized")
        # zoomed: the zoom kept on a resize (the height of the field of view)
        dimensions = red.GetDimensions()[0]
        fieldOfView = list(red.GetFieldOfView())
        red.SetFieldOfView(fieldOfView[0] / 2, fieldOfView[1] / 2, fieldOfView[2])
        inspector.show()
        self.wait(0.5)
        self.waitUntil(wb.isSettled, 30.0)
        self.assertLess(red.GetDimensions()[0], dimensions, "the view resized again")
        self.assertAlmostEqual(red.GetFieldOfView()[1], fieldOfView[1] / 2, places=3)
        # fitted from its view bar: followed again
        wb.views.bars["Red"].fit()
        self.assertTrue(wb.fittedViews.isFollowed(red))

    def test_MaskDeletedCatalogueKept(self):
        """The mask of a SoFiA catalogue deleted from the card: the catalogue
        stays a product of the cube (its sources shown); the mask loaded
        again from its file: the catalogue is placed on it again."""
        import os

        import AstroSampleData
        import vtk

        from AstroWorkbenchLib import Astro
        workbench().enter()
        self.process()
        wb = workbench()
        logic = AstroSampleData.AstroSampleDataLogic()
        cube = logic.downloadSample("WEIN069")
        logic.downloadSample("WEIN069_MASK")
        slicer.util.selectModule("AstroWorkbench")
        wb.activate(cube)
        self.process(30)
        table = Astro.cataloguesOf(cube)[0]
        mask = slicer.mrmlScene.GetNodeByID(table.GetAttribute("SlicerAstro.SoFiAReference"))
        self.assertTrue(mask.IsA("vtkMRMLSegmentationNode"))
        # the file of the sample, in the cache of the scene
        path = os.path.join(slicer.mrmlScene.GetCacheManager().GetRemoteCacheDirectory(), "WEIN069_mask.fits")
        self.assertTrue(os.path.exists(path), path)
        wb.inspector.showSources(table)
        self.process()

        def card():
            # the cards are made again by each refresh: the one shown
            name = f"DatasetCard_{cube.GetID()}"
            cards = [widget for widget in slicer.util.mainWindow().findChildren(qt.QWidget, name)
                     if not widget.isHidden()]
            self.assertEqual(len(cards), 1)
            return cards[0]

        products = card().productCount()
        card().requestProductDelete(mask.GetID())
        confirm = slicer.util.findChild(card(), "ProductDeleteConfirm")
        slicer.util.findChild(confirm, "ProductDeleteAccept").click()
        self.process(30)
        self.assertIsNone(mask.GetScene())
        # the catalogue: still in the scene, a product of the cube
        self.assertIsNotNone(table.GetScene())
        self.assertEqual(Astro.cataloguesOf(cube), [table])
        self.assertEqual(table.GetAttribute("SlicerAstro.SoFiAReference"), cube.GetID())
        self.assertFalse(slicer.util.findChild(card(), f"Product_{table.GetID()}").isHidden())
        self.assertEqual(card().productCount(), products - 1)

        # the mask loaded again: the catalogue on it again
        loaded = vtk.vtkCollection()
        self.assertTrue(slicer.app.coreIOManager().loadNodes("SegmentationFile", {"fileName": path}, loaded))
        self.process(30)
        masks = [loaded.GetItemAsObject(i) for i in range(loaded.GetNumberOfItems())]
        self.assertEqual(len(masks), 1)
        self.assertEqual(table.GetAttribute("SlicerAstro.SoFiAReference"), masks[0].GetID())
        self.assertIsNone(table.GetAttribute("SlicerAstro.SoFiAMaskRemoved"))
        self.assertEqual(Astro.cataloguesOf(cube), [table])
        wb.refresh()
        self.process()
        self.assertFalse(slicer.util.findChild(card(), f"Product_{masks[0].GetID()}").isHidden())
        wb.inspector.showSources(table)
        self.process()

    def test_Sources(self):
        """A SoFiA catalogue: a product of its cube ("N sources"), its points
        in the views (a click on its row of the card shows or hides them, a
        drag shows them in one view), its table in Inspect > Sources; a click
        on a source moves the views to it and selects its point."""
        import os

        import AstroSampleData
        import vtk

        workbench().enter()
        self.process()
        logic = AstroSampleData.AstroSampleDataLogic()
        cube = logic.downloadSample("WEIN069")
        logic.downloadSample("WEIN069_MASK")
        slicer.util.selectModule("AstroWorkbench")
        workbench().activate(cube)
        self.process(30)
        from AstroWorkbenchLib import Astro
        catalogues = Astro.cataloguesOf(cube)
        self.assertEqual(len(catalogues), 1)
        table = catalogues[0]
        rows = table.GetTable().GetNumberOfRows()
        self.assertGreater(rows, 0)
        products = [product for product in Astro.productsOf(cube, slicer.mrmlScene) if product[4] is table]
        self.assertEqual(len(products), 1)
        self.assertIn(f"{rows} source", products[0][2])

        # loaded: its points in all the views, with their names, locked
        wb = workbench()
        points = slicer.vtkSlicerAstroVolumeLogic.GetSourceCataloguePoints(table)
        displayNode = points.GetDisplayNode()
        self.assertTrue(displayNode.GetVisibility2D())
        self.assertTrue(displayNode.GetVisibility3D())
        self.assertFalse(displayNode.GetSliceProjection())
        # (the views are refreshed by the timer of the Workbench: waited for)
        self.waitUntil(lambda: {"Red", workbench().threeDKey()} <= wb.shownViews().get(table.GetID(), set()), 15.0)
        everywhere = wb.shownViews().get(table.GetID(), set())
        self.assertIn("Red", everywhere)
        self.assertIn(workbench().threeDKey(), everywhere, wb.shownViews())
        # a click on its row of the card: hidden; again: shown in all the
        # views with the names, Move off (the Sources tab is not opened)
        page = wb.inspector.stack.currentIndex
        wb.showProduct(table.GetID())
        self.process()
        self.assertFalse(wb.shownViews().get(table.GetID()))
        self.assertEqual(wb.inspector.stack.currentIndex, page)
        displayNode.SetPointLabelsVisibility(False)
        slicer.vtkSlicerAstroVolumeLogic.SetSourcePointsLocked(table, False)
        wb.showProduct(table.GetID())
        self.process()
        self.assertEqual(wb.shownViews().get(table.GetID()), everywhere)
        self.assertTrue(displayNode.GetPointLabelsVisibility())
        self.assertTrue(slicer.vtkSlicerAstroVolumeLogic.GetSourcePointsLocked(table))
        self.assertEqual(wb.inspector.stack.currentIndex, page)
        # dragged onto a view: also there (shown in all the views: as they
        # are; hidden: there only); a click: in all the views again
        wb.dropNode("Red", table.GetID())
        self.process()
        self.assertEqual(wb.shownViews().get(table.GetID()), everywhere)
        wb.showProduct(table.GetID())
        self.process()
        self.assertFalse(wb.shownViews().get(table.GetID()))
        wb.dropNode("Red", table.GetID())
        self.process()
        self.assertEqual(wb.shownViews().get(table.GetID()), {"Red"})
        self.assertFalse(displayNode.GetVisibility3D())
        wb.dropNode(workbench().threeDKey(), table.GetID())
        self.process()
        self.assertEqual(wb.shownViews().get(table.GetID()), {"Red", workbench().threeDKey()})
        self.assertTrue(displayNode.GetVisibility2D())
        self.assertTrue(displayNode.GetVisibility3D())
        wb.showProduct(table.GetID())
        self.process()
        self.assertEqual(wb.shownViews().get(table.GetID()), everywhere)
        self.assertEqual(displayNode.GetNumberOfViewNodeIDs(), 0)

        # the Sources tab with the catalogue
        wb.inspector.showSources(table)
        self.process()
        section = workbench().inspector.sourcesWidget
        self.assertEqual(workbench().inspector.stack.currentIndex, 4)
        self.assertEqual(section.catalogueCount(), 1)
        self.assertEqual(section.sourceCount(), rows)
        tableView = slicer.util.findChild(section, "SourcesTable")
        self.assertEqual(tableView.model().rowCount(), rows)

        # a source: the views move to it, its point is selected, its segment
        # in the mask of the cube is found
        points = slicer.vtkSlicerAstroVolumeLogic.GetSourceCataloguePoints(table)
        tableView.selectRow(0)
        self.process()
        self.assertTrue(points.GetNthControlPointSelected(0))
        self.assertFalse(points.GetNthControlPointSelected(1) if points.GetNumberOfControlPoints() > 1 else False)
        position = [0.0, 0.0, 0.0]
        points.GetNthControlPointPositionWorld(0, position)
        redNode = slicer.mrmlScene.GetNodeByID("vtkMRMLSliceNodeRed")
        offset = redNode.GetSliceOffset()
        normal = [redNode.GetSliceToRAS().GetElement(r, 2) for r in range(3)]
        self.assertAlmostEqual(offset, sum(n * p for n, p in zip(normal, position)), delta=1.0)
        self.assertIn(points.GetNthControlPointLabel(0), section.status())
        mask = slicer.modules.astrovolume.logic().GetMaskSegmentationForVolume(cube, False)
        segmentID = section.selectedSegmentID()
        self.assertNotEqual(segmentID, "")
        sourceID = vtk.reference("")
        mask.GetSegmentation().GetSegment(segmentID).GetTag("SlicerAstro.SourceID", sourceID)
        self.assertEqual("id " + str(sourceID), points.GetNthControlPointDescription(0))
        # points, labels and 2D display
        slicer.util.findChild(section, "SourcesPoints").checked = True
        self.assertTrue(points.GetDisplayNode().GetVisibility3D())
        slicer.util.findChild(section, "SourcesLabels").checked = False
        self.assertFalse(points.GetDisplayNode().GetPointLabelsVisibility())
        slicer.util.findChild(section, "SourcesSlices").checked = True
        self.assertTrue(points.GetDisplayNode().GetVisibility2D())

        # the catalogue loaded again from the section (file type
        # SoFiACatalogFile), placed on the active cube
        cataloguePath = os.path.join(slicer.app.cachePath, "WEIN069_cat.txt")
        self.assertTrue(os.path.exists(cataloguePath), cataloguePath)
        self.assertTrue(section.loadCatalogue(cataloguePath), section.status())
        self.assertEqual(section.catalogueCount(), 2)
        self.assertEqual(section.status(), f"{rows} sources imported")
        self.assertFalse(section.loadCatalogue("/nonexistent/catalogue.txt"))
        self.assertNotEqual(section.status(), "")
        self.delayDisplay("Test passed")

    def test_VirtualRealitySetup(self):
        """The runtime of the headset is found as the OpenXR loader does (no
        connection): an active runtime manifest with its library, a missing
        library, no runtime; the backend is kept in the settings."""
        import sys
        import tempfile

        from AstroWorkbenchLib import VRSetup

        saved = {key: os.environ.get(key) for key in ("XR_RUNTIME_JSON", "XDG_CONFIG_HOME", "XDG_CONFIG_DIRS")}
        backend = VRSetup.backend()
        folder = tempfile.mkdtemp(prefix="astrovr")
        try:
            # no runtime anywhere
            os.environ.pop("XR_RUNTIME_JSON", None)
            os.environ["XDG_CONFIG_HOME"] = os.path.join(folder, "home")
            os.environ["XDG_CONFIG_DIRS"] = os.path.join(folder, "etc")
            if not os.path.exists("/etc/openxr/1/active_runtime.json"):
                runtime = VRSetup.openXRRuntime()
                self.assertFalse(runtime["found"])
                self.assertIn("No OpenXR runtime", runtime["message"])
            # the user's manifest, library relative to it
            manifestFolder = os.path.join(folder, "home", "openxr", "1")
            os.makedirs(manifestFolder)
            library = os.path.join(manifestFolder, "libopenxr_test.so")
            open(library, "w").close()
            manifest = os.path.join(manifestFolder, "active_runtime.json")
            with open(manifest, "w") as f:
                json.dump({"file_format_version": "1.0.0",
                           "runtime": {"name": "TestXR", "library_path": "./libopenxr_test.so"}}, f)
            # (Windows: the loader reads the registry, not XDG_CONFIG_HOME, and
            # the test does not write the registry: XR_RUNTIME_JSON instead)
            windows = sys.platform.startswith("win")
            if windows:
                os.environ["XR_RUNTIME_JSON"] = manifest
            runtime = VRSetup.openXRRuntime()
            self.assertTrue(runtime["found"])
            self.assertEqual(runtime["name"], "TestXR")
            self.assertEqual(os.path.realpath(runtime["library"]), os.path.realpath(library))
            # XR_RUNTIME_JSON first; a missing library is reported
            other = os.path.join(folder, "other.json")
            with open(other, "w") as f:
                json.dump({"runtime": {"name": "Gone", "library_path": "/nonexistent/libgone.so"}}, f)
            os.environ["XR_RUNTIME_JSON"] = other
            runtime = VRSetup.openXRRuntime()
            self.assertFalse(runtime["found"])
            self.assertEqual(runtime["name"], "Gone")
            self.assertIn("library is missing", runtime["message"])
            # the checks without connection
            result = VRSetup.check("OpenXR")
            if VRSetup.moduleAvailable():
                self.assertEqual(result["stage"], "runtime")
                self.assertFalse(result["ok"])
                self.assertNotEqual(result["hint"], "")
                if windows:
                    os.environ["XR_RUNTIME_JSON"] = manifest
                else:
                    del os.environ["XR_RUNTIME_JSON"]
                result = VRSetup.check("OpenXR")
                self.assertTrue(result["ok"])
                self.assertEqual(result["runtime"], "TestXR")
            else:
                self.assertEqual(result["stage"], "module")
            # the backend in the settings
            VRSetup.setBackend("SteamVR")
            self.assertEqual(VRSetup.backend(), "SteamVR")
            self.assertEqual(qt.QSettings().value("SlicerAstro/VR/Backend"), "SteamVR")
            with self.assertRaises(ValueError):
                VRSetup.setBackend("Holodeck")
        finally:
            for key, value in saved.items():
                if value is None:
                    os.environ.pop(key, None)
                else:
                    os.environ[key] = value
            VRSetup.setBackend(backend)
            shutil.rmtree(folder, ignore_errors=True)
        self.delayDisplay("Test passed")

    def test_VirtualRealityHintsByPlatform(self):
        """What to do when virtual reality cannot start is told for the
        platform: WiVRn and Monado on Linux, Meta Horizon Link and SteamVR on
        Windows, no virtual reality on macOS; by the stage and the runtime;
        the details of a failure tell the system of the platform."""
        from AstroWorkbenchLib import VRSession, VRSetup

        system = VRSetup.system
        meta = {"found": True, "name": "Oculus", "manifest": r"C:\Program Files\Oculus\oculus_openxr_64.json"}
        wivrn = {"found": True, "name": "WiVRn", "manifest": "/usr/share/openxr/1/openxr_wivrn.json"}
        try:
            VRSetup.system = lambda: "windows"
            runtimeHint = VRSetup.hint("OpenXR", "runtime", {"found": False, "name": "", "manifest": ""})
            self.assertIn("Meta Horizon Link", runtimeHint)
            self.assertNotIn("WiVRn", runtimeHint)
            connection = VRSetup.hint("OpenXR", "connection", meta)
            self.assertIn("Quest Link", connection)
            self.assertNotIn("WiVRn", connection)
            self.assertIn("SteamVR", VRSetup.hint("OpenXR", "connection", {"found": True, "name": "SteamVR"}))
            # the result of check() names the runtime as "runtime"
            self.assertIn("Quest Link", VRSetup.hint("OpenXR", "connection", {"runtime": "Oculus"}))
            details = VRSession.systemLines()
            self.assertTrue(any("ActiveRuntime" in line for line in details))
            self.assertFalse(any("session" in line for line in details))

            VRSetup.system = lambda: "linux"
            runtimeHint = VRSetup.hint("OpenXR", "runtime", {"found": False, "name": "", "manifest": ""})
            self.assertIn("WiVRn", runtimeHint)
            self.assertNotIn("Meta Horizon Link", runtimeHint)
            self.assertIn("WiVRn app", VRSetup.hint("OpenXR", "connection", wivrn))
            self.assertIn("monado-service", VRSetup.hint("OpenXR", "connection", {"found": True, "name": "Monado"}))
            missing = VRSetup.hint("OpenXR", "runtime", {"found": False, "name": "Gone", "manifest": "/x.json"})
            self.assertIn("Gone", missing)
            self.assertIn("reinstall", missing)
            details = VRSession.systemLines()
            self.assertTrue(any("OpenXR loader" in line for line in details))
            self.assertFalse(any("ActiveRuntime" in line for line in details))

            VRSetup.system = lambda: "macos"
            for stage in ("module", "runtime", "connection"):
                text = VRSetup.hint("OpenXR", stage, {"found": False})
                self.assertIn("Linux or Windows", text)
                self.assertNotIn("WiVRn", text)
                self.assertNotIn("Install the SlicerVirtualReality", text)
            details = VRSession.systemLines()
            self.assertFalse(any("XR_RUNTIME_JSON" in line for line in details))

            # SteamVR: the same on Linux and Windows
            for platform in ("linux", "windows"):
                VRSetup.system = lambda platform=platform: platform
                self.assertIn("Install Steam", VRSetup.hint("SteamVR", "runtime", {"found": False}))
                self.assertIn("sees the headset", VRSetup.hint("SteamVR", "connection", {"found": True}))
                self.assertIn("Extensions Manager", VRSetup.hint("OpenXR", "module"))
        finally:
            VRSetup.system = system
        self.delayDisplay("Test passed")

    def test_VirtualRealityScene(self):
        """The scene of the headset in a normal 3D view: the Milky Way all
        around, the orb around the data (through the corners of its
        bounds, 5 % larger); removed again."""
        import vtk

        from AstroWorkbenchLib import VRScene

        self.assertTrue(os.path.exists(VRScene.SKY_FILE))
        layoutManager = slicer.app.layoutManager()
        renderer = layoutThreeDWidget().threeDView().renderWindow().GetRenderers().GetFirstRenderer()
        actors = renderer.GetActors().GetNumberOfItems()
        scene = VRScene.VRScene()
        bounds = [-30.0, 10.0, -20.0, 20.0, 0.0, 40.0]
        scene.install(renderer, bounds)
        self.assertTrue(scene.installed())
        self.assertEqual(renderer.GetActors().GetNumberOfItems(), actors + 2)
        self.assertIsInstance(scene.skybox, vtk.vtkSkybox)
        self.assertEqual(list(scene.center()), [-10.0, 0.0, 20.0])
        self.assertAlmostEqual(scene.radius(), 0.5 * (40 ** 2 * 3) ** 0.5 * 1.05, places=6)
        self.assertTrue(scene.orb.GetVisibility())
        self.assertTrue(scene.orb.GetProperty().GetFrontfaceCulling())
        layoutThreeDWidget().threeDView().forceRender()
        # no data: no orb; the sky can be hidden
        scene.setBounds(None)
        self.assertFalse(scene.orb.GetVisibility())
        scene.setSkyVisible(False)
        self.assertFalse(scene.skybox.GetVisibility())
        # passthrough: the room in place of the sky
        scene.setSkyVisible(True)
        scene.setPassthrough(True)
        self.assertFalse(scene.skybox.GetVisibility())
        scene.setPassthrough(False)
        self.assertTrue(scene.skybox.GetVisibility())
        scene.remove()
        self.assertFalse(scene.installed())
        self.assertEqual(renderer.GetActors().GetNumberOfItems(), actors)
        self.delayDisplay("Test passed")

    def test_VirtualRealityPanel(self):
        """Without a headset: the panel of the left hand (drawn, its rows
        under the ray), its switches (masks, markups) on the data of the
        3D view, the background (the Milky Way, the room: passthrough,
        none), and the data of the 3D view mirrored to the headset view."""
        import qt

        from AstroWorkbenchLib import VRControls, VRSession, VRSetup

        session = VRSession.VRSession()
        viewNode = layoutThreeDWidget().mrmlViewNode()
        session.viewNode = viewNode
        controls = session.controls

        # the panel: one image, the rows under the ray
        # the icons: the size of the layout, whatever the scaling of the screen
        icon = VRControls.iconPixmap("eye", VRControls.COLORS["accent"], 24)
        self.assertEqual((icon.width(), icon.devicePixelRatio()), (24 * VRControls.PANEL_SCALE, VRControls.PANEL_SCALE))
        image = controls.paint()
        self.assertEqual((image.width(), image.height()), tuple(n * VRControls.PANEL_SCALE for n in VRControls.PANEL_PIXELS))
        controls.redraw(force=True)
        self.assertEqual(controls.panelImage.GetDimensions()[:2], tuple(n * VRControls.PANEL_SCALE for n in VRControls.PANEL_PIXELS))
        def panelPoint(pixelX, pixelY):
            return ((pixelX / VRControls.PANEL_PIXELS[0] - 0.5) * VRControls.PANEL_WIDTH_M,
                    (1.0 - pixelY / VRControls.PANEL_PIXELS[1]) * VRControls.PANEL_HEIGHT_M)

        # every item is in one tab, and every tab fits the panel
        keys = [key for tab in VRControls.TABS for key in tab[3]]
        self.assertEqual(sorted(keys), sorted(item.key for item in controls.items))
        for tabIndex, tab in enumerate(VRControls.TABS):
            self.assertLessEqual(controls.ROWS_TOP + len(tab[3]) * controls.ROW, VRControls.PANEL_PIXELS[1] - 44)
            # the tab under the ray, chosen with the trigger
            rect = controls.tabRects()[tabIndex]
            point = panelPoint(rect.center().x(), rect.center().y())
            self.assertEqual(controls.tabAt(point), tabIndex)
            self.assertEqual(controls.rowAt(point), -1)
            controls.setHovered(-1, -1, tabIndex)
            self.assertTrue(controls.click())
            self.assertEqual(controls.tab, tabIndex)
            self.assertEqual([item.key for item in controls.rows()], list(tab[3]))
            for row in range(len(tab[3])):
                y = VRControls.PANEL_HEIGHT_M - (controls.ROWS_TOP + (row + 0.5) * controls.ROW) \
                    / VRControls.PANEL_PIXELS[1] * VRControls.PANEL_HEIGHT_M
                point = VRControls.intersect([0.0, y, 0.3, 1.0], [0.0, 0.0, -1.0, 0.0])
                self.assertEqual(controls.rowAt(point), row)
                self.assertEqual(controls.tabAt(point), -1)
            controls.paint().save(os.path.join(slicer.app.temporaryPath, f"AstroVRPanel-{tab[0]}.png"))
        controls.setHovered(-1)
        controls.showTab("view")
        self.assertIsNone(VRControls.intersect([0.0, 0.1, 0.3, 1.0], [0.0, 0.0, 1.0, 0.0]))
        self.assertEqual(controls.rowAt((1.0, 0.1)), -1)

        # the left stick: a channel when pushed across, none when back
        channel = {"index": 3, "plane": False}
        controls.setChannelControl(lambda delta: channel.update(index=channel["index"] + delta),
                                   lambda: f"ch {channel['index']}", lambda: channel["plane"],
                                   lambda shown: channel.update(plane=shown))
        self.assertEqual(controls.item("channel").label, "ch 3")
        controls.onStick(0.9)
        controls.onStick(0.95)
        self.assertEqual(channel["index"], 4)
        controls.onStick(0.0)
        self.assertFalse(controls.stepTimer.isActive())
        controls.onStick(-0.8)
        controls.onStick(0.1)
        self.assertEqual(channel["index"], 3)
        controls.item("channel").activate()
        self.assertTrue(channel["plane"])
        # the arrows of the row (no stick with the hands) and its eye
        controls.item("channel").activate(1)
        self.assertEqual(channel["index"], 4)
        controls.item("channel").activate(0)
        self.assertEqual(channel["index"], 3)
        self.assertEqual(controls.item("channel").segmentStates(), (False, False, True))
        controls.item("channel").activate(2)
        self.assertFalse(channel["plane"])
        controls.setChannelControl(None, None, None, None)

        # the switches act on what the 3D view shows
        segmentation = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLSegmentationNode")
        segmentation.CreateDefaultDisplayNodes()
        segmentation.GetSegmentation().AddEmptySegment("source")
        segmentation.GetDisplayNode().SetViewNodeIDs([viewNode.GetID()])
        markup = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLMarkupsLineNode")
        markup.CreateDefaultDisplayNodes()
        try:
            masks = controls.item("masks")
            self.assertTrue(masks.state())
            masks.activate()
            self.assertFalse(segmentation.GetDisplayNode().GetVisibility())
            masks.activate()
            self.assertTrue(segmentation.GetDisplayNode().GetVisibility())
            # the 3D opacity of the masks: - and + by 10 %, never 0
            maskDisplay = segmentation.GetDisplayNode()
            maskDisplay.SetOpacity3D(1.0)
            opacity = controls.item("maskOpacity")
            self.assertIn("maskOpacity", dict((tab[0], tab[3]) for tab in VRControls.TABS)["paint"])
            self.assertEqual(opacity.label, "Opacity · 100 %")
            opacity.activate(1)
            self.assertAlmostEqual(maskDisplay.GetOpacity3D(), 1.0)
            for _ in range(3):
                opacity.activate(0)
            self.assertAlmostEqual(maskDisplay.GetOpacity3D(), 0.7)
            self.assertEqual(opacity.label, "Opacity · 70 %")
            for _ in range(12):
                opacity.activate(0)
            self.assertAlmostEqual(maskDisplay.GetOpacity3D(), VRControls.MASK_OPACITY_MIN)
            maskDisplay.SetOpacity3D(1.0)
            # after a new connection the masks of the headset are built
            # again: hidden in the headset view for a moment, then back
            savedRunning, savedID = session.isRunning, session.vrViewNodeID
            session.isRunning = lambda: True
            session.vrViewNodeID = "vtkMRMLAstroVRTestView"
            try:
                maskDisplay.AddViewNodeID(session.vrViewNodeID)
                session.rebuildMasks()
                self.assertNotIn(session.vrViewNodeID, list(maskDisplay.GetViewNodeIDs()))
                self.waitUntil(lambda: session.vrViewNodeID in list(maskDisplay.GetViewNodeIDs()))
                self.assertIn(session.vrViewNodeID, list(maskDisplay.GetViewNodeIDs()))
                self.assertTrue(maskDisplay.GetVisibility3D())
            finally:
                maskDisplay.RemoveViewNodeID(session.vrViewNodeID)
                session.isRunning, session.vrViewNodeID = savedRunning, savedID
            markups = controls.item("markups")
            markups.activate()
            self.assertFalse(markup.GetDisplayNode().GetVisibility())
            # the quality of the volume rendering: three buttons, the one of
            # the desktop lit; set as the desktop does (the AstroVolume logic:
            # every view of the rendered volumes), the headset in step
            quality = controls.item("quality")
            qualityView = session.viewNode
            savedQuality = qualityView.GetVolumeRenderingQuality()
            logic = session.logic()
            vrViewNode = logic.GetVirtualRealityViewNode() if logic is not None else None
            try:
                self.assertEqual([segment[0] for segment in quality.segments], ["Adaptive", "Normal", "Maximum"])
                for index in (2, 0, 1):
                    quality.activate(index)
                    self.assertEqual(qualityView.GetVolumeRenderingQuality(), index)
                    self.assertEqual(session.renderingQuality(), index)
                    self.assertEqual(quality.segmentStates(), tuple(i == index for i in range(3)))
                    if vrViewNode is not None:
                        self.assertEqual(vrViewNode.GetVolumeRenderingQuality(), index)
                # changed on the desktop: the headset follows
                qualityView.SetVolumeRenderingQuality(2)
                session.syncRendering()
                self.assertEqual(quality.segmentStates(), (False, False, True))
                if vrViewNode is not None:
                    self.assertEqual(vrViewNode.GetVolumeRenderingQuality(), 2)
            finally:
                qualityView.SetVolumeRenderingQuality(savedQuality)
            # the background: no session, so only the setting of the
            # passthrough (the connection follows it in the headset)
            savedPassthrough = VRSetup.passthrough()
            savedBackend = VRSetup.backend()
            try:
                VRSetup.setBackend("OpenXR")
                VRSetup.setPassthrough(False)
                background = controls.item("background")
                self.assertEqual(session.background(), "sky")
                self.assertEqual(background.label, "Milky Way")
                self.assertEqual(background.segmentStates(), (True, False, False))
                background.activate(2)
                self.assertFalse(session.scene.skyVisible)
                self.assertEqual(background.label, "No background")
                background.activate(1)
                self.assertTrue(VRSetup.passthrough())
                self.assertEqual(session.background(), "room")
                self.assertTrue(background.label.startswith("Passthrough"))
                # SteamVR has no passthrough
                VRSetup.setBackend("SteamVR")
                self.assertEqual(session.background(), "none")
                VRSetup.setBackend("OpenXR")
                background.activate(0)
                self.assertFalse(VRSetup.passthrough())
                self.assertTrue(session.scene.skyVisible)
                self.assertEqual(session.background(), "sky")
            finally:
                VRSetup.setPassthrough(savedPassthrough)
                VRSetup.setBackend(savedBackend)

            # the headset view gets the nodes of its 3D view, and loses them
            session.vrViewNodeID = "vtkMRMLVirtualRealityViewNodeTest"
            session.mirrorViews()
            self.assertIn(session.vrViewNodeID, list(segmentation.GetDisplayNode().GetViewNodeIDs()))
            self.assertNotIn(session.vrViewNodeID, list(markup.GetDisplayNode().GetViewNodeIDs()))
            session.mirrorViews(remove=True)
            self.assertNotIn(session.vrViewNodeID, list(segmentation.GetDisplayNode().GetViewNodeIDs()))

            # placing markups on the desktop leaves the headset view out
            singleton = slicer.app.applicationLogic().GetInteractionNode()
            standIn = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLViewNode")
            try:
                session.separateInteraction(standIn)
                own = standIn.GetInteractionNode()
                self.assertIsNot(own, singleton)
                self.assertIs(slicer.mrmlScene.GetNodeByID("vtkMRMLInteractionNodeSingleton"), singleton)
                session.separateInteraction(standIn)
                self.assertIs(standIn.GetInteractionNode(), own)
                singleton.SetCurrentInteractionMode(slicer.vtkMRMLInteractionNode.Place)
                self.assertEqual(own.GetCurrentInteractionMode(), slicer.vtkMRMLInteractionNode.ViewTransform)
                ownID = own.GetID()
                session.separateInteraction(standIn, False)
                self.assertIs(standIn.GetInteractionNode(), singleton)
                self.assertIsNone(slicer.mrmlScene.GetNodeByID(ownID))
            finally:
                singleton.SetCurrentInteractionMode(slicer.vtkMRMLInteractionNode.ViewTransform)
                session.separateInteraction(standIn, False)
                slicer.mrmlScene.RemoveNode(standIn)
        finally:
            slicer.mrmlScene.RemoveNode(segmentation)
            slicer.mrmlScene.RemoveNode(markup)
        # the panel as it looks, for the documentation
        image.save(os.path.join(slicer.app.temporaryPath, "AstroVRPanel.png"))
        self.assertTrue(isinstance(image, qt.QImage))
        self.delayDisplay("Test passed")

    def test_VirtualRealityBrush(self):
        """Without a headset: the mask brush of the headset paints and erases
        a sphere in the selected segment of the mask of the cube, through
        the Segment Editor of the Mask tab (undo too); the Paint button of
        the panel under the ray turns it on."""
        from AstroWorkbenchLib import VRBrush, VRControls, VRSession

        volume = self.cube()
        workbench().enter()
        workbench().activate(volume)
        self.process(30)
        bar = [bar for key, bar in workbench().views.bars.items() if key.startswith("3D")][0]
        editor = bar.maskEditor()
        self.assertIsNotNone(editor)
        segmentation = editor.segmentationNode()
        segmentID = editor.currentSegmentID()
        self.assertTrue(segmentID)

        def voxels():
            labelmap = slicer.vtkOrientedImageData()
            slicer.vtkSlicerSegmentationsModuleLogic.GetSegmentBinaryLabelmapRepresentation(
                segmentation, segmentID, labelmap)
            scalars = labelmap.GetPointData().GetScalars()
            if scalars is None:
                return 0
            from vtk.util import numpy_support
            return int((numpy_support.vtk_to_numpy(scalars) > 0).sum())

        bounds = [0.0] * 6
        volume.GetRASBounds(bounds)
        center = [(bounds[2 * i] + bounds[2 * i + 1]) / 2.0 for i in range(3)]
        radius = 4  # voxels
        # an empty area of the segment first: erase there
        brush = VRBrush.VRBrush()
        brush.setEditorControl(bar.maskEditor)
        brush.setMode("erase")
        brush.apply(center, radius)
        before = voxels()
        brush.setMode("paint")
        self.assertEqual(brush.label(), "Paint")
        editor.effectByName("Paint").saveStateForUndo()
        self.assertTrue(brush.apply(center, radius))
        painted = voxels()
        # a sphere of 4 voxels: 4/3 pi 4^3 = 268 voxels (less where it is
        # already in the segment)
        self.assertGreater(painted, before)
        self.assertLessEqual(painted - before, 300)
        brush.undo()
        self.process(5)
        self.assertEqual(voxels(), before)
        brush.apply(center, radius)
        brush.setMode("erase")
        self.assertTrue(brush.apply(center, radius))
        self.assertEqual(voxels(), before)
        # outside of the data: nothing
        self.assertFalse(brush.apply([bounds[1] + (bounds[1] - bounds[0]), center[1], center[2]], radius))
        # no tracked controller: no stroke paints
        brush.setMode("paint")
        brush.stroking = True
        brush.dab()
        self.assertEqual(voxels(), before)
        brush.endStroke()

        # the tool in the hand: the one of the mode, at the controller, its
        # tip at the centre of the brush; the bristles in the colour of the
        # segment
        import vtk
        view = layoutThreeDWidget().threeDView()
        brush.install(view.renderWindow())
        pose = vtk.vtkMatrix4x4()
        for axis in range(3):
            pose.SetElement(axis, 3, center[axis])
        brush.pose = lambda: pose
        brush.updateActor()
        self.assertTrue(brush.tools["paint"][0].GetVisibility())
        self.assertFalse(brush.tools["erase"][0].GetVisibility())
        self.assertAlmostEqual(brush.tools["paint"][0].GetBounds()[4], center[2] - VRBrush.TIP_M, places=4)
        brush.updateSegmentColor()
        color = segmentation.GetSegmentation().GetSegment(segmentID).GetColor()
        for value, expected in zip(brush.tools["paint"][1][0].GetProperty().GetColor(), color):
            self.assertAlmostEqual(value, expected, places=4)
        brush.setMode("erase")
        brush.updateActor()
        self.assertFalse(brush.tools["paint"][0].GetVisibility())
        self.assertTrue(brush.tools["erase"][0].GetVisibility())
        brush.setMode("off")
        self.assertFalse(any(assembly.GetVisibility() for assembly, _ in brush.tools.values()))
        brush.remove()
        self.assertEqual(brush.tools, {})

        # the panel: the Paint button of the brush row under the ray
        session = VRSession.VRSession()
        controls = session.controls
        controls.setMaskControl(bar.maskEditor)
        controls.showTab("paint")
        row = [item.key for item in controls.rows()].index("brush")
        rect = controls.segmentRects(controls.rowRect(row), 3)[1]
        x = (rect.center().x() / VRControls.PANEL_PIXELS[0] - 0.5) * VRControls.PANEL_WIDTH_M
        y = (1.0 - rect.center().y() / VRControls.PANEL_PIXELS[1]) * VRControls.PANEL_HEIGHT_M
        self.assertEqual(controls.rowAt((x, y)), row)
        self.assertEqual(controls.segmentAt(row, (x, y)), 1)
        controls.setHovered(row, 1)
        self.assertTrue(controls.click())
        self.assertEqual(controls.brush.mode, "paint")
        controls.item("brushSize").activate(1)
        self.assertEqual(controls.brush.radiusIndex, VRBrush.DEFAULT_RADIUS_INDEX + 1)
        self.assertEqual(controls.item("brushSize").label, f"Brush size · {VRBrush.BRUSH_RADII_PX[VRBrush.DEFAULT_RADIUS_INDEX + 1]} px")
        # the segment painted, in step with the Mask tab of the desktop: +
        # adds one (painted from now on), the arrows step through them
        controls.setSegmentControl(bar.maskSegments, bar.selectMaskSegment, bar.addMaskSegment)
        masksSection = workbench().inspector.masksWidget
        self.assertIn("segment", [item.key for item in controls.rows()])
        self.assertIn("masks", [item.key for item in controls.rows()])
        segments, current = bar.maskSegments()
        count = len(segments)
        self.assertEqual(current, editor.currentSegmentID())
        controls.item("segment").activate(2)
        self.process()
        segments, added = bar.maskSegments()
        self.assertEqual(len(segments), count + 1)
        self.assertNotEqual(added, current)
        self.assertEqual(editor.currentSegmentID(), added)
        self.assertEqual(list(masksSection.selectedSegmentIDs()), [added])
        self.assertEqual(controls.item("segment").label, f"{segments[-1][1]} · {count + 1}/{count + 1}")
        addedColor = segmentation.GetSegmentation().GetSegment(added).GetColor()
        for value, expected in zip(controls.item("segment").swatchColor(), addedColor):
            self.assertAlmostEqual(value, expected, places=4)
        controls.item("segment").activate(0)
        self.process()
        self.assertEqual(bar.maskSegments()[1], segments[-2][0])
        self.assertEqual(editor.currentSegmentID(), segments[-2][0])
        self.assertEqual(list(masksSection.selectedSegmentIDs()), [segments[-2][0]])
        # around: from the last to the first
        controls.item("segment").activate(1)
        controls.item("segment").activate(1)
        self.process()
        self.assertEqual(editor.currentSegmentID(), segments[0][0])
        controls.redraw(force=True)
        controls.paint().save(os.path.join(slicer.app.temporaryPath, "AstroVRPanelBrush.png"))
        # the workbench left (Classic Slicer) while the headset goes on: its
        # docks are deleted; no editor for the brush, no channel, no error
        workbench().exit()
        self.process()
        self.assertIsNone(bar.maskEditor())
        self.assertIsNone(controls.brush.editor())
        self.assertEqual(bar.maskSegments(), ([], None))
        self.assertEqual(controls.item("segment").label, "No segment: + adds one")
        self.assertIsNone(bar.addMaskSegment())
        self.delayDisplay("Test passed")

    def test_VirtualRealityHands(self):
        """Without a headset: the bare hands (XR_EXT_hand_interaction) told
        from the controllers, a left pinch for the panel, the hands of glass
        posed by their joints (rings without them), the ray, the controllers
        of glass; the options of the settings (gestures, passthrough)."""
        import qt
        import vtk

        from AstroWorkbenchLib import VRHands, VRSession, VRSetup

        class Model:
            def __init__(self):
                self.visible = True

            def GetVisibility(self):
                return self.visible

            def SetVisibility(self, visible):
                self.visible = visible

        class Window:
            """The render window of the headset: the profiles of the hands,
            their poses, the models of the controllers."""

            def __init__(self, renderer):
                self.renderers = vtk.vtkRendererCollection()
                self.renderers.AddItem(renderer)
                self.profiles = {0: "/interaction_profiles/oculus/touch_controller",
                                 1: "/interaction_profiles/oculus/touch_controller"}
                self.models = {vtk.vtkEventDataDevice.LeftController: Model(),
                               vtk.vtkEventDataDevice.RightController: Model()}
                # the joints of the hands (XR_EXT_hand_tracking), or None
                self.joints = None

            def GetRenderers(self):
                return self.renderers

            def GetInteractor(self):
                return None

            def GetInteractionProfileOfHand(self, hand):
                return self.profiles[hand]

            def GetModelForDevice(self, device):
                return self.models[device]

            def GetHandJoints(self, hand, points, radii):
                """A flat hand: the wrist, the palm, five fingers up (m)."""
                if self.joints is None:
                    return False
                x0 = -0.2 if hand == VRHands.LEFT else 0.2
                points.SetNumberOfPoints(VRHands.JOINT_COUNT)
                radii.SetNumberOfTuples(VRHands.JOINT_COUNT)
                points.SetPoint(VRHands.WRIST, x0, 0.0, 0.0)
                points.SetPoint(VRHands.PALM, x0, 0.04, 0.0)
                for finger, joints in enumerate(VRHands.FINGERS):
                    for step, joint in enumerate(joints):
                        points.SetPoint(joint, x0 + (finger - 2) * 0.02, 0.02 + step * 0.025, 0.0)
                for joint in range(VRHands.JOINT_COUNT):
                    radii.SetValue(joint, 0.008)
                return True

            def GetDeviceToWorldMatrixForDevice(self, device, matrix):
                matrix.Identity()
                matrix.SetElement(0, 3, -0.2 if device == vtk.vtkEventDataDevice.LeftController else 0.2)
                if device == vtk.vtkEventDataDevice.HeadMountedDisplay:
                    matrix.SetElement(0, 3, 0.0)
                    matrix.SetElement(1, 3, 0.3)
                    matrix.SetElement(2, 3, 0.4)
                return True

            def GetPhysicalViewUp(self):
                return (0.0, 1.0, 0.0)

        saved = (VRSetup.handGestures(), VRSetup.passthrough())
        renderer = vtk.vtkRenderer()
        window = Window(renderer)
        session = VRSession.VRSession()
        session.viewNode = layoutThreeDWidget().mrmlViewNode()
        controls = session.controls
        hands = controls.hands
        try:
            VRSetup.setHandGestures(True)
            self.assertTrue(VRSetup.handGestures())
            hands.install(window)
            # the controllers: of glass (the models of SlicerVirtualReality),
            # at the pose of each, the models of VTK hidden; no rings; the ray
            # (the pointer)
            # (the models come with SlicerVirtualReality: without it, the
            # models of VTK stay)
            glassControllers = bool(VRHands.controllerModelsManifest())
            if glassControllers:
                self.assertTrue(VRHands.controllerModelFile(window.profiles[1], VRHands.RIGHT).endswith("right.glb"))
            self.assertEqual(VRHands.controllerModelFile("/interaction_profiles/unknown", VRHands.RIGHT), "")
            hands.update()
            self.assertFalse(hands.active())
            self.assertFalse(any(ring.GetVisibility() for ring in hands.rings.values()))
            self.assertTrue(hands.ray.GetVisibility())
            for hand in (VRHands.LEFT, VRHands.RIGHT):
                actor = hands.controllers.get(hand)
                if not glassControllers:
                    self.assertIsNone(actor)
                    continue
                self.assertIsNotNone(actor)
                self.assertTrue(actor.GetVisibility())
                self.assertGreater(actor.GetMapper().GetInput().GetNumberOfCells(), 100)
                self.assertAlmostEqual(actor.GetUserMatrix().GetElement(0, 3), -0.2 if hand == VRHands.LEFT else 0.2)
                self.assertGreater(actor.GetShaderProperty().GetNumberOfShaderReplacements(), 0)
            self.assertEqual(any(model.visible for model in window.models.values()), not glassControllers)
            # the letters of the buttons of the Quest controllers: above their
            # buttons, facing the eyes
            if glassControllers:
                for hand, letters in ((VRHands.LEFT, ["X", "Y", "menu"]), (VRHands.RIGHT, ["A", "B"])):
                    labels = hands.buttonLabels[hand]
                    self.assertEqual([text for text, _, _ in labels.labels], letters)
                    for text, actor, local in labels.labels:
                        self.assertTrue(actor.GetVisibility())
                        matrix = actor.GetUserMatrix()
                        self.assertAlmostEqual(matrix.GetElement(0, 3), local[0] + (-0.2 if hand == VRHands.LEFT else 0.2))
                        self.assertAlmostEqual(matrix.GetElement(1, 3), local[1])
                        toEyes = [(0.0, 0.3, 0.4)[i] - matrix.GetElement(i, 3) for i in range(3)]
                        facing = sum(matrix.GetElement(i, 2) * toEyes[i] for i in range(3)) / vtk.vtkMath.Norm(toEyes)
                        self.assertAlmostEqual(facing, 1.0, places=6)
                        bounds = actor.GetMapper().GetInput().GetBounds()
                        if text != "menu":
                            self.assertAlmostEqual(bounds[3] - bounds[2], VRHands.LABEL_HEIGHT_M, places=6)
            self.assertIsNone(VRHands.labelsForModel("/models/valve_index/left/scene.gltf", VRHands.LEFT))
            # the hands: the rings, the ray of the right hand to the panel,
            # the models hidden
            window.profiles = {0: "/interaction_profiles/ext/hand_interaction_ext",
                               1: "/interaction_profiles/ext/hand_interaction_ext"}
            hands.update(rayLength=0.3)
            self.assertTrue(hands.active())
            self.assertTrue(all(ring.GetVisibility() for ring in hands.rings.values()))
            self.assertTrue(hands.ray.GetVisibility())
            self.assertAlmostEqual(hands.rayLine.GetPoint2()[2], -0.3)
            self.assertFalse(any(model.visible for model in window.models.values()))
            self.assertFalse(any(actor.GetVisibility() for actor in hands.handActors()))
            self.assertFalse(any(actor.GetVisibility() for labels in hands.buttonLabels.values()
                                 for actor in labels.actors()))
            # with the joints (their positions): the hand models, skinned;
            # no rings; amber while pinching
            import numpy as np
            from vtk.util import numpy_support
            models = {hand: VRHands.readHandModel(VRHands.handModelFile(hand)) for hand in (VRHands.LEFT, VRHands.RIGHT)}
            self.assertTrue(all(model is not None for model in models.values()))
            self.assertEqual(sorted(models[VRHands.RIGHT]["xrJoints"]), list(range(1, VRHands.JOINT_COUNT)))
            window.joints = True
            hands.setPinching(VRHands.RIGHT, True)
            hands.update(rayLength=0.3)
            self.assertFalse(any(ring.GetVisibility() for ring in hands.rings.values()))
            for hand in (VRHands.LEFT, VRHands.RIGHT):
                actor = hands.skinnedHands[hand].actor
                self.assertTrue(actor.GetVisibility())
                self.assertEqual(actor.GetMapper().GetInput().GetNumberOfCells(), len(models[hand]["triangles"]))
                # to nothing at the wrist
                alpha = numpy_support.vtk_to_numpy(actor.GetMapper().GetInput().GetPointData().GetScalars())[:, 3]
                self.assertEqual(alpha.max(), 255)
                self.assertEqual(alpha.min(), 0)
                bounds = actor.GetMapper().GetInput().GetBounds()
                x0 = -0.2 if hand == VRHands.LEFT else 0.2
                self.assertLess(bounds[0], x0 - 0.03)
                self.assertGreater(bounds[1], x0 + 0.03)
                self.assertGreater(bounds[3], 0.11)
            # glass (the shader of the edges)
            right = hands.skinnedHands[VRHands.RIGHT].actor
            self.assertLess(right.GetProperty().GetOpacity(), 1.0)
            self.assertGreater(right.GetShaderProperty().GetNumberOfShaderReplacements(), 0)
            # the hands do not show the controllers
            self.assertFalse(any(actor is not None and actor.GetVisibility() for actor in hands.controllers.values()))
            hands.setPinching(VRHands.RIGHT, False)
            skinnedHands = hands.skinnedHands

            # the frames of the joints from their positions: with the joints
            # of the model where they are in it, the hand is the model as it
            # is; moved, turned and larger, the same of the model
            def modelJoints(hand, points, radii, transform=lambda p: p):
                if window.joints is None:
                    return False
                points.SetNumberOfPoints(VRHands.JOINT_COUNT)
                radii.SetNumberOfTuples(VRHands.JOINT_COUNT)
                for joint, point in enumerate(skinnedHands[hand].bindPoints):
                    points.SetPoint(joint, transform(point))
                    radii.SetValue(joint, 0.008)
                return True
            angle = 0.6
            rotation = np.array([[np.cos(angle), 0.0, np.sin(angle)], [0.0, 1.0, 0.0],
                                 [-np.sin(angle), 0.0, np.cos(angle)]])

            def moved(point):
                return 1.3 * rotation @ np.asarray(point) + np.array([0.1, -0.2, 0.3])
            for transform, expected in ((lambda p: p, lambda p: p),
                                        (moved, lambda p: (1.3 * rotation @ p.T).T + np.array([0.1, -0.2, 0.3]))):
                window.GetHandJoints = lambda hand, points, radii, transform=transform: \
                    modelJoints(hand, points, radii, transform)
                hands.update(rayLength=0.3)
                for hand in (VRHands.LEFT, VRHands.RIGHT):
                    actor = hands.skinnedHands[hand].actor
                    self.assertTrue(actor.GetVisibility())
                    skinned = numpy_support.vtk_to_numpy(actor.GetMapper().GetInput().GetPoints().GetData())
                    self.assertTrue(np.allclose(skinned, expected(models[hand]["positions"]), atol=1e-5))
            del window.GetHandJoints
            # the pinch coming: the tips glow as they come together
            radii = [0.008] * VRHands.JOINT_COUNT
            points = [(0.0, 0.0, 0.0)] * VRHands.JOINT_COUNT
            near = list(points)
            near[VRHands.INDEX_TIP] = (0.008 * VRHands.PINCH_NEAR, 0.0, 0.0)
            far = list(points)
            far[VRHands.INDEX_TIP] = (0.008 * VRHands.PINCH_FAR, 0.0, 0.0)
            self.assertAlmostEqual(VRHands.PinchGlow.strength(near, radii), 1.0)
            self.assertAlmostEqual(VRHands.PinchGlow.strength(far, radii), 0.0)
            self.assertAlmostEqual(VRHands.PinchGlow.strength(far, radii, pinching=True), 1.0)
            hands.setPinching(VRHands.RIGHT, True)
            hands.update(rayLength=0.3)
            self.assertTrue(hands.glows[VRHands.RIGHT].actor.GetVisibility())
            hands.setPinching(VRHands.RIGHT, False)
            window.joints = None
            hands.update(rayLength=0.3)
            self.assertFalse(any(actor.GetVisibility() for actor in hands.handActors()))
            self.assertFalse(any(glow.actor.GetVisibility() for glow in hands.glows.values()))
            # a left pinch: the panel off and on
            controls.renderWindow = window
            visible = controls.panelVisible
            controls.onLeftTrigger(True)
            self.assertEqual(controls.panelVisible, not visible)
            self.assertTrue(hands.pinching[VRHands.LEFT])
            controls.onLeftTrigger(False)
            controls.onLeftTrigger(True)
            controls.onLeftTrigger(False)
            self.assertEqual(controls.panelVisible, visible)
            # the panel says how
            controls.redraw(force=True)
            self.assertTrue(controls.handsActive())
            # the option off (the row of the panel): as with the controllers
            controls.item("hands").activate()
            self.assertFalse(VRSetup.handGestures())
            hands.update()
            self.assertFalse(hands.active())
            self.assertTrue(all(model.visible for model in window.models.values()))
            controls.onLeftTrigger(True)
            self.assertEqual(controls.panelVisible, visible)
            controls.onLeftTrigger(False)
            controls.item("hands").activate()
            self.assertTrue(VRSetup.handGestures())
            # the settings card: the same option (the host of the pages: made
            # with the Workbench)
            workbench().enter()
            self.process()
            page = slicer.app.property("SlicerAstroPageHost").showSettings(slicer.util.mainWindow())
            slicer.app.processEvents()
            checkBox = slicer.util.findChild(page, "SettingsVRHandsCheckBox")
            self.assertTrue(checkBox.checked)
            checkBox.checked = False
            self.assertFalse(VRSetup.handGestures())
            checkBox.checked = True
            self.assertTrue(VRSetup.handGestures())
            for name, getter in (("SettingsVRPassthroughCheckBox", VRSetup.passthrough),):
                checkBox = slicer.util.findChild(page, name)
                self.assertEqual(checkBox.checked, getter())
                checkBox.checked = not checkBox.checked
                self.assertEqual(checkBox.checked, getter())
                checkBox.checked = not checkBox.checked
                self.assertEqual(checkBox.checked, getter())
            page.closePage()

            # the gestures, read from the joints (VRGestures): a hand of
            # joints (m), the palm to +z, the fingers up
            from AstroWorkbenchLib import VRControls, VRGestures

            def syntheticHand(hand, closed=(), pinch=False):
                points = np.zeros((VRHands.JOINT_COUNT, 3))
                points[VRHands.PALM] = (0.0, 0.045, 0.0)
                points[2:6] = ((0.025, 0.02, 0.01), (0.045, 0.04, 0.015), (0.06, 0.06, 0.02), (0.07, 0.08, 0.025))
                for finger, x in enumerate((0.03, 0.01, -0.01, -0.03)):
                    joints = VRHands.FINGERS[finger + 1]
                    if finger in closed:
                        bones = ((x, 0.02, 0.0), (x, 0.09, 0.0), (x, 0.11, 0.03), (x, 0.09, 0.045), (x, 0.065, 0.035))
                    else:
                        bones = ((x, 0.02, 0.0), (x, 0.09, 0.0), (x, 0.13, 0.0), (x, 0.155, 0.0), (x, 0.175, 0.0))
                    points[list(joints)] = bones
                if pinch:
                    points[VRGestures.INDEX_TIP] = (0.05, 0.13, 0.04)
                    points[VRGestures.THUMB_TIP] = (0.052, 0.128, 0.042)
                # the left hand: the mirror of the right one
                if hand == VRHands.LEFT:
                    points[:, 0] *= -1.0
                return points
            front, behind = (0.0, 0.05, 0.4), (0.0, 0.05, -0.4)
            gestures = VRGestures.HandGestures(VRGestures.RIGHT)
            self.assertEqual(gestures.update(syntheticHand(VRHands.RIGHT)), set())
            self.assertTrue(gestures.tracked)
            self.assertFalse(gestures.fist or gestures.pinch)
            # a fist is no pinch
            self.assertEqual(gestures.update(syntheticHand(VRHands.RIGHT, closed=range(4))), {"fist"})
            self.assertFalse(gestures.pinch)
            self.assertEqual(gestures.update(syntheticHand(VRHands.RIGHT, closed=range(3))), set())
            self.assertEqual(gestures.update(syntheticHand(VRHands.RIGHT)), {"fist"})
            self.assertEqual(gestures.update(syntheticHand(VRHands.RIGHT, pinch=True)), {"pinch"})
            # at any zoom (the joints are in the world)
            self.assertEqual(gestures.update(syntheticHand(VRHands.RIGHT, pinch=True) * 300.0), set())
            self.assertTrue(gestures.pinch)
            self.assertEqual(gestures.update(None), {"pinch"})
            self.assertFalse(gestures.tracked)
            # with the time: a fist or a pinch counts once held, ends at once
            gestures = VRGestures.HandGestures(VRGestures.RIGHT)
            gestures.update(syntheticHand(VRHands.RIGHT), now=0.0)
            self.assertEqual(gestures.update(syntheticHand(VRHands.RIGHT, closed=range(4)), now=1.0), set())
            self.assertEqual(gestures.update(syntheticHand(VRHands.RIGHT, closed=range(4)),
                                             now=1.0 + VRGestures.HOLD_S["fist"] - 0.05), set())
            self.assertEqual(gestures.update(syntheticHand(VRHands.RIGHT, closed=range(4)),
                                             now=1.0 + VRGestures.HOLD_S["fist"] + 0.01), {"fist"})
            self.assertEqual(gestures.update(syntheticHand(VRHands.RIGHT), now=2.0), {"fist"})
            # a pinch let go before its time: nothing
            self.assertEqual(gestures.update(syntheticHand(VRHands.RIGHT, pinch=True), now=3.0), set())
            self.assertEqual(gestures.update(syntheticHand(VRHands.RIGHT), now=3.1), set())
            self.assertEqual(gestures.update(syntheticHand(VRHands.RIGHT, pinch=True), now=3.2), set())
            self.assertEqual(gestures.update(syntheticHand(VRHands.RIGHT, pinch=True),
                                             now=3.2 + VRGestures.HOLD_S["pinch"] + 0.01), {"pinch"})
            self.assertEqual(gestures.update(syntheticHand(VRHands.RIGHT), now=4.0), {"pinch"})
            # the palm to the eyes: open, and the eyes in front of it
            for hand in (VRHands.LEFT, VRHands.RIGHT):
                gestures = VRGestures.HandGestures(hand)
                self.assertEqual(gestures.update(syntheticHand(hand), front), {"palm"})
                self.assertEqual(gestures.update(syntheticHand(hand), behind), {"palm"})
                self.assertFalse(gestures.palmFacing)
                gestures.update(syntheticHand(hand, closed=range(4)), front)
                self.assertFalse(gestures.palmFacing)

            # the controls: the left palm shows the panel, the right index
            # touches it, a fist grips, the right pinch paints
            hands.tracked = lambda hand: True
            controls.eyes = lambda: front
            controls.navigation.deviceGripIgnored = controls.gesturesOn
            pointing = syntheticHand(VRHands.RIGHT, closed=(1, 2, 3))
            try:
                hands.joints = {VRHands.LEFT: syntheticHand(VRHands.LEFT), VRHands.RIGHT: pointing}
                controls.updateGestures(now=10.0)
                self.assertTrue(controls.gesturesOn(VRHands.LEFT) and controls.gesturesOn(VRHands.RIGHT))
                self.assertFalse(controls.panelShown())
                controls.updateGestures(now=10.0 + VRControls.PALM_SHOW_S + 0.01)
                self.assertTrue(controls.panelShown())
                # the menu button does not hide it (the palm does)
                controls.panelVisible = False
                self.assertTrue(controls.panelShown())
                controls.panelVisible = True
                # the panel says how
                controls.redraw(force=True)
                self.assertTrue(controls.touchActive())
                # a fist grips (the grip of the runtime ignored)
                hands.joints[VRHands.RIGHT] = syntheticHand(VRHands.RIGHT, closed=range(4))
                controls.updateGestures(now=11.0)
                self.assertFalse(controls.navigation.gripped[VRHands.RIGHT])
                controls.updateGestures(now=11.0 + VRGestures.HOLD_S["fist"] + 0.01)
                self.assertTrue(controls.navigation.gripped[VRHands.RIGHT])
                controls.navigation.onGrip(VRHands.RIGHT, vtk.vtkEventDataAction.Release)
                self.assertTrue(controls.navigation.gripped[VRHands.RIGHT])
                hands.joints[VRHands.RIGHT] = syntheticHand(VRHands.RIGHT)
                controls.updateGestures(now=11.5)
                self.assertFalse(controls.navigation.gripped[VRHands.RIGHT])
                # the pinch: amber, once held
                hands.joints[VRHands.RIGHT] = syntheticHand(VRHands.RIGHT, pinch=True)
                controls.updateGestures(now=11.6)
                self.assertFalse(hands.pinching[VRHands.RIGHT])
                controls.updateGestures(now=11.6 + VRGestures.HOLD_S["pinch"] + 0.01)
                self.assertTrue(hands.pinching[VRHands.RIGHT])
                hands.joints[VRHands.RIGHT] = pointing
                controls.updateGestures(now=12.0)
                self.assertFalse(hands.pinching[VRHands.RIGHT])
                # the finger on a tab: pointed in front, pressed once on the
                # panel, again only once back
                rect = controls.tabRects()[1]
                x = (rect.center().x() / VRControls.PANEL_PIXELS[0] - 0.5) * VRControls.PANEL_WIDTH_M
                y = (1.0 - rect.center().y() / VRControls.PANEL_PIXELS[1]) * VRControls.PANEL_HEIGHT_M
                controls.setTab(0)
                self.assertEqual(controls.updatePoke((x, y, 0.05)), (x, y))
                self.assertEqual(controls.tab, 0)
                controls.updatePoke((x, y, 0.004))
                self.assertEqual(controls.tab, 1)
                controls.setTab(0)
                controls.updatePoke((x, y, 0.0))
                self.assertEqual(controls.tab, 0)
                controls.updatePoke((x, y, 0.03))
                controls.updatePoke((x, y, 0.004))
                self.assertEqual(controls.tab, 1)
                # not from behind, not off the panel
                controls.setTab(0)
                self.assertIsNone(controls.updatePoke(None))
                controls.updatePoke((x, y, -0.01))
                controls.updatePoke((x, y, 0.004))
                self.assertEqual(controls.tab, 0)
                self.assertIsNone(controls.updatePoke((VRControls.PANEL_WIDTH_M, y, 0.0)))
                # the palm turned away: the panel hides, not at once, not
                # while the finger is on it
                controls.eyes = lambda: behind
                controls.updatePoke((x, y, 0.03))
                controls.updateGestures(now=20.0)
                controls.updateGestures(now=20.0 + VRControls.PALM_HIDE_S + 0.01)
                self.assertTrue(controls.panelShown())
                controls.updatePoke(None)
                controls.updateGestures(now=21.0)
                self.assertTrue(controls.panelShown())
                controls.updateGestures(now=21.0 + VRControls.PALM_HIDE_S + 0.01)
                self.assertFalse(controls.panelShown())
                # the hands lost: the gestures off, the grips let go
                hands.joints[VRHands.RIGHT] = syntheticHand(VRHands.RIGHT, closed=range(4))
                controls.updateGestures(now=22.0)
                controls.updateGestures(now=22.0 + VRGestures.HOLD_S["fist"] + 0.01)
                self.assertTrue(controls.navigation.gripped[VRHands.RIGHT])
                hands.joints = {VRHands.LEFT: None, VRHands.RIGHT: None}
                controls.updateGestures(now=22.6)
                self.assertFalse(controls.navigation.gripped[VRHands.RIGHT])
                self.assertFalse(controls.gesturesOn(VRHands.LEFT))
                self.assertEqual(controls.panelShown(), controls.panelVisible)
                # both palms to the eyes, held: back to the start, once until
                # they turn away; the panel does not show meanwhile
                resets = []
                session.resetView = lambda: resets.append(1)
                controls.eyes = lambda: front
                controls.palmShown = False
                hands.joints = {VRHands.LEFT: syntheticHand(VRHands.LEFT), VRHands.RIGHT: syntheticHand(VRHands.RIGHT)}
                controls.updateGestures(now=30.0)
                controls.updateGestures(now=30.0 + VRControls.RESET_HOLD_S - 0.05)
                self.assertEqual(resets, [])
                self.assertFalse(controls.panelShown())
                controls.updateGestures(now=30.0 + VRControls.RESET_HOLD_S + 0.01)
                self.assertEqual(resets, [1])
                controls.updateGestures(now=33.0)
                self.assertEqual(resets, [1])
                self.assertFalse(controls.panelShown())
                hands.joints[VRHands.RIGHT] = pointing
                controls.updateGestures(now=34.0)
                hands.joints[VRHands.RIGHT] = syntheticHand(VRHands.RIGHT)
                controls.updateGestures(now=35.0)
                controls.updateGestures(now=35.0 + VRControls.RESET_HOLD_S + 0.01)
                self.assertEqual(resets, [1, 1])
                del session.resetView
            finally:
                del hands.tracked
                del controls.eyes
                controls.navigation.deviceGripIgnored = lambda hand: False
                controls.resetGestures()
                controls.setTab(0)

            hands.remove()
            self.assertTrue(all(model.visible for model in window.models.values()))
            self.assertEqual(hands.rings, {})
        finally:
            controls.renderWindow = None
            hands.remove()
            VRSetup.setHandGestures(saved[0])
            VRSetup.setPassthrough(saved[1])
        self.delayDisplay("Test passed")

    def headsetWindow(self, renderer, scale=100.0):
        """A render window of the headset without a headset: the poses of
        the devices (dict device -> position, world), the scale of the room
        (world units per metre), the eyes."""
        import vtk

        class Window:
            def __init__(self):
                self.renderers = vtk.vtkRendererCollection()
                self.renderers.AddItem(renderer)
                self.scale = scale
                self.positions = {vtk.vtkEventDataDevice.LeftController: [-0.2 * scale, 0.0, 0.0],
                                  vtk.vtkEventDataDevice.RightController: [0.2 * scale, 0.0, 0.0],
                                  vtk.vtkEventDataDevice.HeadMountedDisplay: [0.0, 0.0, 0.5 * scale]}
                self.profiles = {0: "/interaction_profiles/oculus/touch_controller",
                                 1: "/interaction_profiles/oculus/touch_controller"}

            def GetRenderers(self):
                return self.renderers

            def GetInteractor(self):
                return None

            def GetPhysicalViewUp(self):
                return (0.0, 1.0, 0.0)

            def GetInteractionProfileOfHand(self, hand):
                return self.profiles[hand]

            def GetModelForDevice(self, device):
                return None

            def GetDeviceToWorldMatrixForDevice(self, device, matrix):
                """The devices upright, the ray (-z) away from the eyes."""
                position = self.positions.get(device)
                if position is None:
                    return False
                matrix.Identity()
                for axis in range(3):
                    matrix.SetElement(axis, axis, self.scale)
                    matrix.SetElement(axis, 3, position[axis])
                return True

        return Window()

    def test_VirtualRealityMarkups(self):
        """Without a headset: the Measure tab of the panel places lines,
        angles, curves and points at the tip of the right controller (a line
        complete at 2 points, the next pull a new one; + a new curve), Move
        drags the point within reach, the last point and the markup deleted;
        the brush and the markups tools share the trigger; the markup chosen
        in the headset is the active one of Slicer and the one of the Measure
        tab of the Workbench, and the other way round; the sky measurements
        of SlicerAstro on the markups placed in the headset."""
        import numpy as np
        import vtk

        from AstroWorkbenchLib import Measure, VRControls, VRMarkups, VRSession

        volume = self.cube()
        workbench().enter()
        workbench().activate(volume)
        self.process(30)
        bar = [bar for key, bar in workbench().views.bars.items() if key.startswith("3D")][0]
        inspector = workbench().inspector
        session = VRSession.VRSession()
        session.viewNode = bar.viewNode
        controls = session.controls
        markups = controls.markups
        controls.setMeasureControl(bar.selectMeasure)
        controls.setMaskControl(bar.maskEditor)
        bounds = [0.0] * 6
        volume.GetRASBounds(bounds)
        center = np.array([(bounds[2 * i] + bounds[2 * i + 1]) / 2.0 for i in range(3)])
        size = min(bounds[2 * i + 1] - bounds[2 * i] for i in range(3))
        # the room: the data a metre across
        renderer = vtk.vtkRenderer()
        scale = size
        window = self.headsetWindow(renderer, scale)
        markups.install(window)
        right = vtk.vtkEventDataDevice.RightController

        def tipAt(point):
            """The right controller where its tip is at `point` (world)."""
            window.positions[right] = [point[0], point[1], point[2] + VRMarkups.TIP_M * scale]
            np.testing.assert_allclose(markups.tip(), point, atol=1e-9)

        def pull(point):
            tipAt(point)
            controls.toolPress()
            controls.toolRelease()

        def nodes(className):
            return [node for node in slicer.util.getNodesByClass(className) if Measure.listed(node)]

        # the tab: the rows, the switch of the markups (X) moved here
        controls.showTab("measure")
        self.assertEqual([item.key for item in controls.rows()],
                         ["markups", "tool", "type", "markup", "deletePoint", "deleteMarkup"])
        self.assertNotIn("markups", VRControls.TABS[0][3])
        self.assertEqual(controls.item("tool").segmentStates(), (True, False, False))
        self.assertEqual(controls.item("tool").label, "Measure tool")
        # Off: the trigger does nothing to the markups, no tip
        pull(center)
        self.assertEqual(nodes("vtkMRMLMarkupsNode"), [])
        markups.update()
        self.assertFalse(markups.tipActor.GetVisibility())

        # Place, Line: two pulls, one line with its sky measurements; the
        # third pull starts a new line
        controls.item("tool").activate(1)
        self.assertEqual(markups.tool, "place")
        self.assertEqual(controls.item("type").label, "Type: Line")
        markups.update()
        self.assertTrue(markups.tipActor.GetVisibility())
        self.assertAlmostEqual(markups.tipActor.GetUserMatrix().GetElement(0, 0), VRMarkups.TIP_RADIUS_M * scale)
        a, b = center - [size / 4, 0, 0], center + [size / 4, size / 8, 0]
        pull(a)
        lines = nodes("vtkMRMLMarkupsLineNode")
        self.assertEqual(len(lines), 1)
        line = lines[0]
        self.assertIs(markups.current(), line)
        # the line to the next point
        tipAt(b)
        markups.update()
        self.assertTrue(markups.previewActor.GetVisibility())
        np.testing.assert_allclose(markups.previewLine.GetPoint1(), a, atol=1e-6)
        pull(b)
        self.assertEqual(line.GetNumberOfControlPoints(), 2)
        np.testing.assert_allclose(line.GetNthControlPointPositionWorld(1), b, atol=1e-6)
        markups.update()
        self.assertFalse(markups.previewActor.GetVisibility())
        self.process()
        names = [name for name, _ in Measure.measurementTexts(line)]
        self.assertIn("separation", names)
        self.assertTrue(controls.item("markup").label.startswith(f"{line.GetName()} · "))
        for value, expected in zip(controls.item("markup").swatchColor(), line.GetDisplayNode().GetSelectedColor()):
            self.assertAlmostEqual(value, expected, places=4)
        # chosen in the headset: selected in the Measure tab
        self.assertIs(inspector.measureList.selectedNode(), line)
        pull(center)
        self.assertEqual(len(nodes("vtkMRMLMarkupsLineNode")), 2)
        second = markups.current()
        self.assertIsNot(second, line)
        self.assertEqual(second.GetNumberOfControlPoints(), 1)
        # Delete the last point, then the markup: the one before chosen
        controls.item("deletePoint").activate()
        self.assertEqual(second.GetNumberOfControlPoints(), 0)
        controls.item("deleteMarkup").activate()
        self.assertIsNone(second.GetScene())
        self.assertIs(markups.current(), line)

        # Angle: complete at 3 points
        controls.item("type").activate(2)
        self.assertEqual(markups.type, "angle")
        self.assertTrue(controls.item("markup").label.startswith("New angle"))
        self.assertIsNone(controls.item("markup").swatchColor())
        for point in (a, center, b):
            pull(point)
        angles = nodes("vtkMRMLMarkupsAngleNode")
        self.assertEqual(len(angles), 1)
        self.assertEqual(angles[0].GetNumberOfControlPoints(), 3)
        # Curve: points until +, then a new curve
        controls.item("type").activate(3)
        for point in (a, center, b, center + [0, size / 4, 0]):
            pull(point)
        curves = nodes("vtkMRMLMarkupsCurveNode")
        self.assertEqual(len(curves), 1)
        self.assertEqual(curves[0].GetNumberOfControlPoints(), 4)
        controls.item("markup").activate(2)
        self.assertTrue(markups.fresh)
        pull(center)
        self.assertEqual(len(nodes("vtkMRMLMarkupsCurveNode")), 2)
        # Point: one list, several points
        controls.item("type").activate(0)
        pull(a)
        pull(b)
        points = nodes("vtkMRMLMarkupsFiducialNode")
        self.assertEqual(len(points), 1)
        self.assertEqual(points[0].GetNumberOfControlPoints(), 2)

        # ‹ ›: the markups one by one, the type follows the one chosen
        markups.choose(line)
        controls.item("markup").activate(1)
        self.assertIs(markups.current(), angles[0])
        self.assertEqual(markups.type, "angle")
        controls.item("markup").activate(0)
        self.assertIs(markups.current(), line)
        self.assertEqual(markups.type, "line")
        self.assertIs(inspector.measureList.selectedNode(), line)
        # chosen on the desktop (the Measure tab): the one of the headset
        inspector.measureList.select(angles[0])
        self.assertIs(markups.current(), angles[0])

        # Move: the point within reach lights up, held it follows the tip
        controls.item("tool").activate(2)
        self.assertEqual(markups.tool, "edit")
        self.assertTrue(markups.fresh)
        # (a point of the line alone: the others are at a, center, b)
        start = a + [0, 0, size / 8]
        line.SetNthControlPointPositionWorld(0, *start)
        tipAt(start + [VRMarkups.REACH_M * scale * 3, 0, 0])
        markups.update()
        self.assertIsNone(markups.hovered)
        self.assertFalse(markups.ringActor.GetVisibility())
        near = start + [VRMarkups.REACH_M * scale * 0.5, 0, 0]
        tipAt(near)
        markups.update()
        self.assertEqual(markups.hovered, (line.GetID(), 0))
        self.assertTrue(markups.ringActor.GetVisibility())
        controls.toolPress()
        self.assertIs(markups.current(), line)
        moved = near + [0, size / 10, 0]
        tipAt(moved)
        markups.update()
        np.testing.assert_allclose(line.GetNthControlPointPositionWorld(0), start + [0, size / 10, 0], atol=1e-6)
        controls.toolRelease()
        tipAt(moved + [0, size / 10, 0])
        markups.update()
        np.testing.assert_allclose(line.GetNthControlPointPositionWorld(0), start + [0, size / 10, 0], atol=1e-6)
        # a hidden markup is out of reach
        line.GetDisplayNode().SetVisibility(False)
        tipAt(start + [0, size / 10, 0])
        markups.update()
        self.assertNotEqual(markups.hovered, (line.GetID(), 0))
        line.GetDisplayNode().SetVisibility(True)

        # the brush and the markups tools share the trigger: one at a time;
        # the rays off the panel hidden while one is on
        controls.setBrushMode("paint")
        self.assertEqual(markups.tool, "off")
        self.assertEqual(controls.item("tool").segmentStates(), (True, False, False))
        controls.item("tool").activate(1)
        self.assertEqual(controls.brush.mode, "off")
        # + with the tool off turns Place on
        controls.item("tool").activate(0)
        controls.item("markup").activate(2)
        self.assertEqual(markups.tool, "place")
        self.assertTrue(markups.fresh)
        # the markups shown when a tool is turned on (X)
        controls.item("markups").activate()
        self.assertFalse(line.GetDisplayNode().GetVisibility())
        controls.item("tool").activate(2)
        self.assertTrue(line.GetDisplayNode().GetVisibility())

        controls.redraw(force=True)
        controls.paint().save(os.path.join(slicer.app.temporaryPath, "AstroVRPanelMeasure.png"))
        markups.remove()
        self.assertEqual(renderer.GetActors().GetNumberOfItems(), 0)
        # the workbench left: the desktop selection is gone, no error
        workbench().exit()
        self.process()
        markups.choose(line)
        self.assertIs(markups.current(), line)
        self.delayDisplay("Test passed")

    def test_VirtualRealityHints(self):
        """Without a headset: the hint cards beside the hands (what the
        buttons or the gestures do, the right trigger as the tool on), on by
        default, off from the panel and the settings; placed outside of each
        hand, facing the eyes."""
        import vtk

        from AstroWorkbenchLib import VRControls, VRHands, VRHints, VRSession, VRSetup

        saved = VRSetup.hints()
        settings = qt.QSettings()
        settings.remove(VRSetup.SETTINGS_HINTS)
        try:
            # on by default: the first sessions teach the controls
            self.assertTrue(VRSetup.hints())
            # the rows: every control of each hand, for the controllers, the
            # bare hands with their joints and without
            title, rows = VRHints.hintRows(VRHands.LEFT, "controller", "")
            self.assertEqual(title, "Left controller")
            self.assertEqual([key for key, _ in rows], ["Menu", "X", "Y", "Stick ↔", "Grip"])
            title, rows = VRHints.hintRows(VRHands.RIGHT, "controller", "Place a point")
            self.assertEqual(rows[0], ("Trigger", "Place a point"))
            self.assertIn("A", [key for key, _ in rows])
            self.assertIn("Both grips", [key for key, _ in rows])
            title, rows = VRHints.hintRows(VRHands.LEFT, "joints", "")
            self.assertEqual([key for key, _ in rows], ["Palm", "Both palms", "Fist"])
            title, rows = VRHints.hintRows(VRHands.RIGHT, "joints", "Paint the mask")
            self.assertIn(("Pinch", "Paint the mask"), rows)
            self.assertIn("Pinch", [key for key, _ in VRHints.hintRows(VRHands.LEFT, "hand", "")[1]])

            session = VRSession.VRSession()
            session.viewNode = layoutThreeDWidget().mrmlViewNode()
            controls = session.controls
            hints = controls.hints
            renderer = vtk.vtkRenderer()
            scale = 100.0
            window = self.headsetWindow(renderer, scale)
            hints.install(window)
            controls.hands.renderWindow = window
            try:
                hints.update()
                left, right = hints.cards[VRHands.LEFT], hints.cards[VRHands.RIGHT]
                self.assertTrue(left.actor.GetVisibility() and right.actor.GetVisibility())
                self.assertEqual(left.content[0], "Left controller")
                # outside of each hand (the eyes in front), its top just above
                # the hand, facing the eyes
                leftX = left.actor.GetUserMatrix().GetElement(0, 3)
                rightX = right.actor.GetUserMatrix().GetElement(0, 3)
                self.assertLess(leftX, -0.2 * scale - VRHints.GAP_M * scale)
                self.assertGreater(rightX, 0.2 * scale + VRHints.GAP_M * scale)
                top = left.actor.GetUserMatrix().GetElement(1, 3) + left.heightM / 2 * scale
                self.assertAlmostEqual(top, VRHints.TOP_M * scale, places=6)
                self.assertGreater(left.actor.GetUserMatrix().GetElement(2, 2), 0.5 * scale)
                # the image: as many rows as the card says, drawn finer
                width, height = VRHints.cardPixels(right.content[1])
                self.assertEqual(right.image.GetDimensions()[:2],
                                 (width * VRControls.PANEL_SCALE, height * VRControls.PANEL_SCALE))
                # the right trigger says what it does now
                self.assertEqual(dict(right.content[1])["Trigger"], "Press the panel")
                controls.setBrushMode("erase")
                hints.update()
                self.assertEqual(dict(right.content[1])["Trigger"], "Erase the mask")
                controls.setMarkupsTool("edit")
                hints.update()
                self.assertEqual(dict(right.content[1])["Trigger"], "Drag a point")
                controls.setMarkupsTool("off")
                # bare hands with their joints: the gestures
                controls.gesturesOn = lambda hand: True
                hints.update()
                self.assertEqual(left.content[0], "Left hand")
                self.assertEqual([key for key, _ in left.content[1]], ["Palm", "Both palms", "Fist"])
                del controls.gesturesOn
                # a hand not tracked: no card
                del window.positions[vtk.vtkEventDataDevice.LeftController]
                hints.update()
                self.assertFalse(left.actor.GetVisibility())
                self.assertTrue(right.actor.GetVisibility())
                VRHints.paintCard(*right.content).save(os.path.join(slicer.app.temporaryPath, "AstroVRHints.png"))
                # off on the panel (Session tab): hidden
                controls.showTab("session")
                self.assertIn("hints", [item.key for item in controls.rows()])
                controls.item("hints").activate()
                self.assertFalse(VRSetup.hints())
                hints.update()
                self.assertFalse(right.actor.GetVisibility())
                controls.item("hints").activate()
                self.assertTrue(VRSetup.hints())
            finally:
                controls.hands.renderWindow = None
                hints.remove()
            self.assertEqual(renderer.GetActors().GetNumberOfItems(), 0)

            # the settings: the same switch
            page = slicer.app.property("SlicerAstroPageHost").showSettings(slicer.util.mainWindow())
            self.process()
            try:
                checkBox = slicer.util.findChild(page, "SettingsVRHintsCheckBox")
                self.assertTrue(checkBox.checked)
                checkBox.checked = False
                self.assertFalse(VRSetup.hints())
                checkBox.checked = True
                self.assertTrue(VRSetup.hints())
            finally:
                page.closePage()
        finally:
            VRSetup.setHints(saved)
        self.delayDisplay("Test passed")

    def test_VirtualRealityMusic(self):
        """Without a headset: the music of AstroVR (Holst's Venus, an Ogg
        file of the module), on by default, off from the panel and the
        settings; played in a loop, faded in and out with Qt Multimedia when
        the application has it."""
        import time

        from AstroWorkbenchLib import VRMusic, VRSession, VRSetup

        def wait(ms, until=None):
            end = time.monotonic() + ms / 1000
            while time.monotonic() < end and not (until and until()):
                slicer.app.processEvents()
                time.sleep(0.02)

        saved = VRSetup.music()
        settings = qt.QSettings()
        settings.remove(VRSetup.SETTINGS_MUSIC)
        volume = VRMusic.VOLUME
        try:
            self.assertTrue(VRSetup.music())
            # the recording of the module, credited in About
            with open(VRMusic.MUSIC_FILE, "rb") as f:
                self.assertEqual(f.read(4), b"OggS")
            self.assertIn("Holst", VRMusic.CREDIT)
            self.assertIn("CC BY 4.0", VRMusic.CREDIT)

            session = VRSession.VRSession()
            music = session.music
            controls = session.controls
            # in the Session tab of the panel
            controls.showTab("session")
            self.assertIn("music", [item.key for item in controls.rows()])
            item = controls.item("music")
            self.assertEqual(item.label, "Music")
            self.assertEqual(item.detail, "Venus, the Bringer of Peace" if VRMusic.available() else "Not in this build")
            self.assertTrue(item.get())
            item.activate()
            self.assertFalse(VRSetup.music())
            self.assertFalse(item.get())
            item.activate()
            self.assertTrue(VRSetup.music())

            # not in the headset: no music
            music.sync(session.isRunning())
            self.assertFalse(music.playing())
            if VRMusic.available():
                # (silent: the fades are checked on the volume asked)
                VRMusic.VOLUME = 0.001
                music.sync(True)
                self.assertTrue(music.playing())
                self.assertEqual(music.player.loops, qt.QMediaPlayer.Infinite)
                # (generous waits: the tests run in parallel on a busy machine)
                wait(15000, lambda: music.player.playbackState == qt.QMediaPlayer.PlayingState)
                self.assertEqual(music.player.error, qt.QMediaPlayer.NoError, music.player.errorString)
                self.assertEqual(music.player.playbackState, qt.QMediaPlayer.PlayingState)
                wait(5000, lambda: music.output.volume > 0.0 and music.player.duration > 0)
                self.assertGreater(music.output.volume, 0.0)
                self.assertGreater(music.player.duration, 390000)
                # the setting off: fades out and pauses
                VRSetup.setMusic(False)
                music.sync(True)
                self.assertFalse(music.playing())
                wait(VRMusic.FADE_OUT_MS + 10000, lambda: music.output.volume == 0.0
                     and music.player.playbackState == qt.QMediaPlayer.PausedState)
                self.assertEqual(music.output.volume, 0.0)
                self.assertEqual(music.player.playbackState, qt.QMediaPlayer.PausedState)
                VRSetup.setMusic(True)
                music.sync(True)
                self.assertTrue(music.playing())
                wait(15000, lambda: music.player.playbackState == qt.QMediaPlayer.PlayingState)
                self.assertEqual(music.player.playbackState, qt.QMediaPlayer.PlayingState)
                music.release()
                self.assertIsNone(music.player)
            else:
                music.sync(True)
                self.assertFalse(music.playing())

            # the settings: the same switch
            page = slicer.app.property("SlicerAstroPageHost").showSettings(slicer.util.mainWindow())
            self.process()
            try:
                checkBox = slicer.util.findChild(page, "SettingsVRMusicCheckBox")
                self.assertTrue(checkBox.checked)
                checkBox.checked = False
                self.assertFalse(VRSetup.music())
                checkBox.checked = True
                self.assertTrue(VRSetup.music())
            finally:
                page.closePage()
        finally:
            VRMusic.VOLUME = volume
            VRSetup.setMusic(saved)
        self.delayDisplay("Test passed")

    def test_VirtualRealityNavigation(self):
        """Moving the data in the headset (VRNavigation, without a headset: a
        render window that only knows the room): the point held stays in the
        hand, both hands zoom and turn, the right stick turns about the orb
        and zooms, the sky stays level, the two-hand gesture of VTK stops."""
        import numpy as np
        import vtk

        from AstroWorkbenchLib import VRNavigation

        class Room:
            """The physical/world tie of a VR render window and the hands."""

            def __init__(self):
                self.window = vtk.vtkRenderWindow()
                self.window.SetPhysicalScale(250.0)
                self.window.SetPhysicalTranslation(10.0, -20.0, 30.0)
                self.renderer = vtk.vtkRenderer()
                self.window.AddRenderer(self.renderer)
                self.interactor = vtk.vtkRenderWindowInteractor()
                self.hands = {}

            def __getattr__(self, name):
                return getattr(self.window, name)

            def GetInteractor(self):
                return self.interactor

            def GetDeviceToPhysicalMatrixForDevice(self, device):
                pose = self.hands.get(device)
                return VRNavigation.toMatrix(pose) if pose is not None else None

        class Scene:
            def __init__(self):
                self.ups = []

            def center(self):
                return [5.0, 6.0, 7.0]

            def setUp(self, up, direction=None):
                self.ups.append(list(up))

        def pose(position, rotation=np.eye(3)):
            p = np.eye(4)
            p[:3, :3] = rotation
            p[:3, 3] = position
            return p

        def worldOf(room, physicalPoint):
            return (VRNavigation.toArray(matrix(room)) @ np.append(physicalPoint, 1.0))[:3]

        def matrix(room):
            m = vtk.vtkMatrix4x4()
            room.window.GetPhysicalToWorldMatrix(m)
            return m

        left, right = VRNavigation.DEVICES
        room = Room()
        scene = Scene()
        navigation = VRNavigation.VRNavigation(scene)
        navigation.renderWindow = room
        navigation.interactor = room.interactor
        navigation.startScale = room.GetPhysicalScale()

        # one hand: the world point in the hand follows it, turned with it
        room.hands[right] = pose([0.2, 1.0, -0.4])
        held = worldOf(room, [0.25, 1.05, -0.45])
        navigation.onGrip(VRNavigation.RIGHT, vtk.vtkEventDataAction.Press)
        turn = VRNavigation.aboutVertical(40.0) @ VRNavigation.rotationBetween(np.array([0, 1.0, 0]),
                                                                              np.array([0.3, 1.0, 0]))
        room.hands[right] = pose([0.5, 1.2, -0.1], turn)
        navigation.onFrame()
        handNow = room.hands[right]
        inHand = (handNow @ np.linalg.inv(pose([0.2, 1.0, -0.4])) @ np.array([0.25, 1.05, -0.45, 1.0]))[:3]
        np.testing.assert_allclose(worldOf(room, inHand), held, atol=1e-6)
        self.assertAlmostEqual(room.GetPhysicalScale(), 250.0, places=6)
        # the sky: level with the room
        np.testing.assert_allclose(scene.ups[-1], room.GetPhysicalViewUp(), atol=1e-9)

        # both hands: apart twice as far, the data twice as large
        room.hands[left] = pose([-0.2, 1.0, -0.4])
        room.hands[right] = pose([0.2, 1.0, -0.4])
        navigation.onGrip(VRNavigation.LEFT, vtk.vtkEventDataAction.Press)
        middle = worldOf(room, [0.0, 1.0, -0.4])
        room.hands[left] = pose([-0.4, 1.1, -0.4])
        room.hands[right] = pose([0.4, 1.1, -0.4])
        navigation.onFrame()
        self.assertAlmostEqual(room.GetPhysicalScale(), 125.0, places=6)
        # the point between the hands moved with them
        np.testing.assert_allclose(worldOf(room, [0.0, 1.1, -0.4]), middle, atol=1e-6)
        navigation.onGrip(VRNavigation.LEFT, vtk.vtkEventDataAction.Release)
        navigation.onGrip(VRNavigation.RIGHT, vtk.vtkEventDataAction.Release)
        self.assertFalse(navigation.grabbing())

        # the right stick: about the centre of the orb, which stays put
        center = np.array(scene.center())
        centerInRoom = (np.linalg.inv(VRNavigation.toArray(matrix(room))) @ np.append(center, 1.0))[:3]
        scale = room.GetPhysicalScale()
        navigation.stick = (1.0, 1.0)
        motion = navigation.stickMotion(0.5)
        navigation.setPhysicalToWorld(VRNavigation.toArray(matrix(room)) @ np.linalg.inv(motion))
        np.testing.assert_allclose(worldOf(room, centerInRoom), center, atol=1e-6)
        self.assertAlmostEqual(room.GetPhysicalScale(), scale / VRNavigation.ZOOM_FACTOR_PER_S ** 0.5, places=6)
        # in the dead zone: still
        navigation.stick = (0.05, -0.1)
        self.assertIsNone(navigation.stickMotion(0.5))
        # beyond the zoom range: refused
        self.assertFalse(navigation.setPhysicalToWorld(
            VRNavigation.toArray(matrix(room)) @ np.diag([1e-6, 1e-6, 1e-6, 1.0])))

        # the two-hand gesture of VTK: stopped before the interactor style
        pinches = []
        room.interactor.AddObserver(vtk.vtkCommand.PinchEvent, lambda caller, event: pinches.append(event))
        navigation.swallow(vtk.vtkCommand.PinchEvent)
        room.interactor.InvokeEvent(vtk.vtkCommand.PinchEvent)
        self.assertEqual(pinches, [])
        navigation.remove()
        room.interactor.InvokeEvent(vtk.vtkCommand.PinchEvent)
        self.assertEqual(len(pinches), 1)
        self.delayDisplay("Test passed")

    def test_VirtualRealityControls(self):
        """The headset button in the 3D view bars of the Workbench and the
        card of the settings (backend, test of the setup: a missing runtime
        is explained in the card, no dialog); the start: its steps in a
        dialog with a progress bar, which shows the failure (a warning badge
        on the headset button too)."""
        import qt

        from AstroWorkbenchLib import Views, VRSession, VRSetup

        workbench().enter()
        self.process()
        bars = [bar for key, bar in workbench().views.bars.items() if key.startswith("3D")]
        self.assertGreater(len(bars), 0)
        for bar in bars:
            # shown everywhere: where virtual reality is missing (macOS) a
            # click tells it
            self.assertFalse(bar.vrButton.isHidden())
            self.assertFalse(bar.vrButton.checked)
        # the magnification: the orb 1.2 m across
        session = VRSession.session()
        bounds = [0.0, 100.0, 0.0, 100.0, 0.0, 100.0]
        diameter = (3 * 100.0 ** 2) ** 0.5 * 1.05
        self.assertAlmostEqual(session.magnification(bounds), 1200.0 / diameter, places=6)

        page = slicer.app.property("SlicerAstroPageHost").showSettings(slicer.util.mainWindow())
        self.process()
        backendButton = slicer.util.findChild(page, "SettingsVRBackendButton")
        testButton = slicer.util.findChild(page, "SettingsVRTestButton")
        message = slicer.util.findChild(page, "SettingsVRMessage")
        backend = VRSetup.backend()
        try:
            backendButton.setCurrentIndex(1)
            self.assertEqual(VRSetup.backend(), "SteamVR")
            backendButton.setCurrentIndex(0)
            self.assertEqual(VRSetup.backend(), "OpenXR")
            # a runtime that cannot be there: the result in the card
            saved = os.environ.get("XR_RUNTIME_JSON")
            os.environ["XR_RUNTIME_JSON"] = "/nonexistent/active_runtime.json"
            home = os.environ.get("XDG_CONFIG_HOME")
            dirs = os.environ.get("XDG_CONFIG_DIRS")
            os.environ["XDG_CONFIG_HOME"] = "/nonexistent"
            os.environ["XDG_CONFIG_DIRS"] = "/nonexistent"
            try:
                if not os.path.exists("/etc/openxr/1/active_runtime.json"):
                    testButton.click()
                    self.process()
                    self.assertTrue(testButton.enabled)
                    self.assertEqual(message.kind, "warning")
                    self.assertNotEqual(message.text, "")
                    # the headset button of a 3D view: the failure on its icon
                    # (a warning badge), in its tooltip, and in a message box
                    # with everything in its details
                    bar = bars[0]
                    if VRSetup.moduleAvailable():
                        bar.vrButton.click()
                        self.process()
                        self.assertFalse(bar.vrButton.checked)
                        failure = bar.virtualRealityFailed()
                        self.assertIsNotNone(failure)
                        self.assertEqual(failure["stage"], "runtime")
                        self.assertIn("Click to try again", bar.vrButton.toolTip)
                        box = bar.vrErrorBox
                        self.assertTrue(box.visible)
                        self.assertEqual(box.objectName, "VirtualRealityErrorBox")
                        self.assertEqual(box.text, "No virtual reality runtime is running.")
                        self.assertIn("What to do:", box.detailedText)
                        self.assertIn("Backend: OpenXR", box.detailedText)
                        self.assertIn("Error of SlicerVirtualReality:", box.detailedText)
                        # the failure in a box of its own (the one of the
                        # start closed): no progress bar, the OK button, the
                        # whole text shown
                        self.assertIsNone(box.findChild(qt.QWidget, "VirtualRealityProgress"))
                        self.assertTrue(box.button(qt.QMessageBox.Ok).visible)
                        self.assertEqual(box.windowModality, qt.Qt.NonModal)
                        informative = box.findChild(qt.QLabel, "qt_msgbox_informativelabel")
                        self.assertGreaterEqual(informative.height, informative.heightForWidth(informative.width))
                        # the badge is drawn on the icon
                        badged = qt.QIcon(bar.vrButton.icon).pixmap(15, 15).toImage()
                        plain = Views.viewIcon("headset").pixmap(15, 15).toImage()
                        self.assertNotEqual(badged, plain)
                        box.close()
                        self.process()
                        # while it starts: the progress bar and Cancel, modal
                        box = bar.virtualRealityBox()
                        self.assertTrue(box.visible)
                        self.assertEqual(box.text, "Starting virtual reality")
                        self.assertTrue(bar.vrProgressBar.visible)
                        self.assertEqual(bar.vrProgressLabel.text, "Checking the virtual reality runtime…")
                        self.assertEqual(bar.vrProgressBar.maximum, VRSession.START_STEPS)
                        self.assertIsNone(box.button(qt.QMessageBox.Ok))
                        self.assertTrue(box.button(qt.QMessageBox.Cancel).visible)
                        self.assertEqual(box.windowModality, qt.Qt.ApplicationModal)
                        box.close()
                        self.process()
                        # the steps reported (here: the checks, then the failure)
                        steps = []
                        self.assertFalse(session.start(bar.viewNode, None, lambda step, text: steps.append(step)))
                        self.assertEqual(steps, [0])
                        # cancelled (progress returns False): no failure, and
                        # before the connection nothing is connected
                        self.assertFalse(session.start(bar.viewNode, None, lambda step, text: False))
                        self.assertIsNone(session.lastError)
                        self.assertIn("cancelled", session.lastMessage)
                        # the probe of the runtime (a process of its own): here
                        # the runtime of the test is missing (an error at once),
                        # killed when it takes too long, cancelled
                        probe = VRSetup.probeOpenXR()
                        self.assertIn(probe["stage"], ("error", "skipped"))
                        if probe["stage"] != "skipped":
                            self.assertFalse(probe["ok"])
                            self.assertEqual(VRSetup.probeOpenXR(seconds=0)["stage"], "no-answer")
                            self.assertEqual(VRSetup.probeOpenXR(waiting=lambda: False)["stage"], "cancelled")
                        savedCheck, savedProbe = VRSetup.check, VRSetup.probeOpenXR
                        VRSetup.check = lambda: {"ok": True, "backend": VRSetup.backend(), "runtime": "Test"}
                        try:
                            # a runtime that does not answer: a failure, no
                            # connection tried
                            VRSetup.probeOpenXR = lambda **kwargs: {"ok": False, "stage": "no-answer",
                                                                    "message": "No answer."}
                            self.assertFalse(session.start(bar.viewNode, None, lambda step, text: True))
                            self.assertEqual(session.lastError["stage"], "connection")
                            self.assertIn("No answer.", session.lastError["details"])
                            self.assertFalse(session.logic().GetVirtualRealityConnected())
                            # cancelled while it is asked
                            VRSetup.probeOpenXR = lambda **kwargs: {"ok": False, "stage": "cancelled",
                                                                    "message": "Cancelled."}
                            self.assertFalse(session.start(bar.viewNode, None, lambda step, text: True))
                            self.assertIsNone(session.lastError)
                            self.assertIn("cancelled", session.lastMessage)
                            VRSetup.probeOpenXR = lambda **kwargs: {"ok": True, "stage": "answered", "message": ""}
                            steps = []
                            self.assertFalse(session.start(bar.viewNode, None,
                                                           lambda step, text: steps.append(step) or step < 1))
                            self.assertEqual(steps, [0, 1])
                            self.assertIsNone(session.lastError)
                            self.assertFalse(session.logic().GetVirtualRealityConnected())
                            self.assertFalse(session.isRunning())
                        finally:
                            VRSetup.check, VRSetup.probeOpenXR = savedCheck, savedProbe
                        session.lastError = failure
                        session.notify()
                        # the other 3D views keep their icon
                        for other in bars[1:]:
                            self.assertIsNone(other.virtualRealityFailed())
                        # a start that works clears it
                        session.lastError = None
                        session.notify()
                        self.assertIsNone(bar.virtualRealityFailed())
                        self.assertNotIn("Click to try again", bar.vrButton.toolTip)
                    # on macOS (no SlicerVirtualReality): the button warns
                    savedAvailable, savedSystem = VRSetup.moduleAvailable, VRSetup.system
                    VRSetup.moduleAvailable = lambda: False
                    VRSetup.system = lambda: "macos"
                    try:
                        bar.vrButton.click()
                        self.process()
                        self.assertFalse(bar.vrButton.checked)
                        failure = bar.virtualRealityFailed()
                        self.assertIsNotNone(failure)
                        self.assertEqual(failure["stage"], "module")
                        box = bar.vrErrorBox
                        self.assertTrue(box.visible)
                        self.assertEqual(box.text, "Virtual reality is not available on this computer.")
                        self.assertIn("Linux or Windows", box.informativeText)
                        self.assertIn("not available on macOS", box.detailedText)
                        badged = qt.QIcon(bar.vrButton.icon).pixmap(15, 15).toImage()
                        self.assertNotEqual(badged, Views.viewIcon("headset").pixmap(15, 15).toImage())
                        box.close()
                        self.process()
                    finally:
                        VRSetup.moduleAvailable, VRSetup.system = savedAvailable, savedSystem
                        session.lastError = None
                        session.notify()
            finally:
                for key, value in (("XR_RUNTIME_JSON", saved), ("XDG_CONFIG_HOME", home),
                                   ("XDG_CONFIG_DIRS", dirs)):
                    if value is None:
                        os.environ.pop(key, None)
                    else:
                        os.environ[key] = value
        finally:
            VRSetup.setBackend(backend)
            page.closePage()
        self.delayDisplay("Test passed")
