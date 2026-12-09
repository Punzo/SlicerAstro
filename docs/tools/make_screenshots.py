"""Screenshots of the documentation, taken in the SlicerAstro application.

Run it in SlicerAstroApp (or 3D Slicer with SlicerAstro), e.g. on a virtual
display with its own settings (the recent files and settings of the user are
not touched):

    XDG_CONFIG_HOME=/tmp/astro-shots/config QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=2 \\
    ASTRO_SHOTS=/tmp/astro-shots/raw ASTRO_SHOTS_CACHE=~/.cache/slicer.org/Slicer/SlicerIO \\
    xvfb-run -a -s "-screen 0 3400x2200x24" SlicerAstro --no-splash --python-script make_screenshots.py

ASTRO_SHOTS_ONLY=name,name takes only some of them. The PNG files (twice the
logical size with QT_SCALE_FACTOR=2) are turned into the WebP images of
docs/images by convert_screenshots.py. The 3D views render at the maximum
quality.
"""

import json
import os
import time
import traceback

import qt
import vtk

import slicer

OUT = os.environ.get("ASTRO_SHOTS", os.path.join(slicer.app.temporaryPath, "AstroShots"))
CACHE = os.environ.get("ASTRO_SHOTS_CACHE")
ONLY = [name for name in os.environ.get("ASTRO_SHOTS_ONLY", "").split(",") if name]
WINDOW = (1600, 1000)
MAXIMUM_QUALITY = 2
GEOMETRY = {}


def wait(seconds=0.5):
    end = time.time() + seconds
    while time.time() < end:
        slicer.app.processEvents()
        time.sleep(0.01)


def waitJobs():
    slicer.qSlicerAstroBackgroundRunner().waitForJobs()
    wait(0.5)


def workbench():
    import AstroWorkbench
    return AstroWorkbench.workbench()


def mainWindow():
    return slicer.util.mainWindow()


def find(name, parent=None):
    return slicer.util.findChild(parent or mainWindow(), name)


def sample(name):
    import AstroSampleData
    return AstroSampleData.AstroSampleDataLogic().downloadSample(name)


def maximumQuality():
    """The 3D views and every rendered volume at the maximum quality."""
    logic = slicer.modules.astrovolume.logic()
    for viewNode in slicer.util.getNodesByClass("vtkMRMLViewNode"):
        viewNode.SetVolumeRenderingQuality(MAXIMUM_QUALITY)
    for volume in slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode"):
        if logic.GetVolumeRenderingDisplayNode(volume, False) is not None:
            logic.SetVolumeRenderingQuality(volume, MAXIMUM_QUALITY)


def render(seconds=1.5):
    """The views rendered (the quality set at loading: setting it resets the
    camera of the 3D views)."""
    wait(seconds)
    layoutManager = slicer.app.layoutManager()
    if threeDWidget() is not None:
        threeDWidget().threeDView().forceRender()
    wait(0.3)


def threeDWidget():
    """The 3D view of the layout (the layout manager also holds the hidden
    view of the headset of SlicerVirtualReality: index 0 may be that one)."""
    layoutManager = slicer.app.layoutManager()
    for index in range(layoutManager.threeDViewCount):
        widget = layoutManager.threeDWidget(index)
        if not widget.mrmlViewNode().IsA("vtkMRMLVirtualRealityViewNode") and widget.isVisible():
            return widget
    return None


def threeDKey():
    """The key of the 3D view of the layout in the Workbench (3D0 may be
    the hidden view of the headset)."""
    layoutManager = slicer.app.layoutManager()
    for index in range(layoutManager.threeDViewCount):
        if layoutManager.threeDWidget(index) is threeDWidget():
            return f"3D{index}"
    return "3D0"


def threeDView(index=0):
    return threeDWidget().threeDView()


def zoom3D(factor=1.4, azimuth=0.0, elevation=0.0, index=0):
    view = threeDView(index)
    view.resetFocalPoint()
    camera = view.cameraNode().GetCamera()
    view.resetCamera()
    camera.Azimuth(azimuth)
    camera.Elevation(elevation)
    camera.OrthogonalizeViewUp()
    camera.Dolly(factor)
    view.cameraNode().ResetClippingRange()
    view.cameraNode().Modified()


def hideRendering(wb):
    """Only the volume rendering hidden (the eye of the 3D view bar): the
    masks stay in the 3D view."""
    bar = wb.views.bars.get("3D0")
    if bar is not None and bar.visibilityButton.checked:
        bar.visibilityButton.click()
    wait(0.5)


