# 3. Sources, masks and measurements

SoFiA 2 (Westmeier et al. 2021) found three sources in WEIN069. In this
tutorial you load its mask and catalogue, look at the sources, edit the mask
and measure the separation of two galaxies on the sky.

## Load the mask and the catalogue

1. Load **WEIN069** (see [the first tutorial](first_cube.md)).
2. On the **Home** page, click the **WEIN069_MASK** sample. It loads the SoFiA
   mask and the catalogue, and attaches them to WEIN069 by their world
   coordinates.

The card of WEIN069 now lists its products, `WEIN069_mask` (3 segments) and
`WEIN069_catalogue` (3 sources). The mask is drawn over the data in every
view, one colour per source, and in 3D as surfaces:

![The SoFiA mask of WEIN069 in 3D](../images/hero_mask.webp)

## The mask

Open the **Mask** tab of the inspector:

![The Mask tab](../images/workbench_mask.webp)

- the list has a segment per source, named after the SoFiA catalogue (e.g.
  `SoFiA J050439.39+431804.7`). The eye shows or hides a segment;
- **Edit** opens the Segment Editor in the tab. Choose a segment, then an
  effect: **Paint** or **Erase** with a brush, **Draw**, **Threshold**, or
  the **Cloud Lasso** of SlicerAstro. The Cloud Lasso draws a lasso around a
  cloud of emission and keeps the voxels within a range of intensities,
  from 3 times the noise by default (`n` `m` lower or raise the minimum,
  `k` `l` the maximum, `c` turns on or off the update of the last lasso
  when the range changes, `x` switches between fill and erase);
- **Export** saves the mask as a FITS mask (one integer per source, like
  SoFiA's).

Try it: choose the segment of the largest galaxy, choose **Erase**, and erase
a few voxels of its edge in the channel map. Undo with `Ctrl+Z`.

The mask is used by the other steps: the moment maps and spectra of the
sources only (next tutorial), the region of 3DBarolo, and the crop or
blanking of the cube (**Process › Crop / blank**).

## The catalogue

Open the **Sources** tab:

![The Sources tab](../images/workbench_sources.webp)

The table lists the sources of the catalogue with the columns of SoFiA
(name, position `x` `y` `z`, integrated flux `f_sum`, line widths `w20`
`w50`, size and orientation of the ellipse...). **Points**,
**Labels** and **2D** show them in the views, and a click on a row goes to
the source. **Import** adds another catalogue.

## Measure on the sky

Open the **Measure** tab and choose **Distance**. Click the centre of the
largest galaxy in the channel map, then the centre of the source to the west:

![The separation of two sources](../images/workbench_measure.webp)

The line is measured on the sky, with the world coordinates of the cube:
the **angular separation** of the two points (about 10′ here) and their
**velocity difference** (the channels of the two points). A click on the
measurement in the list shows its values below. **Path** measures a length
along a curve, **Region** a perimeter and an area, **Angle** an angle on the
sky.

Next: [Moment maps, spectra and contours](moments_and_profiles.md).
