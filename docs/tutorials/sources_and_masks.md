# Sources, masks and measurements

A source finder tells where the emission is; you decide if it is right. SoFiA 2 (Westmeier et al. 2021) found three sources in
WEIN069. In this tutorial you look at its mask and catalogue, correct them, and measure the separation of two galaxies.

## Load the mask and the catalogue

1. Load **WEIN069** (see [the first tutorial](first_cube.md)).
2. On the **Home** page, click the **WEIN069_MASK** sample. It loads the SoFiA
   mask and the catalogue, and attaches them to WEIN069 by their world
   coordinates.

The card of WEIN069 now lists its products, `WEIN069_mask` (3 segments) and
`WEIN069_catalogue` (3 sources). The mask is drawn over the data in every
view, one colour per source, and in 3D as surfaces:

![The SoFiA mask of WEIN069 in 3D](../images/hero_mask.webp)

## Look at the mask

Open the **Mask** tab of the inspector:

![The Mask tab](../images/workbench_mask.webp)

The list has one segment for each source, with the name of the SoFiA catalogue. The eye shows or hides a segment.

## Correct it

1. Click **Edit** and choose the segment of the largest galaxy.
2. Choose **Erase** among the effects, and erase a few voxels at the edge of the galaxy in the channel map.
3. Click **Undo**, or press `Ctrl+Z`.

**Paint**, **Draw** and **Threshold** work in the same way. To select a whole structure in 3D, use the
[Cloud Lasso](cloud_lasso.md). **Save as FITS** saves the mask, with one number for each source.

The next steps use the mask: the moment maps, the spectra and the models are computed on the voxels of a source, and not on the
noise around it.

## The catalogue

Open the **Sources** tab:

![The Sources tab](../images/workbench_sources.webp)

The table lists the sources of the catalogue with the columns of SoFiA
(name, position `x` `y` `z`, integrated flux `f_sum`, line widths `w20`
`w50`, size and orientation of the ellipse...). A click on a row goes to
the source; a click on a point in a view selects its row. **3D**, **2D** and
**Labels** show the sources in the views.

The catalogue can be changed: turn **Move** on and drag a point in a view,
its row follows; edit a cell, the point follows. The cells changed are
marked, and **Add source** adds a source with a click in a view.
**Export** saves the catalogue with its changes; **Import** adds another
catalogue.

## Measure on the sky

Open the **Measure** tab and choose **Distance**. In the channel map click the
brightest emission of the largest galaxy, then the one of the source to the
west. The line is shown in the channel of its points and in the 3D view:

![The separation of two sources](../images/workbench_measure.webp)

The line is measured on the sky, with the world coordinates of the cube:
the **angular separation** of the two points (about 6.5′ here) and their
**velocity difference** (zero here: both points are in the same channel). A click on the
measurement in the list shows its values below. **Path** measures a length
along a curve, **Region** a perimeter and an area, **Angle** an angle on the
sky.

Next: [The Cloud Lasso](cloud_lasso.md).
