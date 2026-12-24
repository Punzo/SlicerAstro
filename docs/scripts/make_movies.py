# Two movies of WEIN069: the camera around the 3D view, and the channel maps
# from the first channel to the last one. They are written in the folder of
# the figures (Settings > Figures, by default SlicerAstro/Figures in the home
# folder). MP4 and GIF files need FFmpeg: SlicerAstroApp has it, in 3D Slicer
# the Export tab of the Workbench installs it.
import AstroSampleData

cube = AstroSampleData.AstroSampleDataLogic().downloadSample("WEIN069")
slicer.modules.astrovolume.logic().SetVolumeRenderingQuality(cube, 2)
layoutManager = slicer.app.layoutManager()

maker = slicer.qSlicerAstroMovieMaker()
maker.connect("finished(QString)", lambda path: print("written:", path))
maker.connect("failed(QString)", lambda reason: print("not written:", reason))
maker.format = "mp4"  # or "gif", or "png": a folder with a picture for each frame
maker.width = 1920


def threeDView():
    """The 3D view of the layout. (With SlicerVirtualReality the layout
    manager also holds the hidden view of the headset: threeDWidget(0) may be
    that one.)"""
    for index in range(layoutManager.threeDViewCount):
        widget = layoutManager.threeDWidget(index)
        if not widget.mrmlViewNode().IsA("vtkMRMLVirtualRealityViewNode") and widget.isVisible():
            return widget.threeDView()
    return None


def showLayout(layout):
    """A layout, with its views at their size before the movie starts."""
    layoutManager.setLayout(layout)
    for _ in range(10):
        slicer.app.processEvents()


# 1. The 3D view: once around the data, 8 seconds
showLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutOneUp3DView)
view = threeDView()
view.resetFocalPoint()
view.cameraNode().GetCamera().Elevation(20)
view.cameraNode().GetCamera().OrthogonalizeViewUp()
maker.cameraPath = "horizontal"  # or "vertical", or "cinematic"
maker.cameraDuration = 8
maker.cameraFrameRate = 30
if maker.start(view):
    maker.waitForFinished()

# 2. The channel maps: all the slices of the red view (the sky plane)
showLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutOneUpRedSliceView)
maker.slicesPerSecond = 10
if maker.start(layoutManager.sliceWidget("Red").sliceView()):
    maker.waitForFinished()
