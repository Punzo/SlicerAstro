# AstroSoFiACatalog

Source catalogues of [SoFiA](https://gitlab.com/SoFiA-Admin/SoFiA-2)
(text, CSV or VOTable) and other catalogues with celestial positions and
velocities: they are loaded as tables and as points at the positions of the
sources in the data (right ascension, declination and velocity, converted to
the velocity definition of the data). Sources can be selected, edited, moved,
added, deleted and exported.

## The panel

The panel shows the catalogues of a dataset (it follows the active volume).
It is the same *Sources* section as the Sources tab of AstroVolume and of
the AstroWorkbench.

- **Import**: a catalogue file, placed on the dataset (SoFiA pixel
  positions on the cube or on its mask; other catalogues with the WCS of the
  cube). **Export** saves the catalogue with its changes (CSV, or
  VOTable with .xml or .vot). The bin button removes the catalogue (table and points), after
  a confirmation in the panel (which counts the changes not exported).
- **Table**: a click on a source centres the views on it and selects its
  point and its segment in the mask of the dataset; Ctrl/Shift select
  several sources, whose points are drawn with the selected colour. A click
  on a point in a view selects its row.
- The cells can be **edited**. The cells changed are marked (amber, with a
  corner; the tooltip gives the value they had) and the line above the
  table counts the sources changed. An edited position moves the point; a
  point moved in a view updates its row (pixel and celestial positions,
  velocity).
- **Add source**: a click in a view places a new source, added as a row
  (marked blue). **Delete**: the selected sources (rows of the table and
  points).
- **Show**: **3D**, **2D**, **Labels**: the points in the 3D views, in the
  2D views (only where a slice passes through them) and their names;
  **Move**: the points can be moved with the mouse (they are locked
  otherwise). The two swatches: colour of the points and of the selected
  points. **Size**: size of the points.

Loading the same file again adds a second catalogue (e.g.
`WEIN069_catalogue_1`, with its points), next to the first: remove the one
not needed.

A catalogue loaded is shown in all the views. In the Workbench a click on
the catalogue under the card of its dataset shows or hides its points, and
a drag onto a view shows them in that view too (hidden: in that view
only).
