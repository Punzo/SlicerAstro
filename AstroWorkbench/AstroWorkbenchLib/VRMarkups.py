"""Measurements in the headset: markups placed and edited with the right
controller (or the right hand), mid-air at the tip of the tool.

    Place   each pull of the trigger (or pinch) adds a control point at the
            tip: a line is complete at 2 points, an angle at 3, then the
            next pull starts a new one of the same type; points (one list)
            and curves take points until + (a new markup) or another tool
    Edit    the control point nearest the tip, within reach, lights up; hold
            the trigger (or pinch) to drag it, the values follow

The markups are those of the desktop (the scene): the sky measurements of
SlicerAstro (vtkMRMLAstroMeasurement: separation, velocity difference, angle
on the sky) and their labels in the views update by themselves. The markup
chosen in the headset is the active markup of Slicer (the Markups module, the
placement of the desktop) and the one selected in the Measure tab of the
Workbench, and the other way round.

The placing and editing are done here, not by the markups interaction of
SlicerVirtualReality: the headset view has an interaction node of its own,
always in view transform (VRSession.separateInteraction).
"""

import numpy as np
import slicer
import vtk

from . import Measure

# the types of the headset: (key, name, class, icon of the theme)
TYPES = (
    ("point", "Point", "vtkMRMLMarkupsFiducialNode", "point"),
    ("line", "Line", "vtkMRMLMarkupsLineNode", "ruler"),
    ("angle", "Angle", "vtkMRMLMarkupsAngleNode", "angle"),
    ("curve", "Curve", "vtkMRMLMarkupsCurveNode", "curve"),
)
TOOLS = ("off", "place", "edit")
# the tip in front of the right controller along its ray (m): the one of the
# brush (VRBrush.TIP_M); its sphere, the reach of Edit and the ring around the
# point within reach (m)
TIP_M = 0.12
TIP_RADIUS_M = 0.005
REACH_M = 0.04
RING_RADIUS_M = 0.012
COLORS = {"place": (0.95, 0.70, 0.30), "edit": (0.45, 0.80, 1.0), "preview": (0.95, 0.70, 0.30)}


def typeOf(node):
    """The key of TYPES of a markup, or None (a closed curve, a box: listed
    and editable, not placed in the headset)."""
    if node is None or node.IsA("vtkMRMLMarkupsClosedCurveNode"):
        return None
    for key, _, className, _ in TYPES:
        if node.IsA(className):
            return key
    return None


def typeInfo(key):
    for entry in TYPES:
        if entry[0] == key:
            return entry
    return TYPES[1]


def complete(node):
    """A line with its 2 points, an angle with its 3."""
    maximum = node.GetMaximumNumberOfControlPoints()
    return maximum > 0 and node.GetNumberOfControlPoints() >= maximum


def worldPoints(node):
    """The control points of a markup (world), n x 3."""
    count = node.GetNumberOfControlPoints()
    points = np.zeros((count, 3))
    position = [0.0, 0.0, 0.0]
    for index in range(count):
        node.GetNthControlPointPositionWorld(index, position)
        points[index] = position
    return points


def scaledSphere(radius=1.0):
    sphere = vtk.vtkSphereSource()
    sphere.SetRadius(radius)
    sphere.SetThetaResolution(24)
    sphere.SetPhiResolution(16)
    return sphere


