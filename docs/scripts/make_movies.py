# Two movies of WEIN069 with the Screen Capture module: a full turn of the
# 3D view, and the channel maps from the first channel to the last one.
# ffmpeg makes the video from the frames: install it (Linux: the ffmpeg
# package; macOS: Homebrew) or choose it in the Screen Capture module
# (Windows: it can download it).
import os

import AstroSampleData
import ScreenCapture

cube = AstroSampleData.AstroSampleDataLogic().downloadSample("WEIN069")
slicer.modules.astrovolume.logic().SetVolumeRenderingQuality(cube, 2)

outputDir = os.path.join(os.path.expanduser("~"), "SlicerAstro", "Movies")
capture = ScreenCapture.ScreenCaptureLogic()
if not capture.isFfmpegPathValid():
    capture.findFfmpeg()

layoutManager = slicer.app.layoutManager()


def threeDWidget():
    """The 3D view of the layout. (With SlicerVirtualReality the layout
    manager also holds the hidden view of the headset: threeDWidget(0) may be
    that one.)"""
    layoutManager = slicer.app.layoutManager()
    for index in range(layoutManager.threeDViewCount):
        widget = layoutManager.threeDWidget(index)
        if widget.mrmlViewNode().IsA("vtkMRMLViewNode") and not widget.mrmlViewNode().IsA(
                "vtkMRMLVirtualRealityViewNode") and widget.isVisible():
            return widget
    return None



def showLayout(layout):
    """A layout, its views drawn before the capture starts."""
    layoutManager.setLayout(layout)
    for _ in range(10):
        slicer.app.processEvents()
    if threeDWidget() is not None:
        threeDWidget().threeDView().forceRender()
    for name in layoutManager.sliceViewNames():
        layoutManager.sliceWidget(name).sliceView().forceRender()
    slicer.app.processEvents()


# 1. A full turn of the 3D view, 120 frames (one every 3 degrees), 30 per second
showLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutOneUp3DView)
viewNode = threeDWidget().mrmlViewNode()
view = threeDWidget().threeDView()
view.resetFocalPoint()
view.resetCamera()
view.cameraNode().GetCamera().Elevation(20)
view.cameraNode().GetCamera().OrthogonalizeViewUp()
capture.capture3dViewRotation(viewNode, -180, 180, 120, ScreenCapture.AXIS_YAW, outputDir, "rotation_%05d.png")
capture.createVideo(30, "-codec libx264 -preset slower -pix_fmt yuv420p", outputDir, "rotation_%05d.png",
                    "WEIN069_rotation.mp4")
capture.deleteTemporaryFiles(outputDir, "rotation_%05d.png", 120)

# 2. The channel maps: the red view (the sky plane) through all the channels
showLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutOneUpRedSliceView)
sliceNode = layoutManager.sliceWidget("Red").mrmlSliceNode()
sliceLogic = layoutManager.sliceWidget("Red").sliceLogic()
bounds = [0.0] * 6
sliceLogic.GetLowestVolumeSliceBounds(bounds)
channels = cube.GetImageData().GetDimensions()[2]
capture.captureSliceSweep(sliceNode, bounds[4], bounds[5], channels, outputDir, "channels_%05d.png")
capture.createVideo(10, "-codec libx264 -preset slower -pix_fmt yuv420p", outputDir, "channels_%05d.png",
                    "WEIN069_channels.mp4")
capture.deleteTemporaryFiles(outputDir, "channels_%05d.png", channels)
print("movies in", outputDir)