def arrange(wb, channel=44):
    """The channel maps on a channel with emission (44: the two galaxies and
    the tail of WEIN069) and every slice view fitted to its data."""
    wb.scrubberBar.scrubber.currentIndex = channel
    wait(0.5)
    layoutManager = slicer.app.layoutManager()
    for name in layoutManager.sliceViewNames():
        wb.fitSliceView(layoutManager.sliceWidget(name).mrmlSliceNode())
    wait(0.5)


def save(name, widget=None):
    widget = widget or mainWindow()
    path = os.path.join(OUT, name + ".png")
    widget.grab().save(path)
    print(f"ASTRO-SHOT {name} {path}")
    return path


def rect(widget):
    """The rectangle of a widget in the main window (logical pixels)."""
    origin = widget.mapTo(mainWindow(), qt.QPoint(0, 0))
    return [origin.x(), origin.y(), widget.width, widget.height]


def fresh(theme="dark"):
    """An empty scene in the Workbench, the window at its size."""
    wb = workbench()
    wb.exit()
    slicer.mrmlScene.Clear(0)
    defaultView = slicer.mrmlScene.GetDefaultNodeByClass("vtkMRMLViewNode")
    if defaultView is None:
        defaultView = slicer.vtkMRMLViewNode()
        slicer.mrmlScene.AddDefaultNode(defaultView)
    defaultView.SetVolumeRenderingQuality(MAXIMUM_QUALITY)
    themeObject = slicer.app.property("SlicerAstroTheme")
    if (theme == "dark") != themeObject.dark:
        themeObject.switchMode(theme)
    wb.enter()
    mainWindow().showNormal()
    mainWindow().resize(*WINDOW)
    wait(1.0)
    return wb


def openDataset(wb, *names):
    nodes = [sample(name) for name in names]
    wb.refresh()
    wait(1.0)
    if nodes and nodes[0] is not None:
        wb.activate(nodes[0])
    wait(1.0)
    # the maximum quality before the cameras are set (it resets them)
    maximumQuality()
    wait(2.5)
    return nodes


#
# the shots
#

def shot_home():
    """The home page: open data, scenes, sky search, recent files, sample data."""
    wb = fresh()
    wb.setHomeVisible(True)
    wait(2.0)
    save("workbench_home")


def shot_overview():
    """WEIN069 with its SoFiA mask in the four views; the parts of the
    Workbench recorded for the annotated picture."""
    wb = fresh()
    cube, _ = openDataset(wb, "WEIN069", "WEIN069_MASK")
    wb.setViewLayout(2)
    wait(1.0)
    arrange(wb)
    zoom3D(1.8, azimuth=20, elevation=15)
    render(3.0)
    save("workbench_overview")
    GEOMETRY["overview"] = {
        "header": rect(wb.header),
        "rail": rect(wb.rail),
        "datasets": rect(wb.drawer),
        "views": rect(slicer.app.layoutManager().viewport()),
        "scrubber": rect(wb.scrubberBar),
        "inspector": rect(wb.inspector),
        "status": rect(wb.statusBar),
    }
    save("workbench_inspector_display", wb.inspector)
    save("workbench_header", wb.header)
    save("workbench_scrubber", wb.scrubberBar)


def shot_hero():
    """WEIN069 in 3D (one view) at the maximum quality: the volume rendering,
    then the SoFiA mask."""
    wb = fresh()
    cube, _ = openDataset(wb, "WEIN069", "WEIN069_MASK")
    layoutManager = slicer.app.layoutManager()
    layoutManager.setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutOneUp3DView)
    wait(1.0)
    threeDView().mrmlViewNode().SetAxisLabelsVisible(False)
    for markups in slicer.util.getNodesByClass("vtkMRMLMarkupsNode"):
        markups.GetDisplayNode().SetVisibility(False)
    mask = slicer.modules.astrovolume.logic().GetMaskSegmentationForVolume(cube, False)
    if mask is not None:
        mask.GetDisplayNode().SetVisibility(False)
    zoom3D(1.7, azimuth=30, elevation=35)
    render(4.0)
    save("hero_3d", layoutManager.viewport())
    if mask is not None:
        mask.GetDisplayNode().SetVisibility(True)
        hideRendering(wb)
        render(3.0)
        save("hero_mask", layoutManager.viewport())