class VRMarkups:
    """The markups tools of a session (VRControls: the Measure tab and the
    right trigger)."""

    def __init__(self, session):
        self.session = session
        self.tool = "off"
        self.type = "line"
        # the next point starts a new markup (+, another tool or type)
        self.fresh = False
        # the point within reach in Edit: (node ID, index), and the one
        # dragged: (node ID, index, offset from the tip)
        self.hovered = None
        self.dragging = None
        self.message = ""
        self.selectCallback = None
        self.renderWindow = None
        self.renderer = None
        self.tipActor = None
        self.ringActor = None
        self.previewActor = None
        self.previewLine = None

    # ------------------------------------------------------------------
    def setSelectCallback(self, select):
        """select(node): the markup chosen in the headset is selected on the
        desktop too (the Measure tab of the Workbench), or None."""
        self.selectCallback = select

    def install(self, renderWindow):
        self.remove()
        self.renderWindow = renderWindow
        self.renderer = renderWindow.GetRenderers().GetFirstRenderer()
        self.tipActor = self.makeActor(scaledSphere(), "AstroVRMarkupsTip", 0.8)
        ring = vtk.vtkSphereSource()
        ring.SetRadius(1.0)
        ring.SetThetaResolution(32)
        ring.SetPhiResolution(20)
        self.ringActor = self.makeActor(ring, "AstroVRMarkupsReach", 0.35)
        self.ringActor.GetProperty().SetColor(*COLORS["edit"])
        self.previewLine = vtk.vtkLineSource()
        self.previewActor = self.makeActor(self.previewLine, "AstroVRMarkupsPreview", 0.7)
        self.previewActor.GetProperty().SetLineWidth(2.0)
        self.previewActor.GetProperty().SetLighting(False)
        self.previewActor.GetProperty().SetColor(*COLORS["preview"])

    def makeActor(self, source, name, opacity):
        mapper = vtk.vtkPolyDataMapper()
        mapper.SetInputConnection(source.GetOutputPort())
        actor = vtk.vtkActor()
        actor.SetMapper(mapper)
        actor.SetPickable(False)
        actor.SetObjectName(name)
        actor.GetProperty().SetOpacity(opacity)
        actor.SetVisibility(False)
        self.renderer.AddActor(actor)
        return actor

    def remove(self):
        self.release()
        if self.renderer is not None:
            for actor in (self.tipActor, self.ringActor, self.previewActor):
                if actor is not None:
                    self.renderer.RemoveActor(actor)
        self.tipActor = self.ringActor = self.previewActor = None
        self.previewLine = None
        self.renderer = None
        self.renderWindow = None
        self.hovered = None

    # ------------------------------------------------------------------
    # the tools and the markup chosen
    def setTool(self, tool):
        tool = tool if tool in TOOLS else "off"
        if tool != self.tool:
            self.release()
            self.hovered = None
            # a curve or a list of points ends with another tool
            self.fresh = True
        self.tool = tool
        self.message = ""

    def setType(self, key):
        if key != self.type:
            self.fresh = True
        self.type = key if key in [entry[0] for entry in TYPES] else "line"

    def markups(self):
        """The markups of the Measure tab (not the catalogues)."""
        return [node for node in slicer.util.getNodesByClass("vtkMRMLMarkupsNode") if Measure.listed(node)]

    def current(self):
        """The markup chosen: the active markup of Slicer, if listed."""
        logic = getattr(slicer.modules, "markups", None)
        nodeID = logic.logic().GetActiveListID() if logic is not None else ""
        node = slicer.mrmlScene.GetNodeByID(nodeID) if nodeID else None
        return node if node is not None and Measure.listed(node) else None

    def choose(self, node):
        """The markup chosen in the headset: the active markup of Slicer and
        the one selected in the Measure tab; its type the type placed."""
        if node is None:
            return
        slicer.modules.markups.logic().SetActiveList(node)
        self.fresh = False
        key = typeOf(node)
        if key is not None:
            self.type = key
        if self.selectCallback is not None:
            try:
                self.selectCallback(node)
            except Exception:  # noqa: BLE001 - the workbench left
                import traceback
                traceback.print_exc()

    def step(self, delta):
        """The previous or next markup (around)."""
        nodes = self.markups()
        if not nodes:
            return
        current = self.current()
        ids = [node.GetID() for node in nodes]
        if current is None or current.GetID() not in ids or self.fresh:
            index = len(nodes) - 1 if delta > 0 else 0
            index = (index + delta) % len(nodes)
        else:
            index = (ids.index(current.GetID()) + delta) % len(nodes)
        self.choose(nodes[index])

    def newMarkup(self):
        """+: the next point starts a new markup of the type (none is made
        before)."""
        self.fresh = True

    def markupText(self):
        node = None if self.fresh else self.current()
        if node is None:
            return f"New {typeInfo(self.type)[1].lower()}"
        return f"{node.GetName()} · {Measure.valuesText(node)}"

    def markupColor(self):
        node = None if self.fresh else self.current()
        display = node.GetDisplayNode() if node is not None else None
        return tuple(display.GetSelectedColor()) if display is not None else None

    def deleteLastPoint(self):
        node = self.current()
        if node is None or node.GetLocked() or node.GetNumberOfControlPoints() == 0:
            return False
        node.RemoveNthControlPoint(node.GetNumberOfControlPoints() - 1)
        self.fresh = False
        return True

    def deleteMarkup(self):
        """The markup chosen deleted; the one before it chosen."""
        node = self.current()
        if node is None:
            return False
        nodes = self.markups()
        ids = [other.GetID() for other in nodes]
        index = ids.index(node.GetID()) if node.GetID() in ids else 0
        self.release()
        slicer.mrmlScene.RemoveNode(node)
        left = self.markups()
        if left:
            self.choose(left[max(0, min(index - 1, len(left) - 1))])
        else:
            self.fresh = True
        return True

    def toolLabel(self):
        if self.message:
            return self.message
        return {"off": "Measure tool", "place": "Place points", "edit": "Move points"}[self.tool]

    # ------------------------------------------------------------------
    # the right controller
    def pose(self):
        if self.renderWindow is None:
            return None
        deviceToWorld = vtk.vtkMatrix4x4()
        if not self.renderWindow.GetDeviceToWorldMatrixForDevice(vtk.vtkEventDataDevice.RightController,
                                                                 deviceToWorld):
            return None
        return deviceToWorld

    def tip(self, pose=None):
        """The tip of the tool (world): TIP_M in front of the right
        controller along its ray, or None when it is not tracked."""
        pose = pose if pose is not None else self.pose()
        if pose is None:
            return None
        return np.array([pose.GetElement(row, 3) - TIP_M * pose.GetElement(row, 2) for row in range(3)])

    @staticmethod
    def worldScale(pose):
        """World units per metre (the columns of the pose)."""
        return float(np.linalg.norm([pose.GetElement(row, 0) for row in range(3)]))

    # ------------------------------------------------------------------
    def press(self, tip=None):
        """The trigger pulled (or a pinch), not on the panel: True if the
        tool did something."""
        tip = tip if tip is not None else self.tip()
        if tip is None or self.tool == "off":
            return False
        if self.tool == "place":
            return self.place(tip)
        return self.startDrag(tip)

    def release(self):
        self.dragging = None

    def place(self, tip):
        """A control point at the tip: in the markup chosen while it takes
        points of the type, else in a new one."""
        node = None if self.fresh else self.current()
        if node is not None and (typeOf(node) != self.type or complete(node) or node.GetLocked()):
            node = None
        if node is None:
            node = slicer.modules.markups.logic().AddNewMarkupsNode(typeInfo(self.type)[2])
            if node is None:
                self.message = "No markup could be made"
                return False
            self.choose(node)
        node.AddControlPointWorld(float(tip[0]), float(tip[1]), float(tip[2]))
        self.fresh = False
        self.message = ""
        return True

    def reachable(self, tip, reach):
        """The control point nearest the tip within reach (world), of the
        markups shown in the headset: (node, index) or None."""
        viewID = self.session.vrViewNodeID
        referenceID = self.session.viewNode.GetID() if self.session.viewNode is not None else None
        best, bestDistance = None, reach
        for node in self.markups():
            display = node.GetDisplayNode()
            if display is None or not display.GetVisibility() or node.GetLocked():
                continue
            if not any(display.IsDisplayableInView(view) for view in (viewID, referenceID) if view) and \
                    (viewID or referenceID):
                continue
            points = worldPoints(node)
            if not len(points):
                continue
            distances = np.linalg.norm(points - tip, axis=1)
            index = int(np.argmin(distances))
            if distances[index] < bestDistance and not node.GetNthControlPointLocked(index):
                best, bestDistance = (node, index), float(distances[index])
        return best

    def startDrag(self, tip):
        if self.hovered is None:
            return False
        node = slicer.mrmlScene.GetNodeByID(self.hovered[0])
        if node is None or self.hovered[1] >= node.GetNumberOfControlPoints():
            self.hovered = None
            return False
        index = self.hovered[1]
        position = np.array(node.GetNthControlPointPositionWorld(index))
        self.dragging = (node.GetID(), index, position - tip)
        if self.current() is not node:
            self.choose(node)
        return True

    def drag(self, tip):
        node = slicer.mrmlScene.GetNodeByID(self.dragging[0])
        if node is None or self.dragging[1] >= node.GetNumberOfControlPoints():
            self.dragging = None
            return
        position = tip + self.dragging[2]
        node.SetNthControlPointPositionWorld(self.dragging[1], float(position[0]), float(position[1]),
                                             float(position[2]))

    # ------------------------------------------------------------------
    def update(self):
        """Before each frame: the tip, the point within reach (Edit), the
        point dragged, the line to the next point (Place)."""
        if self.tipActor is None:
            return
        pose = self.pose() if self.tool != "off" else None
        tip = self.tip(pose) if pose is not None else None
        self.tipActor.SetVisibility(tip is not None)
        self.ringActor.SetVisibility(False)
        self.previewActor.SetVisibility(False)
        if tip is None:
            self.hovered = None
            return
        scale = self.worldScale(pose)
        self.tipActor.SetUserMatrix(self.placed(tip, TIP_RADIUS_M * scale))
        self.tipActor.GetProperty().SetColor(*COLORS[self.tool])
        if self.tool == "edit":
            if self.dragging is not None:
                self.drag(tip)
                node = slicer.mrmlScene.GetNodeByID(self.dragging[0]) if self.dragging else None
                found = (node, self.dragging[1]) if node is not None else None
            else:
                found = self.reachable(tip, REACH_M * scale)
            self.hovered = (found[0].GetID(), found[1]) if found is not None else None
            if found is not None:
                position = found[0].GetNthControlPointPositionWorld(found[1])
                self.ringActor.SetUserMatrix(self.placed(position, RING_RADIUS_M * scale))
                self.ringActor.GetProperty().SetOpacity(0.55 if self.dragging is not None else 0.3)
                self.ringActor.SetVisibility(True)
            return
        # Place: a line from the last point of the markup taking points
        node = None if self.fresh else self.current()
        if node is not None and typeOf(node) == self.type and self.type != "point" and not complete(node) \
                and node.GetNumberOfControlPoints() > 0:
            last = node.GetNthControlPointPositionWorld(node.GetNumberOfControlPoints() - 1)
            self.previewLine.SetPoint1(*last)
            self.previewLine.SetPoint2(*tip)
            self.previewActor.SetVisibility(True)

    @staticmethod
    def placed(center, radius):
        """A unit sphere scaled to `radius` at `center` (world)."""
        matrix = vtk.vtkMatrix4x4()
        for axis in range(3):
            matrix.SetElement(axis, axis, radius)
            matrix.SetElement(axis, 3, float(center[axis]))
        return matrix
