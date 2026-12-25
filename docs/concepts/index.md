# Concepts

A radio interferometer or an integral-field spectrograph measures the intensity of a spectral line at each position on
the sky and at each velocity:

$$
I = I(\alpha, \delta, v).
$$

Two of these coordinates are positions on the sky, the third is a velocity. A cube is therefore not a picture of the
galaxy in space: its 3D view mixes the morphology, the kinematics and the geometry of the gas ([Punzo et al.
2015](https://arxiv.org/abs/1505.06976)).

Most of the gas of a spiral galaxy is in a regularly rotating disk. Around it there can be gas that does not follow
this rotation: tidal tails, filaments and extraplanar gas. It is often faint, and it is important to understand how
galaxies gain and lose their gas.

The disk and these structures are coherent in position and velocity, so a 3D view shows them at once. What they are
and how they move is found with measurements and with a model. The analysis of a cube follows this path: from the
voxels to the structures, and from the structures to masses, velocities and orbits.

These pages explain the ideas behind each step. The pages of [the AstroWorkbench](../user_guide/workbench.md)
show the steps in practice, with examples, and the [modules](../user_guide/modules/index.md) describe the methods in detail.

::::{grid} 1 1 2 2
:gutter: 3

:::{grid-item-card} {tile}`cube3d data` The data cube
:link: data_cube
:link-type: doc
What a voxel contains: beam, channel, unit and noise.
:::

:::{grid-item-card} {tile}`compass data` Coordinates
:link: ../user_guide/coordinates
:link-type: doc
The grid of the file, the sky, and the velocity.
:::

:::{grid-item-card} {tile}`volume ui` Seeing in three dimensions
:link: visualization
:link-type: doc
What the third axis means, and what each view shows and hides.
:::

:::{grid-item-card} {tile}`tabMask ui` Signal and masks
:link: masks
:link-type: doc
Which voxels belong to the source, and why the choice matters.
:::

:::{grid-item-card} {tile}`module-moment-maps logic` From voxels to physics
:link: products
:link-type: doc
Moment maps, spectra, position-velocity slices and models.
:::
::::

All the pictures in these pages show the same galaxy, so that you can compare them. It is a model: a rotating gas disk
with an inclination of 60°, observed with a Gaussian beam and with noise.

```{toctree}
:hidden:

data_cube
../user_guide/coordinates
visualization
masks
products
```
