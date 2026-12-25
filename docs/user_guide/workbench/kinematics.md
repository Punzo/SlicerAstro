# Kinematics

A 3D view and a position-velocity slice show the gas in position and velocity. To know how a galaxy rotates you need a model: it
separates the rotation from the geometry of the disk
([From voxels to physics](../../concepts/products.md#models-of-the-rotation)).

| Tool | Result | Method |
|---|---|---|
| {icon}`module-pv-slice logic` **Process › PV slice** | position-velocity along a straight line | [AstroPVSlice](../modules/astropvslice.md) |
| {icon}`module-pv-diagram logic` **Process › PV diagram** | position-velocity along a curve, for example a tidal tail | [AstroPVDiagram](../modules/astropvdiagram.md) |
| {icon}`tabModel ui` **Model** | a tilted-ring model of the disk, with 3DBarolo (Di Teodoro & Fraternali 2015) | [AstroModeling](../modules/astromodeling.md) |

## Example: a position-velocity slice

1. Load **WEIN069** from the Home page. In **Process**, click **PV slice**.
2. The slice is a line on the moment-0 map. Drag its ends in a view, or type its centre, position angle and length. **Centre on
   peak** puts it on the brightest emission, **Major axis** along the major axis.

![A PV slice through the galaxies of WEIN069](../../images/workbench_pvslice.webp)

The PV view shows the position along the slice against the velocity. Along the major axis of a rotating disk the emission rises from the centre on both
sides, in opposite directions: this is the rotation curve, seen twice.

## Example: a tilted-ring model

NGC 2403 is a nearby spiral galaxy with a regular, rotating HI disk.

1. Load **NGC2403** from the Home page and open the **Model** tab.
2. In **Galaxy**, keep **Find source**: 3DBarolo looks for the galaxy in the cube. **Mask** uses the voxels of a mask instead.
3. Click **Estimate**. 3DBarolo finds the centre, the systemic velocity (about 133 km/s), the inclination (about 55°), the
   position angle (about 125°) and 41 rings, as wide as the beam. Check these values: they are the start of the fit.
4. Choose the parameters that are **free**: rotation velocity, dispersion, inclination, position angle.
5. Click **Fit**. It takes a few minutes, in the background. **Create model** makes the model of the values as they are,
   without a fit.

![The model of NGC 2403: the rotation curve on the PV slices along the major and minor axes, the model in 3D](../../images/workbench_model.webp)

:::{div} panel-row
**The rings** are plotted and listed: rotation velocity, dispersion, inclination, position angle. Here the rotation curve rises to
about 125 km/s within 5′ and then stays almost flat, up to about 135 km/s in the last rings. The inclination is about 60°.

**Compare the model with the data.** **Display** shows the contours of both, the model in 3D, and the rotation curve on the PV
slices. Where the contours differ, the gas does not follow the disk. The model cube is under NGC2403 in **Datasets**, and can be
shown in any view.

**Correct the model.** Edit the values in the table and click **Calculate model**: the model is made again without a fit.

![Model: the rotation curve and the rings of NGC 2403](../../images/panel_model.webp)
:::

Next: [Reprojection and mosaics](reprojection.md).
