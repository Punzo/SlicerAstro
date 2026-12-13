"""Icons of the 3D colour functions (AstroVolume/Resources/Icons/Presets).

Every preset is rendered on WEIN069 at the maximum quality, with the same
camera (tilted to show the depth of the cube), and the icons are the same
square around the galaxy WEIN069, 192 pixels. Run it in SlicerAstroApp (or 3D
Slicer with SlicerAstro), e.g. on a virtual display with its own settings:

    XDG_CONFIG_HOME=/tmp/astro-icons/config QT_QPA_PLATFORM=xcb \\
    xvfb-run -a -s "-screen 0 1920x1200x24" SlicerAstro --no-splash --python-script make_preset_icons.py

ASTRO_ICONS=folder writes the icons there instead of the source tree.
"""

import os
import re
import time
import traceback

import numpy as np
import qt
import vtk

import slicer

SOURCE = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
RESOURCES = os.path.join(SOURCE, "AstroVolume", "Resources")
OUT = os.environ.get("ASTRO_ICONS", os.path.join(RESOURCES, "Icons", "Presets"))
SIZE = 192
AZIMUTH, ELEVATION = 30.0, 25.0
MAXIMUM_QUALITY = 2
# the preset whose render finds the galaxy (one opaque surface)
FRAMING_PRESET = "Surface at 3σ · white"


def wait(seconds=0.5):
    end = time.time() + seconds
    while time.time() < end:
        slicer.app.processEvents()
        time.sleep(0.01)


def iconFiles():
    """Preset name -> icon file, from the aliases of the resources."""
    with open(os.path.join(RESOURCES, "qSlicerAstroVolumeModule.qrc"), encoding="utf-8") as qrc:
        return {alias: os.path.basename(path) for alias, path in
                re.findall(r'<file alias="([^"]+)">Icons/Presets/([^<]+)</file>', qrc.read())}


def threeDWidget():
    layoutManager = slicer.app.layoutManager()
    for index in range(layoutManager.threeDViewCount):
        widget = layoutManager.threeDWidget(index)
        if not widget.mrmlViewNode().IsA("vtkMRMLVirtualRealityViewNode") and widget.isVisible():
            return widget
    return None


def grab(view):
    """The 3D view as an RGB array (rows from the top)."""
    view.forceRender()
    wait(0.2)
    grabber = vtk.vtkWindowToImageFilter()
    grabber.SetInput(view.renderWindow())
    grabber.ReadFrontBufferOff()
    grabber.ShouldRerenderOn()
    grabber.Update()
    image = grabber.GetOutput()
    width, height, _ = image.GetDimensions()
    scalars = vtk.util.numpy_support.vtk_to_numpy(image.GetPointData().GetScalars())
    return scalars.reshape(height, width, -1)[::-1, :, :3].copy()


def galaxySquare(rgb):
    """The square around the largest structure of the render: the columns of
    the blurred render brighter than the background, split at the gaps."""
    gray = rgb.astype(float).mean(axis=2)
    background = gray[2, 2]
    kernel = np.ones(25) / 25.0
    blurred = np.apply_along_axis(lambda row: np.convolve(row, kernel, mode="same"), 1, gray)
    blurred = np.apply_along_axis(lambda col: np.convolve(col, kernel, mode="same"), 0, blurred)
    mask = blurred > background + 35
    columns = np.nonzero(mask.any(axis=0))[0]
    segments = np.split(columns, np.nonzero(np.diff(columns) > 20)[0] + 1)
    largest = max(segments, key=lambda segment: mask[:, segment[0]:segment[-1] + 1].sum())
    rows = np.nonzero(mask[:, largest[0]:largest[-1] + 1].any(axis=1))[0]
    x0, x1, y0, y1 = largest[0], largest[-1], rows[0], rows[-1]
    side = max(x1 - x0, y1 - y0) * 1.12
    cx, cy = (x0 + x1) / 2.0, (y0 + y1) / 2.0
    return [int(round(value)) for value in (cx - side / 2, cy - side / 2, cx + side / 2, cy + side / 2)]


