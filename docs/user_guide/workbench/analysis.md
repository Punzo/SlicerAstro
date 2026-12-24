# Analysis

From the voxels to numbers: the **Measure**, **Process** and **Model** tabs of the [inspector](inspector.md).

## Measure

:::{div} panel-row
Distances, angles, positions, paths, regions and boxes, measured on the sky with the coordinates of the data.

- Choose a tool, then click in a view.
- A click on a measurement shows its values; a double click moves the views to it.

What each one computes is in [Measurements](../measurements.md).

![Measure: the separation of two galaxies](../../images/panel_measure.webp)
:::

## Process

:::{div} panel-row
The steps of the analysis. Each one opens its options, and the dot turns green when the dataset has its product. The result
is listed under the dataset, and the next steps can use it.

A step runs in the background. Its button shows the progress and can cancel it.

![Process: the steps of the analysis](../../images/panel_process.webp)
:::

| Step | Result | Method |
|---|---|---|
| {icon}`module-smoothing logic` **Smooth** | a cube with lower noise | [AstroSmoothing](../modules/astrosmoothing.md) |
| {icon}`module-masking logic` **Crop / blank** | a part of the cube, or the cube without some voxels | [AstroMasking](../modules/astromasking.md) |
| {icon}`module-moment-maps logic` **Moments** | integrated intensity, velocity field, dispersion | [AstroMomentMaps](../modules/astromomentmaps.md) |
| {icon}`module-profiles logic` **Profiles** | integrated spectrum, flux, W50, W20 | [AstroProfiles](../modules/astroprofiles.md) |
| {icon}`module-pv-slice logic` **PV slice** | position-velocity along a straight line | [AstroPVSlice](../modules/astropvslice.md) |
| {icon}`module-pv-diagram logic` **PV diagram** | position-velocity along a curve | [AstroPVDiagram](../modules/astropvdiagram.md) |
| {icon}`module-reproject logic` **Reproject** | the data on another grid, or a mosaic | [AstroReproject](../modules/astroreproject.md) |

## Model

:::{div} panel-row
A tilted-ring model of a disk galaxy, with 3DBarolo.

1. **Estimate** the geometry.
2. Check the rings and choose the free parameters.
3. **Fit** the model to the cube, or **Create model** from the values as they are.
4. Look at the **rings** (in the picture): they are plotted and listed, and can be edited to calculate the model again.
5. **Display** compares the model with the data in the views.

Details: [AstroModeling](../modules/astromodeling.md). Tutorial: [Kinematics](../../tutorials/kinematics.md).

![Model: the rotation curve and the rings of NGC 2403](../../images/panel_model.webp)
:::
