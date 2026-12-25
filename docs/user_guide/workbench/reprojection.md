# Reprojection and mosaics

Two datasets can be compared voxel by voxel only on the same grid. **Process › Reproject** puts data on another grid, and joins
several fields in a mosaic.

The panel reads from top to bottom:

1. **Inputs**: the active dataset; **+** adds more data for a mosaic.
2. **Output sky grid** and **Spectral axis**: the pixels and the channels of the result. A summary gives its size and memory.
3. **Resampling**, **Resolution** and **Mosaic**: the interpolation, the beam, and how the inputs are combined.

The result is a product of the first input. All the options, and a table of the common tasks, are in
[AstroReproject](../modules/astroreproject.md).

## Example: a cube in Galactic coordinates

WEIN069 is about one degree from the Galactic plane, so Galactic coordinates suit it well.

1. Load **WEIN069** from the Home page and choose the layout with four views. Open **Process › Reproject**.
2. **Output sky grid**: choose **Covering all the inputs (mosaic)**, which with one input is a new grid around it. Set **Frame** to
   **Galactic**.
3. **Spectral axis**: choose **Input channels, other width** and set the **Channel width factor** to `2`. The channels are 16.4 km/s
   wide in place of 8.2, with less noise.
4. Click **Reproject**.

![WEIN069 on a Galactic grid with channels twice as wide](../../images/workbench_reproject_galactic.webp)

Galactic north is up now, so the field looks rotated. The axes and the status bar give the Galactic longitude *l* and latitude *b*,
and the scrubber has 41 channels in place of 83. Click the card of WEIN069 to go back to the original cube.

## Example: a mosaic of two fields

The sample **Antennae_CO** has two ALMA CO(2-1) cubes of the colliding galaxies NGC 4038/4039: a northern and a southern field, with
the same channels and slightly different beams.

1. Load **Antennae_CO** from the Home page and click the card of **Antennae_CO_North**.
2. In **Process › Reproject**, click **+** next to **Inputs** and add **Antennae_CO_South**.
3. For **Output sky grid** and **Spectral axis**, choose **Covering all the inputs**. The summary shows 401 × 567 × 35 voxels.
4. **Resolution › Beam**: choose **Common**. The two fields are convolved to one beam; otherwise the resolution changes across the
   mosaic.
5. **Mosaic › Weights**: choose **Mean**, which averages the pixels where the fields overlap.
6. Click **Make the mosaic**.

![The mosaic of the two CO fields of the Antennae](../../images/workbench_reproject_mosaic.webp)

`Antennae_CO_North_Mosaic` has the two fields on one grid, at one resolution.

:::{tip}
For the pointings of an interferometer, the weights **Optimal** (Sault et al. 1996) give the lowest noise. Say in **The inputs are**
if the data are corrected for the primary beam (CASA `.pbcor`) or not (`.image`), and give the diameter of the dish, 12 m for ALMA.
Under **Outputs**, the mosaic can come with its weight map and with its sensitivity.
:::

Next: [Sky search](sky_search.md).
