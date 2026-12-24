# The Antennae in the Virtual Observatory

In this tutorial you find and open data of the archives of the Virtual
Observatory from the **Sky** page: the CO(2-1) cube of the Antennae galaxies
(NGC 4038/4039) observed by ALMA, a cutout of the MUSE Hα survey cube of the
same galaxies, and the survey images of the field. The module page
[AstroVO](../user_guide/modules/astrovo.md) describes every option.

The Antennae are at about 1640 km/s: the CO(2-1) line (230.538 GHz at rest)
is near 229.3 GHz, and Hα (656.3 nm) near 659.9 nm. The searches below ask
for these ranges.

## The Sky page

Click **Sky** in the rail (or **Search the sky** on the Home page). The
search bar is on top:

- **Object or position**: a name (resolved by Sesame, then NED) or ICRS
  coordinates;
- **Within**: the radius of the circle searched, in arcminutes;
- **Data**: cubes, images, spectra or all;
- **Spectral range**: any, the HI line at a range of velocities, a range of
  frequencies or of wavelengths.

Under it, four tabs: **Results**, **Activity** (the jobs), **Archives** (the
archives searched) and **SAMP** (the other applications, see
[TOPCAT and Aladin with SAMP](samp.md)). **Data** in the rail brings the views back.

## CO cubes from ALMA

1. Type `NGC 4038` in **Object or position**, set **Within** to `3`
   arcmin, **Data** to **Cubes**, **Spectral range** to **Frequencies
   (GHz)**, from `229` to `231`.
2. Click **Search**. The archives are asked in parallel and their results
   come in as they answer. Under the title of the search each archive is a
   chip with its number of results; click a chip to hide or show its
   results. An archive that does not answer shows why on its chip (red, as
   CADC below): the others are not affected, and **Activity** can try it
   again.
3. Click the result of **JVO ALMA** with the target **Antennae North**: its
   details open on the right, with the position, the field (2.1′), the
   spectral range (229.08–229.62 GHz), the size (12.4 MB) and the
   **products** of the result: here one FITS file, the cube.

![The results of the search and the details of the ALMA cube](../images/sky_results.webp)

4. Click **Download & open**. The download runs in the background, with its
   progress on the product card and in **Activity**. Once it is retrieved,
   the cube is imported and shown in the views: the page switches back to
   **Data**.

![The ALMA CO(2-1) cube of the northern Antennae](../images/sky_alma_cube.webp)

The cube is a dataset like the others, with its card: the channel scrubber
shows its spectrum, the 3D view renders it, and the Inspector tabs work on
it. Its node keeps where it came from (the archive, the identifier and the
address of the file, in the attributes `SlicerAstro.VO.*`).

The ALMA archive itself (the chip **ALMA**) delivers the data of an
observation as packages, often of several GB. The Sky page lists the files
inside them one by one, the cube of the result first, each with its cutout
service, so that only the cube needed (or a cutout of it) is downloaded.

## A cutout of the MUSE survey cube

The CDS serves survey cubes cut into tiles (HiPS3D): there is no file to
download, but any part of the survey can be cut out.

1. Set **Spectral range** to **Wavelengths (µm)**, from `0.657` to `0.663`,
   and click **Search**.
2. Click the result **MUSE** of **CDS** (*survey* on its picture: the peak
   of a few channels of the survey at the position). Its details show the
   pixel of the survey (0.2″) and its spectral range (458–937 nm).
   **Download & open** is off: a survey has no file.
3. Open **Cut out a part** under the products: the circle on the sky (the
   position searched) and, with **Spectral range**, the range searched. Set
   **Radius** to `1` arcmin.

![The cutout card of the MUSE survey](../images/sky_cutout.webp)

4. Click **Download the cutout**. The cutout is a new row of the products,
   with a bar while it is made from the tiles of the survey; then it is
   imported.

![The Hα cutout of the MUSE survey](../images/sky_muse_cube.webp)

The cutout has the pixels of the survey on a grid centred on the position,
and its channels on a wavelength axis, in Å in the views. Its values have no
unit: the surveys do not give it.

## Survey images

1. Set **Within** to `4`, **Data** to **Images** and **Spectral range** to
   **Any spectral range**, then click **Search**.
2. Besides the images of the archives, **CDS** lists the survey images that
   Aladin shows and that cover the field: DSS2, Pan-STARRS, DESI Legacy
   Surveys, SkyMapper, GALEX, 2MASS, WISE, the radio surveys, and more.
3. Click **DSS2 Red (F+R)**. Its details give the resolution (0.8″) and the
   description of the survey. **Cut out a part**, then **Download the
   cutout**, downloads a FITS image of the circle, at the pixel of the
   survey.

![The survey images around the Antennae](../images/sky_images.webp)

The image is a 2D dataset: draw the contours of the CO cube over it
([Contours](contours.md)), or put both on one grid
([Reprojection](reproject.md)).

## History, Activity and Archives

**History**, next to the title of the search, lists the searches made:
choose one to see its results again (the results are kept in the VO folder,
also after a restart); the menu of a row searches again or removes it.

![The searches under History](../images/sky_history.webp)

**Activity** lists the queries, the products and the downloads, with their
progress. A job can be cancelled or tried again; a download goes on from
where it stopped when the archive allows it. A job chosen in the list shows
its result.

![The jobs in Activity](../images/sky_activity.webp)

**Archives** lists the archives searched. The switch of each turns it on or
off; **Test** asks it now. **Add a service** adds any TAP service with an
ObsCore table, by its address, and **Find in the registry** lists the ones
the registry of the Virtual Observatory knows. *Storage*, under the list,
shows the VO folder, where the searches and the retrieved data are kept.

![The archives](../images/sky_archives.webp)

Next: [Reprojection and mosaics](reproject.md).
