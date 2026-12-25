# Masks and sources

Which voxels belong to a source, and where the sources are ([why it matters](../../concepts/masks.md)). A source finder such as
SoFiA 2 (Westmeier et al. 2021) gives a first answer; you check it and correct it in the **Mask** and **Sources** tabs.

## Mask

:::{div} panel-row
The mask of a dataset has one segment for each source or region. The tab lists them; the eye shows or hides a segment.

**Edit** opens the tools of the Segment Editor:

- {icon}`lasso ui` the [**Cloud Lasso**](#the-cloud-lasso) of SlicerAstro selects the emission inside a line that you draw;
- **Paint**, **Erase**, **Draw**, **Threshold**, **Islands** and the other tools of 3D Slicer;
- **Undo** (`Ctrl+Z`) and **Redo** (`y`).

**Save as FITS** writes the mask in the background, with one number for each source.

![Mask: the SoFiA segments of WEIN069 and the effects](../../images/panel_mask.webp)
:::

A mask is attached to its cube by the coordinates, whichever is loaded first, also when it covers only a part of the cube.
Each dataset has one mask: when you load a second one, SlicerAstro asks whether to **replace** the first or to **merge**
them.

:::{tip}
In a mask with many sources, switch on **Color smudge** in the options of **Paint**. The brush then takes the source under
the start of the stroke, or erases if the stroke starts on empty sky. Switch it off to draw a new source.
:::

## The Cloud Lasso

You draw a line around the emission, and the voxels inside the line that are brighter than a level join the mask. The level is
3 times the noise by default.

| The lasso drawn in | Selects |
|---|---|
| the **3D view** | through the whole cube, along the line of sight |
| a **channel map** | only the channel shown |

In 3D the line of sight goes through all the emission behind. Turn the cube and check the selection from another side: two clouds
that overlap in one direction can be separate in velocity.

| Key | |
|---|---|
| `n` `m` | lower or raise the minimum of the range |
| `k` `l` | lower or raise the maximum |
| `c` | update the last lasso when the range changes |
| `x` | fill or erase |

## Sources

:::{div} panel-row
The catalogues of the dataset, as a table and as points in the views.

- A click on a **row** goes to the source; a click on a **point** selects its row.
- **Move**: drag a point and its row follows, or edit a cell and the point follows. **Add source** adds one with a click in a view.
- **Export** {icon}`download ui` writes the catalogue with its changes; **Import** adds another one.
- **Show** chooses the views, the names, the colours and the size of the points.

Details: [AstroSoFiACatalog](../modules/astrosofiacatalog.md).

![Sources: the SoFiA catalogue of WEIN069](../../images/panel_sources.webp)
:::

## Example: check the mask of a source finder

SoFiA 2 found three sources in WEIN069.

1. Load **WEIN069** and **WEIN069_MASK** from the Home page. The mask and the catalogue are added under the card of WEIN069.

   ![The SoFiA mask of WEIN069 in 3D](../../images/hero_mask.webp){width="60%"}

2. In the **Mask** tab, click **Edit** and choose the segment of the largest galaxy.
3. Choose **Erase**, and erase a few voxels at the edge of the galaxy in the channel map. Press `Ctrl+Z` to undo.
4. In the **Sources** tab, click a row: the views go to that source.

The next steps can use this mask: the moment maps, the spectra and the models are then computed on the voxels of a source, and not on
the noise around it.

## Example: select a galaxy and its tail

The largest galaxy of WEIN069 has a tidal tail. In each channel you see only a piece of it; in 3D the pieces are one structure.

1. Load **WEIN069** and **WEIN069_MASK**. In the **Mask** tab, click **Edit**, then the eye above the list to hide the SoFiA
   segments, then **+** for a new segment.
2. Choose the **Cloud Lasso**. In the bar of the 3D view, **Look from › From +f** looks along the spectral axis, at the sky as in the
   channel maps.
3. Drag a lasso around the galaxy and its tail.

   ![A free-form lasso drawn around the largest galaxy of WEIN069 in the 3D view, seen along the spectral axis](../../images/workbench_cloudlasso_3d.webp)

4. Turn the 3D view. A few small clouds of noise are selected too: the **Islands** effect removes them.
5. Click **+** for a second segment, and draw a lasso around the source to the west in a **channel map**. Only that channel is filled:
   move to another channel and draw again to add it.
6. Tune the selection: press `c`, then `m`. The last lasso is applied again with a higher minimum, and keeps only the brighter
   emission.

![The Cloud Lasso: the largest galaxy selected in the 3D view through all the channels (pink), and a lasso being drawn around the source to the west in a channel map (cyan)](../../images/workbench_cloudlasso.webp)

Show the SoFiA segment again to compare the two masks.

Next: [Moment maps and spectra](moments_and_spectra.md).
