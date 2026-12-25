# Contours

Contours compare two things in one view: a cube with its own faint levels, or the gas of a galaxy with its stars.

:::{div} panel-row
The **Contours** tab draws levels over the dataset shown in the slice views. The 3D view shows the masks, not the contours.

- **Source**: the dataset itself, or another one. Its data are then reprojected on the grid of the dataset shown, so the two
  only need to overlap on the sky.
- **Levels**: in units of the noise σ, of HI column density (**N_HI**) or of the data. A negative level selects the values below
  it, for example the negative peaks of the noise.
- **Smooth** (Λ): smooth lines in place of the outlines of the pixels.

The contours are a product of the dataset, under its card: a click shows or hides them. Contours drawn again from the same source
replace the previous ones, and the bin deletes them all.

![Contours: three levels of WEIN069](../../images/panel_contours.webp)
:::

## Example: the contours of a cube

1. Load **WEIN069** from the Home page.
2. In **2D Display**, choose the colours **Grey**: contours read better on grey.
3. In **Contours**, keep the source **This dataset**, type the levels `3, 6, 12` and keep the unit **σ**.
4. Click **Draw contours**, then the **smooth** button beside it.

![Contours of WEIN069 at 3σ, 6σ and 12σ over its channel map](../../images/workbench_contours_cube.webp)

Move through the channels: the contours follow the emission.

## Example: HI over an optical image

The HI disk of a spiral galaxy is often much larger than its stars. NGC 2403 shows it: the sample **NGC2403** is its HI cube from
the HALOGAS survey (Heald et al. 2011), and **NGC2403_DSS** the red image of the Digitized Sky Survey.

1. Load **NGC2403** and **NGC2403_DSS** from the Home page.
2. Click the card of **NGC2403**. In **Process › Moments**, keep **0th** and **Threshold**, and compute the map. It is added as
   `NGC2403_mom0`.
3. Click the card of **NGC2403_DSS** and choose the layout with one view. Show the image in **Grey**.
4. In **Contours**, choose the source **NGC2403_mom0 · HI map** and the unit **N_HI**. Type `25, 50, 100, 200, 300`: these are
   column densities from 2.5 × 10²⁰ to 3 × 10²¹ cm⁻².
5. Click **Draw contours**, then the **smooth** button.

![The HI column density of NGC 2403 (amber, 2.5 × 10²⁰ to 3 × 10²¹ cm⁻²) over the DSS image](../../images/workbench_contours_dss.webp)

The lowest contours reach the edges of the optical image, far beyond the stars.

**One channel over the image.** Choose the cube **NGC2403 · cube** as the source, and a **Channel** slider appears. The contours
then show where the gas of one velocity lies on the optical disk.

Next: [Masks and sources](selection.md).