def shot_mask():
    """The Mask tab: the SoFiA segments of WEIN069, the Segment Editor."""
    wb = fresh()
    cube, _ = openDataset(wb, "WEIN069", "WEIN069_MASK")
    wb.setViewLayout(2)
    wait(1.0)
    wb.inspector.tabs["Mask"].click()
    wait(1.0)
    edit = find("MasksEdit", wb.inspector.masksWidget)
    if edit is not None:
        edit.click()
        wait(1.0)
    arrange(wb)
    zoom3D(1.8, azimuth=-25, elevation=20)
    render(3.0)
    save("workbench_mask")


def shot_sources():
    """The Sources tab: the SoFiA catalogue of WEIN069 in a table and in the views."""
    wb = fresh()
    cube, _ = openDataset(wb, "WEIN069", "WEIN069_MASK")
    wb.setViewLayout(2)
    table = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLTableNode")
    if table is not None:
        wb.showProduct(table.GetID())
    wait(1.0)
    wb.inspector.tabs["Sources"].click()
    section = wb.inspector.sourcesWidget
    for name, checked in (("SourcesPoints", True), ("SourcesLabels", True)):
        widget = find(name, section)
        if widget is not None:
            widget.checked = checked
    arrange(wb)
    zoom3D(1.8, azimuth=10, elevation=20)
    render(3.0)
    save("workbench_sources")


def shot_measure():
    """The Measure tab: the angular separation and velocity difference of
    the two galaxies of WEIN069."""
    wb = fresh()
    cube, = openDataset(wb, "WEIN069")
    wb.setViewLayout(1)
    wait(1.0)
    arrange(wb)
    red = slicer.app.layoutManager().sliceWidget("Red").mrmlSliceNode()
    bounds = [0.0] * 6
    cube.GetRASBounds(bounds)
    z = red.GetSliceOffset()
    width = bounds[1] - bounds[0]
    height = bounds[3] - bounds[2]
    line = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLMarkupsLineNode", "Separation")
    line.AddControlPoint(vtk.vtkVector3d(bounds[1] - 0.18 * width, bounds[2] + 0.55 * height, z))
    line.AddControlPoint(vtk.vtkVector3d(bounds[0] + 0.06 * width, bounds[2] + 0.45 * height, z))
    wb.inspector.tabs["Measure"].click()
    wait(1.0)
    wb.inspector.onMeasureSelected(line)
    arrange(wb)
    zoom3D(1.8, azimuth=10, elevation=20)
    render(2.0)
    save("workbench_measure")


def hidePVLine():
    """The line of the PV slice (made with the moment-0 map) hidden outside
    the PV slice shot."""
    for line in slicer.util.getNodesByClass("vtkMRMLMarkupsLineNode"):
        if line.GetName().startswith("PVSlice") and line.GetDisplayNode() is not None:
            line.GetDisplayNode().SetVisibility(False)


def computeMoments(wb, cube, mask=None):
    """Process > Moments: moment 0, 1 and 2 of the cube, of the voxels of the
    SoFiA mask if given (otherwise above the threshold)."""
    wb.inspector.tabs["Process"].click()
    wb.inspector.showStep(2)
    wait(1.0)
    panel = slicer.modules.astromomentmaps.widgetRepresentation()
    parameters = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLAstroMomentMapsParametersNode")
    parameters.SetInputVolumeNodeID(cube.GetID())
    parameters.SetGenerateZero(True)
    parameters.SetGenerateFirst(True)
    parameters.SetGenerateSecond(True)
    if mask is not None:
        find("VoxelSelectionButton", panel).setCurrentIndex(1)
        find("SegmentationNodeComboBox", panel).setCurrentNode(mask)
        ids = vtk.vtkStringArray()
        mask.GetSegmentation().GetSegmentIDs(ids)
        find("SegmentsTableView", panel).setSelectedSegmentIDs([ids.GetValue(i) for i in range(ids.GetNumberOfValues())])
        wait(0.5)
    find("ApplyButton", panel).click()
    waitJobs()
    wb.refresh()
    wait(1.5)
    hidePVLine()
    return {node.GetAttribute("SlicerAstro.DATAMODEL"): node
            for node in slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode")
            if node.GetAttribute("SlicerAstro.DATAMODEL") in ("ZEROMOMENTMAP", "FIRSTMOMENTMAP", "SECONDMOMENTMAP")}


def theMask(cube):
    return slicer.modules.astrovolume.logic().GetMaskSegmentationForVolume(cube, False)


