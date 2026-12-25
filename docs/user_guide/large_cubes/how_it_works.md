# How large cubes are rendered

## From the file to the picture

1. **Load.** The whole cube is read from the disk into the RAM, like any other cube. The rendering does not
   use the disk after this step.
2. **Divide.** The cube is divided into bricks of 128 × 128 × 128 voxels, about 8 MB each. The data are not copied: the bricks
   at full resolution are read from the cube.
3. **Coarser levels.** The cube at 1/2, 1/4, 1/8, ... of its resolution is computed in the background, on all the processor
   cores, and kept in the RAM.
4. **Select.** For each frame, SlicerAstro takes the bricks inside the view, at the resolution that the screen can show. Bricks
   that the colour function makes transparent are skipped, so the empty regions of a survey cost very little.
5. **Transfer.** The bricks that are not on the card yet are copied to it, the coarse ones first and at most 128 MB per frame. The
   view stays responsive, and sharpens over the next frames.
6. **Render.** The card renders the bricks by ray casting, one after the other, from the farthest to the nearest. The colour
   functions, the light and the quality are the same as for a small cube.

The bricks stay on the card after use, so a rotation usually needs no new transfer. They can fill three quarters of its memory,
12 GB or about 1400 bricks on a card with 16 GB; then the least recently used ones are replaced. The rest is left to the display,
the masks and other programs.

## Level of detail

As you zoom in, fewer voxels fall on each pixel of the screen, and finer bricks replace the coarse ones.

![NGC 2403 rendered as a whole, and from bricks at full, 1/2, 1/4, 1/8 and 1/16 resolution](../../images/large_cubes_levels.webp)

The figure enlarges every level to the same size. In the application a coarse level is used only when its voxels are not larger
than a pixel of the screen, so the loss is hardly visible.
At full resolution the eye sees no difference from the standard rendering; in this figure the mean difference is 2% of the
brightness range.

A coarse voxel stands for 8, 64 or more voxels of the cube (4, 16 or more if the cube has few channels). Their average alone would hide faint sources, so more is stored:

- for the **colour functions**, the mean and the scatter of the values. The function is applied to this distribution: faint
  emission stays visible, and noise below the lowest surface stays hidden;
- for the **maximum and minimum intensity**, the largest or the smallest value. No peak is lost, but the background is brighter
  than at full resolution, because a coarse voxel shows the highest noise peak that it contains.

:::{important}
The coarser levels are only for display. Measurements, moment maps and spectra always use the original voxels.
:::

## When the bricks are used

- The cube is larger than three quarters of the memory of the card, or than the largest texture of the card along one axis.
- The cube would fit alone, but not together with the other cubes shown in 3D.

In all the other cases the cube is rendered as a whole, and no other RAM is used.

The memory of the card is read from the driver. You can set another value in **Settings › 3D views › Graphics card memory**. Cubes
larger than 1 GB are not shown in 3D by themselves: click the eye {icon}`eye ui` in the bar of the 3D view. This limit is in
**Settings › 3D views › Show in 3D up to**.

![The graphics card memory in the settings](../../images/workbench_settings_memory.webp)

## What the view tells you

The bar of the 3D view shows the state:

1. **Preparing bricks**: the coarser levels are computed. A ring shows the progress, and its tooltip the time left. You can go on
   working.

   ![The bar of the 3D view while the bricks are prepared](../../images/workbench_bricks_progress.webp)
2. **Refining**: the cube is visible, and finer bricks are on their way.
3. **Bricks**: the picture is complete. The bar gives the resolution: *full resolution*, *1/4 resolution* (one voxel for every 4
   along each axis), or a range such as *full to 1/8 resolution*, with the finest bricks near the camera.

![NGC 2403 rendered from bricks at full resolution](../../images/workbench_bricks.webp)

| If | Then |
|---|---|
| the picture stays coarse after a zoom | the memory of the card is full. Check its value in the settings, or crop the rendering to a box around the source |
| the bar shows *not enough RAM for 3D* | the coarser levels do not fit in the free RAM, of which up to a tenth is left for other work. The slices still work. Close other data and show the cube again, or [open a part of it](open_a_part.md) |
| another program uses the card | the cube is drawn with coarser bricks. The detail returns when the memory is free |
| you show cubes in several 3D views | the views share the card, and each one can be less detailed. Hidden cubes give their part back |
| you change from a colour function to the maximum intensity | the coarser levels are computed again. The previous ones are drawn, and stay in the RAM, until the new ones are ready |

