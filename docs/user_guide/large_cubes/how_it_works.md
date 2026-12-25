# How large cubes are rendered

## From the file to the picture

1. **Load.** The FITS file is read into the RAM, like any other cube.
2. **Divide.** The cube is divided into bricks of 128 × 128 × 128 voxels, about 8 MB each. The data are not copied: the bricks
   at full resolution are read from the cube.
3. **Coarser levels.** The cube at 1/2, 1/4, 1/8, ... of its resolution is computed in the background, on all the processor
   cores, and kept in the RAM.
4. **Select.** For each frame, SlicerAstro takes the bricks inside the view, at the resolution that the screen can show. Bricks
   that the colour function makes transparent are skipped, so the empty regions of a survey cost very little.
5. **Transfer.** The bricks that are not on the card yet are copied to it, the coarse ones first and at most 128 MB per frame. The
   view stays responsive, and sharpens over the next frames.
6. **Render.** The card renders the bricks by ray casting, with the same colour functions, light and quality as for a small cube.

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

## Related work

Rendering a volume from bricks at several resolutions, with only a part of them on the graphics card, is a known method. An
example is GigaVoxels (Crassin et al. 2009). SlicerAstro differs in how it chooses the bricks:

- in GigaVoxels the rays, while they are cast on the card, tell which bricks are needed;
- in SlicerAstro the processor chooses them before each frame, from the position of the camera and the colour functions. It
  does not know which bricks are hidden behind others, so it can load some that are not visible.

Reference: Crassin, C., Neyret, F., Lefebvre, S., Eisemann, E. 2009, *GigaVoxels: ray-guided streaming for efficient and
detailed voxel rendering*, Proc. I3D 2009, 15, doi:[10.1145/1507149.1507152](https://doi.org/10.1145/1507149.1507152).

Next: [Masks of large cubes](masks.md).
