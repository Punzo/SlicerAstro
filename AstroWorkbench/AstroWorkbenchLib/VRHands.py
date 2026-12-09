"""The hands in the headset: with the controllers put down, a Meta Quest
(or another OpenXR runtime with XR_EXT_hand_interaction) tracks the bare
hands, and the bindings of SlicerVirtualReality make them act as the
controllers:

    the left palm    turned to the eyes, the hand open: the panel shows
    both palms       turned to the eyes, held: back to the start
    the right index  on the panel: its items, as a touch screen
    pinch (right)    the mask brush while held
    fist             grab; both fists: move, turn and zoom the scene

They are read from the joints of the hands (VRGestures), not from the
actions of the runtime (its pinch: nearly every gesture). Without the
joints the actions do it: a pinch of the right hand is the trigger (the
item of the panel under the ray, or the brush), of the left hand the panel
on/off, a fist the grip.

The buttons of the controllers (A, B, X, Y, the sticks) have no gesture:
their items are on the panel.

What is drawn at the hands:

- a bare hand: a hand model (Resources/VR/Hands: the rigged hands of the
  WebXR Input Profiles) posed by the joints of the hand
  (XR_EXT_hand_tracking, VTK gives their positions; their frames follow
  from them: jointFrames), skinned on the CPU, of glass and fading out at
  the wrist, amber while pinching; the thumb and the index tip glow as
  they come together, so a pinch is seen coming. Without joints (no hand
  tracking), a ring at the hand;
- a controller: its model (the glTF files of SlicerVirtualReality, the ones
  VTK draws, hidden) of glass too; the model of VTK where there is none. On
  the Meta Quest controllers the letters of the buttons (A, B, X, Y, and ☰
  for the menu) float above them, facing the eyes (ButtonLabels).

Glass: brighter at the edges, the data seen through it.

The ray of the right controller (or of the right hand without its joints)
is drawn: the pointer of the panel (amber while pinching or pulling the
trigger). The gestures: Settings > Virtual reality > Hand gestures, and the
panel in the headset (VRSetup.handGestures).
"""

import glob
import json
import os
import struct

import numpy as np
import slicer
import vtk
from vtk.util import numpy_support

from . import VRSetup

LEFT, RIGHT = 0, 1
DEVICES = {LEFT: "LeftController", RIGHT: "RightController"}
# the interaction profile of the hands (XR_EXT_hand_interaction; the
# Microsoft one of Windows Mixed Reality too)
HAND_PROFILE = "hand_interaction"
# the ring at a hand and the ray of the right hand (m)
RING_RADII_M = (0.010, 0.014)
RAY_M = 1.5
COLORS = {"idle": (0.91, 0.92, 0.95), "pinch": (0.95, 0.70, 0.30)}

# the joints of XR_EXT_hand_tracking (XrHandJointEXT)
PALM, WRIST = 0, 1
JOINT_COUNT = 26
# from the wrist to the tip: thumb (metacarpal, proximal, distal, tip), the
# fingers (metacarpal, proximal, intermediate, distal, tip)
FINGERS = ((2, 3, 4, 5), (6, 7, 8, 9, 10), (11, 12, 13, 14, 15), (16, 17, 18, 19, 20), (21, 22, 23, 24, 25))
# glass: the colour (idle, pinching), the opacity seen face on and at the
# edges, how fast it goes from one to the other
GLASS_COLORS = {"idle": (0.62, 0.80, 1.0), "pinch": (1.0, 0.72, 0.32)}
GLASS_OPACITY = (0.08, 0.85)
GLASS_POWER = 2.2
GLASS_SHADER = """//VTK::Light::Impl
  {
  vec3 glassN = normalize(normalVCVSOutput);
  vec3 glassV = normalize(-vertexVC.xyz);
  float glassRim = pow(1.0 - abs(dot(glassN, glassV)), glassPower);
  gl_FragData[0] = vec4(glassColor * (0.45 + 0.55 * glassRim), mix(glassOpacity.x, glassOpacity.y, glassRim));
  }
"""
# the same, faded by the alpha of the vertices (the hand model: to nothing
# at the wrist)
GLASS_FADE_SHADER = GLASS_SHADER.replace("mix(glassOpacity.x, glassOpacity.y, glassRim))",
                                         "mix(glassOpacity.x, glassOpacity.y, glassRim) * vertexColorVSOutput.a)")

