"""The scene of virtual reality: the sky all around, the data in an "orb".

- The sky: the Milky Way at infinity (vtkSkybox, an equirectangular panorama:
  ESO/S. Brunier, CC BY 4.0), the galactic plane along the horizon.
  With passthrough (the room seen through the cameras of the headset) the
  room is the background: no sky.
- The orb: a dark crystal ball around the data. Only its far side is
  drawn (front faces culled): black behind the data, nothing between the eye
  and the data; its edge glows faintly.

The decoration goes on any renderer: the one of the headset and, to look at
it without a headset, the one of a 3D view.
"""

import os

import vtk

SKY_FILE = os.path.join(os.path.dirname(os.path.dirname(__file__)), "Resources", "VR", "MilkyWay.jpg")
SKY_CREDIT = "Milky Way panorama: ESO/S. Brunier (CC BY 4.0)"

# the edge of the ball: brighter where the surface is seen edge-on
RIM_SHADER = """//VTK::Light::Impl
  {
  vec3 rimN = normalize(normalVCVSOutput);
  vec3 rimV = normalize(-vertexVC.xyz);
  float rim = pow(1.0 - abs(dot(rimN, rimV)), rimPower);
  gl_FragData[0] = vec4(rimColor * rim, mix(baseOpacity, 1.0, rim));
  }
"""


class VRScene:
    """The sky and the orb on one renderer."""

    def __init__(self):
        self.renderer = None
        self.skybox = None
        self.orb = None
        self.sphere = None
        self.texture = None
        self.skyVisible = True
        self.passthrough = False
        self.orbVisible = True
        self.up = None
        self.direction = None

    # ------------------------------------------------------------------
    def skyTexture(self):
        if self.texture is None:
            reader = vtk.vtkJPEGReader()
            reader.SetFileName(SKY_FILE)
            texture = vtk.vtkTexture()
            texture.SetInputConnection(reader.GetOutputPort())
            texture.InterpolateOn()
            texture.MipmapOn()
            texture.RepeatOff()
            texture.EdgeClampOn()
            self.texture = texture
        return self.texture

    def makeSkybox(self):
        skybox = vtk.vtkSkybox()
        skybox.SetProjectionToSphere()
        skybox.SetTexture(self.skyTexture())
        # the up direction of the scene (RAS: superior), the panorama's
        # centre (galactic centre) towards anterior
        skybox.SetFloorPlane(0.0, 0.0, 1.0, 0.0)
        skybox.SetFloorRight(1.0, 0.0, 0.0)
        skybox.SetPickable(False)
        skybox.SetObjectName("AstroVRSky")
        return skybox

    def makeOrb(self):
        sphere = vtk.vtkSphereSource()
        sphere.SetThetaResolution(96)
        sphere.SetPhiResolution(64)
        normals = vtk.vtkPolyDataNormals()
        normals.SetInputConnection(sphere.GetOutputPort())
        mapper = vtk.vtkPolyDataMapper()
        mapper.SetInputConnection(normals.GetOutputPort())
        actor = vtk.vtkActor()
        actor.SetMapper(mapper)
        actor.SetPickable(False)
        actor.SetObjectName("AstroVROrb")
        prop = actor.GetProperty()
        prop.SetColor(0.0, 0.0, 0.0)
        prop.SetOpacity(0.85)
        prop.FrontfaceCullingOn()
        prop.SetAmbient(0.0)
        prop.SetDiffuse(0.0)
        prop.SetSpecular(0.0)
        shaderProperty = actor.GetShaderProperty()
        shaderProperty.AddFragmentShaderReplacement("//VTK::Light::Impl", True, RIM_SHADER, False)
        uniforms = shaderProperty.GetFragmentCustomUniforms()
        uniforms.SetUniform3f("rimColor", [0.55, 0.7, 1.0])
        uniforms.SetUniformf("rimPower", 4.0)
        uniforms.SetUniformf("baseOpacity", 0.85)
        self.sphere = sphere
        return actor

    # ------------------------------------------------------------------
    def install(self, renderer, bounds=None):
        """Adds the sky and the orb to the renderer (bounds: of the data,
        RAS [xmin, xmax, ymin, ymax, zmin, zmax])."""
        if self.renderer is not None:
            self.remove()
        self.renderer = renderer
        self.skybox = self.makeSkybox()
        self.orb = self.makeOrb()
        renderer.AddActor(self.skybox)
        renderer.AddActor(self.orb)
        self.skybox.SetVisibility(self.skyShown())
        if self.up is not None:
            self.setUp(self.up, self.direction)
        self.setBounds(bounds)

    def remove(self):
        if self.renderer is not None:
            for actor in (self.skybox, self.orb):
                if actor is not None:
                    self.renderer.RemoveActor(actor)
        self.renderer = None
        self.skybox = None
        self.orb = None

    def installed(self):
        return self.renderer is not None

    def setBounds(self, bounds):
        """The orb around the data: the sphere through the corners of
        the bounds, 5 % larger. No bounds (no data): no orb."""
        if self.orb is None:
            return
        valid = bounds is not None and len(bounds) == 6 and bounds[0] <= bounds[1] \
            and bounds[2] <= bounds[3] and bounds[4] <= bounds[5]
        if not valid:
            self.orb.SetVisibility(False)
            return
        center = [(bounds[2 * i] + bounds[2 * i + 1]) / 2.0 for i in range(3)]
        halfDiagonal = 0.5 * sum((bounds[2 * i + 1] - bounds[2 * i]) ** 2 for i in range(3)) ** 0.5
        self.sphere.SetCenter(center)
        self.sphere.SetRadius(max(halfDiagonal, 1e-3) * 1.05)
        self.orb.SetVisibility(self.orbVisible)

    def setUp(self, up, direction=None):
        """The horizon of the sky across the up direction of the room (world
        coordinates); direction: where the user looks first (the galactic
        centre ahead)."""
        self.up = list(up)
        self.direction = list(direction) if direction is not None else None
        if self.skybox is None:
            return
        self.skybox.SetFloorPlane(up[0], up[1], up[2], 0.0)
        if direction is not None:
            # right of the user: direction x up
            right = [direction[1] * up[2] - direction[2] * up[1],
                     direction[2] * up[0] - direction[0] * up[2],
                     direction[0] * up[1] - direction[1] * up[0]]
            if sum(c * c for c in right) > 1e-12:
                self.skybox.SetFloorRight(right)

    def radius(self):
        return self.sphere.GetRadius() if self.sphere is not None else 0.0

    def center(self):
        return self.sphere.GetCenter() if self.sphere is not None else (0.0, 0.0, 0.0)

    def skyShown(self):
        return self.skyVisible and not self.passthrough

    def setSkyVisible(self, visible):
        self.skyVisible = bool(visible)
        if self.skybox is not None:
            self.skybox.SetVisibility(self.skyShown())

    def setPassthrough(self, passthrough):
        """The room around (passthrough active): no sky."""
        self.passthrough = bool(passthrough)
        if self.skybox is not None:
            self.skybox.SetVisibility(self.skyShown())

    def setOrbVisible(self, visible):
        self.orbVisible = bool(visible)
        if self.orb is not None and self.sphere is not None and self.sphere.GetRadius() > 0:
            self.orb.SetVisibility(self.orbVisible)
