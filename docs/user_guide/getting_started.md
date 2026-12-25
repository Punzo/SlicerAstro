# Getting started

This page takes you from an empty window to a first result, in about ten minutes. You need
SlicerAstro [installed](installation.md), and no data of your own.

## 1. Open data

SlicerAstro starts on the **Home** page:

![The Home page of SlicerAstro](../images/workbench_home.webp)

For this page, click **WEIN069** under **Sample data**: a data cube of neutral hydrogen (HI)
with a group of galaxies and a tidal tail.

To open your own files, click **Open data** or drop them on the window. SlicerAstro reads:

- images and cubes in FITS format (`.fits`, `.fits.gz`, `.fz`);
- masks in FITS format, for example from SoFiA, and SoFiA source catalogues;
- saved SlicerAstro scenes.

You can also [search the sky](modules/astrovo.md): the archives of the Virtual Observatory,
from inside SlicerAstro.

## 2. Look at the views

![WEIN069 in SlicerAstro, here with the mask of its sources in colour](../images/workbench_overview.webp)

| Where | What you see |
| --- | --- |
| Top left (**XY**) | One channel of the cube: a map of the sky, with its coordinates |
| Top right (**3D**) | The whole cube, with surfaces at 3, 7 and 15 times the noise (σ) |
| Bottom (**XZ** and **ZY**) | Position-velocity cuts, along right ascension and declination |
| Below the views | The integrated spectrum: click on it to go to a channel |
| Left | Your **datasets**, and what you made from them |
| Right | The **inspector**: information and tools for the selected dataset |
| Bottom line | Coordinates and value under the mouse |

## 3. Move through the cube

| To | In a 2D view | In the 3D view |
| --- | --- | --- |
| Change channel | mouse wheel, or `←` `→` | |
| Rotate | | drag with the left button |
| Zoom | drag with the right button, or `Ctrl` + wheel | the same |
| Move | drag with the middle button, or `Shift` + left button | the same |
| Reset the view | `r` | `Insert` |

Press `Space` to play all the channels as a movie. Double-click on a view to enlarge it, and
again to go back.

## 4. Change the colours

- In 2D, the **2D Display** tab of the inspector sets the colour table. Drag the edges of the range on the histogram, or
  click a percentage.
- In 3D, choose the colour-function tool {icon}`colormap ui` in the header and drag in the view: left-right moves the
  colours along the values, up-down changes the opacity. The pointer {icon}`pointer ui` goes back to navigation.

:::{important}
The third axis of the 3D view is the velocity, not the distance:
[The third axis is velocity](../concepts/visualization.md#the-third-axis-is-velocity).
:::

## 5. Make your first maps

1. In the inspector, open the **Process** tab and click **Moments**.
2. Click **Compute 3 maps**. SlicerAstro makes the maps of the total intensity (moment 0), of
   the velocity (moment 1) and of the velocity dispersion (moment 2).
3. The maps appear in the views, and in the **Datasets** list below their cube. A click on the
   cube shows it again.

![The three moment maps of WEIN069, made inside the mask of its sources](../images/workbench_moments.webp)

The maps depend on the voxels that are used: those above a threshold, or those inside a mask
as in the picture. [Moment maps and spectra](workbench/moments_and_spectra.md) explains how to
choose.

## 6. Save your work

- **A picture:** the camera button in the bar of a view. Size, format and resolution are in
  the [Export tab](workbench/export.md), which also makes movies.
- **Everything:** the **Scenes** page saves the data, the results and the views, to continue
  another day.

## What do you want to do next?

| Goal | Page |
| --- | --- |
| Know the window, part by part | [The AstroWorkbench](workbench.md) |
| Find faint emission, make and edit masks | [Masks and sources](workbench/selection.md) |
| Measure fluxes, velocities and line widths | [Moment maps and spectra](workbench/moments_and_spectra.md) |
| Model a rotating galaxy | [Kinematics](workbench/kinematics.md) |
| Compare with images at other wavelengths | [Contours](workbench/contours.md) and [Reprojection](workbench/reprojection.md) |
| Find data in the public archives | [Sky search](workbench/sky_search.md) |
| Open a cube that does not fit in the memory | [Open a part of a cube](large_cubes/open_a_part.md) or [a server](web.md) |
| See the data in virtual reality | [Virtual reality](virtual_reality.md) |
| Automate the analysis | [Python scripting](scripting.md) |

Each page has an example to follow step by step. All the shortcuts are in SlicerAstro: press `F1`.
