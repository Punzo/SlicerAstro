# Kinematics

In this tutorial you cut a position-velocity slice through WEIN069, then
fit a tilted-ring model of the disk of NGC 2403 with 3DBarolo (Di Teodoro &
Fraternali 2015).

Load **WEIN069** from the Home page.

## A position-velocity slice

1. Open **Process** and click **PV slice**.
2. The slice is a line on the moment-0 map, shown in the panel and in the
   views. Drag its ends in a view, or type its centre (RA, Dec), position
   angle (PA) and length in the panel. **Centre on peak** puts it on the
   brightest emission, and **Major axis** along the major axis of the
   emission.
3. The PV view shows the cube along the line: position along the slice
   against velocity.

![A PV slice through the galaxies of WEIN069](../images/workbench_pvslice.webp)

Along the major axis of a rotating disk, the PV slice shows the rotation
curve, twice: rising from the centre on both sides, in opposite directions.
**PV diagram** (the next step) cuts the cube along a curve instead, e.g.
along a tidal feature.

## A tilted-ring model with 3DBarolo

The 3D view and the PV slice show the gas in position and velocity. To know how the galaxy rotates, you need a model: it
separates the rotation from the geometry of the disk
([From voxels to physics](../concepts/products.md#models-of-the-rotation)).

NGC 2403 is a nearby spiral galaxy with a regular, rotating disk of HI.
Load **NGC2403** from the Home page: its card becomes the active one.

1. Open the **Model** tab.
2. **Galaxy**: keep **Find source**. 3DBarolo looks for the galaxy in the
   cube (or choose **Mask** to model the voxels of a mask).
3. Click **Estimate**. 3DBarolo estimates the centre, the systemic velocity
   (about 133 km/s), the inclination (about 55°), the position angle (about
   125°) and the rings: 41 rings 29.7″ wide (the beam), out to about 20′.
   The values fill the fields (the mode becomes **Manual**), to be checked
   or changed.
4. Choose which parameters are **free** in the fit (rotation velocity,
   dispersion, inclination, position angle...).
5. Click **Fit** (or **Create model** for the model of the values as they
   are, without a fit). The fit runs in the background (a few minutes for
   NGC 2403), with *Cancel*.

![The model of NGC 2403: the rotation curve on the PV slices along the major and minor axes, the model in 3D](../images/workbench_model.webp)

The results:

- the **rings** in a plot and a table: the rotation velocity of each ring
  (the rotation curve), the dispersion, the inclination, the position
  angle... The menu chooses the parameter plotted;

  ![The rotation curve of NGC 2403](../images/workbench_model_rings.webp)

  The rotation curve rises to about 125 km/s within 5′ and stays flat out
  to the last ring, rising a little to about 135 km/s beyond 13′. The fit
  gives an inclination of about 60° and a position angle of about 124°; the
  dispersion falls from about 18 km/s in the centre to about 8 km/s outside;

- **Display**: the contours of the data and of the model (in 2D), the model
  in 3D, the rotation curve on the PV slices along the major and minor axes,
  and the **model region** (the voxels of the model, off by default);
- the **model cube** (`NGC2403_model_…` under NGC2403 in Datasets), to
  compare with the data in any view.

Edit values in the table and click **Calculate model** for the model of the
table without a fit. On the PV slice along the major axis, the rotation
curve follows the emission on both sides of the centre; the contours of the
model over those of the data show where the gas does not follow the disk.

Next: [The Antennae in the Virtual Observatory](sky_search.md).