# the hand models (the rigged hands of the WebXR Input Profiles, MIT: see
# Resources/VR/Hands/README.md); their joints: the ones of XrHandJointEXT
# without the palm, by name
HAND_MODELS_DIR = os.path.join(os.path.dirname(os.path.dirname(__file__)), "Resources", "VR", "Hands")
MODEL_JOINTS = ("wrist",) + tuple(
    f"{finger}-{bone}" for finger, bones in (
        ("thumb", ("metacarpal", "phalanx-proximal", "phalanx-distal", "tip")),
        ("index-finger", ("metacarpal", "phalanx-proximal", "phalanx-intermediate", "phalanx-distal", "tip")),
        ("middle-finger", ("metacarpal", "phalanx-proximal", "phalanx-intermediate", "phalanx-distal", "tip")),
        ("ring-finger", ("metacarpal", "phalanx-proximal", "phalanx-intermediate", "phalanx-distal", "tip")),
        ("pinky-finger", ("metacarpal", "phalanx-proximal", "phalanx-intermediate", "phalanx-distal", "tip")))
    for bone in bones)

# the pinch coming: the thumb and the index tip glow from PINCH_FAR to
# PINCH_NEAR tip radii apart (full when pinching); the glow PINCH_GLOW tip
# radii across
THUMB_TIP, INDEX_TIP = 5, 10
PINCH_FAR = 7.0
PINCH_NEAR = 2.2
PINCH_GLOW = 1.8
# a soft light: bright at the centre, nothing at the edge
GLOW_SHADER = """//VTK::Light::Impl
  {
  vec3 glowN = normalize(normalVCVSOutput);
  vec3 glowV = normalize(-vertexVC.xyz);
  float glowFacing = abs(dot(glowN, glowV));
  gl_FragData[0] = vec4(glowColor, glowStrength * pow(glowFacing, 2.5));
  }
"""
# the hand model to nothing at the wrist: from FADE_M[0] to FADE_M[1]
# behind the wrist (m, along the forearm; its end is about 0.02 m behind it)
FADE_M = (-0.015, 0.012)

# the models of the controllers of SlicerVirtualReality: the interaction
# profile -> left/right glTF file
CONTROLLER_MODELS = "openxr_controllermodels.json"

# the letters of the buttons, by the folder of the model: for each hand the
# normal of the face of the controller and the top of each button, in the
# frame of the model (m; measured on the meshes of the WebXR Input Profiles);
# "menu" is drawn as ☰ (the Meta button of the right controller: the system)
BUTTON_LABELS = {
    "meta_quest_touch_plus": {
        LEFT: ((0.060, 0.852, -0.521),
               (("X", (0.0028, 0.0109, -0.0182)), ("Y", (0.0135, 0.0033, -0.0284)),
                ("menu", (-0.0150, 0.0117, -0.0144)))),
        RIGHT: ((-0.062, 0.852, -0.520),
                (("A", (-0.0027, 0.0109, -0.0182)), ("B", (-0.0135, 0.0033, -0.0283)))),
    },
}
# the letters: their height, above the top of their button (m)
LABEL_HEIGHT_M = 0.008
LABEL_LIFT_M = 0.007
LABEL_COLOR = (0.95, 0.70, 0.30)


def device(hand):
    return getattr(vtk.vtkEventDataDevice, DEVICES[hand])


def side(hand):
    return "Left" if hand == LEFT else "Right"


# ----------------------------------------------------------------------------
_manifest = None


def controllerModelsManifest():
    """The controller models of SlicerVirtualReality (its share folder: in
    the application, or in the extension), or ""."""
    global _manifest
    if _manifest is not None:
        return _manifest
    roots = [slicer.app.slicerHome]
    module = getattr(slicer.modules, "virtualreality", None)
    path = getattr(module, "path", "") if module is not None else ""
    if path:
        # <root>/lib/<Slicer-x.y>/qt-loadable-modules/<library>
        roots.append(os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(path)))))
    _manifest = ""
    for root in roots:
        found = sorted(glob.glob(os.path.join(root, "share", "*", "qt-loadable-modules", "VirtualReality",
                                              "xr_controller_models", CONTROLLER_MODELS)))
        if found:
            _manifest = found[0]
            break
    return _manifest


def controllerModelFile(profile, hand):
    """The glTF file of the controller of an interaction profile, or ""."""
    manifest = controllerModelsManifest()
    if not manifest or not profile:
        return ""
    try:
        with open(manifest, encoding="utf-8") as f:
            mappings = json.load(f)
    except (OSError, ValueError):
        return ""
    for mapping in mappings if isinstance(mappings, list) else []:
        if mapping.get("interaction_profile") == profile:
            asset = mapping.get("asset_paths", {}).get("left_controller" if hand == LEFT else "right_controller", "")
            path = os.path.normpath(os.path.join(os.path.dirname(manifest), asset)) if asset else ""
            return path if path and os.path.exists(path) else ""
    return ""