def shot_moments():
    """Process > Moments on WEIN069 (voxels of the SoFiA mask): moment 0 and
    the velocity field."""
    wb = fresh()
    cube, _ = openDataset(wb, "WEIN069", "WEIN069_MASK")
    moments = computeMoments(wb, cube, theMask(cube))
    wb.setViewLayout(1)
    wait(1.0)
    if "FIRSTMOMENTMAP" in moments:
        wb.dropNode("Red", moments["FIRSTMOMENTMAP"].GetID())
    arrange(wb)
    zoom3D(1.8, azimuth=20, elevation=25)
    render(3.0)
    save("workbench_moments")
    save("workbench_datasets", wb.drawer)


def shot_profiles():
    """Process > Profiles on WEIN069: the integrated spectrum in the layout with a plot."""
    wb = fresh()
    cube, = openDataset(wb, "WEIN069")
    wb.inspector.tabs["Process"].click()
    wb.inspector.showStep(3)
    wait(1.0)
    # the panel of the step in the inspector (its spectrum shows the result)
    panel = find("PipelinePanel_AstroProfiles")
    run = [b for b in find("RunButton", panel).findChildren("QPushButton") if b.objectName != "CancelButton"][0]
    run.click()
    wait(1.0)
    waitJobs()
    wait(1.0)
    wb.setViewLayout(3)
    wait(1.0)
    wb.refresh()
    arrange(wb)
    zoom3D(1.8, azimuth=20, elevation=25)
    # the spectrum of the panel, with W50 and W20
    area = wb.inspector.stack.currentWidget()
    area.verticalScrollBar().setValue(area.verticalScrollBar().maximum)
    render(3.0)
    save("workbench_profiles")


def shot_pvslice():
    """Process > PV slice on WEIN069 along the galaxy with the tidal tail."""
    wb = fresh()
    cube, = openDataset(wb, "WEIN069")
    wb.inspector.tabs["Process"].click()
    wb.inspector.showStep(4)
    wait(2.0)
    wb.setViewLayout(2)
    wait(1.0)
    arrange(wb)
    zoom3D(1.8, azimuth=20, elevation=25)
    render(3.0)
    save("workbench_pvslice")


MODEL_RINGS = 8


def shot_model():
    """Model: a tilted-ring fit with 3DBarolo of the disk of the largest
    galaxy of WEIN069 (its tidal tail left out)."""
    wb = fresh()
    cube, = openDataset(wb, "WEIN069")
    wb.inspector.tabs["Model"].click()
    wait(2.0)
    widget = slicer.modules.astromodeling.widgetRepresentation()
    logic = slicer.modules.astromodeling.logic()
    parameters = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLAstroModelingParametersNode")
    for operation in (widget.estimate, widget.fit):
        if operation == widget.fit:
            # the central body only: 3DBarolo's estimate has 15 rings, out
            # to 110" through the tidal tail; 8 rings (to about 59", within
            # the disk) give a clean rotation curve
            parameters.SetNumberOfRings(MODEL_RINGS)
            wait(0.5)
        operation()
        begin = time.time()
        while logic.IsOperationRunning() and time.time() < begin + 1200:
            slicer.app.processEvents()
            time.sleep(0.05)
        wait(1.0)
        print("ASTRO-SHOT-MODEL", operation.__name__, logic.GetLastOperationResult(), logic.GetLastError())
    # Show in views: the four views with the PV slices along the major and
    # minor axes and the rotation curve; the results of the tab in view
    find("ShowResultsButton", widget).click()
    wait(2.0)
    wb.setViewLayout(2)
    wait(2.0)
    wb.scrubberBar.scrubber.currentIndex = 46
    zoom3D(2.2, azimuth=0, elevation=0)
    area = wb.inspector.stack.currentWidget()
    area.verticalScrollBar().setValue(area.verticalScrollBar().maximum)
    render(3.0)
    save("workbench_model")
    plots = [plot for plot in widget.findChildren("QWidget") if plot.className() == "qSlicerAstroRingPlot"]
    if plots:
        save("workbench_model_rings", plots[0])


def shot_contours():
    """Contours of WEIN069 at 3, 6, 12 sigma over its channel maps."""
    wb = fresh()
    cube, = openDataset(wb, "WEIN069")
    moments = computeMoments(wb, cube)
    greyData(cube, *moments.values())
    wb.inspector.tabs["Inspect"].click()
    section = wb.inspector.contoursWidget
    wb.inspector.contoursFold.collapsed = False
    section.setSourceNode(None)
    section.setLevels("3, 6, 12", section.Sigma)
    section.drawContours()
    waitJobs()
    wb.refresh()
    wb.setViewLayout(1)
    wait(1.0)
    hidePVLine()
    arrange(wb)
    zoom3D(1.8, azimuth=20, elevation=25)
    render(2.0)
    save("workbench_contours")


