# AstroVO (sky search)

Data of the Virtual Observatory archives around an object or a position:
cubes, images and spectra of the
[ObsCore](https://www.ivoa.net/documents/ObsCore/) tables of TAP services,
found, retrieved and imported into the scene. The searches run in the
background: the work goes on in the views meanwhile.

In the AstroWorkbench the sky browser is a page in place of the views, as
the home page: the *Sky* entry of the rail or the *Search the sky* card of
the home page; *Data* or *Scenes* bring the views back (and so does data
imported from it). Outside the AstroWorkbench it is a window of its own (the
panel of the AstroVO module, *Open the sky browser*).

Tutorials: [The Antennae in the Virtual Observatory](../../tutorials/sky_search.md)
(searches, downloads, cutouts) and
[TOPCAT and Aladin with SAMP](../../tutorials/samp.md).

The search bar is on top; under it four tabs show their page in the same
place: **Results** (with their number), **Activity** (the jobs; a badge
while some run, red when one failed), **Archives** (the archives searched,
and the VO folder) and **SAMP** (a dot: green when connected).

## Searching

- **Object or position**: a name, resolved by
  [Sesame](https://cds.unistra.fr/cgi-bin/Sesame) (SIMBAD, NED, VizieR) and
  then by NED, or ICRS coordinates in degrees (`190.708 2.688`) or
  sexagesimal (`12:42:49.8 +02:41:16`).
- **Within**: the data whose field touches the circle of this radius.
- **Data**: cubes, images, spectra or all types.
- **Spectral range**: any, the HI line at a range of velocities (cz, optical
  convention), a range of frequencies or of wavelengths.
- **Archives** (the tab): the services searched; the switch of each (on
  its row, or *Search this archive* in its description) turns it on or off,
  saved at once. SlicerAstro lists CADC, CASDA, ALMA,
  ESO, the Nobeyama 45 m telescope and the ALMA FITS files of the Japanese
  Virtual Observatory (JVO), and the surveys of the CDS (on); MAST, GAVO,
  ESA JWST and ASTRON are off (slower, less often useful for line data, or,
  for ASTRON, a service that often does not answer). Any TAP service with an
  ObsCore table can be added, by its address or from the IVOA registry:
  *Find in the registry* in the archives page lists the TAP services with
  an ObsCore table that the registry of the Virtual Observatory knows
  (RegTAP), the radio ones first; keywords (e.g. ASKAP, VLBI, LOFAR) and a
  waveband narrow the list, and *Add to the archives* adds the one chosen
  (searched with the others). NRAO has a TAP service, but its ObsCore table
  holds the visibilities of the VLA and links to pages of its portal, not
  to files; the VLASS images are found at CADC.

The archives are asked in parallel (*Parallel queries* in the settings); the
results come in as they answer. Under the title of the search each archive
is a chip with its number of results in a badge (green; orange: nothing
found; `+`: more than the 1000 kept), or why it failed. Click a chip to hide
or show the results of that archive. While the search runs *Search* becomes
*Stop*, which ends its queries.

The searches made are under *History*, next to the title of the search: a
panel that opens under it (choose a search to see its results; the menu of
a row, or a right click: search again, remove).

## Results

The results are cards with a picture (the default) or a table (collection, telescope and instrument, target, type,
spectral range, resolution, size, distance from the position searched,
archive). The picture is the preview of the archive when it has one,
otherwise the sky at the position (DSS2 colour, from the
[hips2fits](https://alasky.cds.unistra.fr/hips-image-services/hips2fits)
service of the CDS).

A result shows its details and its **products**
([DataLink](https://www.ivoa.net/documents/DataLink/)): the data, previews,
auxiliary files, packages, cutout services.

- **Download & open**: the product chosen, into the VO folder and into the
  scene (the menu next to it: only download). Each product card has its own
  download button; while it downloads, the card shows its progress and a
  button to cancel it. Very large data ask first: a cutout is often much
  smaller. A product already retrieved has a green check: the bar under the
  list then imports it, shows its folder or removes it (double click
  imports it).
- **Cutout**: when the archive has a cutout service
  ([SODA](https://www.ivoa.net/documents/SODA/)), only the part of the data
  in a circle on the sky (and in a spectral range) is downloaded. The card
  is shown when the data are the product chosen (a preview or a thumbnail
  cannot be cut). The cutout is a row of the products at once, with a bar
  while the archive cuts the data and it downloads, then a green check.
- **Import**: FITS data are loaded as
  datasets, pictures (PNG, JPEG, ...) as 2D datasets (the brightness of
  their colours, in pixel coordinates). Their nodes keep the provenance in the attributes
  `SlicerAstro.VO.DID` (publisher identifier), `SlicerAstro.VO.Service`,
  `SlicerAstro.VO.Collection`, `SlicerAstro.VO.URL`,
  `SlicerAstro.VO.Retrieved` and, for cutouts, `SlicerAstro.VO.Cutout`.
  A package (tar, zip) is unpacked into the VO folder; a page lists its
  files with the data of the result ticked, and only the files chosen are
  imported.
- The cutouts and the files of packages retrieved are rows of the list
  too.

Some archives need an account to download their data (e.g. CASDA, a CSIRO
OPAL account): their results are found, the download answers that an
account is needed. ALMA delivers the data of an observation as packages
(tar files, often of several GB): the browser lists the files inside them
one by one, the cube of the result first, each with its cutout service, so
only the cube needed (or a cutout of it) is downloaded.

## Survey cubes of the CDS

The CDS serves survey cubes cut into tiles
([HiPS3D](https://aladin.cds.unistra.fr/hips/), the cubes of HiPS 2.0, an
IVOA working draft): HI4PI, GALFA-HI, CGPS, DHIGLS, WALLABY (pilot), MUSE,
MaNGA, PHANGS-ALMA, SEDIGISM and more. The *CDS* archive lists the ones with
data in the circle searched and in its spectral range (from the coverage of
each survey, kept in the VO folder until the survey changes). Their picture
is the peak of a few channels of the survey at the position, from its
tiles.

A survey has no file to download: **Cutout** makes one from its tiles, in a
circle on the sky and a spectral range (the whole survey without one). The
cutout has the pixels of the survey on a TAN grid centred on the position
and its channels on a frequency axis; a cutout of a large region or a long
spectral range uses coarser tiles (half the pixels on the sky and on the
spectral axis at each step) to stay within 2 GB. The surveys do not give the
unit of their values (e.g. K for the HI surveys).

## Survey images of the CDS

Searches of images also list the classic survey images that Aladin shows
(2D [HiPS](https://aladin.cds.unistra.fr/hips/)): DSS2, SDSS, Pan-STARRS,
DESI Legacy Surveys, SkyMapper, GALEX, 2MASS, WISE, NVSS, VLASS, SUMSS,
WENSS, TGSS, VLSSr, the SKA precursors and pathfinders (ASKAP RACS, MeerKAT
Galactic Centre, MWA GLEAM, LOFAR LoTSS DR3), the HI4PI column density and
the ROSAT all-sky survey, those that cover the circle searched. (Their
cubes: the ASKAP cubes, e.g. WALLABY, come from CASDA; the Apertif HI cubes
from ASTRON.) **Cutout** downloads a FITS image of the
region, at the pixel of the survey (at most 2048 pixels a side), cut by the
[hips2fits](https://alasky.cds.unistra.fr/hips-image-services/hips2fits)
service of the CDS.

## SAMP: TOPCAT, Aladin, DS9 and the other applications

[SAMP](https://www.ivoa.net/documents/SAMP/) connects SlicerAstro with
TOPCAT, Aladin, DS9, CARTA, Vaex and the other applications of the Virtual
Observatory, through a hub. The *SAMP* tab of the sky browser (and the
panel of the AstroVO module) shows the connection, the applications
connected, sending and the messages exchanged: newest first, each with its
direction (received, sent, an error) and its time.

- *Connect*: SlicerAstro connects to the hub that runs (TOPCAT and Aladin
  start one), or starts one if none runs. A hub started by SlicerAstro stops
  when SlicerAstro disconnects or quits. With *Connect when a hub starts*
  (on by default) SlicerAstro connects by itself when a hub runs, also when
  it starts.
- Received: cubes and images (`image.load.fits`) are loaded as data; tables
  of sources (`table.load.votable`, `table.load.fits`, e.g. from TOPCAT) are
  placed on the active data as a catalogue (the Sources of the data: table
  and points), from their sky positions (degrees or sexagesimal, any column
  names VizieR or TAP services give) and their velocities, frequencies or
  redshifts; rows without a position, or not on the sky of the data, are
  left out. A position (`coord.pointAt.sky`) moves the views and the
  crosshair there.
- Sent: data cubes and images (their FITS file, or a FITS file written for
  the other applications if they changed), tables and point lists (their
  sky positions on the active data, ICRS, and their velocities or
  frequencies) with *Send*; a product or retrieved file of the sky browser
  with its share button (*Send via SAMP*); the results of a search as a
  table (the button next to the list and cards views); the position of the
  crosshair (Shift + mouse move in the views) with *Share the crosshair
  position*.
- Selections: selecting sources of a table that came or went by SAMP selects
  their rows in the other application (`table.highlight.row`,
  `table.select.rowList`), and the other way round.

The files received from a web address and those written for the other
applications are kept in the folder `SAMP` of the VO folder.

## Archives that answer

Every week the archives of SlicerAstro are asked as the sky browser asks
them (an ObsCore query, a search around NGC 4636), and so are the name
resolvers, the pictures and the registry (the workflow `vo-services.yml` of
the repository; the table is in the summary of each run). The same checks
run from a terminal:

```
PYTHONPATH=AstroVO/Python python -m AstroVOLib.network
```

## Activity

The *Activity* tab shows the queries, products and downloads with their
progress; they can be cancelled and tried again (a download goes on from
where it stopped when the archive allows it). A job chosen in the list shows
its result (in its search); double clicked, the results open with its result
and the file it retrieved chosen.

## The VO folder

The searches, their results and the pictures, and the retrieved data are
kept in the VO folder (settings of SlicerAstro, *Virtual Observatory*;
default `<home>/SlicerAstro/VO`, next to the scenes folder). *Storage*,
under the archives, shows the folder and the space its data take, and opens
the folder or the settings. Above the
maximum size the retrieved data used least recently are removed (never the
data of the scene); the searches stay.

## Python

```python
browser = slicer.modules.astrovo.browser()
search = browser.search("NGC 4636", 10, "cube")
jobs = browser.jobManager()
jobs.waitForIdle(120000)
database = browser.database()
for result in browser.resultIds():
    print(database.result(result)["obs_publisher_did"])
```

The protocol work (pyvo, astropy) runs in worker processes (`PythonSlicer -m
AstroVOLib.worker`), not in the Python of 3D Slicer. SlicerAstroApp includes
pyvo and astropy; the SlicerAstro extension offers to install them on the
first search.

SAMP from Python:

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
