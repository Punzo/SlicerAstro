# 3. Moment maps, spectra and contours

In this tutorial you compute the moment maps of the largest galaxy of
WEIN069 with its SoFiA mask, the integrated spectrum of the cube, and draw
contours.

Load **WEIN069** and **WEIN069_MASK** from the Home page (see
[the previous tutorial](sources_and_masks.md)).

## Moment maps

1. Open **Process** in the inspector and click **Moments**.
2. In **Maps**, keep **0th** (flux), **1st** (velocity) and **2nd**
   (dispersion).
3. In **Which voxels**, choose **Mask**, and in the list the segment of the
   largest galaxy, `SoFiA J050439.39+431804.7`. The maps use the voxels of
   that source (with a mask, the velocity range does not apply). With
   **Threshold** instead, they use the voxels above a level in units of the
   noise, within the velocity range chosen on the spectrum.
4. Click **Compute 3 maps**.

The maps are added under WEIN069 in **Datasets** (`WEIN069_mom0` in
Jy/beam km/s, `WEIN069_mom1` and `WEIN069_mom2` in km/s). The moment-0 map
replaces the second channel map. Drag `WEIN069_mom1` from Datasets onto the
channel map to see the velocity field:

![The velocity field (left) and the moment-0 map (top right) of WEIN069](../images/workbench_moments.webp)

The velocity field goes from blue (approaching) to red (receding): the gas
of the galaxy rotates in a disk. Move the cursor over it: the status
bar shows the velocity of each pixel.

## The integrated spectrum

1. In **Process**, click **Profiles**.
2. Keep the **velocity range** found from the line (**Auto from line**), or
   drag its ends on the spectrum, and choose what to integrate (**Integrate
   over**): the **Cube** above a threshold (3σ by default), or a segment of
   the **Mask**.
3. Click **Compute profile**.

The **Spectrum** of the panel shows the profile with its W50 band and W20
lines, and below it the integrated flux, the peak, the systemic velocity
(the middle of W50) and W20. **Open in plot view** plots it in the layout
with a plot (the fourth layout button of the header), and **CSV** saves it:

![The integrated spectrum of WEIN069](../images/workbench_profiles.webp)

## Contours

1. Open **Inspect** and its **Contours** section.
2. Keep the source **This dataset**, type the levels `3, 6, 12` and keep the
   unit **σ** (the noise of the cube).
3. Click **Draw contours**.

The contours are drawn on the channel maps and the moment maps. Their source
can also be another dataset: the HI contours of a cube over an optical image,
for example, are drawn from the Contours section of the image (the data are
reprojected on its grid). A chip on the card of the image then shows or hides
them.

![Contours of WEIN069 at 3σ, 6σ and 12σ](../images/workbench_contours.webp)

Next: [Contours](contours.md): WEIN069 over its channel maps, and the HI of
NGC 2403 over an optical image.
