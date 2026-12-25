# TOPCAT and Aladin

SlicerAstro works together with TOPCAT, Aladin, DS9, CARTA and the other programs that speak
[SAMP](https://www.ivoa.net/documents/SAMP/), the protocol of the Virtual Observatory. Data, positions and selections go both
ways. The connection is in the page **Sky** of the rail, tab **SAMP**; what each message does is in
[SAMP](../modules/astrovo/samp.md).

## Example: a catalogue in three programs

You need [TOPCAT](https://www.star.bris.ac.uk/mbt/topcat/) and [Aladin Desktop](https://aladin.cds.unistra.fr/).

**Connect**

1. Start TOPCAT, then Aladin.
2. In SlicerAstro, load **WEIN069** and **WEIN069_MASK** from the Home page.
3. Open **Sky › SAMP**. SlicerAstro connects by itself, and lists **Aladin** and **topcat**. If it does not, click **Connect**.

**Send the cube and the catalogue**

4. Under **Send to the applications**, choose **WEIN069** and click **Send**: Aladin loads the cube.
5. Choose **WEIN069_catalogue** and click **Send**: TOPCAT loads the table, and Aladin draws the sources over the cube.

![The SAMP tab: the applications connected, sending, the messages](../../images/samp_tab.webp)

**Plot it in TOPCAT**

6. In TOPCAT, choose **Graphics › Plane Plot**. Type `w20` in **X** and `f_sum` in **Y**: the line width of each galaxy against its
   flux.

![SlicerAstro, Aladin with WEIN069 and its sources, TOPCAT with the plot of the catalogue](../../images/samp_screen.webp)

## Share positions and selections

- **Share the crosshair position**: hold `Shift` and move the mouse over the views, and Aladin follows. A position sent by another
  program moves the views of SlicerAstro.
- **Selections**: sources selected in SlicerAstro are selected in TOPCAT, and the other way round.

## Receive data

Send from the *Interop* menu of the other program:

- **a table**, for example a VizieR catalogue of the field: it becomes a catalogue of the active data. The rows outside the field
  are left out;
- **an image or a cube**: it is loaded as a dataset.

Next: [Figures, movies and 3D models](export.md).
