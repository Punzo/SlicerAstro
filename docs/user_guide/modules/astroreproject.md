# AstroReproject

Reprojection, resampling and mosaicking: the input data are put on a new
grid of sky pixels and channels. The module panel has a *Quick guide*; each
option has a tooltip and the text under each choice explains the selected
option. The summary below *Spectral axis* shows the grid that will be
created.

The algorithms are those of [astropy reproject](https://reproject.readthedocs.io)
(Robitaille, Deil & Ginsburg 2020), CASA/casacore, Miriad and
[Montage](http://montage.ipac.caltech.edu) (Berriman & Good 2017), written in
C++ for SlicerAstro (see [Why a new implementation](#why-a-new-implementation)).
The exact overlap uses the spherical-polygon overlap code of astropy
reproject, derived from Montage (both BSD-3, see
[Licence](../../about/license.md)).

**Inputs**: the data to reproject (the active data, followed while the
panel is open); **+** adds more data for a mosaic, each with a remove
button. **Reproject** (or *Make the mosaic*) runs in the background: the
views and the other panels stay usable, the button shows the progress and
*Cancel*. The result is new data (`<input>_Reprojected`, or `_Mosaic`), with
a card to show it in place of the input or delete it; reprojecting the same
inputs again replaces it, other inputs give new data. In the AstroWorkbench
the panel is the *Reproject* step of *Process*.

The tutorial [Reprojection and mosaics](../../tutorials/reproject.md) goes
through a change of frame and channels, and a mosaic.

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
  channels twice as wide). The formulas are below.

Optional outputs: the weight (the denominator of the mosaic), the
sensitivity (the expected noise of the mosaic at each pixel) and the
Sault-weighted data (uniform noise at the edges of the mosaic).

## Contours of other data

The contours of data on another grid (AstroVolume, *Contours*) use this
module: the data are reprojected on the grid of the shown data (bilinear),
then the levels are computed. Both steps run in the background, with the
progress and *Cancel* in the *Draw contours* button.

## Why a new implementation

The reprojection is not a new algorithm, but its code is written for
SlicerAstro, because none of the existing codes could be used as a library:

- **astropy reproject** is a Python package. SlicerAstro needed the
  reprojection in C++: it runs in the C++ logic of the module, in the
  background with the progress and *Cancel*, in parallel on the data in
  memory, and the C++ modules use it too (the contours of other data in
  AstroVolume).
- **CASA** and its C++ libraries (casacore) have the spectral regridding
  (`imregrid`) and the linear mosaics (`linearmosaic`) of radio data, but
  they are too big to add as a dependency: a large set of libraries with
  their own build and data tables (the measures data), for the 3D Slicer
  extension and SlicerAstroApp on Linux, macOS and Windows.
- **Montage** was not used for the mosaics: it is a toolkit of command-line
  programs working on FITS files on disk, designed for optical and infrared
  image mosaics (background matching and co-addition). The mosaics of
  SlicerAstro are linear mosaics of radio data (primary beam and noise
  weights, Sault weighting [9], as CASA `linearmosaic` and Miriad `linmos`),
  with the spectral regridding and the frame conversions, on the data loaded
  in the scene.

The results are compared with astropy reproject, casacore and Montage (see
below). If you use the exact overlap, please cite astropy reproject and
Montage too (see [Citing](../../about/citing.md)).

## Algorithms and references

The computations follow the FITS WCS standard and the algorithms of CASA,
Miriad, Montage and astropy reproject. The tests of the module check them
against analytic results and astropy (celestial and spectral frames); a
developer comparison on the Antennae sample data
(`vtkAstroReproject/Testing/validation`) agrees with astropy reproject,
casacore `ImageRegrid` (CASA `imregrid`) and Montage to about $10^{-8}$ of
the peak. The source code (`vtkAstroReproject/vtkAstroReprojector.h`)
documents every formula.

**Coordinates.** Pixel and world coordinates follow the FITS WCS papers
[1–3] (WCSLIB): pixel centres are at integer pixel numbers, and every output
pixel is mapped to the input through the sky, without flat-sky
approximation. The celestial frames are converted with ERFA (as astropy);
the topocentric and geocentric spectral frames use the mean time of the
observation (MJD-AVG), else its start (MJD-OBS) [3].

**Sky interpolation.** With $t$ the fractional pixel offset, the bicubic
interpolation is the cubic convolution of Keys [4] with $a = -1/2$, weights
of the pixels at offsets $-1, 0, 1, 2$:

$$
\tfrac12(-t^3 + 2t^2 - t),\quad \tfrac12(3t^3 - 5t^2 + 2),\quad
\tfrac12(-3t^3 + 4t^2 + t),\quad \tfrac12(t^3 - t^2).
$$

Lanczos-3 uses $w(x) = \mathrm{sinc}(x)\,\mathrm{sinc}(x/3)$ for $|x| < 3$
[5], normalized by the sum of the weights. *Area average* is the mean over
$S \times S$ points of each output pixel; *Exact overlap* weights the input
pixels by the area of their spherical overlap with the output pixel [6, 7].
Jy/pixel data are multiplied by the ratio of the pixel solid angles, so the
total flux is kept. The output is in the unit of the first input: inputs in a
unit of the same kind with another prefix or writing (mJy/beam with Jy/beam,
Jy beam-1) are converted, and inputs of another kind (K with Jy/beam) are
refused.

**Spectral axes** [3]. With $f_0$ the rest frequency:

$$
V_\mathrm{rad} = c\,\frac{f_0 - f}{f_0},\qquad
V_\mathrm{opt} = c\left(\frac{f_0}{f} - 1\right),\qquad
V = c\,\frac{f_0^2 - f^2}{f_0^2 + f^2},\qquad
\lambda = \frac{c}{f}.
$$

A spectral frame moving with velocity $v$ towards the source sees the
frequency $f' = f\,\sqrt{(1 + v/c)/(1 - v/c)}$. *Channel overlap* averages
the input channels with weights equal to their overlap with the output
channel [8]: the flux is kept and the noise of $n$ averaged channels drops
by $\sqrt{n}$.

**Mosaics** [9–11]. For pointings $p$ with primary beam $A_p$, noise
$\sigma_p$, weight $w_p = 1/\sigma_p^2$ (noise weighting, else 1) and primary
beam corrected data $I_p$:

$$
I_\mathrm{optimal} = \frac{\sum_p w_p A_p^2 I_p}{\sum_p w_p A_p^2},\qquad
I_\mathrm{PB} = \frac{\sum_p w_p A_p I_p}{\sum_p w_p A_p},\qquad
I_\mathrm{mean} = \frac{\sum_p w_p I_p}{\sum_p w_p}.
$$

The weight output is the denominator, $W$. For the optimal mosaic with noise
weights the sensitivity output is

$$
\sigma(I) = \left(\sum_p \frac{A_p^2}{\sigma_p^2}\right)^{-1/2}.
$$

The Sault-weighted output [9, 11] is
$I_S = I\,\min\left(1, \sqrt{W/W_t}\right)$, with $W_t$ the chosen fraction
of the maximum of $W$ in each channel: it is flux correct where $W \ge W_t$
and, for the optimal mosaic with noise weights, has a uniform noise
$1/\sqrt{W_t}$ elsewhere. Miriad `linmos` takes an absolute threshold
instead ($W_t = 1/\sigma_\mathrm{max}^2$): the two differ where the peak
weight changes from channel to channel.

**Noise of the inputs.** $\sigma_p$ above is the noise of input $p$ after
the steps that change it, $\sigma_p = \sigma_\mathrm{in}\,f_\mathrm{conv}\,f_\mathrm{spec}$.
A convolution to the target beam $T$ with the Gaussian kernel of covariance
$S$ (unit integral) and the flux scale $s$ (below) multiplies the noise by

$$
f_\mathrm{conv} = s\left(\frac{\det B}{\det(B + 2S)}\right)^{1/4}
\;\overset{\text{Jy/beam}}{=}\;
\frac{\Omega_T}{\Omega_B}\left(\frac{\det B}{\det(2T - B)}\right)^{1/4}
$$

for data with a beam $B$ (covariance matrices; the noise of radio images is
correlated as the beam [16]): smoothing a beam to twice its FWHM raises the
noise in Jy/beam by 1.51. For data without a beam (independent pixels,
e.g. Jy/pixel), $f_\mathrm{conv} = s\,(\sum_i k_i^2)^{1/2}$ over the samples
$k_i$ of the kernel. An output channel made of the input channels $j$ with
weights $w_j$ (interpolation or channel overlap) has

$$
f_\mathrm{spec} = \frac{\left(\sum_j w_j^2\right)^{1/2}}{\sum_j w_j},
$$

i.e. $1/\sqrt{n}$ for the mean of $n$ channels. This assumes independent
channels: Hanning-smoothed channels are correlated and their mean is
noisier. The spatial resampling keeps the noise (data with several pixels
per beam, whose noise is correlated over the output pixels). The primary beam models, with $\rho$ the
distance from the pointing centre and $D$ the dish diameter, are a Gaussian
of FWHM $k\,\lambda/D$ ($k = 1.13$ by default [12]) and the Airy pattern of a
uniformly illuminated aperture [13]:

$$
A_\mathrm{Gauss} = \exp\left(-4\ln 2\,\frac{\rho^2}{\mathrm{FWHM}^2}\right),\qquad
A_\mathrm{Airy} = \left(\frac{2 J_1(x)}{x}\right)^2,\quad x = \frac{\pi D \sin\rho}{\lambda}.
$$

**Resolution.** A Gaussian beam of FWHM $\theta_\mathrm{maj}$,
$\theta_\mathrm{min}$ has the solid angle
$\Omega = \pi\,\theta_\mathrm{maj}\,\theta_\mathrm{min}/(4 \ln 2)$. The
convolution kernel is the deconvolution of the target beam by the beam of
the data [14], and Jy/beam data are scaled by
$s = \Omega_\mathrm{target}/\Omega_\mathrm{data}$ (point sources keep their
peak); $s = 1$ for brightness temperature (extended emission keeps its
brightness), and Jy/pixel data are convolved with the target beam of unit
peak (the result is in Jy/beam). The common beam is the
algorithm of CASA [10]. Blank pixels and edges are handled with normalized
convolution [15]: an output pixel is blank where less than half of the
kernel is on data.

### References

1. Greisen, E. W. & Calabretta, M. R. 2002, *Representations of world
   coordinates in FITS*, A&A 395, 1061,
   [doi:10.1051/0004-6361:20021326](https://doi.org/10.1051/0004-6361:20021326)
2. Calabretta, M. R. & Greisen, E. W. 2002, *Representations of celestial
   coordinates in FITS*, A&A 395, 1077,
   [doi:10.1051/0004-6361:20021327](https://doi.org/10.1051/0004-6361:20021327)
3. Greisen, E. W., Calabretta, M. R., Valdes, F. G. & Allen, S. L. 2006,
   *Representations of spectral coordinates in FITS*, A&A 446, 747,
   [doi:10.1051/0004-6361:20053818](https://doi.org/10.1051/0004-6361:20053818)
4. Keys, R. 1981, *Cubic convolution interpolation for digital image
   processing*, IEEE Trans. ASSP 29, 1153,
   [doi:10.1109/TASSP.1981.1163711](https://doi.org/10.1109/TASSP.1981.1163711)
5. Duchon, C. E. 1979, *Lanczos filtering in one and two dimensions*, J.
   Appl. Meteor. 18, 1016,
   [doi:10.1175/1520-0450(1979)018<1016:LFIOAT>2.0.CO;2](https://doi.org/10.1175/1520-0450(1979)018%3C1016:LFIOAT%3E2.0.CO;2)
6. Montage image mosaic engine, <http://montage.ipac.caltech.edu>;
   Berriman, G. B. & Good, J. C. 2017, *The Application of the Montage Image
   Mosaic Engine to the Visualization of Astronomical Images*, PASP 129,
   058006, [doi:10.1088/1538-3873/aa5456](https://doi.org/10.1088/1538-3873/aa5456)
7. astropy reproject, <https://reproject.readthedocs.io>; Robitaille, T.,
   Deil, C. & Ginsburg, A. 2020, *reproject: Python-based astronomical image
   reprojection*, Astrophysics Source Code Library,
   [ascl:2011.023](https://ascl.net/2011.023)
8. Carnall, A. C. 2017, *SpectRes: a fast spectral resampling tool in
   Python*, [arXiv:1705.05165](https://arxiv.org/abs/1705.05165)
9. Sault, R. J., Staveley-Smith, L. & Brouw, W. N. 1996, *An approach to
   interferometric mosaicing*, A&AS 120, 375,
   [doi:10.1051/aas:1996287](https://doi.org/10.1051/aas:1996287)
10. CASA `linearmosaic` and `imsmooth`, <https://casadocs.readthedocs.io>
11. Miriad `linmos`,
    <https://www.atnf.csiro.au/computing/software/miriad/doc/linmos.html>
12. ALMA Technical Handbook (primary beam of the 12 m antennas),
    <https://almascience.org/documents-and-tools>
13. Born, M. & Wolf, E., *Principles of Optics*, sect. 8.5.2 (Fraunhofer
    diffraction at a circular aperture)
14. Wild, J. P. 1970, Aust. J. Phys. 23, 113,
    [1970AuJPh..23..113W](https://ui.adsabs.harvard.edu/abs/1970AuJPh..23..113W)
15. Knutsson, H. & Westin, C.-F. 1993, *Normalized and differential
    convolution*, CVPR, [doi:10.1109/CVPR.1993.341081](https://doi.org/10.1109/CVPR.1993.341081)
16. Condon, J. J. 1997, *Errors in elliptical Gaussian fits*, PASP 109, 166,
    [doi:10.1086/133871](https://doi.org/10.1086/133871)

The kinematic frames (LSRK, LSRD, galactocentric, Local Group, CMB) use the
velocities of casacore; their sources are in
`vtkAstroCoordinates/vtkAstroFrames.cxx`.
