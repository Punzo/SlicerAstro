# AstroSoFiACatalog

A source finder gives a mask and a catalogue. AstroSoFiACatalog shows the catalogue as a table and as points in the cube, joined
to the segments of the mask, so each detection can be checked by eye and corrected.

It reads the catalogues of [SoFiA](https://gitlab.com/SoFiA-Admin/SoFiA-2) (text, CSV or VOTable) and other catalogues with a right
ascension, a declination and a velocity. The velocities are converted to the definition of the data.

In the AstroWorkbench it is the tab **Sources** of the [inspector](../workbench/selection.md#sources).

## Check the sources

- Click a row: the views go to the source, and its point and its segment are selected.
- Click a point in a view: its row is selected. <kbd>Ctrl</kbd> and <kbd>Shift</kbd> select several rows.
- **3D**, **2D** and **Labels** show the points in the views, and their names. In 2D a point is drawn only in the slices that pass
  through it.

## Correct them

| | |
|---|---|
| **Edit a cell** | the changed cells are amber, and their tooltip has the old value |
| **Move** | the points can be dragged; the position and the velocity in the table follow |
| **Add source** | a click in a view makes a new row, marked blue |
| **Delete** | removes the selected sources, from the table and from the views |

## Import and export

**Import** places a catalogue on the dataset: SoFiA catalogues with their pixel positions, the others with the coordinates.
**Export** saves it with your changes, as CSV or VOTable (`.xml`, `.vot`). Loading a file again adds a second catalogue beside the
first one.

Catalogues can also come from TOPCAT or Aladin with [SAMP](astrovo/samp.md).
Tutorial: [Sources, masks and measurements](../../tutorials/sources_and_masks.md).