## Where the method comes from

The method is known in computer graphics. A well-known example is *GigaVoxels* (Crassin et al. 2009). SlicerAstro and GigaVoxels
have the same principle:

- the volume is divided into bricks at several resolutions, and only a part of them is on the graphics card;
- a brick is fine enough when its voxels are not larger than a pixel of the screen;
- while a fine brick is missing, a coarser one is drawn;
- when the card is full, the least recently used bricks are replaced.

They differ in two points: where the volume is kept, and who chooses the bricks.

| | GigaVoxels | SlicerAstro |
| --- | --- | --- |
| **Where the volume is kept** | in the RAM or, if it is too large, on the hard disk. The RAM then holds a part of the bricks | in the RAM, always whole |
| **Who chooses the bricks** | the rays. While the card draws a frame, each ray reports the bricks that it used and those that it missed; the missing ones are loaded for the next frames | the processor. Before each frame, it computes from the camera which bricks are in view and at which resolution, and skips those that the colour function makes transparent |
| **Bricks hidden behind opaque ones** | not loaded, because no ray reaches them | loaded, because the processor does not know that they are hidden |

For SlicerAstro this means:

- a cube must fit in the RAM. For a larger one, [open a part of it](open_a_part.md), or see
  [what reading from the disk would need](#cubes-larger-than-the-ram);
- with an opaque colour function, a part of the memory of the card goes to bricks that you do not see. This does not
  happen with the maximum or the minimum intensity, where every voxel along the line of sight counts.

In an earlier method (Gobbetti et al. 2008) the processor chooses the bricks too, but it also tests which ones are hidden.

**References**

- Crassin, C., Neyret, F., Lefebvre, S., Eisemann, E. 2009, *GigaVoxels: ray-guided streaming for efficient and detailed voxel
  rendering*, Proc. I3D 2009, 15, doi:[10.1145/1507149.1507152](https://doi.org/10.1145/1507149.1507152).
- Gobbetti, E., Marton, F., Iglesias Guitián, J. A. 2008, *A single-pass GPU ray casting framework for interactive out-of-core
  rendering of massive volumetric datasets*, The Visual Computer, 24, 797,
  doi:[10.1007/s00371-008-0261-9](https://doi.org/10.1007/s00371-008-0261-9).

## Cubes larger than the RAM

*Out-of-core* means that the data are larger than the memory that has to process them, and are processed in parts. There are two
cases:

| | The cube is larger than | The bricks are read from | In SlicerAstro |
| --- | --- | --- | --- |
| **Out-of-core for the graphics card** | the memory of the card | the RAM | yes, as described in this page |
| **Out-of-core for the RAM** | the RAM | the hard disk | not yet |

SlicerAstro could be extended with an out-of-core solution for the RAM. Only the bricks in use would be in the RAM, and the others
would stay on the hard disk. They would be read directly from the FITS file, without a second copy of the cube. This needs work in
two places.

**3D Slicer.** 3D Slicer, on which SlicerAstro is built, assumes that the whole volume is loaded in the RAM, in one `vtkImageData`
object, and its views and tools read the data from there. To change this is a major rework.

**Reading the FITS file.** FITS is the standard format of astronomy, and SlicerAstro is built around it. An image is stored row by
row and channel by channel, which is efficient to read a channel, a range of channels or the whole cube. For this feature only, it
has a few limitations:

- **The voxels of a brick are not together in the file.** A brick of 128 × 128 × 128 voxels (8 MB) is made of 16,384 separate
  pieces of 512 bytes. In the cube of the [SKA Science Data Challenge 2](https://arxiv.org/abs/2303.07943)
  (5851 × 5851 × 6668 voxels, 0.9 TB) they are spread over 17 GB of the file.
- **The coarser levels are not in the file.** To compute them, the whole file must be read once.

A solution is to read many bricks together, a range of channels at a time. A compressed FITS file can also be stored in blocks, as
HDF5, Zarr and the CASA image can: then a block is read in one piece. See the [roadmap](../../about/roadmap.md).

Next: [Masks of large cubes](masks.md).