def writeIcon(rgb, square, path):
    """The square of the render (the background outside the view), resized
    with a Lanczos filter, as an RGBA PNG."""
    x0, y0, x1, y1 = square
    crop = np.empty((y1 - y0, x1 - x0, 3), dtype=np.uint8)
    crop[:] = rgb[2, 2]
    height, width = rgb.shape[:2]
    sx0, sy0, sx1, sy1 = max(x0, 0), max(y0, 0), min(x1, width), min(y1, height)
    crop[sy0 - y0:sy1 - y0, sx0 - x0:sx1 - x0] = rgb[sy0:sy1, sx0:sx1]
    image = vtk.vtkImageData()
    image.SetDimensions(crop.shape[1], crop.shape[0], 1)
    rgba = np.concatenate([crop, np.full(crop.shape[:2] + (1,), 255, dtype=np.uint8)], axis=2)
    array = vtk.util.numpy_support.numpy_to_vtk(rgba[::-1].reshape(-1, 4), deep=True)
    array.SetNumberOfComponents(4)
    image.GetPointData().SetScalars(array)
    interpolator = vtk.vtkImageSincInterpolator()
    interpolator.SetWindowFunctionToLanczos()
    interpolator.AntialiasingOn()
    resize = vtk.vtkImageResize()
    resize.SetInputData(image)
    resize.SetOutputDimensions(SIZE, SIZE, 1)
    resize.SetInterpolator(interpolator)
    writer = vtk.vtkPNGWriter()
    writer.SetFileName(path)
    writer.SetInputConnection(resize.GetOutputPort())
    writer.Write()


def main():
    import vtk.util.numpy_support  # noqa: F401
    import AstroSampleData

    os.makedirs(OUT, exist_ok=True)
    files = iconFiles()
    mainWindow = slicer.util.mainWindow()
    mainWindow.resize(1900, 1180)
    layoutManager = slicer.app.layoutManager()
    layoutManager.setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutOneUp3DView)
    volume = AstroSampleData.AstroSampleDataLogic().downloadSample("WEIN069")
    wait(2)
    # only the 3D view in the window: the largest render
    for widget in mainWindow.findChildren(qt.QDockWidget) + mainWindow.findChildren(qt.QToolBar):
        widget.hide()
    layoutManager.setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutOneUp3DView)
    wait(1)
    widget = threeDWidget()
    view = widget.threeDView()
    viewNode = widget.mrmlViewNode()
    viewNode.SetBoxVisible(False)
    viewNode.SetAxisLabelsVisible(False)
    viewNode.SetOrientationMarkerType(slicer.vtkMRMLAbstractViewNode.OrientationMarkerTypeNone)
    viewNode.SetVolumeRenderingQuality(MAXIMUM_QUALITY)

    logic = slicer.modules.astrovolume.logic()
    renders = {}
    for preset in slicer.util.getNodesByClass("vtkMRMLVolumePropertyNode", logic.GetPresetsScene()):
        name = preset.GetName()
        if name not in files:
            print(f"no icon file for the preset {name}")
            continue
        logic.ApplyPreset(volume, preset, True)
        logic.SetVolumeRenderingQuality(volume, MAXIMUM_QUALITY)
        wait(0.5)
        view.resetFocalPoint()
        view.resetCamera()
        camera = view.cameraNode().GetCamera()
        camera.Azimuth(AZIMUTH)
        camera.Elevation(ELEVATION)
        camera.OrthogonalizeViewUp()
        view.cameraNode().ResetClippingRange()
        view.cameraNode().Modified()
        wait(1.0)
        renders[name] = grab(view)

    square = galaxySquare(renders[FRAMING_PRESET])
    for name, rgb in renders.items():
        path = os.path.join(OUT, files[name])
        writeIcon(rgb, square, path)
        print(f"{name}: {path}")


try:
    main()
except Exception:
    traceback.print_exc()
slicer.util.exit(0)
