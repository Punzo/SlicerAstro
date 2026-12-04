"""The mask brush in the headset: the right trigger held paints (or erases)
the selected segment of the mask with a sphere at the tip of the right
controller.

It works through the Paint effect of the Segment Editor of the Mask tab
(modifySelectedSegmentByLabelmap, as every effect does): the segment
selected there, the masking settings of the editor (e.g. only where the
source is above a threshold, or not over other segments) and undo, as on
the desktop. The size of the brush is in pixels of the data (a radius in
voxels, as the sizes of the Mask tab), drawn at the tip in the voxel
geometry of the data: what is seen is what is painted.
"""

import math

import numpy as np
import qt
import slicer
import vtk

# the sizes of the brush (radius in voxels of the data) and the first one
BRUSH_RADII_PX = (1, 2, 3, 5, 8, 12, 20)
DEFAULT_RADIUS_INDEX = 3
# the brush in front of the controller, along the ray (m)
TIP_M = 0.06
# a dab every DAB_MS while the trigger is held, if the brush moved
DAB_MS = 60
MIN_MOVE = 0.3  # of the radius

MODES = ("off", "paint", "erase")
COLORS = {"paint": (1.0, 0.72, 0.25), "erase": (1.0, 0.35, 0.35)}


def worldBrush(labelmap, center, radius):
    """The voxels of a labelmap (vtkOrientedImageData) inside a sphere of
    `radius` voxels centred at a world point: a boolean array (k, j, i) of
    the box around it, and the box [i0, i1, j0, j1, k0, k1] (None, None
    outside of the labelmap)."""
    worldToImage = vtk.vtkMatrix4x4()
    labelmap.GetWorldToImageMatrix(worldToImage)
    imageToWorld = vtk.vtkMatrix4x4()
    labelmap.GetImageToWorldMatrix(imageToWorld)
    c = worldToImage.MultiplyPoint(list(center) + [1.0])[:3]
    r = [float(radius)] * 3
    extent = labelmap.GetExtent()
    box = []
    for axis in range(3):
        low = max(extent[2 * axis], int(math.floor(c[axis] - r[axis])))
        high = min(extent[2 * axis + 1], int(math.ceil(c[axis] + r[axis])))
        if low > high:
            return None, None
        box += [low, high]
    k, j, i = np.meshgrid(np.arange(box[4], box[5] + 1), np.arange(box[2], box[3] + 1),
                          np.arange(box[0], box[1] + 1), indexing="ij")
    inside = ((i - c[0]) / max(r[0], 1e-6)) ** 2 + ((j - c[1]) / max(r[1], 1e-6)) ** 2 \
        + ((k - c[2]) / max(r[2], 1e-6)) ** 2 <= 1.0
    if not inside.any():
        return None, None
    return inside, box