def loadControllerModel(path):
    """The surface of a controller model (its frame: the one of the pose of
    the controller, metres), with normals; None if it cannot be read. The
    first mesh, as VTK draws it."""
    reader = vtk.vtkGLTFReader()
    reader.SetFileName(path)
    try:
        reader.Update()
    except Exception:  # noqa: BLE001
        return None
    output = reader.GetOutput()
    iterator = output.NewIterator() if output is not None else None
    if iterator is None:
        return None
    iterator.InitTraversal()
    polyData = None
    while not iterator.IsDoneWithTraversal():
        candidate = vtk.vtkPolyData.SafeDownCast(iterator.GetCurrentDataObject())
        if candidate is not None and candidate.GetNumberOfPoints() > 0:
            polyData = candidate
            break
        iterator.GoToNextItem()
    if polyData is None:
        return None
    normals = vtk.vtkPolyDataNormals()
    normals.SetInputData(polyData)
    normals.SplittingOff()
    normals.Update()
    surface = vtk.vtkPolyData()
    surface.DeepCopy(normals.GetOutput())
    return surface


def setGlass(actor, fade=False):
    """Glass: brighter at the edges (fade: faded by the alpha of the colours
    of the vertices)."""
    shaderProperty = actor.GetShaderProperty()
    shaderProperty.ClearAllFragmentShaderReplacements()
    shaderProperty.AddFragmentShaderReplacement("//VTK::Light::Impl", True,
                                                GLASS_FADE_SHADER if fade else GLASS_SHADER, False)
    uniforms = shaderProperty.GetFragmentCustomUniforms()
    uniforms.SetUniform3f("glassColor", list(GLASS_COLORS["idle"]))
    uniforms.SetUniform2f("glassOpacity", list(GLASS_OPACITY))
    uniforms.SetUniformf("glassPower", GLASS_POWER)
    prop = actor.GetProperty()
    # the translucent pass (the shader gives the alpha)
    prop.SetOpacity(0.5)
    prop.BackfaceCullingOn()


def setPinchColor(actor, pinching):
    actor.GetShaderProperty().GetFragmentCustomUniforms().SetUniform3f(
        "glassColor", list(GLASS_COLORS["pinch" if pinching else "idle"]))


# ----------------------------------------------------------------------------
def glyph(text, height=LABEL_HEIGHT_M):
    """A letter (or "menu": three bars) as polygons, `height` tall, centred
    on the origin in the plane z = 0."""
    if text == "menu":
        append = vtk.vtkAppendPolyData()
        bar = height * 0.16
        for row in (-1, 0, 1):
            plane = vtk.vtkPlaneSource()
            y = row * height * 0.36
            plane.SetOrigin(-height * 0.5, y - bar / 2, 0.0)
            plane.SetPoint1(height * 0.5, y - bar / 2, 0.0)
            plane.SetPoint2(-height * 0.5, y + bar / 2, 0.0)
            append.AddInputConnection(plane.GetOutputPort())
        append.Update()
        return append.GetOutput()
    letters = vtk.vtkVectorText()
    letters.SetText(text)
    letters.Update()
    bounds = letters.GetOutput().GetBounds()
    scale = height / max(bounds[3] - bounds[2], 1e-9)
    transform = vtk.vtkTransform()
    transform.Scale(scale, scale, scale)
    transform.Translate(-(bounds[0] + bounds[1]) / 2, -(bounds[2] + bounds[3]) / 2, 0.0)
    fit = vtk.vtkTransformPolyDataFilter()
    fit.SetInputConnection(letters.GetOutputPort())
    fit.SetTransform(transform)
    fit.Update()
    return fit.GetOutput()


def labelsForModel(path, hand):
    """The (normal, ((text, top), ...)) of the buttons of a controller model,
    or None (no letters for it)."""
    for folder, hands in BUTTON_LABELS.items():
        if folder in path.replace("\\", "/").split("/"):
            return hands.get(hand)
    return None


class ButtonLabels:
    """The letters of the buttons of a controller: each above its button,
    upright and facing the eyes."""

    def __init__(self, renderer, name, normal, buttons):
        self.renderer = renderer
        self.labels = []
        normal = np.asarray(normal, dtype=float)
        normal /= np.linalg.norm(normal)
        for text, top in buttons:
            mapper = vtk.vtkPolyDataMapper()
            mapper.SetInputData(glyph(text))
            actor = vtk.vtkActor()
            actor.SetMapper(mapper)
            actor.SetPickable(False)
            actor.SetObjectName(f"{name}{text.capitalize()}")
            prop = actor.GetProperty()
            prop.SetLighting(False)
            prop.SetColor(*LABEL_COLOR)
            actor.SetVisibility(False)
            renderer.AddActor(actor)
            self.labels.append((text, actor, np.asarray(top, dtype=float) + LABEL_LIFT_M * normal))

    def actors(self):
        return [actor for _, actor, _ in self.labels]

    def remove(self):
        for actor in self.actors():
            self.renderer.RemoveActor(actor)
        self.labels = []

    def hide(self):
        for actor in self.actors():
            actor.SetVisibility(False)

    def update(self, pose, eyes, up):
        """pose: the controller (model to world, vtkMatrix4x4); eyes: the
        head (world); up: the up of the room (world)."""
        if eyes is None:
            self.hide()
            return
        model = np.array([[pose.GetElement(i, j) for j in range(4)] for i in range(4)])
        scale = float(np.linalg.norm(model[:3, 0]))
        up = np.asarray(up, dtype=float)
        up /= max(np.linalg.norm(up), 1e-12)
        for _, actor, local in self.labels:
            center = (model @ np.append(local, 1.0))[:3]
            z = np.asarray(eyes, dtype=float) - center
            x = np.cross(up, z)
            if np.linalg.norm(x) < 1e-12 or np.linalg.norm(z) < 1e-12:
                actor.SetVisibility(False)
                continue
            x /= np.linalg.norm(x)
            z /= np.linalg.norm(z)
            y = np.cross(z, x)
            matrix = vtk.vtkMatrix4x4()
            for i in range(3):
                matrix.SetElement(i, 0, x[i] * scale)
                matrix.SetElement(i, 1, y[i] * scale)
                matrix.SetElement(i, 2, z[i] * scale)
                matrix.SetElement(i, 3, center[i])
            actor.SetUserMatrix(matrix)
            actor.SetVisibility(True)


