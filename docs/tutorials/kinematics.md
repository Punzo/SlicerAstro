# 6. Kinematics: PV slices and 3DBarolo

In this tutorial you cut a position-velocity slice through WEIN069 and fit a
tilted-ring model of its largest galaxy with 3DBarolo (Di Teodoro &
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

1. Open the **Model** tab.
2. **Galaxy**: keep **Find source**. 3DBarolo looks for the galaxy in the
   cube (or choose **Mask** to model the voxels of a mask).
3. Click **Estimate**. 3DBarolo estimates the centre, the systemic velocity
   (about 2835 km/s), the inclination (about 40°), the position angle and
   the rings. The values fill the fields (the mode becomes **Manual**), to
   be checked or changed.
4. **Fit the disk only.** The estimate has 15 rings, 7.3″ wide: out to
   about 110″, through the tidal tail of the galaxy. The tail does not
   rotate with the disk, and a fit of its rings goes wrong (rotation
   velocities of 0 or 340 km/s, a model larger than the galaxy). Set
   **Rings** to **8**: the rings then end at about 59″, within the disk (the
   emission fills every ring out to about 80″, the tail beyond).
5. Choose which parameters are **free** in the fit (rotation velocity,
   dispersion, inclination, position angle...).
6. Click **Fit** (or **Create model** for the model of the values as they
   are, without a fit). The fit runs in the background (a few seconds for
   WEIN069), with *Cancel*.

![The model of the disk of the largest galaxy of WEIN069 (yellow, in 3D): the tidal tail is left out](../images/workbench_model.webp)

The results:

- the **rings** in a plot and a table: the rotation velocity of each ring
  (the rotation curve), the dispersion, the inclination, the position
  angle... The menu chooses the parameter plotted;

  ![The rotation curve](../images/workbench_model_rings.webp)

  The rotation curve rises to about 224 km/s within 20″ (a little more
  than a beam), stays flat and falls gently to about 203 km/s at 55″;

- **Display**: the contours of the data and of the model (in 2D), the model
  in 3D, the rotation curve on the PV slices along the major and minor axes,
  and the **model region** (the voxels of the model, off by default);
- the **model cube** (`WEIN069_model_…` under WEIN069 in Datasets), to
  compare with the data in any view.

Edit values in the table and click **Calculate model** for the model of the
table without a fit. The model in 3D (yellow) over the data shows where the
gas does not follow the disk: here, the tidal tail.

Next: [WEIN069 in virtual reality](astrovr.md).
