# Masks and sources

Which voxels belong to a source, and where the sources are: the **Mask** and **Sources** tabs of the
[inspector](inspector.md).

## Mask

:::{div} panel-row
The mask of a dataset has one segment for each source or region ([why it matters](../../concepts/masks.md)). The tab lists
the segments, and shows, hides, adds or deletes them.

**Edit** opens the tools of the Segment Editor:

- {icon}`lasso ui` the **Cloud Lasso** of SlicerAstro selects the emission above a level inside a line that you
  draw. In a 3D view it goes through the whole cube; in a channel map it selects that channel only;
- **Paint**, **Erase**, **Draw**, **Threshold**, **Islands** and the other tools of 3D Slicer;
- **Undo** (`Ctrl+Z`) and **Redo** (`y`).

**Save as FITS** writes the mask in the background.

![Mask: the SoFiA segments of WEIN069 and the effects](../../images/panel_mask.webp)
:::

A mask is attached to its cube by the coordinates, whichever is loaded first, also when it covers only a part of the cube.
Each dataset has one mask: when you load a second one, SlicerAstro asks whether to **replace** the first or to **merge**
them.

:::{tip}
In a mask with many sources, switch on **Color smudge** in the options of **Paint**. The brush then takes the source under
the start of the stroke, or erases if the stroke starts on empty sky. Switch it off to draw a new source.
:::

Tutorial: [Sources, masks and measurements](../../tutorials/sources_and_masks.md).

## Sources

:::{div} panel-row
The catalogues of the dataset, as a table and as points in the views.

- A click on a **row** goes to the source; a click on a **point** selects its row.
- Sources can be added, moved, edited and deleted. **Export** {icon}`download ui` writes the new catalogue.
- **Show** chooses the views, the names, the colours and the size of the points.

Details: [AstroSoFiACatalog](../modules/astrosofiacatalog.md).

![Sources: the SoFiA catalogue of WEIN069](../../images/panel_sources.webp)
:::

Next: [Analysis](analysis.md).