# ----------------------------------------------------------------------------
_models = {}


def readHandModel(path):
    """The skinned mesh of a glTF binary (.glb) hand: a dict of numpy arrays
    (positions, normals, joints and weights per vertex, triangles, inverse
    bind matrices) and the joint of XrHandJointEXT of each joint of the
    skin; None if it cannot be read."""
    if path in _models:
        return _models[path]
    model = None
    try:
        with open(path, "rb") as f:
            data = f.read()
        magic, _, _ = struct.unpack_from("<4sII", data, 0)
        if magic != b"glTF":
            raise ValueError("not a glTF binary")
        chunks, offset = {}, 12
        while offset + 8 <= len(data):
            length, kind = struct.unpack_from("<II", data, offset)
            chunks[kind] = data[offset + 8:offset + 8 + length]
            offset += 8 + length
        gltf = json.loads(chunks[0x4E4F534A])
        binary = chunks[0x004E4942]
        types = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
        sizes = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}

        def accessor(index):
            item = gltf["accessors"][index]
            view = gltf["bufferViews"][item["bufferView"]]
            dtype = np.dtype(types[item["componentType"]])
            width = sizes[item["type"]]
            start = view.get("byteOffset", 0) + item.get("byteOffset", 0)
            stride = view.get("byteStride", dtype.itemsize * width)
            array = np.ndarray((item["count"], width), dtype, binary, start, (stride, dtype.itemsize))
            return np.array(array)

        node = next(n for n in gltf["nodes"] if "skin" in n and "mesh" in n)
        primitive = gltf["meshes"][node["mesh"]]["primitives"][0]
        attributes = primitive["attributes"]
        skin = gltf["skins"][node["skin"]]
        names = [gltf["nodes"][joint].get("name", "") for joint in skin["joints"]]
        weights = accessor(attributes["WEIGHTS_0"]).astype(np.float64)
        weights /= np.maximum(weights.sum(axis=1, keepdims=True), 1e-9)
        model = {
            "positions": accessor(attributes["POSITION"]).astype(np.float64),
            "normals": accessor(attributes["NORMAL"]).astype(np.float64),
            "joints": accessor(attributes["JOINTS_0"]).astype(np.int64),
            "weights": weights,
            "triangles": accessor(primitive["indices"]).reshape(-1, 3).astype(np.int64),
            # column by column in glTF
            "inverseBind": accessor(skin["inverseBindMatrices"]).astype(np.float64).reshape(-1, 4, 4)
                                                                .transpose(0, 2, 1),
            "xrJoints": np.array([MODEL_JOINTS.index(name) + 1 for name in names]),
        }
    except (OSError, ValueError, KeyError, IndexError, StopIteration, struct.error):
        model = None
    _models[path] = model
    return model


def handModelFile(hand):
    path = os.path.join(HAND_MODELS_DIR, "left.glb" if hand == LEFT else "right.glb")
    return path if os.path.exists(path) else ""


def jointFrames(points, hand):
    """The frames of the 26 joints (3 x 3 rotations, columns X Y Z) from
    their positions (26 x 3), as XR_EXT_hand_tracking orients them: -Z along
    the bone towards the tip, +Y out of the back of the hand. The twist of
    each bone (the thumb) is the one of the back of the hand: see
    SkinnedHand for the correction."""
    points = np.asarray(points, dtype=np.float64)
    forward = np.empty_like(points)
    for chain in FINGERS:
        for joint, child in zip(chain[:-1], chain[1:]):
            forward[joint] = points[child] - points[joint]
        forward[chain[-1]] = points[chain[-1]] - points[chain[-2]]
    forward[WRIST] = forward[PALM] = points[12] - points[WRIST]
    across = np.cross(points[12] - points[WRIST], points[22] - points[7])
    back = across if hand == LEFT else -across
    z = -forward / np.maximum(np.linalg.norm(forward, axis=1, keepdims=True), 1e-12)
    y = back - np.outer(z @ back, np.ones(3)) * z
    y /= np.maximum(np.linalg.norm(y, axis=1, keepdims=True), 1e-12)
    x = np.cross(y, z)
    return np.stack((x, y, z), axis=2)


