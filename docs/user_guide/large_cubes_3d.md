# Large cubes in 3D: rendering from RAM

SlicerAstro can render cubes that are larger than the memory of your graphics card
(GPU). The whole cube stays in the main memory of the computer (RAM), and only the
parts needed for the current view are sent to the GPU. These parts are small blocks
of voxels, called **bricks**.

This technique is called *out-of-core volume rendering*: the data are kept outside
the GPU memory. In SlicerAstro they are kept in RAM, never on disk.

The rendering is also *multi-resolution* and *adaptive*, like an online map: a cube seen
from far is drawn with coarse bricks, and the regions you zoom in on with finer ones, up
to the full resolution of the data. In this way a GPU with 16 GB can draw a cube of 80 GB: the whole
cube at half its resolution or less, and a galaxy you zoom in on at full resolution.

![The cube and its coarser levels are kept in RAM; the GPU receives only the bricks needed for the view](../images/large_cubes_ram_gpu.svg)

| | Standard rendering | Rendering from bricks |
| --- | --- | --- |
| Data in RAM | the cube | the cube and its coarser levels |
| Data in GPU memory | the whole cube | only the bricks in view |
| Maximum cube size set by | the GPU memory | the RAM |
| Color functions, shading, masks | yes | yes |

SlicerAstro switches to bricks automatically when a cube needs them. There is
nothing to configure.