def greyData(*volumes):
    """The data in grey: the contours (amber) read better over them."""
    grey = slicer.util.getFirstNodeByClassByName("vtkMRMLColorTableNode", "Grey")
    for volume in volumes:
        if volume is not None and volume.GetDisplayNode() is not None:
            volume.GetDisplayNode().SetAndObserveColorNodeID(grey.GetID())
    wait(0.5)


def contoursSection(wb):
    """The Contours section of the Inspect tab, open."""
    wb.inspector.tabs["Inspect"].click()
    wb.inspector.contoursFold.collapsed = False
    wait(0.5)
    return wb.inspector.contoursWidget


def scrollInspectorTo(wb, widget):
    area = wb.inspector.stack.currentWidget()
    area.ensureWidgetVisible(widget, 0, 0)
    wait(0.5)


def shot_contourscube():
    """The contours of the data cube WEIN069 over its channel maps (3, 6,
    12 sigma), smooth lines, in one large view."""
    wb = fresh()
    cube, = openDataset(wb, "WEIN069")
    greyData(cube)
    wb.setViewLayout(0)
    wait(1.0)
    section = contoursSection(wb)
    section.setSourceNode(None)
    section.setLevels(CONTOURS_CUBE_LEVELS, section.Sigma)
    section.drawContours()
    waitJobs()
    section.setContoursSmooth(True)
    wait(1.0)
    waitJobs()
    wb.refresh()
    hidePVLine()
    arrange(wb, channel=CONTOURS_CUBE_CHANNEL)
    scrollInspectorTo(wb, section)
    wait(2.0)
    render(2.0)
    print("ASTRO-SHOT-CONTOURS", section.status())
    save("workbench_contours_cube")


def shot_contoursdss():
    """The HI of NGC 2403 over the DSS image: the moment-0 map in column
    density."""
    wb = fresh()
    cube, image = openDataset(wb, "NGC2403", "NGC2403_DSS")
    moments = computeMoments(wb, cube)
    mom0 = moments["ZEROMOMENTMAP"]
    factor = slicer.vtkSlicerAstroVolumeLogic.GetHIColumnDensityFactor(mom0)
    low, high = mom0.GetImageData().GetScalarRange()
    print("ASTRO-SHOT-NHI 1e19 cm^-2 units:", low * factor / 1e19, high * factor / 1e19)
    greyData(image)
    wb.activate(image)
    wait(1.0)
    wb.setViewLayout(0)
    wait(1.0)
    wb.dropNode("Red", image.GetID())
    wait(1.0)
    section = contoursSection(wb)
    section.setSourceNode(mom0)
    wait(0.5)
    section.setLevels(CONTOURS_NHI_LEVELS, section.ColumnDensity)
    section.drawContours()
    waitJobs()
    # smooth lines (computed in the background from the drawn contours)
    section.setContoursSmooth(True)
    wait(1.0)
    waitJobs()
    wait(1.0)
    wb.refresh()
    hidePVLine()
    wb.fitSliceView(slicer.app.layoutManager().sliceWidget("Red").mrmlSliceNode())
    scrollInspectorTo(wb, section)
    wait(6.0)
    render(2.0)
    print("ASTRO-SHOT-CONTOURS", section.status())
    save("workbench_contours_dss")


CONTOURS_CUBE_LEVELS = "3, 6, 12"
CONTOURS_CUBE_CHANNEL = 44
CONTOURS_NHI_LEVELS = "25, 50, 100, 200, 300"


def shot_scenes():
    """The Scenes page with two saved scenes."""
    from AstroWorkbenchLib import Scenes
    import shutil
    directory = os.path.join(OUT, "scenes")
    shutil.rmtree(directory, ignore_errors=True)
    Scenes.setScenesDirectory(directory, persistent=False)
    wb = fresh()
    openDataset(wb, "WEIN069", "WEIN069_MASK")
    wb.setViewLayout(2)
    arrange(wb)
    zoom3D(1.8, azimuth=20, elevation=15)
    render(2.0)
    Scenes.saveScene("WEIN069 · SoFiA sources", "Galaxy group with a tidal tail: SoFiA 2 mask and catalogue.")
    wb = fresh()
    cube, = openDataset(wb, "WEIN069")
    computeMoments(wb, cube)
    wb.setViewLayout(1)
    arrange(wb)
    zoom3D(1.8, azimuth=-20, elevation=30)
    render(2.0)
    Scenes.saveScene("WEIN069 · moment maps", "Moment 0, velocity field and dispersion.")
    wb.showDrawerPage("scenes")
    wait(1.5)
    save("workbench_scenes")