class SkinnedHand:
    """The hand model posed by the joints of the hand: each vertex moved by
    up to four joints (joint to world x inverse bind matrix, weighted);
    world coordinates.

    The joint to world matrices come from the positions of the joints: their
    frames (jointFrames) corrected by what the frames of the model differ
    from the ones its own joints give (fixed per joint: exact in the pose of
    the model), scaled by the size of the hand against the model (the bones:
    the hand of the user, and the scale of the headset)."""

    def __init__(self, model, name, hand):
        self.model = model
        self.hand = hand
        bind = np.tile(np.eye(4), (JOINT_COUNT, 1, 1))
        bind[model["xrJoints"]] = np.linalg.inv(model["inverseBind"])
        bindPoints = bind[:, :3, 3].copy()
        bindPoints[PALM] = 0.5 * (bindPoints[WRIST] + bindPoints[12])
        self.bindPoints = bindPoints
        bindRotations = bind[:, :3, :3] / np.linalg.norm(bind[:, :3, 0], axis=1)[:, None, None]
        self.corrections = np.transpose(jointFrames(bindPoints, hand), (0, 2, 1)) @ bindRotations
        self.bones = np.array([(joint, child) for chain in FINGERS for joint, child in zip(chain[:-1], chain[1:])])
        self.bindLengths = np.linalg.norm(bindPoints[self.bones[:, 1]] - bindPoints[self.bones[:, 0]], axis=1)
        polyData = vtk.vtkPolyData()
        points = vtk.vtkPoints()
        points.SetData(numpy_support.numpy_to_vtk(model["positions"], deep=True))
        polyData.SetPoints(points)
        # the colours of the vertices: their alpha to nothing at the wrist
        # (along the forearm, behind the wrist)
        wrist = bind[WRIST]
        forearm = wrist[:3, 2] / np.linalg.norm(wrist[:3, 2])
        behind = (model["positions"] - wrist[:3, 3]) @ forearm
        triangles = model["triangles"]
        fade = np.clip((FADE_M[1] - behind) / (FADE_M[1] - FADE_M[0]), 0.0, 1.0)
        fade = fade * fade * (3.0 - 2.0 * fade)
        colors = np.empty((len(fade), 4), dtype=np.uint8)
        colors[:, :3] = 255
        colors[:, 3] = np.round(255 * fade).astype(np.uint8)
        offsets = numpy_support.numpy_to_vtkIdTypeArray(np.arange(0, 3 * len(triangles) + 1, 3, dtype=np.int64),
                                                        deep=True)
        connectivity = numpy_support.numpy_to_vtkIdTypeArray(triangles.ravel().astype(np.int64), deep=True)
        cells = vtk.vtkCellArray()
        cells.SetData(offsets, connectivity)
        polyData.SetPolys(cells)
        normals = numpy_support.numpy_to_vtk(model["normals"], deep=True)
        normals.SetName("Normals")
        polyData.GetPointData().SetNormals(normals)
        fadeArray = numpy_support.numpy_to_vtk(colors, deep=True, array_type=vtk.VTK_UNSIGNED_CHAR)
        fadeArray.SetName("Fade")
        polyData.GetPointData().SetScalars(fadeArray)
        self.polyData = polyData
        mapper = vtk.vtkPolyDataMapper()
        mapper.SetInputData(polyData)
        mapper.SetColorModeToDirectScalars()
        self.actor = vtk.vtkActor()
        self.actor.SetMapper(mapper)
        self.actor.SetPickable(False)
        self.actor.SetObjectName(name)
        self.actor.SetVisibility(False)
        setGlass(self.actor, fade=True)

    def setJoints(self, points):
        """The positions of the 26 joints (world)."""
        points = np.asarray(points, dtype=np.float64)
        lengths = np.linalg.norm(points[self.bones[:, 1]] - points[self.bones[:, 0]], axis=1)
        scale = float(np.median(lengths / np.maximum(self.bindLengths, 1e-12)))
        poses = np.tile(np.eye(4), (JOINT_COUNT, 1, 1))
        poses[:, :3, :3] = scale * (jointFrames(points, self.hand) @ self.corrections)
        poses[:, :3, 3] = points
        self.setPoses(poses)

    def setPoses(self, poses):
        """poses: the joint to world matrices of the 26 joints (26 x 4 x 4)."""
        model = self.model
        jointMatrices = poses[model["xrJoints"]] @ model["inverseBind"]
        vertexMatrices = np.einsum("vk,vkij->vij", model["weights"], jointMatrices[model["joints"]])
        positions = np.einsum("vij,vj->vi", vertexMatrices[:, :3, :3], model["positions"]) + vertexMatrices[:, :3, 3]
        normals = np.einsum("vij,vj->vi", vertexMatrices[:, :3, :3], model["normals"])
        normals /= np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-12)
        self.polyData.GetPoints().SetData(numpy_support.numpy_to_vtk(positions, deep=True))
        normalArray = numpy_support.numpy_to_vtk(normals, deep=True)
        normalArray.SetName("Normals")
        self.polyData.GetPointData().SetNormals(normalArray)
        self.polyData.Modified()


