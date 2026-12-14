# Getting started

This page covers the first minutes with SlicerAstro: opening data, reading
the views and finding the tools. The [tutorials](../tutorials/index.md) then
go step by step through an analysis of the WEIN069 data cube.

## Start

Start the SlicerAstro application (see [Installation](installation.md)). It
opens on the **Home** page of the [AstroWorkbench](workbench.md):

![The Home page of the AstroWorkbench](../images/workbench_home.webp)

- **Open data** opens FITS files: images and cubes (`.fits`, `.fit`, `.fts`,
  gzip-compressed `.fits.gz`, tile-compressed `.fz`), FITS masks (e.g.
  SoFiA), SoFiA catalogues, packages (tar, zip) and saved scenes. Files can
  also be dropped on the window.
- **Scenes** lists the saved scenes.
- **Search the sky** searches the archives of the Virtual Observatory (see
  [AstroVO](modules/astrovo.md)).
- **Sample data** loads a sample with one click. It is downloaded once, then
  cached (see [Sample data](sample_data.md)).

In 3D Slicer with the SlicerAstro extension, open the Workbench with
`Ctrl+Shift+W` (or the **Astro Workbench** module, category *Astronomy*).

## The data in the views

Click **WEIN069** in the sample data. It is an HI cube of a galaxy group with
a tidal tail. The Workbench shows it at once:

![WEIN069 in the AstroWorkbench](../images/workbench_overview.webp)

- the **channel map** (XY, top left): the sky plane at one channel, with the
  world coordinates (WCS) along its borders, the compass and a scale bar;
- the **3D view**: the volume rendering of the cube, with surfaces at 3σ, 7σ
  and 15σ of the noise;
- a **position-velocity** view (bottom left): the cube cut along right
  ascension (XZ);
- the **moment-0 map** (bottom right) once it is computed, until then a
  second position-velocity view: the cube cut along declination (ZY);
- the **channel scrubber** below the views: the integrated spectrum of the
  cube. Click or drag on it, or press `Space`, to move through the channels;
- the **status bar** at the bottom: the data under the cursor (the dataset
  or a product shown in its place), right ascension, declination, frequency
  or velocity, value and the segment of a mask shown there.

The **Datasets** list on the left shows each dataset with a preview and its
products (masks, catalogues, moment maps, smoothed cubes). A click on a card
shows the dataset in all the views, a click on a product shows it in place
of the dataset, and a card or a product dragged onto a view is shown in that
view only ([tutorial](../tutorials/datasets_and_views.md)). The **inspector**
on the right has tabs for the dataset: **Inspect** (facts and header),
**2D Display** (colours), **3D Display** (rendering), **Contours**, **Mask**,
**Sources**, **Measure**, **Process** (the analysis steps) and **Model**
(3DBarolo).

## Navigate

| In a slice view | |
|---|---|
| mouse wheel, `←` `→` | previous or next channel |
| `Ctrl`+wheel, right-drag | zoom |
| middle-drag, `Shift`+left-drag | pan |
| `r` | reset zoom and pan |
| double-click | maximize the view, or back to the layout |

| In the 3D view | |
|---|---|
| left-drag | rotate |
| right-drag, `Ctrl`+wheel | zoom |
| middle-drag, `Shift`+left-drag | pan |

All the shortcuts are in **About › Shortcuts** (`F1`) and in
[Shortcuts](workbench.md#shortcuts). The [AstroWorkbench](workbench.md) page
describes each part of the interface.

## A typical analysis of an HI data cube

1. Load the cube, and its SoFiA mask and catalogue if you have them
   ([tutorial](../tutorials/first_cube.md)).
2. **Process › Smooth**: smooth the cube to bring out faint emission.
3. **Mask**: edit the mask of the sources (Segment Editor, Cloud Lasso)
   ([tutorial](../tutorials/sources_and_masks.md)).
4. **Process › Moments**: the total intensity (moment 0), velocity field
   (moment 1) and velocity dispersion (moment 2) maps
   ([tutorial](../tutorials/moments_and_profiles.md)).
5. **Process › Profiles**: the integrated spectrum, with W50, W20, systemic
   velocity and flux.
6. **Process › PV slice** and **PV diagram**: position-velocity diagrams.
7. **Model**: a tilted-ring model of the kinematics with 3DBarolo
   ([tutorial](../tutorials/kinematics.md)).
8. **Process › Reproject**: overlay the data on images at other wavelengths,
   or combine several observations
   ([tutorial](../tutorials/reproject.md)).
9. **Scenes**: save the scene with a picture of the views.

Each step is also a module of the **Astronomy** category (see
[Modules](modules/index.md)), and all of them can be run from Python (see
[Python scripting](scripting.md)).
