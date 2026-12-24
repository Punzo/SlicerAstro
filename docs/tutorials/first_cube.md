# A first look at a data cube

In this tutorial you load the WEIN069 HI cube, move through its channels, look
at it in 3D and adjust its colours. It takes about ten minutes.

## Load WEIN069

1. Start SlicerAstro. It opens on the **Home** page.
2. In **Sample data**, click **WEIN069**. The cube is downloaded (about
   3 MB, once) and opened in the views.

![WEIN069 in the AstroWorkbench](../images/workbench_overview.webp)

The card of WEIN069 in **Datasets** shows its size (134 × 70 pixels, 83
channels), its integrated spectrum, the channel width (0.039 MHz, 8.2 km/s)
and the line (HI 21 cm). The **Inspect** tab shows the rest of its facts:
the noise, the coordinates and the FITS header. The header of this cube has no
beam.

WEIN069 has a frequency axis, and SlicerAstro shows each dataset as in its
file: the channels in MHz. To see velocities instead, set **Inspect ›
Coordinates › Spectrum** to **Radio velocity**: the views, the scrubber and
the status bar then show km/s.

## Move through the channels

The channel map (XY, top left) shows one channel of the cube. Move through
the channels:

- drag on the integrated spectrum of the **channel scrubber** below the
  views. The galaxies appear between about 1407.6 and 1406.2 MHz (2700 to
  3000 km/s);
- or use the mouse wheel, or `←` `→`, over the channel map;
- or press `Space` to play the channels, and again to stop.

The position-velocity view (XZ, bottom left) cuts the cube along right
ascension at the position of the channel map. The emission of a rotating
galaxy makes the typical "S" or tilted shape there. Hold `Shift` and move
the mouse over a view: the crosshair moves the other views to the same
position.

Move the cursor over a galaxy: the **status bar** shows its right ascension,
declination, frequency (or velocity) and value (in Jy/beam).

## Look at the cube in 3D

The 3D view (top right) renders the whole cube: the surfaces of the emission
at 3σ, 7σ and 15σ of the noise.

1. Double-click the 3D view to maximize it (double-click again to go back).
2. Drag with the left button to rotate the cube, with the right button to
   zoom.
3. **Look from** in the bar of the view shows the cube from an axis: from
   the north, the east, or along the velocity (the sky as on the channel map).
4. In the **3D Display** tab, set the **Quality** to **Maximum** for the
   finest rendering.

![WEIN069 in 3D at the maximum quality](../images/hero_3d.webp)

The largest galaxy is on the left (east), with gas extending away from its
disk. Two smaller sources are to the west. The faint blobs around them are
noise above 3σ: the mask of
[Sources, masks and measurements](sources_and_masks.md) separates the
sources from the noise.

:::{important}
The third axis is the velocity, not the distance. The view shows what is connected in position and velocity, such as the tail
of the largest galaxy, but not the shape of the galaxies in space:
[The third axis is velocity](../concepts/visualization.md#the-third-axis-is-velocity).
:::

## Change the colours

- The **2D Display** tab sets the colour table of the 2D views (Observatory,
  magma, viridis, grey...) and its window. Drag the edges of the window on
  the histogram, or click a percentage (99%, 99.5%...).
- The **colour-function tool** of the header (the palette icon) changes the
  colours by dragging in a view. In 2D, left-right sets the contrast and
  up-down the brightness. In 3D, left-right moves the colour function along
  the data values and up-down makes it more or less opaque. The pointer
  button goes back to navigation.

## Save the scene

Click **Scenes** in the rail, type a name (e.g. "WEIN069 first look") and
**Save**. The scene keeps the data, the views and the colours, with a picture
of the views. Open it again later from **Scenes** or from **Recent** on the
Home page.

Next: [Datasets, products and views](datasets_and_views.md).
