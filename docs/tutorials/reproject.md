# Reprojection and mosaics

Two datasets can be compared voxel by voxel only on the same grid. In this tutorial you put data on new grids with **Process › Reproject**:
WEIN069 in Galactic coordinates with channels twice as wide, then a mosaic
of the two ALMA CO fields of the Antennae galaxies. The module page
[AstroReproject](../user_guide/modules/astroreproject.md) describes every
option.

The panel reads from top to bottom:

- **Inputs**: the data to reproject (the active dataset); **+** adds more
  data for a mosaic;
- **Output sky grid** and **Spectral axis**: the pixels and the channels of
  the output. The text under each choice explains it, and the summary
  below the spectral axis shows the grid that will be made (size, pixels,
  channels, memory);
- **Resampling**, **Resolution** and **Mosaic**: how the values are
  interpolated, the beam of the output, how several inputs are combined;
- **Reproject** (or **Make the mosaic**): runs in the background, with the
  progress and **Cancel** in the button. The result is a product of the
  first input, with a card to show it or delete it.

## WEIN069 in Galactic coordinates

WEIN069 lies in the Zone of Avoidance, about one degree from the Galactic
plane: Galactic coordinates suit it better than right ascension and
declination.

1. Load **WEIN069** from the Home page and choose the layout with four
   views.
2. Open **Process › Reproject**. **Inputs** shows WEIN069.
3. **Output sky grid**: choose **Covering all the inputs (mosaic)**. With
   one input, this is a new grid around it in the frame, projection and
   pixel size given below. Set **Frame** to **Galactic** and keep **SIN**
   and the pixel size (*smallest of the inputs*).
4. **Spectral axis**: choose **Input channels, other width** and set the
   **Channel width factor** to `2`: channels of 16.4 km/s instead of 8.2,
   with less noise (the default **Automatic** channel resampling averages
   the channels that overlap).
5. Check the summary, then click **Reproject**.
6. `WEIN069_Reprojected` is added under the card of WEIN069 and replaces it
   in the views. Click it (or **Hide** on its card in the panel) to see
   WEIN069 again.

![WEIN069 on a Galactic grid with channels twice as wide](../images/workbench_reproject_galactic.webp)

The field of WEIN069 is rotated by the angle between the equatorial and
the Galactic north at its position: Galactic north is up now. The axes of
the views, and the status bar under the cursor, show the Galactic longitude
*l* (about 163° 28′) and latitude *b* (about 1° 12′), in degrees. The
position-velocity view and the 3D view show the new cube too, and the
channel scrubber has 41 channels instead of 83. Click the card of WEIN069
to go back to the original cube.

## A mosaic of the Antennae in CO

The sample **Antennae_CO** has two ALMA CO(2-1) cubes of the colliding
galaxies NGC 4038/4039: a northern field (300 × 300 pixels) and a southern
field (400 × 400 pixels), with the same channels of 20 km/s and slightly
different beams.

1. Load **Antennae_CO** from the sample data of the Home page: both cubes
   are added, each with its card. Click the card of **Antennae_CO_North**.
2. Open **Process › Reproject**. Click **+** next to **Inputs** and choose
   **Antennae_CO_South**: the two fields are the inputs, and the button
   becomes **Make the mosaic**.
3. **Output sky grid**: **Covering all the inputs (mosaic)**: a grid that
   contains both fields, in ICRS with the pixels of the inputs (0.3″).
4. **Spectral axis**: **Covering all the inputs**. The axis, the frame, the
   rest frequency and the width of the channels are taken from the first
   input (radio velocity, LSRK, 230.538 GHz, 20 km/s); the summary shows
   401 × 567 × 35 voxels, 30 MB.
5. **Resolution › Beam**: **Common**: the two fields are convolved to the
   smallest beam both fit in, so that the mosaic has one resolution
   (otherwise a warning says that the resolution varies across it).
6. **Mosaic › Weights**: **Mean**: where the fields overlap, their pixels
   are averaged. For interferometer pointings, choose **Optimal** (Sault et
   al. 1996: the lowest noise), set **The inputs are** to their primary
   beam state (**Not corrected** for CASA `.image` products, **Primary beam
   corrected** for `.pbcor`), a **Gaussian** primary beam and the dish
   diameter (12 m for ALMA). Under **Outputs**, the mosaic can come with a
   **Weight map**, its **Sensitivity** (the expected noise at each pixel,
   from the noise of each input) and a **Sault-weighted** version (uniform
   noise at the edges, for display).
7. Click **Make the mosaic**.

![The mosaic of the two CO fields of the Antennae](../images/workbench_reproject_mosaic.webp)

`Antennae_CO_North_Mosaic` is added under Antennae_CO_North and shown in
its views: the two fields on one grid, at one resolution; the brightest CO
is in the southern field. Compute its moment maps, or draw its contours
over another dataset, like any other cube.

## Other common tasks

| Task | Settings |
|---|---|
| Compare two datasets pixel by pixel (e.g. an optical image on the grid of an HI cube) | Sky grid: **Grid of a reference**, Reference: the other dataset |
| Larger pixels, less data | Sky grid: **Input grid, other pixel size**, factor 2; Resampling: **Area average** or **Exact overlap** |
| North up | Sky grid: **Manual**, then **From input, north up** |
| CO on the channels of HI | Spectral axis: **Channels of the reference**; Match by: **Velocity** |
| Same resolution as other data | Resolution, Beam: **Target**, the beam of the other data |

Contours of a dataset over another one on a different grid
([Contours](contours.md)) use the same engine: the source is reprojected on
the grid of the dataset shown.

Next: [A part of a large cube](large_cubes.md).
