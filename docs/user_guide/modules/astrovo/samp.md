# SAMP: TOPCAT, Aladin, DS9

[SAMP](https://www.ivoa.net/documents/SAMP/) connects SlicerAstro with
TOPCAT, Aladin, DS9, CARTA, Vaex and the other applications of the Virtual
Observatory, through a hub. The *SAMP* tab of the sky browser (and the
panel of the AstroVO module) shows the connection, the applications
connected, sending and the messages exchanged: newest first, each with its
direction (received, sent, an error) and its time.

## Connect

**Connect** connects SlicerAstro to the hub that runs (TOPCAT and Aladin
start one), or starts one if none runs. A hub started by SlicerAstro stops
when SlicerAstro disconnects or quits. With *Connect when a hub starts*
(on by default) SlicerAstro connects by itself when a hub runs, also when
it starts.

## What SlicerAstro receives

Cubes and images (`image.load.fits`) are loaded as data; tables
of sources (`table.load.votable`, `table.load.fits`, e.g. from TOPCAT) are
placed on the active data as a catalogue (the Sources of the data: table
and points), from their sky positions (degrees or sexagesimal, any column
names VizieR or TAP services give) and their velocities, frequencies or
redshifts; rows without a position, or not on the sky of the data, are
left out. A position (`coord.pointAt.sky`) moves the views and the
crosshair there.

## What it sends

Data cubes and images (their FITS file, or a FITS file written for
the other applications if they changed), tables and point lists (their
sky positions on the active data, ICRS, and their velocities or
frequencies) with *Send*; a product or retrieved file of the sky browser
with its share button (*Send via SAMP*); the results of a search as a
table (the button next to the list and cards views); the position of the
crosshair (Shift + mouse move in the views) with *Share the crosshair
position*.

## Selections

Selecting sources of a table that came or went by SAMP selects
their rows in the other application (`table.highlight.row`,
`table.select.rowList`), and the other way round.

The files received from a web address and those written for the other
applications are kept in the folder `SAMP` of the VO folder.

Tutorial: [TOPCAT and Aladin with SAMP](../../../tutorials/samp.md).

## Python

```python
samp = slicer.modules.astrovo.samp()
samp.connectToHub()  # starts a hub if none runs
samp.waitForState("connected")
print([client["name"] for client in samp.clients()])
samp.sendNode(slicer.util.getNode("NGC2403"))  # to all the applications that take it
samp.pointAt(114.2142, 65.6026)
```

The SAMP client (pyvo.samp) is a process too (`PythonSlicer -m
AstroVOLib.samp`), running while SlicerAstro is connected.
