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

import numpy as np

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
    bar = wb.views.bars.get(threeDKey())
    if bar is not None and bar.visibilityButton.checked:
        bar.visibilityButton.click()
    wait(0.5)


def arrange(wb, channel=41):
    """The channel maps on a channel with emission (41: the two galaxies and
    the tail of WEIN069) and every slice view fitted to its data."""
    wb.scrubberBar.scrubber.currentIndex = channel
    wait(0.5)
    layoutManager = slicer.app.layoutManager()
    for name in layoutManager.sliceViewNames():
        wb.fitSliceView(layoutManager.sliceWidget(name).mrmlSliceNode())
    throughEmission()
    wait(0.5)


def throughEmission():
    """The position-velocity views of a cube cut through its emission, not
    through the centre (often empty sky, only noise): along declination
    (ZY) at the right ascension, along right ascension (XZ) at the
    declination with the most signal (above 4 times the noise)."""
    layoutManager = slicer.app.layoutManager()
    for name in layoutManager.sliceViewNames():
        sliceNode = layoutManager.sliceWidget(name).mrmlSliceNode()
        composite = layoutManager.sliceWidget(name).mrmlSliceCompositeNode()
        volume = slicer.mrmlScene.GetNodeByID(composite.GetBackgroundVolumeID() or "")
        orientation = sliceNode.GetOrientation()
        if orientation not in ("ZY", "XZ") or volume is None or volume.GetImageData() is None:
            continue
        from vtk.util.numpy_support import vtk_to_numpy
        image = volume.GetImageData()
        dims = image.GetDimensions()
        if dims[2] < 2 or image.GetPointData().GetScalars() is None:
            continue
        data = vtk_to_numpy(image.GetPointData().GetScalars()).astype(np.float64).reshape(dims[2], dims[1], dims[0])
        noise = float(volume.GetAttribute("SlicerAstro.RMS") or 0) or float(np.nanstd(data))
        bright = np.where(data > 4 * noise, data, 0.0)
        ijk = [data.shape[2] * 0.5, data.shape[1] * 0.5, data.shape[0] * 0.5]
        if orientation == "ZY":
            signal = np.nansum(bright, axis=(0, 1))
            ijk[0] = int(np.argmax(signal))
        else:
            signal = np.nansum(bright, axis=(0, 2))
            ijk[1] = int(np.argmax(signal))
        if not np.any(signal > 0):
            continue
        ijkToRAS = vtk.vtkMatrix4x4()
        volume.GetIJKToRASMatrix(ijkToRAS)
        ras = ijkToRAS.MultiplyPoint(ijk + [1.0])
        sliceNode.JumpSliceByOffsetting(ras[0], ras[1], ras[2])
    wait(0.3)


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
    # a few files opened before: rows in Recent (the settings of the shots)
    for name in ("NGC2403_DSS", "NGC2403", "WEIN069"):
        sample(name)
        wait(0.5)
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
    wb.inspector.tabs["Display"].click()
    wait(0.5)
    save("workbench_inspector_display", wb.inspector)
    # the picture of the READMEs and of the documentation: the whole window
    # with the colours of the data (2D Display), the data alone in the views
    # (the mask and the catalogue hidden, still under the card)
    mask = slicer.modules.astrovolume.logic().GetMaskSegmentationForVolume(cube, False)
    hidden = [node for node in slicer.util.getNodesByClass("vtkMRMLMarkupsNode")
              if node.GetDisplayNode() is not None and node.GetDisplayNode().GetVisibility()]
    if mask is not None and mask.GetDisplayNode() is not None:
        hidden.append(mask)
    for node in hidden:
        node.GetDisplayNode().SetVisibility(False)
    render(2.0)
    save("workbench_overview_display")
    for node in hidden:
        node.GetDisplayNode().SetVisibility(True)
    wait(0.5)
    wb.inspector.tabs["3D"].click()
    advanced = wb.inspector.renderingWidget.findChild(qt.QWidget, "RenderingAdvanced")
    advanced.collapsed = False
    wait(1.0)
    # the Advanced part at the top of the tab
    area = wb.inspector.stack.currentWidget()
    area.verticalScrollBar().value = advanced.mapTo(area.widget(), qt.QPoint(0, 0)).y() - 12
    wait(0.5)
    save("workbench_inspector_rendering", wb.inspector)
    area.verticalScrollBar().value = 0
    advanced.collapsed = True
    wb.inspector.tabs["Inspect"].click()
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


def freeformOutline(points, margin=0.15, steps=72):
    """A hand-drawn lasso around points (display coordinates): their convex
    hull, widened by a margin, walked at even steps with a small wobble."""
    import math
    points = sorted(set((round(x, 1), round(y, 1)) for x, y in points))

    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    lower, upper = [], []
    for point in points:
        while len(lower) >= 2 and cross(lower[-2], lower[-1], point) <= 0:
            lower.pop()
        lower.append(point)
    for point in reversed(points):
        while len(upper) >= 2 and cross(upper[-2], upper[-1], point) <= 0:
            upper.pop()
        upper.append(point)
    hull = lower[:-1] + upper[:-1]
    cx = sum(x for x, _ in hull) / len(hull)
    cy = sum(y for _, y in hull) / len(hull)
    size = max(max(x for x, _ in hull) - min(x for x, _ in hull), max(y for _, y in hull) - min(y for _, y in hull))
    widened = []
    for x, y in hull:
        dx, dy = x - cx, y - cy
        length = math.hypot(dx, dy) or 1.0
        widened.append((x + dx / length * margin * size, y + dy / length * margin * size))
    closed = widened + widened[:1]
    lengths = [math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(closed, closed[1:])]
    total = sum(lengths)
    outline = []
    for index in range(steps + 1):
        target = total * index / steps
        for (a, b), length in zip(zip(closed, closed[1:]), lengths):
            if target <= length or (a, b) == (closed[-2], closed[-1]):
                t = target / length if length else 0.0
                wobble = 0.02 * size * math.sin(5 * 2 * math.pi * index / steps)
                x, y = a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1])
                dx, dy = x - cx, y - cy
                length2 = math.hypot(dx, dy) or 1.0
                outline.append((x + dx / length2 * wobble, y + dy / length2 * wobble))
                break
            target -= length
    return outline


