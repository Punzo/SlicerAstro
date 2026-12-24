# Concepts

A radio telescope, or an integral-field spectrograph, does not take a picture of a galaxy. It
measures the intensity of a spectral line at each position on the sky and at each velocity:

$$
I = I(\alpha, \delta, v).
$$

Two of the three coordinates are the sky and the third is a velocity, so a cube is not a picture of the galaxy in space. It
mixes the geometry of the gas with its motion. A structure that is coherent in the cube, a rotating disk, a tail pulled out
by a companion, a filament, is seen at once in three dimensions. What it is, and how it moves, needs a model.

The analysis of a cube goes from the numbers $I$ to these structures, and from the structures to masses, velocities and
orbits.

These pages explain the ideas behind each step, once and in general. The tutorials show the steps
in practice, and the other sections describe the window and the methods in detail.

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

The pictures in these pages are computed from one model: a rotating gas disk, inclined by 60°,
observed with a Gaussian beam and with noise. You can compare them, because they all show the same
galaxy.

```{toctree}
:hidden:

data_cube
../user_guide/coordinates
visualization
masks
products
```