def shot_light():
    """The light theme."""
    wb = fresh("light")
    openDataset(wb, "WEIN069", "WEIN069_MASK")
    wb.setViewLayout(2)
    arrange(wb)
    zoom3D(1.8, azimuth=20, elevation=15)
    render(3.0)
    save("workbench_light")
    fresh("dark")


def shot_about():
    """About SlicerAstro (F1): the shortcuts."""
    fresh()
    from AstroWorkbenchLib import About
    dialog = About.AboutDialog()
    dialog.show()
    wait(1.0)
    dialog.tabs.setCurrentIndex(1)
    wait(1.0)
    save("workbench_about_shortcuts", dialog)
    dialog.close()


def shot_open():
    """Open: a part of a FITS file (extension, pixel and channel ranges)."""
    wb = fresh()
    sample("WEIN069")
    slicer.mrmlScene.Clear(0)
    wb.refresh()
    wait(0.5)
    path = os.path.join(os.path.expanduser(CACHE or ""), "WEIN069.fits")
    wb.drawer.openPart(path)
    wait(2.0)
    save("workbench_open")


def vrScene(names, sample, pitch=22.0, yaw=0.0, distance=2.6, viewAngle=90.0, maskOnly=False):
    """The AstroVR scene in a 3D view of the desktop: the same decoration as
    in the headset (the Milky Way, the galactic plane along the horizon and
    its centre ahead; the orb around the data), seen from a viewer standing
    in front of the orb and looking slightly down at it."""
    import math
    from AstroWorkbenchLib import VRScene
    wb = fresh()
    nodes = openDataset(wb, *names)
    cube = nodes[0]
    layoutManager = slicer.app.layoutManager()
    layoutManager.setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutOneUp3DView)
    wait(1.5)
    view = threeDView()
    view.mrmlViewNode().SetAxisLabelsVisible(False)
    view.mrmlViewNode().SetBoxVisible(False)
    for markups in slicer.util.getNodesByClass("vtkMRMLMarkupsNode"):
        markups.GetDisplayNode().SetVisibility(False)
    if maskOnly:
        hideRendering(wb)
    renderer = view.renderWindow().GetRenderers().GetFirstRenderer()
    bounds = [0.0] * 6
    cube.GetRASBounds(bounds)
    scene = VRScene.VRScene()
    scene.install(renderer, bounds)
    center = list(scene.center())
    radius = scene.radius()
    # up: superior (+z), the galactic centre: anterior (+y), as in the headset
    pitch, yaw = math.radians(pitch), math.radians(yaw)
    d = distance * radius
    position = [center[0] - d * math.cos(pitch) * math.sin(yaw),
                center[1] - d * math.cos(pitch) * math.cos(yaw),
                center[2] + d * math.sin(pitch)]
    camera = view.cameraNode().GetCamera()
    camera.SetFocalPoint(*center)
    camera.SetPosition(*position)
    camera.SetViewUp(0.0, 0.0, 1.0)
    camera.OrthogonalizeViewUp()
    camera.SetViewAngle(viewAngle)
    camera.SetClippingRange(0.01 * radius, 100.0 * radius)
    view.cameraNode().Modified()
    render(5.0)
    save(sample, layoutManager.viewport())
    scene.remove()


def shot_vr():
    """AstroVR: WEIN069 in the orb under the Milky Way."""
    vrScene(["WEIN069"], "astrovr_scene", pitch=10.0, yaw=55.0, distance=2.3)


def shot_vrmask():
    """AstroVR: the SoFiA mask of WEIN069 in the orb."""
    vrScene(["WEIN069", "WEIN069_MASK"], "astrovr_mask", pitch=12.0, yaw=45.0, distance=2.3, maskOnly=True)


def shot_errorlog():
    """The error log below the views (the error log button of the header)."""
    wb = fresh()
    openDataset(wb, "WEIN069")
    arrange(wb)
    wb.header.errorLogButton.click()
    wait(1.0)
    render(2.0)
    save("workbench_error_log")