class PinchGlow:
    """The thumb and the index tip glowing as they come together."""

    def __init__(self, name):
        self.points = vtk.vtkPoints()
        self.points.SetNumberOfPoints(2)
        self.radii = vtk.vtkDoubleArray()
        self.radii.SetName("radius")
        self.radii.SetNumberOfTuples(2)
        tips = vtk.vtkPolyData()
        tips.SetPoints(self.points)
        tips.GetPointData().SetScalars(self.radii)
        self.tips = tips
        sphere = vtk.vtkSphereSource()
        sphere.SetRadius(1.0)
        sphere.SetThetaResolution(20)
        sphere.SetPhiResolution(14)
        glyphs = vtk.vtkGlyph3D()
        glyphs.SetInputData(tips)
        glyphs.SetSourceConnection(sphere.GetOutputPort())
        glyphs.SetScaleModeToScaleByScalar()
        glyphs.SetScaleFactor(1.0)
        glyphs.OrientOff()
        mapper = vtk.vtkPolyDataMapper()
        mapper.SetInputConnection(glyphs.GetOutputPort())
        mapper.ScalarVisibilityOff()
        self.actor = vtk.vtkActor()
        self.actor.SetMapper(mapper)
        self.actor.SetPickable(False)
        self.actor.SetObjectName(name)
        self.actor.SetVisibility(False)
        prop = self.actor.GetProperty()
        prop.SetOpacity(0.5)  # the translucent pass: the shader gives the alpha
        prop.BackfaceCullingOn()
        shaderProperty = self.actor.GetShaderProperty()
        shaderProperty.AddFragmentShaderReplacement("//VTK::Light::Impl", True, GLOW_SHADER, False)
        self.uniforms = shaderProperty.GetFragmentCustomUniforms()
        self.uniforms.SetUniform3f("glowColor", list(GLASS_COLORS["pinch"]))
        self.uniforms.SetUniformf("glowStrength", 0.0)

    @staticmethod
    def strength(points, radii, pinching=False):
        """0 (apart) to 1 (touching, or pinching)."""
        if pinching:
            return 1.0
        thumb, index = points[THUMB_TIP], points[INDEX_TIP]
        distance = sum((thumb[i] - index[i]) ** 2 for i in range(3)) ** 0.5
        radius = max(0.5 * (radii[THUMB_TIP] + radii[INDEX_TIP]), 1e-9)
        return min(1.0, max(0.0, (PINCH_FAR * radius - distance) / ((PINCH_FAR - PINCH_NEAR) * radius)))

    def update(self, points, radii, pinching):
        strength = self.strength(points, radii, pinching)
        self.actor.SetVisibility(strength > 0.02)
        if strength <= 0.02:
            return
        for slot, joint in enumerate((THUMB_TIP, INDEX_TIP)):
            self.points.SetPoint(slot, points[joint])
            self.radii.SetValue(slot, radii[joint] * PINCH_GLOW)
        self.points.Modified()
        self.radii.Modified()
        self.tips.Modified()
        self.uniforms.SetUniformf("glowStrength", 0.25 + 0.65 * strength)


