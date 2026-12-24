# Seeing in three dimensions

A screen has two dimensions and a cube has three. Every view leaves something out, and a good look at
a cube uses more than one.

| View | Shows | Hides |
| --- | --- | --- |
| **Channel map** | the exact values at one velocity | how the structure goes on in the other channels |
| **Position-velocity slice** | the motion along one line on the sky | what is beside the line |
| **Moment map** | the whole galaxy in one picture | two components on the same line of sight: they become one average |
| **Volume rendering** | the whole structure, and how its parts are connected | the exact values, and what is behind |

In a set of channel maps, a tidal tail is a small patch that moves from map to map, and the eye has to
put the pieces together. In the volume rendering it is one object. This is the strength of 3D: it shows what is
**coherent**, in position and velocity together. Tidal tails, filaments, bridges and gas outside the disk stand out,
also when they are faint and no model describes them ([Punzo et al. 2015](https://arxiv.org/abs/1505.06976)).

## The third axis is velocity

A data cube is not a three-dimensional picture of a galaxy. Two of its axes are the sky, where the galaxy is seen in
projection. The third is the velocity along the line of sight, $v$. The distance along the line of sight, and the two
velocities across the sky, are not measured.

![A disk in space and in the cube, and two clouds with the same place in the cube](../images/scheme_depth.svg)

The shape in the 3D view therefore mixes geometry and motion, and different galaxies can give the same shape:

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

Each pixel of the 3D view is a ray through the cube. The **colour function** gives each value along the
ray a colour $c$ and an opacity $\alpha$, and the samples are combined from the front to the back:

$$
C = \sum_i c_i\,\alpha_i \prod_{j<i} (1 - \alpha_j).
$$

What you see is decided by the opacity. Where it is zero the cube is transparent, and this is how the
noise is removed from the picture:

- **Surfaces** are peaks of opacity around chosen levels, by default 3, 7 and 15σ. They show the shape: the
  outer surface is the faint gas, the inner ones the bright gas.
- **Emission** makes the opacity grow with the value. It shows how the brightness is distributed, and
  faint gas is less evident.
- **Maximum intensity** keeps the highest value of each ray. No opacity is needed, but the depth is lost.

The levels are multiples of the noise, so the same function suits cubes of different instruments. The
list of functions is in [AstroVolume](../user_guide/modules/astrovolume.md#3d-display).

## Reading a 3D view

- **Turn it.** On a still picture the depth is ambiguous; motion makes it clear. From the front, along the
  velocity axis, you see the sky. From the side you see position against velocity.
- **Change the level.** Real emission grows smoothly when the level goes down from 5 to 3σ. Noise appears
  everywhere as small isolated spots.
- **Check in the slices.** The 2D views have the exact values. With the crosshair (`Shift` and the mouse) they show
  the same position, so a structure found in 3D can be examined channel by channel.
- **Use both hands.** In [virtual reality](../user_guide/virtual_reality.md) the depth is seen directly,
  and a structure can be selected with the hands. The depth is still the velocity.

Next: [Signal and masks](masks.md).
