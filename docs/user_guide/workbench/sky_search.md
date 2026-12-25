# Sky search

The page **Sky** of the rail finds cubes, images and spectra in the public archives, and opens what you choose, or only the part of it
that you need. **Data** brings the views back. All the options and the archives are in [AstroVO](../modules/astrovo.md).

- **Object or position**: a name, or ICRS coordinates. **Within**: the radius searched, in arcminutes.
- **Data**: cubes, images, spectra or all.
- **Spectral range**: any, the HI line at some velocities, or a range of frequencies or wavelengths.

Under the search bar, **Results** shows what the archives found, **Activity** the jobs, **Archives** the archives searched, and
**SAMP** the [connection with TOPCAT and Aladin](samp.md).

The examples find data of the Antennae galaxies (NGC 4038/4039). They are at about 1640 km/s, so CO(2-1) is near 229.3 GHz and Hα
near 659.9 nm.

## Example: a CO cube from ALMA

1. Type `NGC 4038`. Set **Within** to `3`, **Data** to **Cubes**, and **Spectral range** to **Frequencies (GHz)** from `229` to `231`.
2. Click **Search**. The results come in as the archives answer. Each archive is a chip with its number of results; a red chip tells
   why an archive did not answer, and the others are not affected.
3. Click the result of **JVO ALMA** with the target **Antennae North**. Its details open on the right, with the files.

   ![The results of the search and the details of the ALMA cube](../../images/sky_results.webp)

4. Click **Download & open**. The cube is downloaded in the background and shown in the views, as any other dataset.

![The ALMA CO(2-1) cube of the northern Antennae](../../images/sky_alma_cube.webp)

The archive **ALMA** itself delivers packages of several GB. SlicerAstro lists the files inside them one by one, so that you download
only the cube that you need, or a part of it.

## Example: a part of a survey cube

The CDS serves survey cubes such as MUSE in tiles. There is no file to download, but any part can be cut out.

1. Set **Spectral range** to **Wavelengths (µm)**, from `0.657` to `0.663`, and click **Search**.
2. Click the result **MUSE** of **CDS**, and open **Cut out a part** under the products. Set **Radius** to `1`.

   ![The cutout card of the MUSE survey](../../images/sky_cutout.webp)

3. Click **Download the cutout**. It is a new row of the products, and opens when it is ready.

![The Hα cutout of the MUSE survey](../../images/sky_muse_cube.webp)

The values have no unit, because the survey does not give it.

## Example: a survey image

1. Set **Within** to `4`, **Data** to **Images** and **Spectral range** to **Any spectral range**, and click **Search**.
2. **CDS** lists the surveys that cover the field: DSS2, Pan-STARRS, SkyMapper, GALEX, 2MASS, WISE and more. Click **DSS2 Red
   (F+R)**, then **Cut out a part** and **Download the cutout**.

![The survey images around the Antennae](../../images/sky_images.webp)

Draw the [contours](contours.md) of the CO cube over the image, or put both on [one grid](reprojection.md).

## Go back to a search

**History**, next to the title of the search, keeps the searches with their results, also after a restart.

![The searches under History](../../images/sky_history.webp)

**Activity** lists the queries and the downloads. A job can be cancelled or tried again, and a click shows its result.

![The jobs in Activity](../../images/sky_activity.webp)

**Archives** turns each archive on or off. **Add a service** adds one by its address, and **Find in the registry** lists those that the
Virtual Observatory knows.

![The archives](../../images/sky_archives.webp)

Next: [TOPCAT and Aladin](samp.md).
