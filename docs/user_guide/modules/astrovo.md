# AstroVO (sky search)

Most published cubes are in public archives, and the archives of the
[Virtual Observatory](https://www.ivoa.net) answer the same questions in the same way. AstroVO asks many of them together for the
cubes, images and spectra around an object, and opens what you choose, or only the part of it that you need.

The sky browser is the page **Sky** of the rail. **Data** or **Scenes** bring the views back. The searches and the downloads run
in the background.

| Tab | Content |
|---|---|
| **Results** | what the archives found |
| **Activity** | the queries and the downloads |
| **Archives** | which archives are searched, and the space used by the downloads |
| **SAMP** | the connection with TOPCAT, Aladin and DS9 |

| | Standard of the Virtual Observatory |
|---|---|
| **Search** | [TAP](https://www.ivoa.net/documents/TAP/) services, with the common table [ObsCore](https://www.ivoa.net/documents/ObsCore/) |
| **Files of a result** | [DataLink](https://www.ivoa.net/documents/DataLink/) |
| **Cutouts** | [SODA](https://www.ivoa.net/documents/SODA/), and the tiles of the [surveys of the CDS](astrovo/surveys.md) |
| **Other archives** | the registry, [RegTAP](https://www.ivoa.net/documents/RegTAP/) |
| **Other programs** | [SAMP](astrovo/samp.md) |

Tutorial: [The Antennae in the Virtual Observatory](../../tutorials/sky_search.md).

## Searching

- **Object or position**: a name, resolved by
  [Sesame](https://cds.unistra.fr/cgi-bin/Sesame) (SIMBAD, NED, VizieR) and
  then by NED, or ICRS coordinates in degrees (`190.708 2.688`) or
  sexagesimal (`12:42:49.8 +02:41:16`).
- **Within**: the data whose field touches the circle of this radius.
- **Data**: cubes, images, spectra or all types.
- **Spectral range**: any, the HI line at a range of velocities (cz, optical
  convention), a range of frequencies or of wavelengths.
- **Archives** (the tab): the services searched ([The archives](astrovo/archives.md)).

The archives are asked in parallel (**Archives asked in parallel** in the settings); the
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

## Activity

The *Activity* tab shows the queries, products and downloads with their
progress; they can be cancelled and tried again (a download goes on from
where it stopped when the archive allows it). Double-click a job
to open its result.

## The VO folder

The searches, their results and the pictures, and the retrieved data are
kept in the VO folder (**Settings › Sky search › VO folder**;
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

```{toctree}
:hidden:

astrovo/archives
astrovo/surveys
astrovo/samp
```
