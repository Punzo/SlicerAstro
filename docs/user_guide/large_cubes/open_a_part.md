# Open a part of a cube

A survey cube can be larger than the memory of the computer, or much larger than the source you study. SlicerAstro can read only a
part of the file: a box on the sky and a range of channels, or one extension of a file with several, such as the data or the variance
of a MUSE cube.

Choose one FITS file in the **Open** page, and the panel **A part** opens beside it. A large file offers this by itself: when it would
take more than 25% of the memory, the page **Load a part of the data** is shown first. The limit is in **Settings › Files › Offer a
part of large files**.

The part has the coordinates of the file, so every position, velocity and measurement is correct. It is data like any other, and a
saved scene keeps only the part. A part cannot be read from a DSS image, because its plate solution describes the whole image.

## Example: NGC 3198 without the empty field

Download [NGC3198.fits](https://github.com/Punzo/SlicerAstro/releases/download/SampleData-v2/NGC3198.fits) (90 MB) with the web
browser. It is the HI cube of NGC 3198 from HALOGAS (Heald et al. 2011): 349 × 682 pixels and 99 channels.

1. In **Datasets**, click **Open**. Go to your Downloads folder and click **NGC3198.fits** once.
2. In **A part**, type the ranges of pixels and channels. The galaxy fills the southern half of the field:
   - **x (pixels)**: 30 to 280;
   - **y (pixels)**: 50 to 330;
   - **Channels**: 7 to 88.

   The panel gives the velocities (488.8 to 822.6 km/s) and the size of the part: 22 MB in place of 90.

   ![The part of NGC 3198 chosen next to the files](../../images/workbench_subcube.webp)

3. Click **Open the part**. Only these voxels are read.

![NGC3198_part in the AstroWorkbench](../../images/workbench_subcube_loaded.webp)

The part is loaded as `NGC3198_part`. The whole galaxy is in the 3D view, and the integrated spectrum shows the two horns of a
rotating disk.
