# 10. TOPCAT and Aladin with SAMP

In this tutorial SlicerAstro works with two applications of the Virtual
Observatory through [SAMP](https://www.ivoa.net/documents/SAMP/): WEIN069
goes to Aladin, its SoFiA catalogue to TOPCAT and Aladin, TOPCAT plots the
catalogue, and positions and selections go both ways. DS9, CARTA and the
other applications that speak SAMP work the same way. The module page
[AstroVO](../user_guide/modules/astrovo.md) describes every option.

You need [TOPCAT](https://www.star.bris.ac.uk/mbt/topcat/) and
[Aladin Desktop](https://aladin.cds.unistra.fr/) (both run on Java).

## Connect

1. Start TOPCAT, then Aladin. TOPCAT starts a SAMP hub, a small server that
   passes the messages between the applications; Aladin connects to it.
2. In SlicerAstro, load **WEIN069** and **WEIN069_MASK** from the Home
   page: the cube, its SoFiA mask and its catalogue (`WEIN069_catalogue`).
3. Click **Sky** in the rail, then the **SAMP** tab. With **Connect when a
   hub starts** on (the default), SlicerAstro is already connected:
   **Connected to the hub**, and the applications connected (**Aladin**,
   **topcat**) under it. Otherwise click **Connect**: without a hub,
   SlicerAstro starts one, which stops when SlicerAstro disconnects or
   quits.

## Send the cube and the catalogue

1. Under **Send to the applications**, choose **WEIN069** and keep **All
   the applications**. Click **Send**: Aladin loads the cube (TOPCAT takes
   tables, not images).
2. Choose **WEIN069_catalogue** and click **Send**: TOPCAT loads the table,
   and Aladin draws the sources over the cube.

The **Messages** list shows what was sent and received, newest first, each
with its direction and its time.

![The SAMP tab: the applications connected, sending, the messages](../images/samp_tab.webp)

## Plot the catalogue in TOPCAT

1. In TOPCAT, choose **Graphics › Plane Plot**. The plot window opens on
   `WEIN069_catalogue`.
2. Type `w20` in the **X** field and `f_sum` in the **Y** field: the
   line width of each galaxy at 20% of its peak (in channels) against its
   integrated flux. The largest galaxy is the point at the top right.

Any column, or an expression of columns, can be plotted the same way; the
column names are those of SoFiA (see
[AstroSofiaCatalog](../user_guide/modules/astrosofiacatalog.md)).

![SlicerAstro, Aladin with WEIN069 and its sources, TOPCAT with the plot of the catalogue](../images/samp_screen.webp)

## Positions and selections

- **Share the crosshair position**: switch it on, then hold **Shift** and
  move the mouse over the views of SlicerAstro. Aladin follows the
  crosshair; zoom in Aladin to see the field around it.
- A position sent by another application moves the views and the crosshair
  of SlicerAstro there.
- Selecting sources of the catalogue in SlicerAstro selects their rows in
  TOPCAT, and rows selected in TOPCAT select the sources in SlicerAstro.

## Receive data

- **A table from TOPCAT** (or Aladin): send it from TOPCAT to SlicerAstro
  (its *Interop* menu). SlicerAstro places it on the active data as a
  catalogue, from the sky positions of its rows and their velocities,
  frequencies or redshifts; rows that are not on the sky of the data are
  left out. A VizieR catalogue of the field, loaded in TOPCAT, can be
  overlaid on WEIN069 this way.
- **An image or a cube from Aladin** (or DS9): send it from Aladin (its
  *Interop* menu). SlicerAstro loads it as a dataset.

The results of the Sky page can be sent too: a product or a retrieved file
with its share button (*Send via SAMP*), and the results of a search as a
table with the button next to the list and cards views.

Next: [A part of a large cube](large_cubes.md).
