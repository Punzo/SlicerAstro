# The AstroWorkbench

The AstroWorkbench is the window of SlicerAstro. The data, the views and the analysis tools are in one
place, and all of them follow the dataset you are working on.

![The parts of the AstroWorkbench](../images/workbench_parts.webp)

| | Part | What it does |
|---|---|---|
| 1 | **Header bar** | layouts of the views, tools of the mouse, measurements, theme, settings |
| 2 | **Rail** | the pages: Home, Scenes, Data, Sky |
| 3 | [**Datasets**](workbench/datasets.md) | the data loaded, with everything computed from them |
| 4 | [**Views**](workbench/views.md) | channel maps, position-velocity slices, 3D, plots |
| 5 | [**Channel scrubber**](workbench/views.md#channel-scrubber) | the spectral axis, over the integrated spectrum |
| 6 | [**Inspector**](workbench/inspector.md) | information, display and analysis of the active dataset |
| 7 | **Status bar** | coordinates and value under the cursor, and the beam |

## How it works

**One dataset is active.** Click its card in **Datasets**: the views show it, the scrubber runs along
its spectral axis, and the inspector works on it. The card has an amber outline.

**A dataset keeps its products.** A mask, a moment map or a smoothed cube is listed under the cube it comes
from. A click on a product shows it in place of the cube; a click on the cube brings the cube back. The
cube is never changed: each step makes new data. The same step, run again, can replace its previous result.

**One view is active.** It is the one you clicked last, with an amber border. The scrubber, the keys and the
Export tab act on it.

Long computations run in the background. The button that started one shows its progress and can cancel it,
and you can go on working in the meantime.

## The header bar

![The header bar](../images/workbench_header.webp)

**Layouts of the views**

| | |
|---|---|
| {icon}`layout1 ui` | one view |
| {icon}`layout3 ui` | three views: channel map, position-velocity along declination, 3D |
| {icon}`layout4 ui` | four views: channel map, 3D and the two position-velocity slices |
| {icon}`layoutPlot ui` | views with a plot, for spectra and rotation curves |
| {icon}`layout3DAbove ui` | a large 3D view above the three slice views |
| {icon}`layoutDual3D ui` | [two 3D views](workbench/views.md#two-3d-views) above the three slice views |

**Tools of the mouse**, one at a time

| | |
|---|---|
| {icon}`pointer ui` Navigate | pan, zoom and move through the channels (the default) |
| {icon}`target ui` Crosshair | the same position in all the views |
| {icon}`sliceIntersections ui` Slice intersections | the lines of the other slices |
| {icon}`colormap ui` Colour function | drag in a 2D view to change contrast (left-right) and brightness (up-down); in 3D, to move the colour function along the values and change its opacity |

**Measurements on the sky**: points {icon}`point ui`, line {icon}`ruler ui`, curve {icon}`curve ui`, closed
curve {icon}`closedCurve ui`, angle {icon}`angle ui` and box {icon}`roi ui`. Click to place the points, `Esc`
or a right click to stop. See [Measurements](measurements.md).

**On the right**: the theme, About (`F1`), the [settings](workbench/settings.md), the Python console
(`Ctrl+3`), the [error log](workbench/settings.md#error-log) (`Ctrl+0`) and the full interface of 3D Slicer
(`Ctrl+Shift+W`).

:::{note}
The application opens on the Workbench. In 3D Slicer, open it with `Ctrl+Shift+W` or with the module
**Astro Workbench**; the same keys go back.
:::

## In detail

Each page describes a part of the window, and then has an **example** to follow step by step. The examples use the
[sample data](sample_data.md) of the Home page, one click away. Most of them use **WEIN069**, an HI cube of a galaxy group behind the
Milky Way, with a tidal tail (Ramatsoku et al. 2016).

::::{grid} 1 2 3 3
:gutter: 3

:::{grid-item-card} {tile}`folder data` Data
:link: workbench/datasets
:link-type: doc
Open files, and choose what each view shows.
:::

:::{grid-item-card} {tile}`layout4 ui` Views
:link: workbench/views
:link-type: doc
Channel maps, position-velocity, 3D, and the scrubber.
:::

:::{grid-item-card} {tile}`tabInspect ui` Inspector
:link: workbench/inspector
:link-type: doc
Read the header, choose the colours and the 3D, start an analysis.
:::

:::{grid-item-card} {tile}`contour data` Contours
:link: workbench/contours
:link-type: doc
A cube with its levels, or HI over an optical image.
:::

:::{grid-item-card} {tile}`tabMask ui` Masks and sources
:link: workbench/selection
:link-type: doc
Check a mask, or select a galaxy in 3D with the Cloud Lasso.
:::

:::{grid-item-card} {tile}`module-moment-maps logic` Moment maps and spectra
:link: workbench/moments_and_spectra
:link-type: doc
Flux, velocity field, dispersion, line widths.
:::

:::{grid-item-card} {tile}`module-modelling logic` Kinematics
:link: workbench/kinematics
:link-type: doc
Position-velocity slices, and a model of the rotation.
:::

:::{grid-item-card} {tile}`module-reproject logic` Reprojection and mosaics
:link: workbench/reprojection
:link-type: doc
Another frame, wider channels, several fields in one.
:::

:::{grid-item-card} {tile}`module-sky-search-vo data` Sky search
:link: workbench/sky_search
:link-type: doc
Find cubes and images in the public archives.
:::

:::{grid-item-card} {tile}`share data` TOPCAT and Aladin
:link: workbench/samp
:link-type: doc
Share data, positions and selections.
:::

:::{grid-item-card} {tile}`tabExport ui` Figures and movies
:link: workbench/export
:link-type: doc
Pictures for articles, movies, masks as 3D models.
:::

:::{grid-item-card} {tile}`archive data` Scenes
:link: workbench/scenes
:link-type: doc
Save the work, and continue another day.
:::

:::{grid-item-card} {tile}`settings base` Settings
:link: workbench/settings
:link-type: doc
Settings, themes, error log, Python console.
:::

:::{grid-item-card} {tile}`pointer base` Shortcuts
:link: workbench/shortcuts
:link-type: doc
All the keys and the actions of the mouse.
:::
::::

Examples are also in [Measurements on the sky](measurements.md), [Open a part of a cube](large_cubes/open_a_part.md),
[Virtual reality](virtual_reality.md#example-a-first-session) and [Python](scripting.md).

```{toctree}
:hidden:

workbench/datasets
workbench/views
workbench/inspector
workbench/contours
workbench/selection
workbench/moments_and_spectra
workbench/kinematics
workbench/reprojection
workbench/sky_search
workbench/samp
workbench/export
workbench/scenes
workbench/settings
workbench/shortcuts
```
