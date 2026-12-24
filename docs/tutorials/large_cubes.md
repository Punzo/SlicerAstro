# 11. A part of a large cube

Survey cubes can be larger than the memory of the computer, or much larger
than the source you study. SlicerAstro reads only a part of the file: a box
on the sky and a range of channels, or one extension of a file with several
(e.g. the data or the variance of a MUSE cube). Here you load NGC 3198 from
its HALOGAS cube without the empty half of the field and the channels
without emission. It takes about five minutes.

## Download the cube

Download [NGC3198.fits](https://github.com/Punzo/SlicerAstro/releases/download/SampleData-v2/NGC3198.fits)
(90 MB) with the web browser, into your Downloads folder. It is the HI cube
of NGC 3198 from HALOGAS DR1 (WSRT, Heald et al. 2011), also a sample of
SlicerAstro: 349 × 682 pixels and 99 channels of 4.1 km/s.

## Choose the part

1. In **Datasets** (or on the Home page), click **Open**. The page of files
   replaces the views.
2. Click your Downloads folder on the left (or type its path at the top),
   then click **NGC3198.fits** once.
3. The **A part** panel opens next to the files. It shows the size of the
   whole data, 349 × 682 × 99 voxels (90 MB), and the memory of the
   computer.
4. Type the pixel and channel ranges of the part (first and last, counted
   from 1 as in the FITS file). NGC 3198 fills the southern half of the
   field:
   - **x (pixels)**: 30 to 280;
   - **y (pixels)**: 50 to 330;
   - **Channels**: 7 to 88.

   Below the ranges, the velocities of the channels (488.8 to 822.6 km/s)
   and the size of the part (251 × 281 × 82 voxels, 22 MB) follow what you
   type. **The whole data** goes back to all the pixels and channels.

![The part of NGC 3198 chosen next to the files](../images/workbench_subcube.webp)

5. Click **Open the part**. Only these voxels are read from the file.

## The part in the views

The part is loaded as **NGC3198_part**, with the coordinates of the file:
the axes of the views, the cursor readout, the spectrum and every
measurement are at the right right ascension, declination and velocity.
The integrated spectrum on the channel scrubber shows the two horns of the
rotating disk, and the whole galaxy is in the 3D view.

![NGC3198_part in the AstroWorkbench](../images/workbench_subcube_loaded.webp)

The part is data like any other: moment maps, masks, models and
reprojections use it. A saved scene (**Scenes**) keeps it as its own FITS
file, with the coordinates of the part (the reference pixels of the header
are moved), not the whole cube.

## Files larger than the memory

When a file would take a large part of the memory (more than 25% by
default), opening it in another way (dropped on the window, or from
**Recent**) first shows the page **Load a part of the data**, with the
same choices: **Load the part**, **Load the whole data**, or **Cancel**.
The limit is in **Settings › Files › Offer a part of large files** (as a
percentage of the memory).

Files with several image extensions show an **Extension** list above the
ranges: e.g. DATA or STAT of a MUSE cube. The ranges and the size follow the
extension chosen.

A part cannot be read from a DSS image: its plate solution describes the
whole image.

A cube that fits in RAM but not in the memory of the graphics card can be opened
whole: see [Large cubes in 3D](../user_guide/large_cubes_3d.md).

Back to the [tutorials](index.md).