def drawLasso(view, center, radius, steps=48, beforeRelease=None, path=None):
    """A left-drag along a circle (or along path) in a view (display
    coordinates of its render window, origin at the bottom left), as a user
    draws a lasso; beforeRelease: called while the lasso is drawn (button
    down)."""
    import math
    interactor = view.interactor()
    if path:
        points = [(int(x), int(y)) for x, y in path]
    else:
        points = [(int(center[0] + radius * math.cos(2 * math.pi * i / steps)),
                   int(center[1] + radius * math.sin(2 * math.pi * i / steps))) for i in range(steps + 1)]
    interactor.SetEventInformation(points[0][0], points[0][1], 0, 0, chr(0), 0, None)
    interactor.MouseMoveEvent()
    interactor.LeftButtonPressEvent()
    for x, y in points[1:]:
        interactor.SetEventInformation(x, y, 0, 0, chr(0), 0, None)
        interactor.MouseMoveEvent()
        slicer.app.processEvents()
    if beforeRelease:
        beforeRelease()
    interactor.LeftButtonReleaseEvent()
    wait(1.0)


def segmentVoxels(mask, segmentID, cube):
    """The voxels of a segment on the grid of its cube (the function of
    slicer.util leaves warnings in the error log, whose button is in the
    pictures)."""
    import numpy as np
    from vtk.util.numpy_support import vtk_to_numpy
    voxels = np.zeros(cube.GetImageData().GetDimensions()[::-1], bool)
    image = slicer.vtkOrientedImageData()
    if mask.GetBinaryLabelmapRepresentation(segmentID, image) and image.GetNumberOfPoints():
        i0, i1, j0, j1, k0, k1 = image.GetExtent()
        part = vtk_to_numpy(image.GetPointData().GetScalars()).reshape(k1 - k0 + 1, j1 - j0 + 1, i1 - i0 + 1)
        voxels[k0:k1 + 1, j0:j1 + 1, i0:i1 + 1] = part != 0
    return voxels


