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
  the **Cloud Lasso** of SlicerAstro (see
  [below](#select-a-galaxy-with-the-cloud-lasso)). The Cloud Lasso draws a
  lasso around a cloud of emission and keeps the voxels within a range of
  intensities, from 3 times the noise by default (`n` `m` lower or raise
  the minimum, `k` `l` the maximum, `c` turns on or off the update of the
  last lasso when the range changes, `x` switches between fill and erase);
- **Save as FITS** saves the mask as a FITS mask (one integer per source, like
  SoFiA's).

Try it: choose the segment of the largest galaxy, choose **Erase**, and erase
a few voxels of its edge in the channel map. Undo it with **Undo**, above
the effects (or `Ctrl+Z`).

The mask is used by the other steps: the moment maps and spectra of the
sources only (next tutorial), the region of 3DBarolo, and the crop or
blanking of the cube (**Process › Crop / blank**).

## Select a galaxy with the Cloud Lasso

The Cloud Lasso selects a cloud of emission: you draw a lasso around it, and
the voxels inside the lasso with an intensity in a range are added to the
segment (by default, from 3 times the noise to the maximum of the cube).
Drawn in the 3D view, the lasso goes through the whole cube along the line
of sight; drawn in a channel map, it selects only the channel shown.

Make your own mask of the largest galaxy of WEIN069:

1. In the **Mask** tab, click **Edit**. Click the eye above the list to hide
   the SoFiA segments, then **+**: a new segment, `Segment_1`, is added and
   selected.
2. Choose the **Cloud Lasso** (the lasso icon among the effects). The
   **Editable intensity range** under **Masking** is the range of the lasso.
3. In the bar of the 3D view, click **Look from** and choose **From +f**: you
   look along the spectral axis, at the sky as in the channel maps (east on
   the left).
4. Drag a lasso around the largest galaxy, the one with the tidal tail,
   following its outline. When you release the button, its emission in all
   the channels is added to the segment.

   ![A free-form lasso drawn around the largest galaxy of WEIN069 in the 3D view, seen along the spectral axis](../images/workbench_cloudlasso_3d.webp)

5. Rotate the 3D view: the segment is the galaxy and its tail in 3D. A few
   small clouds of noise above 3 times the noise are selected too: the
   **Islands** effect removes them.
6. Now a lasso in a channel map: click **+** for a second segment, and drag a
   lasso around the source to the west in a channel map. While you draw, the
   voxels of the channel that the lasso selects are shown in the colour of
   the segment; only that channel is filled. Move to another channel with the
   scrubber and draw again to add it.
7. Tune the selection: press `c` (**Update the last lasso with the intensity
   range**), then `m` to raise the minimum of the range: the last lasso, in
   the 3D view or in a channel map, is applied again and keeps only the
   brighter emission; `n` lowers the minimum again.

![The Cloud Lasso: the largest galaxy selected in the 3D view through all the channels (pink), and a lasso being drawn around the source to the west in a channel map (cyan)](../images/workbench_cloudlasso.webp)

Show the SoFiA segment of the galaxy again (its eye) to compare the two
masks. `x` switches the lasso between **Fill** and **Erase** (erase the
voxels inside the lasso), and **Undo** (or `Ctrl+Z`) undoes the last lasso;
**Redo** does it again.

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

Next: [Moment maps and spectra](moments_and_profiles.md).
