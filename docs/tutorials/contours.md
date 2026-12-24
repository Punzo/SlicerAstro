# 5. Contours

In this tutorial you draw contours of a data cube over its own channel maps
(WEIN069), then the HI of a galaxy over an optical image: the column density
of NGC 2403 over the Digitized Sky Survey.

Contours are drawn from the **Contours** tab of the inspector, on the
dataset shown in the views. Their **source** is the dataset itself, or
another dataset: then its data are reprojected on the grid of the dataset
shown, so the two need not have the same pixels, only overlapping sky.

## WEIN069: contours of the data cube

1. Load **WEIN069** from the Home page.
2. For contours that read well, show the data in grey: **2D Display ›
   Colours › Grey**.
3. Open the **Contours** tab. Keep the source **This dataset**.
4. Type the levels `3, 6, 12` and keep the unit **σ**: the levels are 3, 6
   and 12 times the noise of the cube (σ = 0.338 mJy/beam, shown below the
   levels).
5. Click **Draw contours**, then the **smooth** button beside it (Λ) for
   smooth lines instead of the outlines of the pixels.

![Contours of WEIN069 at 3σ, 6σ and 12σ over its channel map](../images/workbench_contours_cube.webp)

The contours are drawn in every channel of the cube, in the slice views (not
in the 3D view, which shows the masks): move through the channels (the
scrubber, or the mouse wheel in the view) and they follow the emission from
channel to channel. They are a product of WEIN069 in **Datasets**,
**HI contours · self** (3 levels): a click shows or hides them, a drag onto
a slice view showing WEIN069 shows them there, and the list below **Draw
contours** has an eye per source.

Other settings of the section:

- **Colours**: the colours of the levels, from the lowest to the highest
  (e.g. *Amber*);
- a negative level (e.g. `-3`) selects the values below it: the negative
  noise peaks, useful to judge the noise;
- the **trash** button deletes all the contours of the dataset; drawing
  again with the same source replaces its contours.

## NGC 2403: the HI over the optical image

NGC 2403 is a nearby spiral galaxy, and its HI disk is much larger than its
stars. The sample **NGC2403** is its HI cube from the HALOGAS survey (Heald
et al. 2011, a 30″ beam); **NGC2403_DSS** is the red image of the
Digitized Sky Survey of the same field.

1. Load **NGC2403** and **NGC2403_DSS** from the Home page.
2. The moment-0 map of the HI: click the card of **NGC2403**, open
   **Process › Moments**, keep **0th** in **Maps** (the other maps are not
   needed here), **Threshold** in **Which voxels** and the velocity range
   found from the line, and click **Compute 1 map** (or **Compute 3
   maps**). `NGC2403_mom0` is added under NGC2403.
3. Click the card of **NGC2403_DSS**: the image becomes the active dataset.
   Choose the layout with one view (the first layout button of the header)
   and drag the card onto the view. Show it in grey (**2D Display ›
   Colours › Grey**).
4. In the **Contours** tab of the image, choose the source
   **NGC2403_mom0 · HI map**.
5. Choose the unit **N_HI**: the levels are HI column densities, in units
   of 10¹⁹ cm⁻² (for a moment-0 map of HI with a beam; the conversion is
   shown below the levels: 1 = 0.00787 Jy/beam km/s here). Type
   `25, 50, 100, 200, 300`: from 2.5 × 10²⁰ to 3 × 10²¹ cm⁻² (the peak of
   NGC 2403 is about 3.8 × 10²¹ cm⁻²).
6. Click **Draw contours**, then the **smooth** button.

![The HI column density of NGC 2403 (amber, 2.5 × 10²⁰ to 3 × 10²¹ cm⁻²) over the DSS image](../images/workbench_contours_dss.webp)

The HI map is reprojected on the grid of the image (a message in the error
log says so). The HI disk extends well beyond the stars: the lowest
contours, at 2.5 × 10²⁰ cm⁻², reach the edges of the optical image. Under
the card of the image, the product **HI contours · NGC2403** shows or hides
them.

**One channel of the cube over the image.** Choose the cube **NGC2403 ·
cube** as the source instead of the map: a **Channel** slider appears, and
the contours are those of one channel map, e.g. where the gas of one
velocity lies on the optical disk.

Next: [Kinematics: PV slices and 3DBarolo](kinematics.md).