def shot_vrbutton():
    """The bar of the 3D view, its headset button (the visor) circled: the
    button that starts AstroVR."""
    wb = fresh()
    openDataset(wb, "WEIN069")
    arrange(wb)
    render(2.0)
    bar = wb.views.bars["3D0"]
    button = bar.vrButton
    pixmap = bar.grab()
    ratio = pixmap.devicePixelRatio()
    painter = qt.QPainter(pixmap)
    painter.setRenderHint(qt.QPainter.Antialiasing)
    pen = qt.QPen(qt.QColor("#f5b84a"))
    pen.setWidthF(2.0)
    painter.setPen(pen)
    origin = button.mapTo(bar, qt.QPoint(0, 0))
    margin = 3
    painter.drawEllipse(qt.QRectF(origin.x() - margin, origin.y() - margin,
                                  button.width + 2 * margin, button.height + 2 * margin))
    painter.end()
    path = os.path.join(OUT, "workbench_vr_button.png")
    pixmap.save(path)
    print(f"ASTRO-SHOT workbench_vr_button {path} {ratio}")


def shot_vrpanel():
    """The panel of the left hand in the headset, one image per tab (take it
    without QT_SCALE_FACTOR: the panel is drawn at its own scale)."""
    from AstroWorkbenchLib import VRControls, VRSession
    wb = fresh()
    openDataset(wb, "WEIN069", "WEIN069_MASK")
    session = VRSession.VRSession()
    session.viewNode = threeDWidget().mrmlViewNode()
    controls = session.controls
    for tab in VRControls.TABS:
        controls.showTab(tab[0])
        controls.paint().save(os.path.join(OUT, f"astrovr_panel_{tab[0]}.png"))


def smoothCube(wb, cube):
    """Process > Smooth with the default filter (intensity-driven gradient):
    a smoothed copy of the cube, a product of the dataset."""
    wb.inspector.tabs["Process"].click()
    wb.inspector.showStep(0)
    wait(1.0)
    # the panel of the step in the inspector (the module panel would
    # arrange the views to compare the input and the output)
    panel = find("PipelinePanel_AstroSmoothing")
    parameters = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLAstroSmoothingParametersNode")
    parameters.SetInputVolumeNodeID(cube.GetID())
    find("ApplyButton", panel).click()
    waitJobs()
    wb.refresh()
    wait(1.5)
    for node in slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode"):
        if node is not cube and node.GetName().startswith(cube.GetName() + "_Filtered"):
            return node
    return None


def shot_products():
    """The Datasets drawer: a click on a product (the smoothed cube in all the
    views of WEIN069, the velocity field in one channel-map view) and
    products dragged onto single views."""
    wb = fresh()
    cube, _ = openDataset(wb, "WEIN069", "WEIN069_MASK")
    smoothed = smoothCube(wb, cube)
    moments = computeMoments(wb, cube, theMask(cube))
    wb.inspector.tabs["Inspect"].click()
    wb.setViewLayout(2)
    wait(1.0)
    wb.onDatasetClicked(cube)
    wait(1.0)
    arrange(wb)
    zoom3D(1.8, azimuth=20, elevation=25)
    render(3.0)
    save("workbench_cards", wb.drawer)
    # the smoothed cube in place of WEIN069 in all its views
    wb.showProduct(smoothed.GetID())
    wait(1.0)
    render(3.0)
    save("workbench_product_cube")
    # back (the active card clicked), then the velocity field: one map view
    wb.onDatasetClicked(cube)
    wait(1.0)
    wb.showProduct(moments["FIRSTMOMENTMAP"].GetID())
    wait(1.0)
    render(3.0)
    save("workbench_product_map")
    # dragged: the smoothed cube onto the 3D view (rendered there only), the
    # velocity dispersion onto the position-velocity view
    wb.onDatasetClicked(cube)
    wait(1.0)
    wb.setMaskShown(theMask(cube), False)
    wait(0.5)
    wb.dropNode(threeDKey(), smoothed.GetID())
    wb.dropNode("Green", moments["SECONDMOMENTMAP"].GetID())
    wait(1.0)
    arrange(wb)
    render(3.0)
    save("workbench_product_drag")


def reprojectPanel(wb):
    """Process > Reproject in the inspector, and its parameters."""
    wb.inspector.tabs["Process"].click()
    wb.inspector.showStep(6)
    wait(1.5)
    panel = find("PipelinePanel_AstroReproject")
    parameters = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLAstroReprojectParametersNode")
    return panel, parameters


