# Rotate the 3D view: the camera turned step by step, then the spin of the
# view (it turns on its own until it is stopped).
import time

import AstroSampleData

cube = AstroSampleData.AstroSampleDataLogic().downloadSample("WEIN069")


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


# a layout with a 3D view (the four views)
slicer.app.layoutManager().setLayout(slicer.vtkMRMLLayoutNode.SlicerLayoutFourUpView)
slicer.app.processEvents()
view = threeDWidget().threeDView()
viewNode = threeDWidget().mrmlViewNode()

# the best rendering of the cube (0 adaptive, 1 normal, 2 maximum)
slicer.modules.astrovolume.logic().SetVolumeRenderingQuality(cube, 2)

# the camera: in front of the sky plane, then a quarter turn about the
# vertical axis (north), 2 degrees at a time, and 30 degrees up
view.resetFocalPoint()
view.resetCamera()
camera = view.cameraNode().GetCamera()
for step in range(45):
    camera.Azimuth(2)
    view.forceRender()
    slicer.app.processEvents()
camera.Elevation(30)
camera.OrthogonalizeViewUp()
view.cameraNode().Modified()

# the spin of the view: 2 degrees per frame about the vertical axis, for 5 s
viewNode.SetAnimationMode(slicer.vtkMRMLViewNode.Spin)
viewNode.SetSpinDirection(slicer.vtkMRMLViewNode.YawLeft)
viewNode.SetSpinDegrees(2.0)
end = time.time() + 5
while time.time() < end:
    slicer.app.processEvents()
    time.sleep(0.01)
viewNode.SetAnimationMode(slicer.vtkMRMLViewNode.Off)
