# Seeing in three dimensions

A cube has three dimensions and a screen has two, so every view leaves something out. There is not a single best way
to look at a cube: the strength is in the combination of several linked views.

| View | Shows | Hides |
| --- | --- | --- |
| **Channel map** | the exact values at one velocity | how the structure goes on in the other channels |
| **Position-velocity slice** | the motion along one line on the sky | what is beside the line |
| **Moment map** | the whole galaxy in one picture | two components on the same line of sight: they become one average |
| **Volume rendering** | the whole structure, and how its parts are connected | the exact values, and what is behind |

In a movie of channel maps, a tidal tail is a small patch that moves from one map to the next. You have to remember
the other channels, and to reconstruct the structure in your mind. In a volume rendering the tail is one object, easy
to recognise because the data are **coherent** in all three dimensions. The same holds for filaments, bridges and
extraplanar gas, also when they are faint and no model describes them ([Punzo et al.
2015](https://arxiv.org/abs/1505.06976)).

The 3D view has its limits. Gas well below 3σ is difficult to find also in 3D:
[smooth](../user_guide/modules/astrosmoothing.md) the cube first. And a rendering is qualitative: the values are read
in the 2D views and in the spectra.

## The third axis is velocity

The 3D view of a cube is not a 3D picture of a galaxy. Two of its axes are the sky, where the galaxy is seen in
projection. The third is the velocity along the line of sight, $v$. An observation does not measure the distance along
the line of sight, nor the two components of the velocity across the sky.

![A disk in space and in the cube, and two clouds with the same place in the cube](../images/scheme_depth.svg)

The shape in the 3D view therefore mixes geometry and motion, and different galaxies can give the same shape. Radio
astronomers learned to read channel maps and position-velocity slices; a 3D view has to be learned in the same way:

- **A rotating disk**, flat in space, is a twisted surface in the cube. The twist is the rotation curve, not a warp of the
  disk.
- **Rotation and inclination** are combined: the cube contains $v_\mathrm{rot} \sin i$. A slowly rotating disk seen from the
  side and a fast one seen almost from the front can have the same velocities.
- **Falling in or flowing out** look the same. A cloud that moves away from us falls onto the disk if it is in front of it,
  and leaves the disk if it is behind it.
- **Close in the cube is not close in space.** Two clouds at different distances overlap when they have the same position on
  the sky and the same velocity.

:::{important}
Use the 3D view to **find and follow** structures, and to decide what needs an explanation. To **interpret** the kinematics,
fit a [model](products.md#models-of-the-rotation): it says which geometry and which motions reproduce the cube, and which
gas they do not explain.
:::

## Volume rendering

![Values along a ray, the colour function, and three renderings of the same cube](../images/scheme_rendering.svg)

Volume rendering makes a 2D picture of the whole cube. Each pixel of the picture is a ray through the cube. The
**colour function** gives each value along the ray a colour $c$ and an opacity $\alpha$, and the samples are combined
from the front to the back:

$$
C = \sum_i c_i\,\alpha_i \prod_{j<i} (1 - \alpha_j).
$$

The opacity decides what you see. Where it is zero the cube is transparent, and this is how the noise is removed from
the picture. There are three common ways to show a cube:

- **Surfaces** are peaks of opacity around chosen levels, by default 3, 7 and 15σ. They show the shape: the
  outer surface is the faint gas, the inner ones the bright gas.
- **Emission** makes the opacity grow with the value. It shows how the brightness is distributed, and
  faint gas is less evident.
- **Maximum intensity** keeps the highest value of each ray. No opacity is needed, but the depth is lost.

The levels are multiples of the noise, so the same function suits cubes of different instruments. The
list of functions is in [AstroVolume](../user_guide/modules/astrovolume.md#3d-display).

## Reading a 3D view

- **Turn it.** The depth is ambiguous in a still picture, and clear when the cube moves. From the front, along the
  velocity axis, you see the sky. From the side you see position against velocity.
- **Change the level.** Real emission grows smoothly when the level goes down from 5σ to 3σ. Noise appears everywhere,
  as small isolated spots.
- **Check in the slices.** The 2D views have the exact values. The crosshair (`Shift` and the mouse) shows the same
  position in all the views, so you can examine a structure found in 3D channel by channel.
- **Use virtual reality.** With a mouse and a screen, the interaction with a volume is limited to two dimensions. In
  [virtual reality](../user_guide/virtual_reality.md) you see the depth directly, and you select a structure with your
  hands. The depth is still the velocity.

Next: [Signal and masks](masks.md).
