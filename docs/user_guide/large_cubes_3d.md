# Large cubes

A graphics card can render a cube quickly only if the data are in its own memory, and a cube of a modern survey is often
larger than that. SlicerAstro keeps the whole cube in the main memory of the computer (RAM), and sends to the card only what
the current view needs.

![The cube and its coarser levels in the RAM, the bricks in view on the graphics card, the picture on the screen](../images/scheme_bricks.svg)

It works like an online map. The cube is divided into small blocks, the **bricks**, and stored at several resolutions. Seen
from far it is drawn with a few coarse bricks; where you zoom in, finer ones replace them, up to the full resolution. This is
called *out-of-core, multi-resolution* volume rendering.

*Out-of-core* means that the data are larger than the memory that has to process them, so they are processed in parts. Here this
memory is the one of the graphics card. **The whole cube stays in the RAM**: the disk is read once, to load the cube, and the bricks
go from the RAM to the card. For the other case, see
[Cubes larger than the RAM](large_cubes/how_it_works.md#cubes-larger-than-the-ram).

With this method a card with 16 GB can render a cube of 80 GB: the whole cube at half its resolution or less, and the galaxy you zoom in on
with all its voxels.

| | The cube fits on the card | The cube is larger |
| --- | --- | --- |
| Data on the card | the whole cube | the bricks in view |
| Data in the RAM | the cube | the cube and its coarser levels, + 7% to + 33% |
| Limit | the memory of the card | the RAM |

There is nothing to configure: SlicerAstro uses the bricks when a cube needs them.

:::{note}
The rendering from bricks is in the [application](installation.md). The extension of 3D Slicer renders cubes only as a whole:
see [Differences from the application](extension.md#differences-from-the-application).
:::

::::{grid} 1 2 2 4
:gutter: 3

:::{grid-item-card} {tile}`layers ui` How it works
:link: large_cubes/how_it_works
:link-type: doc
Bricks, levels of detail, and what the view tells you.
:::

:::{grid-item-card} {tile}`tabMask ui` Masks
:link: large_cubes/masks
:link-type: doc
Display and edit the mask of a large cube.
:::

:::{grid-item-card} {tile}`chip data` Memory
:link: large_cubes/memory
:link-type: doc
How much RAM a cube needs.
:::

:::{grid-item-card} {tile}`crop logic` Open a part
:link: large_cubes/open_a_part
:link-type: doc
For a cube larger than the RAM.
:::
::::

```{toctree}
:hidden:

large_cubes/how_it_works
large_cubes/masks
large_cubes/memory
large_cubes/open_a_part
```