class VRBrush:
    """The brush of a session (VRControls: the panel and the trigger)."""

    def __init__(self):
        self.mode = "off"
        self.radiusIndex = DEFAULT_RADIUS_INDEX
        self.editorControl = None
        self.renderWindow = None
        self.renderer = None
        self.actor = None
        self.sphere = None
        self.stroking = False
        self.lastDab = None
        self.message = ""
        # voxels of the data to world (the 3x3 of IJK to RAS of the data)
        self.voxelToWorld = None
        self.timer = qt.QTimer()
        self.timer.setInterval(DAB_MS)
        self.timer.connect("timeout()", self.dab)

    # ------------------------------------------------------------------
    def setEditorControl(self, editor):
        """editor(): the Segment Editor on the mask of the data shown (a
        segment selected), or None."""
        self.editorControl = editor

    def editor(self):
        try:
            return self.editorControl() if self.editorControl is not None else None
        except Exception:  # noqa: BLE001 - no data, no mask
            import traceback
            traceback.print_exc()
            return None

    @property
    def radiusPx(self):
        return BRUSH_RADII_PX[self.radiusIndex]

    def updateGeometry(self, editor=None):
        """The voxels of the data edited (its source volume), for the sphere
        at the tip and the spacing of the dabs."""
        editor = editor if editor is not None else self.editor()
        volume = editor.sourceVolumeNode() if editor is not None else None
        if volume is None:
            self.voxelToWorld = None
            return
        matrix = vtk.vtkMatrix4x4()
        volume.GetIJKToRASMatrix(matrix)
        self.voxelToWorld = [[matrix.GetElement(row, column) for column in range(3)] for row in range(3)]

    def voxelSize(self):
        """The mean size of a voxel (world), 1 if unknown."""
        if self.voxelToWorld is None:
            return 1.0
        return sum(math.sqrt(sum(self.voxelToWorld[row][axis] ** 2 for row in range(3))) for axis in range(3)) / 3

    def setMode(self, mode):
        self.mode = mode if mode in MODES else "off"
        if self.mode == "off":
            self.endStroke()
        self.message = ""
        if self.mode != "off":
            editor = self.editor()
            if editor is None:
                self.message = "no mask: show a dataset"
            self.updateGeometry(editor)
        self.updateActor()

    def bigger(self):
        self.radiusIndex = min(self.radiusIndex + 1, len(BRUSH_RADII_PX) - 1)
        self.updateActor()

    def smaller(self):
        self.radiusIndex = max(self.radiusIndex - 1, 0)
        self.updateActor()

    def segmentName(self):
        editor = self.editor() if self.mode != "off" else None
        if editor is None:
            return ""
        segmentation = editor.segmentationNode()
        segmentID = editor.currentSegmentID()
        segment = segmentation.GetSegmentation().GetSegment(segmentID) if segmentation and segmentID else None
        return segment.GetName() if segment is not None else ""

    def label(self):
        """The row of the panel: the mode and the segment edited."""
        if self.mode == "off":
            return "Mask brush"
        if self.message:
            return f"{self.mode.capitalize()} · {self.message}"
        name = self.segmentName()
        return f"{self.mode.capitalize()} · {name}" if name else self.mode.capitalize()

    def undo(self):
        editor = self.editor()
        if editor is not None:
            editor.undo()

    # ------------------------------------------------------------------
    def install(self, renderWindow):
        self.remove()
        self.renderWindow = renderWindow
        self.renderer = renderWindow.GetRenderers().GetFirstRenderer()
        self.sphere = vtk.vtkSphereSource()
        self.sphere.SetThetaResolution(32)
        self.sphere.SetPhiResolution(24)
        mapper = vtk.vtkPolyDataMapper()
        mapper.SetInputConnection(self.sphere.GetOutputPort())
        self.actor = vtk.vtkActor()
        self.actor.SetMapper(mapper)
        self.actor.SetPickable(False)
        self.actor.SetObjectName("AstroVRBrush")
        self.actor.GetProperty().SetOpacity(0.35)
        self.actor.SetVisibility(False)
        self.renderer.AddActor(self.actor)

    def remove(self):
        self.endStroke()
        if self.renderer is not None and self.actor is not None:
            self.renderer.RemoveActor(self.actor)
        self.renderer = None
        self.renderWindow = None
        self.actor = None
        self.sphere = None

    def tip(self):
        """The centre of the brush (world): in front of the right
        controller along its ray, or None when it is not tracked."""
        if self.renderWindow is None:
            return None
        deviceToWorld = vtk.vtkMatrix4x4()
        if not self.renderWindow.GetDeviceToWorldMatrixForDevice(vtk.vtkEventDataDevice.RightController,
                                                                 deviceToWorld):
            return None
        # the columns of the matrix are scaled by the physical scale: the
        # -z column is TIP_M along the ray per metre
        return [deviceToWorld.GetElement(row, 3) - TIP_M * deviceToWorld.GetElement(row, 2) for row in range(3)]

    def updateActor(self):
        """Before each frame: the sphere at the tip, in the colour of the
        mode."""
        if self.actor is None:
            return
        tip = self.tip() if self.mode != "off" else None
        self.actor.SetVisibility(tip is not None and self.voxelToWorld is not None)
        if tip is None or self.voxelToWorld is None:
            return
        # a sphere of radiusPx voxels, in the voxels of the data
        self.sphere.SetCenter(0.0, 0.0, 0.0)
        self.sphere.SetRadius(self.radiusPx)
        matrix = vtk.vtkMatrix4x4()
        for row in range(3):
            for column in range(3):
                matrix.SetElement(row, column, self.voxelToWorld[row][column])
            matrix.SetElement(row, 3, tip[row])
        self.actor.SetUserMatrix(matrix)
        self.actor.GetProperty().SetColor(*COLORS[self.mode])
        self.actor.GetProperty().SetOpacity(0.55 if self.stroking else 0.3)

    # ------------------------------------------------------------------
    def startStroke(self):
        """The trigger pressed (not on the panel): a stroke, undone at once
        by Undo."""
        if self.mode == "off":
            return False
        editor = self.editor()
        effect = editor.effectByName("Paint") if editor is not None else None
        if effect is None:
            self.message = "no mask: show a dataset"
            return False
        effect.saveStateForUndo()
        self.updateGeometry(editor)
        self.stroking = True
        self.lastDab = None
        self.dab()
        self.timer.start()
        return True

    def endStroke(self):
        self.timer.stop()
        self.stroking = False
        self.lastDab = None

    def dab(self):
        if not self.stroking:
            return
        tip = self.tip()
        if tip is None:
            return
        if self.lastDab is not None and \
                math.dist(tip, self.lastDab) < MIN_MOVE * self.radiusPx * self.voxelSize():
            return
        if self.apply(tip, self.radiusPx):
            self.lastDab = tip

    def apply(self, center, radius, editor=None):
        """Paints (or erases) a sphere of `radius` voxels at a world point in
        the selected segment: True if it touched the mask."""
        editor = editor if editor is not None else self.editor()
        effect = editor.effectByName("Paint") if editor is not None else None
        if effect is None:
            return False
        labelmap = effect.defaultModifierLabelmap()
        if labelmap is None or labelmap.GetPointData().GetScalars() is None:
            return False
        inside, box = worldBrush(labelmap, center, radius)
        if inside is None:
            return False
        from vtk.util import numpy_support
        extent = labelmap.GetExtent()
        dims = [extent[1] - extent[0] + 1, extent[3] - extent[2] + 1, extent[5] - extent[4] + 1]
        voxels = numpy_support.vtk_to_numpy(labelmap.GetPointData().GetScalars()).reshape(dims[2], dims[1], dims[0])
        region = voxels[box[4] - extent[4]:box[5] - extent[4] + 1,
                        box[2] - extent[2]:box[3] - extent[2] + 1,
                        box[0] - extent[0]:box[1] - extent[0] + 1]
        region[inside] = 1
        labelmap.GetPointData().GetScalars().Modified()
        labelmap.Modified()
        Effect = slicer.qSlicerSegmentEditorAbstractEffect
        mode = Effect.ModificationModeRemove if self.mode == "erase" else Effect.ModificationModeAdd
        effect.modifySelectedSegmentByLabelmap(labelmap, mode, box)
        return True
