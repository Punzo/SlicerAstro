# Masks of large cubes

Masks work with large cubes as they do with small ones. You can load a SoFiA mask,
display its sources in 3D over the cube, change their opacity, edit them in the
Segment Editor and export the result. For the steps, see the tutorial
[Sources, masks and measurements](../../tutorials/sources_and_masks.md).

![A cube rendered from bricks, with its mask opaque, at 50% opacity, and with one source partly erased](../../images/large_cubes_mask.webp)

The figure shows WEIN069 and its SoFiA mask, with the cube rendered from bricks.
Changing the mask does not rebuild the bricks.

## Memory

A mask has as many voxels as its cube, so its size matters. SlicerAstro stores it in
the smallest data type that can hold all the source numbers, both in RAM and in the
exported FITS file:

| Number of sources | Bytes per voxel | Mask of a 40 GB cube |
| --- | --- | --- |
| up to 255 | 1 | 10 GB |
| 256 to 32 767 | 2 | 20 GB |
| more than 32 767 | 4 | 40 GB |

## Display in 3D

Mask surfaces are drawn from a reduced copy of the mask, which needs at most about
256 MB of GPU memory, however large the mask is. The surfaces of a very large mask are
therefore less detailed than the mask itself. For a mask of 4 billion voxels, one
surface cell covers about 5 voxels along each axis, and a source only a few voxels
wide appears as a small blob.

This affects only the 3D display. Slice views, measurements and exported files always
use every voxel.

## Editing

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
[open just the part of the cube](../../tutorials/large_cubes.md) around it.

Next: [Memory](memory.md).