def runReprojection(wb, panel, source):
    find("ApplyButton", panel).click()
    wait(1.0)
    waitJobs()
    wait(1.0)
    wb.refresh()
    wait(1.0)
    for node in slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode"):
        inputs = node.GetAttribute("SlicerAstro.ReprojectInputs")
        if inputs and source.GetID() in inputs.split(";"):
            return node
    return None


def shot_reprojectgalactic():
    """Process > Reproject: WEIN069 on a grid in Galactic coordinates, with
    channels twice as wide."""
    from slicer import vtkMRMLAstroReprojectParametersNode as P
    wb = fresh()
    cube, = openDataset(wb, "WEIN069")
    wb.setViewLayout(2)
    wait(1.0)
    panel, parameters = reprojectPanel(wb)
    parameters.SetInputVolumeNodeID(cube.GetID())
    parameters.SetSpatialGridMode(P.SpatialUnion)
    parameters.SetCelestialFrame("GALACTIC")
    parameters.SetSpectralGridMode(P.SpectralResample)
    parameters.SetSpectralResampleFactor(2.0)
    wait(1.0)
    result = runReprojection(wb, panel, cube)
    if result is not None:
        wb.showProduct(result.GetID())
        wait(1.0)
    arrange(wb, channel=22)
    zoom3D(1.8, azimuth=20, elevation=25)
    render(3.0)
    save("workbench_reproject_galactic")


def shot_reprojectmosaic():
    """Process > Reproject: the mosaic of the two ALMA CO(2-1) fields of the
    Antennae (north and south)."""
    from slicer import vtkMRMLAstroReprojectParametersNode as P
    wb = fresh()
    # the sample Antennae_CO: the two fields
    import SampleData
    SampleData.SampleDataLogic().downloadSamples("Antennae_CO")
    north = slicer.util.getNode("Antennae_CO_North")
    south = slicer.util.getNode("Antennae_CO_South")
    wb.refresh()
    wait(1.0)
    wb.activate(north)
    wait(1.0)
    maximumQuality()
    wait(2.5)
    wb.setViewLayout(2)
    wait(1.0)
    panel, parameters = reprojectPanel(wb)
    parameters.SetInputVolumeNodeID(north.GetID())
    wait(0.5)
    panel.addInputVolume(south)
    # as in the panel: the channels covering the inputs start from the
    # axis, frame, rest frequency and width of the input
    find("SpatialGridModeComboBox", panel).setCurrentIndex(P.SpatialUnion)
    find("SpectralGridModeComboBox", panel).setCurrentIndex(P.SpectralUnion)
    parameters.SetCombination(P.CombineMean)
    # the two fields have different beams: both convolved to their common beam
    parameters.SetResolutionMode(P.ResolutionCommonBeam)
    wait(0.5)
    print("ASTRO-SHOT-GRID", find("GridSummaryLabel", panel).text)
    wait(1.0)
    result = runReprojection(wb, panel, north)
    if result is not None:
        wb.showProduct(result.GetID())
        wait(1.0)
    arrange(wb, channel=17)
    zoom3D(1.6, azimuth=20, elevation=25)
    render(3.0)
    save("workbench_reproject_mosaic")


SHOTS = [shot_home, shot_overview, shot_hero, shot_mask, shot_sources, shot_measure, shot_moments, shot_profiles,
         shot_pvslice, shot_contours, shot_contourscube, shot_contoursdss, shot_scenes, shot_light, shot_about, shot_vr, shot_vrmask,
         shot_vrbutton, shot_errorlog, shot_vrpanel, shot_model, shot_products, shot_reprojectgalactic,
         shot_reprojectmosaic]


def main():
    os.makedirs(OUT, exist_ok=True)
    if CACHE:
        slicer.mrmlScene.GetCacheManager().SetRemoteCacheDirectory(os.path.expanduser(CACHE))
    for shot in SHOTS:
        name = shot.__name__[len("shot_"):]
        if ONLY and name not in ONLY:
            continue
        begin = time.time()
        try:
            shot()
            print(f"ASTRO-SHOT-DONE {name} {time.time() - begin:.0f} s")
        except Exception:
            print(f"ASTRO-SHOT-FAILED {name}")
            traceback.print_exc()
    if GEOMETRY:
        with open(os.path.join(OUT, "geometry.json"), "w") as file:
            json.dump(GEOMETRY, file, indent=1)
    slicer.util.exit(0)


qt.QTimer.singleShot(3000, main)