:::{note}
This page describes the [SlicerAstro application](installation.md). The SlicerAstro
extension of 3D Slicer renders cubes in the standard way only, and needs more RAM and
time to edit the masks of large cubes. See
[Differences from the application](extension.md#differences-from-the-application).
:::

## How it works

1. **Load.** The FITS file is read into RAM, like any other cube.
2. **Divide.** The cube is divided into bricks of 128 × 128 × 128 voxels, about 8 MB
   each. This does not duplicate the data: full-resolution bricks are read directly
   from the cube in RAM.
3. **Build the coarser levels.** Versions of the cube at 1/2, 1/4, 1/8, ... of its
   resolution are computed in the background, on all processor cores. They are also
   kept in RAM.
4. **Select.** For each frame, SlicerAstro selects the bricks inside the view, at the
   resolution the screen can show. Bricks that the color function makes fully
   transparent are skipped, so the empty regions of a survey cube cost very little.
5. **Transfer.** Bricks that are not yet on the GPU are copied from RAM, coarser ones
   first and at most 128 MB per frame. The view stays responsive and sharpens over
   the next frames.
6. **Render.** The GPU renders the bricks by ray casting, with the same color
   functions, shading and quality settings as for a small cube.

Bricks stay in GPU memory after use, so rotating the view or returning to a region
usually needs no new transfer. When the space is full, the least recently used
bricks are replaced. Bricks can fill up to three quarters of the GPU memory: 12 GB on
a 16 GB card, or about 1400 bricks. The rest is left for the display, the masks and
other applications.

If you show cubes in several 3D views, the views share the space on the GPU, so each
view can be a little less detailed than a single one. Views of the same cube also use
the same coarser levels in RAM. A hidden cube, or a view that is not in the current
layout, gives its GPU memory back to the others.

If the GPU has less free memory than expected, for example because another application
is using it, the cubes are drawn with coarser bricks. SlicerAstro tries again after a
few seconds, and the detail returns when the memory is free.

## Interactive level of detail when zooming

The level of detail follows the camera. When you look at the whole cube, many voxels
fall on each screen pixel, so coarse bricks are enough. As you zoom in, they are
replaced by finer bricks, up to the full resolution of the data.

![The same galaxy rendered normally, and from bricks at full, 1/2, 1/4, 1/8 and 1/16 resolution](../images/large_cubes_levels.webp)

The figure enlarges every level to the same size for comparison. In practice, a
coarse level is used only when its voxels are no larger than a screen pixel, so the
loss of detail is hardly visible.

At full resolution, the image matches the standard rendering. At coarser levels, each
voxel represents 8, 64 or more voxels of the cube. A simple average would hide faint
sources, so SlicerAstro keeps more information:

- **Surfaces and other color functions:** each coarse voxel stores the mean and the
  scatter of the values it represents, and the color function is applied to that
  distribution. Faint emission remains visible, while noise below the lowest surface
  level stays hidden. Surfaces look smoother than at full resolution.
- **Maximum and minimum intensity projections:** each coarse voxel stores the
  largest or smallest value, so no peak is lost. In a maximum intensity projection
  the background looks brighter than at full resolution, because each coarse voxel
  shows the highest noise peak it contains.

The coarser levels are used only for display. Measurements, moment maps and spectra
always use the original voxels.

## When bricks are used

- **The cube fits in GPU memory:** it is rendered as a whole. No bricks are built and
  no extra RAM is used.
- **The cube is larger than three quarters of the GPU memory**, or exceeds the maximum
  texture size of the GPU along one axis: it is rendered from bricks.
- **The cube would fit alone, but not together with the other cubes shown in 3D:** it is
  rendered from bricks too.

SlicerAstro reads the amount of GPU memory from the graphics driver. You can set a
different value in **Settings › 3D views › Graphics card memory**.

![The graphics card memory setting](../images/workbench_settings_memory.webp)

Cubes larger than 1 GB are not shown in 3D automatically: click the eye icon in the
3D view bar to render them. You can change this limit in
**Settings › 3D views › Show in 3D up to**.

## What you see on screen

The 3D view bar shows the current state:

1. **Preparing bricks:** the coarser levels are being built. A ring shows the
   progress, and its tooltip the time remaining. You can keep working in the meantime.

   ![The 3D view bar while the bricks are being prepared](../images/workbench_bricks_progress.webp)

2. **Refining:** the cube is visible, and finer bricks are being sent to the GPU.
3. **Bricks:** the image is complete. The bar shows the resolution in use: *full
   resolution*, *1/4 resolution* (one voxel drawn for every 4 along each axis), or a
   range such as *full to 1/8 resolution*, with the finest bricks near the camera.

![NGC 2403 rendered from bricks at full resolution](../images/workbench_bricks.webp)

Before the coarser levels are built, SlicerAstro checks that they fit in the free RAM
and leaves up to a tenth of the RAM for other work. If they do not fit, the bar shows
*not enough RAM for 3D* and the cube is not drawn in 3D. The slice views still work. Close other data and show
the cube again, or [open a part of it](../tutorials/large_cubes.md).

Changing between a color function and a maximum or minimum intensity projection prepares
the coarser levels again. Until they are ready, the previous ones are drawn, and both
are in RAM.

Contours, the region of interest, the quality settings and surface smoothing work in
the same way as for smaller cubes.

:::{tip}
If the image stays coarse after you zoom in, the GPU memory is full. Check that the
value in the settings is not lower than the memory of your card, or use the region of
interest to hide the data around your source.
:::

## Masks of large cubes

Masks work with large cubes as they do with small ones. You can load a SoFiA mask,
display its sources in 3D over the cube, change their opacity, edit them in the
Segment Editor and export the result. For the steps, see the tutorial
[Sources, masks and measurements](../tutorials/sources_and_masks.md).

![A cube rendered from bricks, with its mask opaque, at 50% opacity, and with one source partly erased](../images/large_cubes_mask.webp)

The figure shows WEIN069 and its SoFiA mask, with the cube rendered from bricks.
Changing the mask does not rebuild the bricks.

### Memory

A mask has as many voxels as its cube, so its size matters. SlicerAstro stores it in
the smallest data type that can hold all the source numbers, both in RAM and in the
exported FITS file:

| Number of sources | Bytes per voxel | Mask of a 40 GB cube |
| --- | --- | --- |
| up to 255 | 1 | 10 GB |
| 256 to 32 767 | 2 | 20 GB |
| more than 32 767 | 4 | 40 GB |

### Display in 3D

Mask surfaces are drawn from a reduced copy of the mask, which needs at most about
256 MB of GPU memory, however large the mask is. The surfaces of a very large mask are
therefore less detailed than the mask itself. For a mask of 4 billion voxels, one
surface cell covers about 5 voxels along each axis, and a source only a few voxels
wide appears as a small blob.

This affects only the 3D display. Slice views, measurements and exported files always
use every voxel.

### Editing

All the tools of the Segment Editor are available. On very large masks, note that:

- **An edit takes time, and the window does not respond until it ends:** 1 to 2 seconds
  per billion voxels, measured on four cores. The same applies to undo and redo.
- **An edit needs extra RAM.** Only the region you change is processed, but the first
  edit and an undo can need one more copy of the mask. Paint, Erase and Draw also keep a
  working image of 1 byte per voxel. In total, count 2 bytes per voxel, or 3 with more
  than 255 sources.
- **Tools that process the whole cube need much more RAM:** Threshold, for example,
  needs about 6 bytes per voxel. On a very large cube, select the sources with the Cloud
  Lasso or with Paint and an intensity range instead.
- **The undo history needs very little RAM:** the last 5 states are kept, and they are
  compressed without loss. A state of a mask with a few hundred sources takes a few MB.
- **Deleting a source is fast**, and does not copy the mask.

If you want to edit only one source of a very large cube, it is faster to
[open just the part of the cube](../tutorials/large_cubes.md) around it.

## How much RAM you need

The cube and its coarser levels must fit in RAM. The extra RAM for the coarser levels
depends on the number of channels and on the type of rendering:

| Cube (32-bit) | Color functions | Maximum or minimum |
| --- | --- | --- |
| Several hundred channels or more | + 14% | + 7% |
| Up to 128 channels | up to + 33% | up to + 17% |

Cubes with few channels need more because their coarser levels are reduced only along
the two sky axes. For a cube with many channels, on four processor cores:

| Cube | Extra RAM | Preparation time |
| --- | --- | --- |
| 4 GB | 0.6 GB | 6 s |
| 8 GB | 1.1 GB | 13 s |
| 50 GB | 7 GB | about 80 s |
| 100 GB | 14 GB | under 3 min |

The 4 and 8 GB values were measured; the others are extrapolated. More cores shorten
the preparation. Cubes with few channels take longer, up to about 5 seconds per GB.

### Example: 16 GB of GPU memory and 128 GB of RAM

On this computer the cube size is limited by the RAM, not by the GPU. The table shows
the total RAM used by a cube with many channels and a mask of up to 255 sources, edited
with the Cloud Lasso, Paint or Erase:

| Cube | Coarser levels | Mask | Total in 3D | Total while editing |
| --- | --- | --- | --- | --- |
| 20 GB | 3 GB | 5 GB | 28 GB | 38 GB |
| 40 GB | 6 GB | 10 GB | 56 GB | 76 GB |
| 60 GB | 9 GB | 15 GB | 84 GB | 114 GB |
| 80 GB | 11 GB | 20 GB | 111 GB | 151 GB (too much) |

The largest practical cube is therefore:

| Number of sources | View the cube and its mask | Edit the mask |
| --- | --- | --- |
| up to 255 | about 80 GB | about 60 GB |
| 256 to 32 767 | about 70 GB | about 50 GB |

These limits leave some RAM for the operating system. They are calculated from
measurements on smaller data: cubes of up to 8 GB, and masks of up to 4 billion voxels
for display and 1 billion for editing. Moment maps, smoothed cubes and other products
need additional RAM.

## Cubes larger than the RAM

SlicerAstro does not use the disk as additional memory. If a cube does not fit in RAM,
[open only the part you need](../tutorials/large_cubes.md).