def shot_cloudlasso():
    """The Cloud Lasso: a lasso drawn in the 3D view around the largest
    galaxy of WEIN069 (the cube seen along the spectral axis: all its
    channels, the voxels from 3 times the noise) fills a new segment, then a
    lasso drawn in a channel map around the source to the west (that
    channel only) fills a second one; the SoFiA segments hidden. Pictures
    while the lassos are drawn."""
    wb = fresh()
    cube, sofia = openDataset(wb, "WEIN069", "WEIN069_MASK")
    wb.setViewLayout(2)
    wait(1.0)
    wb.inspector.tabs["Mask"].click()
    wait(1.0)
    masks = wb.inspector.masksWidget
    find("MasksEdit", masks).click()
    wait(1.0)
    mask = slicer.modules.astrovolume.logic().GetMaskSegmentationForVolume(cube, False)
    segmentation = mask.GetSegmentation()
    # the largest SoFiA source: where the lasso is drawn
    import numpy as np
    largest, largestCount = None, -1
    for index in range(segmentation.GetNumberOfSegments()):
        segmentID = segmentation.GetNthSegmentID(index)
        voxels = segmentVoxels(mask, segmentID, cube)
        if int(voxels.sum()) > largestCount:
            largest, largestCount, largestVoxels = segmentID, int(voxels.sum()), voxels
    # its voxels (the segments share one labelmap, whose bounds are the
    # whole cube)
    k, j, i = np.nonzero(largestVoxels)
    ijkToRAS = vtk.vtkMatrix4x4()
    cube.GetIJKToRASMatrix(ijkToRAS)
    find("MasksShowAll", masks).click()
    wait(0.5)
    find("MasksAddSegment", masks).click()
    wait(0.5)
    # the new segment in a colour of its own (the SoFiA ones are hidden)
    added = segmentation.GetNthSegmentID(segmentation.GetNumberOfSegments() - 1)
    segmentation.GetSegment(added).SetColor(1.0, 0.42, 0.72)
    find("AstroCloudLasso", find("MasksEffects", masks)).click()
    wait(1.0)
    arrange(wb)
    # the 3D view along the velocity axis, the sky as in the channel maps
    # (east on the left): Look from > the end of the spectral axis, in its bar
    view = threeDView()
    bar = wb.views.bars.get(threeDKey())
    bar.fillAxesMenu()
    name = f"From {bar.viewNode.GetAxisLabel(3)}"
    next(action for action in bar.axesMenu.actions() if action.text == name).trigger()
    view.resetCamera()
    camera = view.cameraNode().GetCamera()
    camera.Dolly(1.6)
    view.cameraNode().ResetClippingRange()
    view.cameraNode().Modified()
    render(2.0)
    # the galaxy (the voxels of its SoFiA segment) in the render window: a
    # free-form lasso drawn around them
    renderer = view.renderWindow().GetRenderers().GetFirstRenderer()
    projected = []
    for ck, cj, ci in zip(k[::7], j[::7], i[::7]):
        renderer.SetWorldPoint(*ijkToRAS.MultiplyPoint([ci, cj, ck, 1.0])[:3], 1.0)
        renderer.WorldToDisplay()
        projected.append(renderer.GetDisplayPoint()[:2])
    outline = freeformOutline(projected)
    # the picture of the lasso being drawn around the galaxy (the volume
    # rendering shows what is circled; no catalogue labels)
    for markups in slicer.util.getNodesByClass("vtkMRMLMarkupsNode"):
        markups.GetDisplayNode().SetVisibility(False)

    def drawn3D():
        view.forceRender()
        render(1.0)
        save("workbench_cloudlasso_3d")
    drawLasso(view, None, None, beforeRelease=drawn3D, path=outline)
    print("ASTRO-SHOT-LASSO voxels", int(segmentVoxels(mask, added, cube).sum()),
          "SoFiA", largestCount)
    # the segment alone in 3D: no volume rendering
    hideRendering(wb)
    zoom3D(1.8, azimuth=-25, elevation=20)
    render(3.0)
    # then a lasso in a channel map (the current channel only) around the
    # source to the west, in a second segment: the picture is taken while it
    # is drawn (the lasso and the voxels it selects)
    find("MasksAddSegment", masks).click()
    wait(0.5)
    second = segmentation.GetNthSegmentID(segmentation.GetNumberOfSegments() - 1)
    segmentation.GetSegment(second).SetColor(0.35, 0.85, 1.0)
    find("AstroCloudLasso", find("MasksEffects", masks)).click()
    wait(0.5)
    channel = wb.scrubberBar.scrubber.currentIndex
    layoutManager = slicer.app.layoutManager()
    sliceWidget = None
    for name in layoutManager.sliceViewNames():
        widget = layoutManager.sliceWidget(name)
        if widget.isVisible() and widget.mrmlSliceNode().GetOrientationString() == "XY" and (
                sliceWidget is None or widget.width > sliceWidget.width):
            sliceWidget = widget
    sliceView = sliceWidget.sliceView()
    xyToRAS = sliceWidget.mrmlSliceNode().GetXYToRAS()
    rasToXY = vtk.vtkMatrix4x4()
    vtk.vtkMatrix4x4.Invert(xyToRAS, rasToXY)
    west = None
    for index in range(segmentation.GetNumberOfSegments()):
        segmentID = segmentation.GetNthSegmentID(index)
        if segmentID in (largest, added, second):
            continue
        voxels = segmentVoxels(mask, segmentID, cube)
        j, i = np.nonzero(voxels[channel])
        if len(i) == 0:
            continue
        points = [rasToXY.MultiplyPoint(ijkToRAS.MultiplyPoint([ci, cj, channel, 1.0])) for ci, cj in
                  ((i.min() - 0.5, j.min() - 0.5), (i.max() + 0.5, j.max() + 0.5))]
        xs, ys = [p[0] for p in points], [p[1] for p in points]
        box = ((min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2, max(max(xs) - min(xs), max(ys) - min(ys)))
        if west is None or box[0] > west[0]:
            west = box

    def drawn():
        sliceView.forceRender()
        render(1.0)
        save("workbench_cloudlasso")
    drawLasso(sliceView, west[:2], 0.9 * west[2], beforeRelease=drawn)


def shot_sources():
    """The Sources tab: the SoFiA catalogue of WEIN069 in a table and in the views."""
    wb = fresh()
    cube, _ = openDataset(wb, "WEIN069", "WEIN069_MASK")
    wb.setViewLayout(2)
    # (the sources are shown in all the views when loaded)
    wait(1.0)
    wb.inspector.tabs["Sources"].click()
    section = wb.inspector.sourcesWidget
    for name, checked in (("SourcesPoints", True), ("SourcesLabels", True)):
        widget = find(name, section)
        if widget is not None:
            widget.checked = checked
    arrange(wb)
    # a source selected: its row and its point (the views go to it)
    section.selectRow(0)
    wait(0.5)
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
    # both points in the channel shown, on the emission peaks of the galaxies
    import numpy as np
    from vtk.util.numpy_support import vtk_to_numpy
    red = slicer.app.layoutManager().sliceWidget("Red").mrmlSliceNode()
    toIJK, toRAS = vtk.vtkMatrix4x4(), vtk.vtkMatrix4x4()
    cube.GetRASToIJKMatrix(toIJK)
    cube.GetIJKToRASMatrix(toRAS)
    centre = red.GetSliceToRAS()
    channel = round(toIJK.MultiplyPoint([centre.GetElement(axis, 3) for axis in range(3)] + [1.0])[2])
    image = cube.GetImageData()
    nx, ny, nz = image.GetDimensions()
    plane = np.nan_to_num(vtk_to_numpy(image.GetPointData().GetScalars()).reshape(nz, ny, nx)[channel])
    line = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLMarkupsLineNode", "Separation")
    for first, last in ((0, nx // 2), (nx // 2, nx)):
        y, x = np.unravel_index(np.argmax(plane[:, first:last]), (ny, last - first))
        line.AddControlPoint(vtk.vtkVector3d(*toRAS.MultiplyPoint([float(x + first), float(y), float(channel), 1.0])[:3]))
    wb.inspector.tabs["Measure"].click()
    wait(1.0)
    wb.inspector.onMeasureSelected(line)
    zoom3D(1.15, azimuth=10, elevation=20)
    render(2.0)
    save("workbench_measure")


def shot_measurements():
    """A path, a region and an angle in channel maps of NGC 2403, with their
    values in the Measure tab."""
    import numpy as np
    from vtk.util.numpy_support import vtk_to_numpy
    wb = fresh()
    cube, = openDataset(wb, "NGC2403")
    wb.setViewLayout(0)
    wait(1.0)
    wb.inspector.tabs["Measure"].click()
    toRAS = vtk.vtkMatrix4x4()
    cube.GetIJKToRASMatrix(toRAS)
    image = cube.GetImageData()
    nx, ny, nz = image.GetDimensions()
    voxels = vtk_to_numpy(image.GetPointData().GetScalars()).reshape(nz, ny, nx)

    # the outline of the emission of a channel, from its centre
    channel = 17
    plane = np.nan_to_num(voxels[channel])
    noise = 1.48 * np.median(np.abs(np.nan_to_num(voxels[:3])))
    y, x = np.nonzero(plane > 12.0 * noise)
    x0, y0 = np.median(x), np.median(y)
    angles, radii = np.arctan2(y - y0, x - x0), np.hypot(x - x0, y - y0)
    outline = []
    for angle in np.linspace(-np.pi, np.pi, 16, endpoint=False):
        near = np.abs((angles - angle + np.pi) % (2.0 * np.pi) - np.pi) < 0.15
        radius = np.percentile(radii[near], 97) + 2.0
        outline.append((x0 + radius * np.cos(angle), y0 + radius * np.sin(angle)))

    for name, className, channel, points in (
            ("Path", "vtkMRMLMarkupsCurveNode", 45,
             ((76, 146), (116, 133), (149, 123), (167, 102), (169, 72), (160, 40))),
            ("Region", "vtkMRMLMarkupsClosedCurveNode", 17, outline),
            ("Angle", "vtkMRMLMarkupsAngleNode", 82, ((191, 197), (172, 127), (265, 108)))):
        wb.scrubberBar.scrubber.currentIndex = channel
        wait(0.5)
        wb.fitSliceView(slicer.app.layoutManager().sliceWidget("Red").mrmlSliceNode())
        node = slicer.mrmlScene.AddNewNodeByClass(className, name)
        for point in points:
            node.AddControlPoint(vtk.vtkVector3d(*toRAS.MultiplyPoint([*map(float, point), float(channel), 1.0])[:3]))
        wait(1.0)
        wb.inspector.onMeasureSelected(node)
        # closer, on the markup; the picture: the view and the Measure tab
        red = slicer.app.layoutManager().sliceWidget("Red").mrmlSliceNode()
        fieldOfView = red.GetFieldOfView()
        red.SetFieldOfView(0.62 * fieldOfView[0], 0.62 * fieldOfView[1], fieldOfView[2])
        bounds = [0.0] * 6
        node.GetRASBounds(bounds)
        red.JumpSliceByCentering(*(0.5 * (bounds[2 * axis] + bounds[2 * axis + 1]) for axis in range(3)))
        render(1.0)
        window = slicer.util.mainWindow()
        views = slicer.app.layoutManager().viewport()
        corner = views.mapTo(window, qt.QPoint(0, 0))
        path = os.path.join(OUT, f"workbench_measure_{name.lower()}.png")
        window.grab(qt.QRect(corner.x(), corner.y(), window.width - corner.x(), views.height)).save(path)
        print(f"ASTRO-SHOT workbench_measure_{name.lower()} {path}")
        node.GetDisplayNode().SetVisibility(False)


def hidePVLine():
    """The line of the PV slice (made with the moment-0 map) hidden outside
    the PV slice shot."""
    for line in slicer.util.getNodesByClass("vtkMRMLMarkupsLineNode"):
        if line.GetName().startswith("PVSlice") and line.GetDisplayNode() is not None:
            line.GetDisplayNode().SetVisibility(False)


def computeMoments(wb, cube, mask=None):
    """Process > Moments: moment 0, 1 and 2 of the cube, of the voxels of the
    SoFiA mask if given (otherwise above the threshold). With the panel of
    the Workbench, as a user: the maps are shown in its views (not with the
    panel of the Moment maps module, which arranges the views its own way)."""
    wb.inspector.tabs["Process"].click()
    wb.inspector.stepButtons[2].click()
    wait(1.0)
    panel = find("PipelinePanel_AstroMomentMaps")
    parameters = (find("ParametersNodeComboBox", panel).currentNode()
                  or slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLAstroMomentMapsParametersNode"))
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
    """Process > Moments on WEIN069 (voxels of the SoFiA mask): the three
    maps, each in a view of the four views (as after Compute)."""
    wb = fresh()
    cube, _ = openDataset(wb, "WEIN069", "WEIN069_MASK")
    computeMoments(wb, cube, theMask(cube))
    wait(1.0)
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
    wb.inspector.stepButtons[3].click()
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
    """Process > PV slice on WEIN069: the line across the galaxy with the
    tidal tail, along its major axis; the moment-0 map with the line, the
    slice in 3D and the PV slices along the minor and major axes."""
    wb = fresh()
    cube, = openDataset(wb, "WEIN069")
    wb.setViewLayout(2)
    wait(1.0)
    wb.inspector.tabs["Process"].click()
    [button for button in wb.inspector.stepButtons if button.step.name == "PV slice"][0].click()
    wait(2.0)
    panel = slicer.modules.astropvslice.widgetRepresentation()
    for name, value in (("PVSliceRightAscension", 76.15586), ("PVSliceDeclination", 43.30083),
                        ("PVSlicePositionAngle", 8.2), ("PVSliceLength", 3.22)):
        field = find(name, panel)
        field.value = value
        field.editingFinished()
        wait(0.3)
    wait(1.0)
    # the moment-0 map with the line (top left), the cube along the major
    # axis (bottom right; the minor axis bottom left)
    zero = [node for node in slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode")
            if node.GetAttribute("SlicerAstro.DATAMODEL") == "ZEROMOMENTMAP"]
    layoutManager = slicer.app.layoutManager()
    if zero:
        wb.dropNode("Red", zero[-1].GetID())
    layoutManager.sliceWidget("Yellow").mrmlSliceCompositeNode().SetBackgroundVolumeID(cube.GetID())
    layoutManager.sliceWidget("Green").mrmlSliceCompositeNode().SetBackgroundVolumeID(cube.GetID())
    wait(1.0)
    # the PV views keep the slices of the line (a fit would centre them)
    wb.fitSliceView(layoutManager.sliceWidget("Red").mrmlSliceNode())
    wb.setActiveView("Yellow")
    zoom3D(1.3, azimuth=0, elevation=10)
    render(3.0)
    save("workbench_pvslice")


def shot_model():
    """Model: a tilted-ring fit with 3DBarolo of the disk of NGC 2403 (a
    regular disk: the rings of the estimate of 3DBarolo)."""
    wb = fresh()
    cube, = openDataset(wb, "NGC2403")
    wb.inspector.tabs["Model"].click()
    wait(2.0)
    # the panel of the Model tab (embedded: it keeps the layout of the
    # Workbench), not the panel of the module
    widget = wb.inspector.modelStep.widget()
    widget.acceptLicence()  # (3D Slicer extension: GPL-2 of 3DBarolo, FFTW)
    logic = slicer.modules.astromodeling.logic()
    parameters = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLAstroModelingParametersNode")
    for operation in (widget.estimate, widget.fit):
        operation()
        begin = time.time()
        while logic.IsOperationRunning() and time.time() < begin + 1800:
            slicer.app.processEvents()
            time.sleep(0.05)
        wait(1.0)
        print("ASTRO-SHOT-MODEL", operation.__name__, logic.GetLastOperationResult(), logic.GetLastError())
        print("ASTRO-SHOT-MODEL-PARAMS", operation.__name__,
              "rings", parameters.GetNumberOfRings(), "radsep", parameters.GetRadSep(),
              "vsys", parameters.GetSystemicVelocity(), "inc", parameters.GetInclination(),
              "pa", parameters.GetPositionAngle(), "vrot", parameters.GetRotationVelocity(),
              "disp", parameters.GetVelocityDispersion(), "distance", parameters.GetDistance())
    table = parameters.GetParamsTableNode()
    if table is not None and table.GetTable() is not None:
        data = table.GetTable()
        names = [data.GetColumnName(c) for c in range(data.GetNumberOfColumns())]
        print("ASTRO-SHOT-MODEL-RINGS", names)
        for r in range(data.GetNumberOfRows()):
            print("ASTRO-SHOT-MODEL-RING", [data.GetValue(r, c).ToString() for c in range(data.GetNumberOfColumns())])
    # Show in views, in the four views: the channel map, the 3D view, and
    # the PV slices along the major and minor axes with the rotation curve
    # (the yellow and green views; the layout set before, as it would reset
    # them); the results of the tab in view
    wb.setViewLayout(2)
    wait(2.0)
    find("ShowResultsButton", widget).click()
    wait(2.0)
    # the middle channel (near the systemic velocity of the disk)
    wb.scrubberBar.scrubber.currentIndex = cube.GetImageData().GetDimensions()[2] // 2
    zoom3D(1.2, azimuth=0, elevation=0)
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
    wb.onDatasetClicked(cube)
    greyData(cube, *moments.values())
    wb.inspector.tabs["Contours"].click()
    section = wb.inspector.contoursWidget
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
    """The Contours tab of the inspector."""
    wb.inspector.tabs["Contours"].click()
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
CONTOURS_CUBE_CHANNEL = 41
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
    arrange(wb)
    zoom3D(1.8, azimuth=-20, elevation=30)
    render(2.0)
    Scenes.saveScene("WEIN069 · moment maps", "Moment 0, velocity field and dispersion.")
    wb.showDrawerPage("scenes")
    wait(1.5)
    save("workbench_scenes")


def shot_figures():
    """The WCS axes and the colour bars of the 2D and 3D views, the
    coordinates chosen in Inspect, the Export tab."""
    wb = fresh()
    cube, = openDataset(wb, "WEIN069")
    wb.setViewLayout(2)
    wait(1.0)
    arrange(wb)
    bars = wb.views.bars
    axes = bars[threeDKey()].wcsAxesButton
    if not axes.checked:
        axes.click()
    wb.setActiveView(threeDKey())
    zoom3D(1.0, azimuth=-35, elevation=15)
    render(2.0)
    wb.inspector.tabs["Export"].click()
    panel = wb.inspector.exportPanel
    panel.kind.setCurrentIndex(panel.MOVIE)
    panel.cameraPath.setCurrentIndex(2)
    wait(1.0)
    save("workbench_export")

    # the slice and the 3D view side by side, with their colour bars
    for bar in (bars[threeDKey()], bars["Red"]):
        if not bar.colorBar.checked:
            bar.colorBar.click()
    zoom3D(0.88, azimuth=-20, elevation=15)
    render(2.0)
    views = slicer.app.layoutManager().viewport()
    path = os.path.join(OUT, "workbench_axes.png")
    views.grab(qt.QRect(0, 0, views.width, views.height // 2)).save(path)
    print(f"ASTRO-SHOT workbench_axes {path}")
    for bar in (bars[threeDKey()], bars["Red"]):
        bar.colorBar.click()

    # other coordinates chosen in Inspect
    wb.inspector.tabs["Inspect"].click()
    for name, choice in (("InfoSkyFrame", "Galactic"), ("InfoSpectralAxis", "Optical velocity")):
        control = find(name, wb.inspector)
        index = control.findText(choice)
        if index < 0:
            raise RuntimeError(f"{name}: no {choice}")
        control.setCurrentIndex(index)
    # (longer numbers: more room around the cube)
    zoom3D(0.75, azimuth=-20, elevation=15)
    wait(1.0)
    render(1.0)
    save("workbench_coordinates")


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


def repeatedCube(source, target, times):
    """A FITS cube repeated along its first two axes: a larger one."""
    with open(source, "rb") as file:
        header = b""
        while not header.rstrip(b" ").endswith(b" END"):
            header += file.read(2880)
        cards = [header[i:i + 80] for i in range(0, len(header), 80)]
        sizes = {card[:8].strip(): int(card[10:30]) for card in cards if card[:5] == b"NAXIS" and card[5:6] != b" "}
        nx, ny, nz = (sizes[b"NAXIS%d" % axis] for axis in (1, 2, 3))
        data = np.fromfile(file, ">f4", nx * ny * nz).reshape(nz, ny, nx)
    for i, card in enumerate(cards):
        for axis, size in ((1, nx), (2, ny)):
            if card[:8] == b"NAXIS%d  " % axis:
                cards[i] = (b"NAXIS%d  = %20d" % (axis, size * times)).ljust(80)
    with open(target, "wb") as file:
        file.write(b"".join(cards))
        for plane in data:
            file.write(np.tile(plane, (times, times)).tobytes())
        file.write(b"\0" * (-(data.nbytes * times ** 2) % 2880))


def shot_bricks():
    """Cubes larger than the graphics memory: the row of the settings,
    NGC2403 rendered from bricks, and the progress of the preparation for a
    larger cube (NGC2403 repeated, 600 MB, with 0.5 GB set)."""
    wb = fresh()
    page = slicer.app.property("SlicerAstroPageHost").showSettings(mainWindow())
    wait(1.0)
    row = find("SettingsGPUMemory")
    area = row.parent()
    while area is not None and not hasattr(area, "ensureWidgetVisible"):
        area = area.parent()
    if area is not None:
        area.ensureWidgetVisible(row, 0, 200)
    wait(0.5)
    saveRegion("workbench_settings_memory", [row.parent()], margin=10)
    page.closePage()
    wait(0.5)

    slicer.app.layoutManager().setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutOneUp3DView)
    openDataset(wb, "NGC2403")
    bar = wb.views.bars.get(threeDKey())
    mapper = bar.volumeMapper()
    zoom3D(1.5, azimuth=30, elevation=25)
    render(0.5)
    # after the changes of the view, which set it back to automatic
    mapper.SetOutOfCoreMode(mapper.OutOfCoreOn)
    begin = time.time()
    while (not mapper.GetOutOfCoreActive() or mapper.GetOutOfCoreBuilding()
           or mapper.GetOutOfCoreRefinementPending()) and time.time() - begin < 60:
        render(0.1)
    render(1.0)
    save("workbench_bricks")

    path = os.path.join(slicer.app.temporaryPath, "Survey.fits")
    settings = slicer.qSlicerAstroSettingsPage()
    shots = []

    def watch(caller, event):
        if not shots and bar.buildProgress is not None and 0.3 < bar.buildProgress < 0.9:
            shots.append(bar.grab())
    window = bar.threeDWidget.threeDView().renderWindow()
    # after the bar, which follows the same event
    tag = window.AddObserver(vtk.vtkCommand.EndEvent, watch, -1.0)
    try:
        settings.setGPUMemoryMegabytes(512)
        cache = slicer.mrmlScene.GetCacheManager().GetRemoteCacheDirectory()
        repeatedCube(os.path.join(cache, "NGC2403.fits"), path, 4)
        slicer.util.loadVolume(path)
        begin = time.time()
        while not shots and time.time() - begin < 30:
            wait(0.05)
        if not shots:
            raise RuntimeError("the preparation of the bricks was not seen")
        target = os.path.join(OUT, "workbench_bricks_progress.png")
        shots[0].save(target)
        print(f"ASTRO-SHOT workbench_bricks_progress {target}")
    finally:
        window.RemoveObserver(tag)
        settings.setGPUMemoryMegabytes(0)
        if os.path.exists(path):
            os.remove(path)


def bricksDrawn(mapper, seconds=90):
    """The cube of the 3D view rendered from bricks, sharp."""
    begin = time.time()
    while (not mapper.GetOutOfCoreActive() or mapper.GetOutOfCoreBuilding()
           or mapper.GetOutOfCoreRefinementPending()):
        if time.time() - begin > seconds:
            raise RuntimeError("the bricks were not drawn")
        render(0.1)
    render(0.5)


def bricksView(wb, *names):
    """One 3D view with the cube, without the letters of the axes."""
    layoutManager = slicer.app.layoutManager()
    layoutManager.setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutOneUp3DView)
    nodes = openDataset(wb, *names)
    threeDView().mrmlViewNode().SetAxisLabelsVisible(False)
    return nodes[0], wb.views.bars.get(threeDKey()).volumeMapper()


def shot_levels():
    """NGC2403 rendered whole, and from bricks at each level of detail (the
    panels of large_cubes_levels)."""
    wb = fresh()
    _, mapper = bricksView(wb, "NGC2403")
    # orthographic: a voxel has the same size on the screen near and far, so
    # one level is drawn at a time
    threeDView().mrmlViewNode().SetRenderMode(slicer.vtkMRMLViewNode.Orthographic)
    wait(0.5)
    zoom3D(1.0, azimuth=30, elevation=25)
    threeDView().cameraNode().GetCamera().Zoom(1.5)
    render(2.0)
    save("levels_whole", threeDView())
    mapper.SetOutOfCoreMode(mapper.OutOfCoreOn)
    # small bricks: a cube of this size has all the levels
    mapper.SetOutOfCoreBrickSize(32)
    wanted, error = 0, 1.0
    while wanted < 5 and error < 1000.0:
        mapper.SetOutOfCoreMaximumScreenSpaceError(error)
        bricksDrawn(mapper)
        levels = (mapper.GetOutOfCoreFinestDrawnLevel(), mapper.GetOutOfCoreCoarsestDrawnLevel())
        print(f"ASTRO-LEVEL error {error:.2f} levels {levels}")
        if levels == (wanted, wanted):
            save(f"levels_{wanted}", threeDView())
            wanted += 1
        error *= 2.0  # one level
    mapper.SetOutOfCoreMaximumScreenSpaceError(1.0)
    if wanted < 5:
        raise RuntimeError(f"level {wanted} was not drawn alone")


def shot_bricksmask():
    """WEIN069 rendered from bricks with its mask: opaque, at half opacity,
    and with a part of a source erased (the panels of large_cubes_mask)."""
    wb = fresh()
    cube, mapper = bricksView(wb, "WEIN069", "WEIN069_MASK")
    mask = theMask(cube)
    display = mask.GetDisplayNode()
    for markups in slicer.util.getNodesByClass("vtkMRMLMarkupsNode"):
        markups.GetDisplayNode().SetVisibility(False)
    display.SetVisibility(False)
    zoom3D(1.7, azimuth=30, elevation=35)
    render(0.5)
    mapper.SetOutOfCoreMode(mapper.OutOfCoreOn)
    bricksDrawn(mapper)
    save("bricksmask_cube", threeDView())
    display.SetVisibility(True)
    display.SetOpacity3D(1.0)
    render(2.0)
    save("bricksmask_opaque", threeDView())
    display.SetOpacity3D(0.5)
    render(2.0)
    save("bricksmask_half", threeDView())
    # the largest source: the half of it on one side erased
    segmentation = mask.GetSegmentation()
    arrays = {i: slicer.util.arrayFromSegmentBinaryLabelmap(mask, i, cube)
              for i in segmentation.GetSegmentIDs()}
    largest = max(arrays, key=lambda i: arrays[i].sum())
    array = arrays[largest].copy()
    columns = np.nonzero(array.any(axis=(0, 1)))[0]
    array[:, :, :int(columns.mean())] = 0
    slicer.util.updateSegmentBinaryLabelmapFromArray(array, mask, largest, cube)
    render(2.0)
    if not mapper.GetOutOfCoreActive():
        raise RuntimeError("the cube is not rendered from bricks")
    save("bricksmask_erased", threeDView())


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


def clickWidget(widget, point):
    """A left click at a point of a widget (as the mouse)."""
    for eventType in (qt.QEvent.MouseButtonPress, qt.QEvent.MouseButtonRelease):
        event = qt.QMouseEvent(eventType, qt.QPointF(point), qt.QPointF(widget.mapToGlobal(point)),
                               qt.Qt.LeftButton, qt.Qt.LeftButton if eventType == qt.QEvent.MouseButtonPress
                               else qt.Qt.NoButton, qt.Qt.NoModifier)
        qt.QApplication.sendEvent(widget, event)
    wait(0.3)


def typeInto(spinBox, value):
    """A value typed in a spin box and confirmed (as with Enter)."""
    spinBox.setFocus()
    spinBox.lineEdit().selectAll()
    spinBox.lineEdit().setText(str(value))
    spinBox.interpretText()
    spinBox.editingFinished()
    wait(0.2)


def saveRegion(name, widgets, margin=12):
    """The part of the main window around some widgets."""
    window = mainWindow()
    left = top = 10 ** 6
    right = bottom = 0
    for widget in widgets:
        x, y, w, h = rect(widget)
        left, top = min(left, x), min(top, y)
        right, bottom = max(right, x + w), max(bottom, y + h)
    pixmap = window.grab()
    ratio = pixmap.devicePixelRatio()
    region = qt.QRect(int((left - margin) * ratio), int((top - margin) * ratio),
                      int((right - left + 2 * margin) * ratio), int((bottom - top + 2 * margin) * ratio))
    path = os.path.join(OUT, name + ".png")
    pixmap.copy(region).save(path)
    print(f"ASTRO-SHOT {name} {path}")
    return path


def shot_subcube():
    """The docs: a part of a cube (NGC 3198) chosen in the Open page by
    clicks and typed ranges, then loaded."""
    wb = fresh()
    # a folder of downloaded cubes (links to the cached sample data)
    folder = os.path.join(os.path.dirname(os.path.abspath(OUT)), "Downloads")
    os.makedirs(folder, exist_ok=True)
    for name in ("NGC3198", "NGC2403", "WEIN069"):
        sample(name)
        target = os.path.join(folder, name + ".fits")
        if not os.path.exists(target):
            os.symlink(os.path.join(os.path.expanduser(CACHE or ""), name + ".fits"), target)
    slicer.mrmlScene.Clear(0)
    wb.refresh()
    wait(0.5)
    find("OpenDataButton").click()
    wait(1.0)
    page = slicer.app.property("SlicerAstroPageHost").showOpen(mainWindow())
    page.setDirectory(folder)
    wait(1.0)
    view = find("AstroOpenFiles")
    model = view.model()
    root = view.rootIndex()
    for row in range(model.rowCount(root)):
        index = model.index(row, 0, root)
        if index.data() == "NGC3198.fits":
            clickWidget(view.viewport(), view.visualRect(index).center())
            break
    wait(1.0)
    # the galaxy (the southern half of the field) and its channels
    for name, value in (("SubCubeFirst0", 30), ("SubCubeLast0", 280), ("SubCubeFirst1", 50),
                        ("SubCubeLast1", 330), ("SubCubeFirst2", 7), ("SubCubeLast2", 88)):
        typeInto(find(name), value)
    view.setFocus()
    wait(1.0)
    print("ASTRO-SHOT-SUBCUBE", find("SubCubeWhole").text, "|", find("SubCubePart").text, "|",
          find("SubCubeVelocities").text, "|", find("AstroOpenButton").text)
    saveRegion("workbench_subcube", [find("AstroOpenFiles"), find("AstroOpenPart"), find("AstroOpenButton")])
    find("AstroOpenButton").click()
    wait(3.0)
    volume = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLAstroVolumeNode")
    if volume is not None:
        print("ASTRO-SHOT-SUBCUBE loaded", volume.GetName(), volume.GetImageData().GetDimensions())
        wb.refresh()
        wait(1.0)
        wb.activate(volume)
        maximumQuality()
        wait(3.0)
        render()
    save("workbench_subcube_loaded")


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
    bar = wb.views.bars[threeDKey()]
    if not bar.isVisible():
        # (never laid out: its picture would be 100 pixels wide)
        raise RuntimeError("the bar of the 3D view is hidden")
    button = bar.vrButton
    pixmap = bar.grab()
    ratio = pixmap.devicePixelRatio()
    painter = qt.QPainter(pixmap)
    painter.setRenderHint(qt.QPainter.Antialiasing)
    pen = qt.QPen(qt.QColor("#f5b84a"))
    pen.setWidthF(2.0)
    painter.setPen(pen)
    # a circle around the button, whole inside the bar
    center = button.mapTo(bar, button.rect.center())
    radius = min(button.height / 2 + 3, center.y() - 0.5, bar.height - center.y() - 1.5)
    painter.drawEllipse(qt.QRectF(center.x() + 0.5 - radius, center.y() + 0.5 - radius,
                                  2 * radius, 2 * radius))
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
    wb.inspector.stepButtons[0].click()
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


def shot_two3dviews():
    """The layout with two 3D views: WEIN069 and its smoothed copy, with the
    same camera."""
    wb = fresh()
    cube, _ = openDataset(wb, "WEIN069", "WEIN069_MASK")
    smoothed = smoothCube(wb, cube)
    wb.onDatasetClicked(cube)
    wait(1.0)
    wb.setMaskShown(theMask(cube), False)
    wb.setViewLayout(5)
    wait(1.0)
    first, second = wb.threeDKeys()
    wb.dropNode(second, smoothed.GetID())
    arrange(wb)
    logic = slicer.vtkSlicerAstroVolumeLogic
    for key in (first, second):
        camera = logic.GetThreeDViewCameraNode(slicer.mrmlScene, wb.viewNodeID(key))
        camera.GetCamera().Zoom(1.15)
        camera.GetCamera().Azimuth(20)
        camera.GetCamera().Elevation(20)
        camera.GetCamera().OrthogonalizeViewUp()
        camera.ResetClippingRange()
    render(3.0)
    save("workbench_two_3d_views", slicer.app.layoutManager().viewport())


def reprojectPanel(wb):
    """Process > Reproject in the inspector, and its parameters."""
    wb.inspector.tabs["Process"].click()
    wb.inspector.stepButtons[6].click()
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
    # (the result is shown in place of its input when it is ready)
    assert result is not None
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
    # (the result is shown in place of its input when it is ready)
    assert result is not None
    wait(1.0)
    arrange(wb, channel=17)
    zoom3D(1.6, azimuth=20, elevation=25)
    render(3.0)
    save("workbench_reproject_mosaic")


#
# the sky search (Virtual Observatory): the Antennae, NGC 4038 (the archives
# answer over the network: the results may differ from one day to another)
#

ANTENNAE = "NGC 4038"


def skyPage(wb):
    """The sky browser of the Workbench (the Sky page) and its widgets."""
    wb.setPage("sky")
    wait(1.5)
    browser = slicer.modules.astrovo.browser()
    browser.setResultsView("cards")
    return browser


def skySearch(browser, target, radius, typeIndex, spectralIndex=0, minimum=None, maximum=None):
    """A search as typed in the search bar, Search clicked; waits for all
    the archives."""
    find("AstroVOTargetEdit", browser).text = target
    find("AstroVORadiusField", browser).value = radius
    find("AstroVOTypeCombo", browser).currentIndex = typeIndex
    find("AstroVOSpectralCombo", browser).currentIndex = spectralIndex
    wait(0.3)
    if minimum is not None:
        find("AstroVOSpectralMinimumField", browser).value = minimum
        find("AstroVOSpectralMaximumField", browser).value = maximum
    done = {"search": None}
    callback = lambda search: done.update(search=search)
    browser.connect("searchFinished(int)", callback)
    find("AstroVOSearchButton", browser).click()
    begin = time.time()
    while done["search"] is None and time.time() - begin < 300:
        wait(0.5)
    browser.disconnect("searchFinished(int)", callback)
    # the pictures of the cards (jobs of their own)
    browser.jobManager().waitForIdle(120000)
    wait(3.0)
    return done["search"]


def skyResult(browser, service, match):
    """The first result of a service whose collection or target is match."""
    database = browser.database()
    for result in browser.resultIds():
        row = database.result(result)
        if row.get("service") == service and match in (row.get("obs_collection") or "") + (row.get("target_name") or ""):
            return result
    return -1


def skyShowResult(browser, result):
    browser.showResult(result)
    begin = time.time()
    while time.time() - begin < 60 and browser.database().result(result).get("products_status") not in ("done", "failed"):
        wait(0.5)
    wait(1.5)


def skyWaitImport(browser):
    """Waits for the downloads and the import into the scene."""
    browser.jobManager().waitForIdle(600000)
    wait(3.0)


def shot_skysearch():
    """CO(2-1) cubes of the Antennae (ALMA): the results, the details of a
    JVO ALMA cube; then the cube downloaded and opened."""
    wb = fresh()
    browser = skyPage(wb)
    skySearch(browser, ANTENNAE, 3.0, 0, 2, 229.0, 231.0)
    result = skyResult(browser, "JVO ALMA", "Antennae North")
    skyShowResult(browser, result)
    save("sky_results")
    find("AstroVODownloadButton", browser).click()
    skyWaitImport(browser)
    wb.setPage(None)
    wb.setViewLayout(2)
    wait(1.0)
    arrange(wb, channel=40)
    zoom3D(1.4, azimuth=20, elevation=20)
    render(3.0)
    save("sky_alma_cube")


def shot_skycutout():
    """Hα of the Antennae: the MUSE survey cube of the CDS, its cutout card;
    then the cutout in the views."""
    wb = fresh()
    browser = skyPage(wb)
    skySearch(browser, ANTENNAE, 3.0, 0, 3, 0.657, 0.663)
    result = skyResult(browser, "CDS", "MUSE")
    skyShowResult(browser, result)
    find("AstroVOCutoutToggle", browser).checked = True
    wait(1.0)
    find("AstroVOCutoutRadiusField", browser).value = 1.0
    wait(0.5)
    # the details scrolled to the cutout card (its fields and its button)
    find("AstroVODetailsArea", browser).ensureWidgetVisible(find("AstroVOCutoutButton", browser), 0, 20)
    wait(0.5)
    save("sky_cutout")
    find("AstroVOCutoutButton", browser).click()
    skyWaitImport(browser)
    wb.setPage(None)
    wb.setViewLayout(2)
    wait(1.0)
    arrange(wb, channel=21)
    zoom3D(1.4, azimuth=20, elevation=20)
    render(3.0)
    save("sky_muse_cube")


def shot_skyimages():
    """Survey images around the Antennae (the CDS): the cards."""
    wb = fresh()
    browser = skyPage(wb)
    skySearch(browser, ANTENNAE, 4.0, 1)
    result = skyResult(browser, "CDS", "DSS2 Red")
    skyShowResult(browser, result)
    find("AstroVOCutoutToggle", browser).checked = True
    wait(1.0)
    save("sky_images")


def shot_skypages():
    """The Activity and Archives tabs, the History panel (after the searches
    of the shots above)."""
    wb = fresh()
    browser = skyPage(wb)
    find("AstroVOHistoryButton", browser).click()
    wait(1.5)
    save("sky_history")
    find("AstroVOHistoryButton", browser).click()
    wait(1.0)
    find("AstroVOJobsButton", browser).click()
    wait(1.5)
    save("sky_activity")
    # the archives, above the Storage card (it shows the path of the VO
    # folder of the machine)
    find("AstroVOServicesButton", browser).click()
    wait(1.5)
    storage = find("AstroVOStorageCard", browser)
    bottom = storage.mapTo(mainWindow(), qt.QPoint(0, 0)).y() - 8
    path = os.path.join(OUT, "sky_archives.png")
    mainWindow().grab(qt.QRect(0, 0, mainWindow().width, bottom)).save(path)
    print(f"ASTRO-SHOT sky_archives {path}")
    find("AstroVOResultsTab", browser).click()


def shot_samp():
    """SAMP with TOPCAT and Aladin (ASTRO_SHOTS_SAMP=1: both already run on
    the display, with the same home and so the same hub): WEIN069 to Aladin,
    its SoFiA catalogue to TOPCAT, Aladin pointed at its largest galaxy; the SAMP tab,
    then the whole screen (ASTRO_SHOTS_SAMP_SCREEN: the screen picture,
    taken by ImageMagick's import, once the file ASTRO_SHOTS_SAMP_READY exists if set)."""
    if not os.environ.get("ASTRO_SHOTS_SAMP"):
        print("ASTRO-SHOT-SKIPPED samp (ASTRO_SHOTS_SAMP not set)")
        return
    import subprocess
    wb = fresh()
    mainWindow().move(0, 0)
    cube, _ = openDataset(wb, "WEIN069", "WEIN069_MASK")
    samp = slicer.modules.astrovo.samp()
    if not samp.isConnected():
        samp.connectToHub(False)
        samp.waitForState("connected", 30000)
    begin = time.time()
    while time.time() - begin < 60:
        names = " ".join(str(client.get("name", "")).lower() for client in samp.clients())
        if "topcat" in names and "aladin" in names:
            break
        wait(1.0)
    print("ASTRO-SHOT-SAMP clients", [client.get("name") for client in samp.clients()])
    samp.waitForRequest(samp.sendNode(cube), 60000)
    catalogues = [node for node in slicer.util.getNodesByClass("vtkMRMLTableNode") if "catalogue" in node.GetName()]
    if catalogues:
        samp.waitForRequest(samp.sendNode(catalogues[0]), 60000)
    wait(8.0)
    # Aladin at the largest galaxy (SoFiA J050439.39+431804.7)
    samp.waitForRequest(samp.pointAt(76.16413, 43.30131), 30000)
    wait(5.0)
    wb.setPage("sky")
    wait(1.0)
    browser = slicer.modules.astrovo.browser()
    find("AstroVOSampButton", browser).click()
    wait(2.0)
    save("samp_tab")
    screen = os.environ.get("ASTRO_SHOTS_SAMP_SCREEN")
    if screen:
        wait(3.0)
        # ASTRO_SHOTS_SAMP_READY: a file the script arranging the other applications writes when they are ready
        ready = os.environ.get("ASTRO_SHOTS_SAMP_READY")
        begin = time.time()
        while ready and not os.path.exists(ready) and time.time() - begin < 300:
            wait(1.0)
        subprocess.run(["import", "-window", "root", screen], check=False)
        print(f"ASTRO-SHOT samp_screen {screen}")


SHOTS = [shot_home, shot_overview, shot_hero, shot_mask, shot_cloudlasso, shot_sources, shot_measure, shot_measurements, shot_moments, shot_profiles,
         shot_pvslice, shot_contours, shot_contourscube, shot_contoursdss, shot_scenes, shot_figures, shot_light, shot_bricks, shot_levels, shot_bricksmask, shot_about, shot_subcube, shot_vr, shot_vrmask,
         shot_vrbutton, shot_errorlog, shot_vrpanel, shot_model, shot_products, shot_two3dviews, shot_reprojectgalactic,
         shot_reprojectmosaic, shot_skysearch, shot_skycutout, shot_skyimages, shot_skypages, shot_samp]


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
