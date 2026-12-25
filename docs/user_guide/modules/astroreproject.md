# AstroReproject

Two datasets can be compared pixel by pixel only if they are on the same grid. AstroReproject puts data on another grid of sky
pixels and channels. It is used to overlay and compare data, to change the frame, the resolution or the channels, and to make
mosaics.

![Each pixel of the output is placed on the sky, then in the input](../../images/scheme_reproject.svg)

The output pixels are mapped to the input through the sky, with the FITS WCS standard, and without a flat-sky approximation. The
algorithms are those of [astropy reproject](https://reproject.readthedocs.io), CASA, Miriad and
[Montage](http://montage.ipac.caltech.edu), written in C++ for SlicerAstro. The formulas, the comparison with these programs and
the references are in [Methods](astroreproject/methods.md).

In the AstroWorkbench this is the step {icon}`module-reproject logic` **Reproject** of **Process**.

## How to use it

1. Choose the **input**. For a mosaic, add the other data with **+**.
2. Choose the **output grid**, on the sky and along the spectral axis. The summary shows the grid and its size.
3. Choose the **resampling** and, if needed, the **resolution**.
4. Click **Reproject**, or **Make the mosaic**. It runs in the background; the button shows the progress and can cancel it.

The result is a new dataset, `<input>_Reprojected` or `<input>_Mosaic`. The same inputs replace their previous result.

Examples: [Reprojection and mosaics](../workbench/reprojection.md).

## Common tasks

| Task | Settings |
|---|---|
| Overlay or compare two data sets (e.g. HI contours on an optical image) | Sky grid: *Grid of a reference*; Reference: the other data |
| Larger or smaller pixels | Sky grid: *Input grid, other pixel size*; factor 2: pixels twice as large (use *Area average* or *Exact overlap*) |
| North up, another projection or celestial frame | Sky grid: *Manual*, *From input, north up*, then edit |
| Wider channels, frequency to velocity, another spectral frame | Channels: *Input channels, other width* or *Manual* |
| Same resolution for several data sets | Resolution, Beam: *Common* |
| Mosaic of several pointings or fields | Add them to the inputs (**+**); Sky grid and Channels: *Covering all the inputs*; primary beam options in *Mosaic* |
| Different lines (e.g. CO on the channels of HI) | Channels: *Channels of the reference*; Match by: *Velocity* |

## Output grid

- **Sky grid**: the grid of a reference volume, of the input (optionally
  with larger or smaller pixels), a grid covering all the inputs (union) or
  their common area (intersection), or a manual grid (celestial frame,
  equinox, projection, centre, pixel size, rotation, number of pixels).
- **Celestial frames**: ICRS, FK5 and FK4 at any equinox, Galactic,
  Supergalactic, ecliptic (mean ecliptic and equinox, e.g. J2000); the
  inputs are converted (ERFA, the conventions of astropy). Helioecliptic
  coordinates are not converted.
- **Channels**: those of the input or of a reference volume, wider or
  narrower channels, channels covering the inputs or their common range, or
  manual channels: spectral axis (radio, optical or relativistic velocity,
  frequency, wavelength), spectral frame (topocentric, geocentric,
  barycentric, LSRK, LSRD, galactocentric, Local Group, CMB), rest
  frequency, first channel, width and number. The kinematic frames use the
  velocities of CASA (casacore): Local Group 308 km/s towards Galactic
  (l, b) = (105°, −7°), CMB 369.5 km/s towards (264.4°, 48.4°). Data from
  software following the approximate values of the FITS standard (Local
  Group 300 km/s towards (90°, 0°)) can differ by up to 88 km/s in the
  Local Group frame. Topocentric and geocentric conversions use the mean
  time of the observation (MJD-AVG/DATE-AVG), else its start
  (MJD-OBS/DATE-OBS).
  Channels covering the inputs or their common range start from the
  spectral axis, frame, rest frequency and channel width of the first
  input; change them below the choice.
- **Match channels by** frequency, or by velocity: each input with its own
  rest frequency (as CASA `imregrid`).
- An output grid larger than the memory of the computer is refused with a
  message (the summary shows the size before the run).

Images with distortions (SIP polynomials, e.g. HST exposures; the DSS
plate solution) are reprojected with their exact coordinates. A grid derived
from such an image (its grid, larger or smaller pixels) is a linear
approximation of its grid at the centre of the image, as the distortion
belongs to its own pixels.

## Resampling

| Sky | |
|---|---|
| Nearest neighbour | value of the closest pixel (masks, labels) |
| Bilinear | default, for output pixels similar to or smaller than the input pixels |
| Bicubic | cubic convolution (as CASA) |
| Lanczos-3 | sharpest interpolation |
| Area average | approximately flux conserving (mean of sub-pixel samples), for larger output pixels |
| Exact overlap | exact flux conservation (spherical overlap of the pixels, as Montage and astropy reproject) |

Channels: nearest, linear or cubic interpolation, or the flux-conserving
*Channel overlap* (averages the noise down); *Automatic* uses the overlap for
wider output channels. Jy/pixel data are scaled by the ratio of the pixel
areas. Output pixels covered by data for less than the *Minimum coverage* are
blank.

## Resolution

The inputs can be convolved to their **common beam** (the smallest beam all
their beams fit in, the algorithm of CASA) or to a **target beam**, before
the resampling. Jy/beam data keep the peak of point sources; Jy/pixel data
become Jy/beam. The noise changes too (in Jy/beam it grows with the beam):
the mosaic weights and the sensitivity output take it into account.

## Mosaic

With several inputs, overlapping data are combined: mean, or linear mosaic
(Sault, Staveley-Smith & Brouw 1996): optimal (primary beam squared) or
primary beam weights, optionally with 1/noise² weights (Miriad `linmos`).
The inputs can be primary beam corrected or not; the primary beams are
Gaussian or Airy models (dish diameter, FWHM factor, cutoff) centred on the
pointings, or primary beam data chosen per input. The default dish diameter
(25 m) and FWHM factor (1.13 λ/D, ALMA) are not those of one array: set both
for your data.

- **Pointing centre**: OBSRA and OBSDEC of the header, equatorial (in the
  RADESYS and EQUINOX of the header), also for data in Galactic or ecliptic
  coordinates. Without them the beam is centred on the reference position
  (CRVAL), with a warning: CRVAL is the pointing of images made by the
  imaging tasks, not of cutouts or regridded data.
- **Frequency**: the beam models are computed at the frequency of each
  channel; for images without a spectral axis, at the observed frequency of
  the image (a removed single-channel axis), else at its rest frequency.
- **Noise**: the noise of each input (automatic: the noise estimated when
  the data were loaded) is set in the *Mosaic* section. The 1/noise² weights
  and the sensitivity output use it after the steps that change it: the
  convolution to the target beam and the channel resampling (e.g. ÷√2 for
  channels twice as wide). The formulas are in [Methods](astroreproject/methods.md#noise-of-the-inputs).

Optional outputs: the weight (the denominator of the mosaic), the
sensitivity (the expected noise of the mosaic at each pixel) and the
Sault-weighted data (uniform noise at the edges of the mosaic).

## Contours of other data

The contours of data on another grid (AstroVolume, *Contours*) use this
module: the data are reprojected on the grid of the shown data (bilinear),
then the levels are computed. Both steps run in the background, with the
progress and *Cancel* in the *Draw contours* button.

If you use the exact overlap, please cite astropy reproject and Montage too (see [Citing](../../about/citing.md)).

```{toctree}
:hidden:

astroreproject/methods
astroreproject/implementation
```
