# Inspector

The inspector works on the active dataset. Its ten tabs follow the order of an analysis:

::::{grid} 1 2 4 4
:gutter: 2

:::{grid-item-card} 1 · Read
{icon}`tabInspect ui` [Inspect](#inspect)
:::
:::{grid-item-card} 2 · Look
{icon}`tabDisplay ui` [2D Display](#2d-display)<br>
{icon}`tabRendering ui` [3D Display](#3d-display)<br>
{icon}`tabContours ui` [Contours](#contours)
:::
:::{grid-item-card} 3 · Select
{icon}`tabMask ui` [Mask](selection.md#mask)<br>
{icon}`tabSources ui` [Sources](selection.md#sources)
:::
:::{grid-item-card} 4 · Measure
{icon}`tabMeasure ui` [Measure](analysis.md#measure)<br>
{icon}`tabProcess ui` [Process](analysis.md#process)<br>
{icon}`tabModel ui` [Model](analysis.md#model)
:::
::::

The last tab, {icon}`tabExport ui` [Export](export.md), saves figures, movies and 3D models. **Inspect**, the two **Display**
tabs and **Contours** also work on a product, for example a moment map: choose it at the top of the tab.

## Inspect

:::{div} panel-row
What the file says about the data.

- **Facts**: size, axes, unit and noise.
- **Coordinates**: the sky frame, the format, the spectral axis and its frame used for display, and the rest frequency of
  the line. They change what you read, not the data: see
  [Coordinates](../coordinates.md#choose-the-coordinates-in-inspect).
- **Beam**: from the header. If it is missing, type it or estimate it from the noise.
- **Header**: all the FITS keywords, with a filter.

![Inspect: the facts and the coordinates of WEIN069](../../images/panel_inspect.webp)
:::

## 2D Display

:::{div} panel-row
The colours of the slices.

- The **colour table** can be reversed, inverted or logarithmic.
- The **histogram** shows the data, the noise σ and the range of values that the colours cover. Drag the edges of the range,
  or type them.
- The **percentages** set the range to contain that part of the voxels.

![2D Display: the colours and the histogram of WEIN069](../../images/panel_display.webp)
:::

## 3D Display

:::{div} panel-row
The [volume rendering](../../concepts/visualization.md#volume-rendering) of a cube. Its third axis is the
[velocity, not the distance](../../concepts/visualization.md#the-third-axis-is-velocity).

- The **colour function**, in units of σ, with its shift, stretch and opacity.
- **Shown in 3D**, for cubes too large to be shown automatically.
- The **box**: crop the rendering to it, fit it to the cube, or measure the noise σ inside it.
- The **quality**: *Adaptive* is lower while the view moves, *Normal*, *Maximum*.

**Advanced** (in the picture) changes the rendering by hand:

- **Projection**: *Composite* for surfaces and emission, *Maximum* or *Minimum* along each line of sight.
- **Opacity and colour**: click to add a point, drag it to move it, `Delete` to remove it. A double click changes a colour.
- **Light**: shading, smooth surfaces, ambient, diffuse and specular light.
- **Voxels**: interpolated, or nearest (as blocks).

To undo the changes, choose the colour function again.

![3D Display: the Advanced part](../../images/panel_rendering.webp)
:::

## Contours

:::{div} panel-row
Levels in units of σ, in HI column density or in data values, drawn in the slice views.

The **source** is the dataset itself or another one, for example HI over an optical image. The other data are then
reprojected on the grid of the image.

Tutorial: [Contours](../../tutorials/contours.md).

![Contours: three levels of WEIN069](../../images/panel_contours.webp)
:::

Next: select the emission, in [Masks and sources](selection.md).