# ----------------------------------------------------------------------------
class VRHands:
    """The hands of a session (VRControls)."""

    def __init__(self):
        self.renderWindow = None
        self.renderer = None
        self.rings = {}
        self.skinnedHands = {}
        self.glows = {}
        self.controllers = {}
        self.controllerFiles = {}
        self.buttonLabels = {}
        self.ray = None
        self.rayLine = None
        self.pinching = {LEFT: False, RIGHT: False}
        # the joints of the bare hands at the last frame (world), or None:
        # the gestures (VRGestures) read them
        self.joints = {LEFT: None, RIGHT: None}
        self.hiddenModels = set()
        self.jointPoints = vtk.vtkPoints()
        self.jointRadii = vtk.vtkDoubleArray()

    # ------------------------------------------------------------------
    def install(self, renderWindow):
        self.remove()
        self.renderWindow = renderWindow
        self.renderer = renderWindow.GetRenderers().GetFirstRenderer()
        for hand in (LEFT, RIGHT):
            ring = vtk.vtkDiskSource()
            ring.SetInnerRadius(RING_RADII_M[0])
            ring.SetOuterRadius(RING_RADII_M[1])
            ring.SetCircumferentialResolution(48)
            self.rings[hand] = self.makeActor(ring, f"AstroVRHand{side(hand)}Ring")
            model = readHandModel(handModelFile(hand)) if handModelFile(hand) else None
            if model is not None:
                skinnedHand = SkinnedHand(model, f"AstroVRHand{side(hand)}", hand)
                self.renderer.AddActor(skinnedHand.actor)
                self.skinnedHands[hand] = skinnedHand
            glow = PinchGlow(f"AstroVRHand{side(hand)}Pinch")
            self.renderer.AddActor(glow.actor)
            self.glows[hand] = glow
        self.rayLine = vtk.vtkLineSource()
        self.rayLine.SetPoint1(0.0, 0.0, 0.0)
        self.rayLine.SetPoint2(0.0, 0.0, -RAY_M)
        self.ray = self.makeActor(self.rayLine, "AstroVRHandRay")
        self.ray.GetProperty().SetLineWidth(2.0)
        self.ray.GetProperty().SetOpacity(0.7)

    def makeActor(self, source, name):
        mapper = vtk.vtkPolyDataMapper()
        mapper.SetInputConnection(source.GetOutputPort())
        actor = vtk.vtkActor()
        actor.SetMapper(mapper)
        actor.SetPickable(False)
        actor.SetObjectName(name)
        actor.GetProperty().SetLighting(False)
        actor.GetProperty().SetColor(*COLORS["idle"])
        actor.SetVisibility(False)
        self.renderer.AddActor(actor)
        return actor

    def handActors(self, hand=None):
        """The models of the hands (both, or one)."""
        hands = (LEFT, RIGHT) if hand is None else (hand,)
        return [self.skinnedHands[h].actor for h in hands if h in self.skinnedHands]

    def actors(self):
        actors = list(self.rings.values()) + self.handActors() + [glow.actor for glow in self.glows.values()]
        actors += [actor for actor in self.controllers.values() if actor is not None]
        actors += [actor for labels in self.buttonLabels.values() if labels is not None for actor in labels.actors()]
        return actors + ([self.ray] if self.ray is not None else [])

    def remove(self):
        self.showModels()
        if self.renderer is not None:
            for actor in self.actors():
                self.renderer.RemoveActor(actor)
        self.rings = {}
        self.skinnedHands = {}
        self.glows = {}
        self.controllers = {}
        self.controllerFiles = {}
        self.buttonLabels = {}
        self.ray = None
        self.rayLine = None
        self.renderer = None
        self.renderWindow = None
        self.pinching = {LEFT: False, RIGHT: False}
        self.joints = {LEFT: None, RIGHT: None}

    # ------------------------------------------------------------------
    def profile(self, hand):
        """The interaction profile of a hand ("" if unknown, e.g. SteamVR or
        a VTK without GetInteractionProfileOfHand)."""
        getter = getattr(self.renderWindow, "GetInteractionProfileOfHand", None)
        try:
            return getter(hand) if getter is not None else ""
        except Exception:  # noqa: BLE001
            return ""

    def tracked(self, hand):
        """The bare hand is in use (not a controller) and the gestures on."""
        return self.renderWindow is not None and HAND_PROFILE in self.profile(hand) and VRSetup.handGestures()

    def active(self):
        return self.tracked(LEFT) or self.tracked(RIGHT)

    def pose(self, hand):
        if self.renderWindow is None:
            return None
        matrix = vtk.vtkMatrix4x4()
        if not self.renderWindow.GetDeviceToWorldMatrixForDevice(device(hand), matrix):
            return None
        return matrix

    def setPinching(self, hand, pinching):
        self.pinching[hand] = bool(pinching)

    def controller(self, hand):
        """The glass model of the controller in the hand (its profile), or
        None (no model for it)."""
        path = controllerModelFile(self.profile(hand), hand)
        if self.controllerFiles.get(hand) == path:
            return self.controllers.get(hand)
        old = self.controllers.get(hand)
        if old is not None:
            self.renderer.RemoveActor(old)
        oldLabels = self.buttonLabels.pop(hand, None)
        if oldLabels is not None:
            oldLabels.remove()
        actor = None
        surface = loadControllerModel(path) if path else None
        if surface is not None:
            mapper = vtk.vtkPolyDataMapper()
            mapper.SetInputData(surface)
            mapper.ScalarVisibilityOff()
            actor = vtk.vtkActor()
            actor.SetMapper(mapper)
            actor.SetPickable(False)
            actor.SetObjectName(f"AstroVRController{side(hand)}")
            actor.SetVisibility(False)
            setGlass(actor)
            self.renderer.AddActor(actor)
            buttons = labelsForModel(path, hand)
            if buttons is not None:
                self.buttonLabels[hand] = ButtonLabels(self.renderer, f"AstroVRButtons{side(hand)}", *buttons)
        self.controllerFiles[hand] = path
        self.controllers[hand] = actor
        return actor

    # ------------------------------------------------------------------
    def update(self, rayLength=None, rayVisible=True):
        """Before each frame: the hands (or rings), the controllers, the
        ray. rayLength: where the ray meets the panel (m), or None;
        rayVisible: False while the tool of the brush points (off the
        panel)."""
        if self.renderWindow is None or not self.rings:
            return
        for hand in (LEFT, RIGHT):
            self.updateHand(hand)
            if hand == RIGHT:
                # the pointer: of the hand or of the controller
                pose = self.pose(hand) if rayVisible else None
                self.ray.SetVisibility(pose is not None)
                if pose is not None:
                    self.ray.SetUserMatrix(pose)
                    length = rayLength if rayLength is not None and 0.0 < rayLength < RAY_M else RAY_M
                    if abs(self.rayLine.GetPoint2()[2] + length) > 1e-6:
                        self.rayLine.SetPoint2(0.0, 0.0, -length)
                    self.ray.GetProperty().SetColor(*COLORS["pinch" if self.pinching[hand] else "idle"])

    def locateJoints(self, hand):
        """The joints of a hand now: (positions, radii), or None when the
        hand is not tracked."""
        getter = getattr(self.renderWindow, "GetHandJoints", None)
        if getter is None:
            return None
        try:
            found = getter(hand, self.jointPoints, self.jointRadii)
        except Exception:  # noqa: BLE001
            return None
        if not found or self.jointPoints.GetNumberOfPoints() != JOINT_COUNT:
            return None
        return ([self.jointPoints.GetPoint(i) for i in range(JOINT_COUNT)],
                [self.jointRadii.GetValue(i) for i in range(JOINT_COUNT)])

    def updateHand(self, hand):
        ring = self.rings[hand]
        pinching = self.pinching[hand]
        skinnedHand = self.skinnedHands.get(hand)
        glow = self.glows[hand]
        if self.tracked(hand):
            # a bare hand: no controller
            self.setModelVisible(hand, False)
            controller = self.controllers.get(hand)
            if controller is not None:
                controller.SetVisibility(False)
            labels = self.buttonLabels.get(hand)
            if labels is not None:
                labels.hide()
            joints = self.locateJoints(hand)
            self.joints[hand] = joints[0] if joints is not None else None
            if joints is not None and skinnedHand is not None:
                points, radii = joints
                skinnedHand.setJoints(points)
                setPinchColor(skinnedHand.actor, pinching)
                glow.update(points, radii, pinching)
            else:
                glow.actor.SetVisibility(False)
            if skinnedHand is not None:
                skinnedHand.actor.SetVisibility(joints is not None)
            joints = joints if skinnedHand is not None else None
            # no joints: the ring at the hand
            pose = None if joints is not None else self.pose(hand)
            ring.SetVisibility(pose is not None)
            if pose is not None:
                ring.SetUserMatrix(pose)
                ring.GetProperty().SetColor(*COLORS["pinch" if pinching else "idle"])
            return
        self.joints[hand] = None
        for actor in self.handActors(hand):
            actor.SetVisibility(False)
        glow.actor.SetVisibility(False)
        ring.SetVisibility(False)
        # a controller: of glass (as VTK draws it where there is no model)
        controller = self.controller(hand)
        pose = self.pose(hand) if controller is not None else None
        if controller is not None:
            controller.SetVisibility(pose is not None)
        if pose is not None:
            controller.SetUserMatrix(pose)
            setPinchColor(controller, pinching)
        labels = self.buttonLabels.get(hand)
        if labels is not None:
            if pose is not None:
                labels.update(pose, self.eyes(), self.renderWindow.GetPhysicalViewUp())
            else:
                labels.hide()
        self.setModelVisible(hand, pose is None)

    def eyes(self):
        """The head (world), or None."""
        matrix = vtk.vtkMatrix4x4()
        if self.renderWindow is None or not self.renderWindow.GetDeviceToWorldMatrixForDevice(
                vtk.vtkEventDataDevice.HeadMountedDisplay, matrix):
            return None
        return [matrix.GetElement(i, 3) for i in range(3)]

    def setModelVisible(self, hand, visible):
        """The model of the controller VTK draws at a hand (the Quest
        controller, or a box while no controller was seen)."""
        getter = getattr(self.renderWindow, "GetModelForDevice", None)
        model = getter(device(hand)) if getter is not None else None
        if model is None:
            return
        if visible and hand in self.hiddenModels:
            model.SetVisibility(True)
            self.hiddenModels.discard(hand)
        elif not visible and model.GetVisibility():
            model.SetVisibility(False)
            self.hiddenModels.add(hand)

    def showModels(self):
        if self.renderWindow is not None:
            for hand in list(self.hiddenModels):
                self.setModelVisible(hand, True)
        self.hiddenModels = set()
