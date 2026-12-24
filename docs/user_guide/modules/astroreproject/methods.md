# Methods of AstroReproject

The computations of [AstroReproject](../astroreproject.md) follow the FITS WCS standard and the algorithms of CASA,
Miriad, Montage and astropy reproject. The tests of the module check them
against analytic results and astropy (celestial and spectral frames); a
developer comparison on the Antennae sample data
(`vtkAstroReproject/Testing/validation`) agrees with astropy reproject,
casacore `ImageRegrid` (CASA `imregrid`) and Montage to about $10^{-8}$ of
the peak. The source code (`vtkAstroReproject/vtkAstroReprojector.h`)
documents every formula.

## Coordinates

Pixel and world coordinates follow the FITS WCS papers
[1–3] (WCSLIB): pixel centres are at integer pixel numbers, and every output
pixel is mapped to the input through the sky, without flat-sky
approximation. The celestial frames are converted with ERFA (as astropy);
the topocentric and geocentric spectral frames use the mean time of the
observation (MJD-AVG), else its start (MJD-OBS) [3].

## Interpolation on the sky

With $t$ the fractional pixel offset, the bicubic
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

## Spectral axes

The definitions follow [3]. With $f_0$ the rest frequency:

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

## Mosaics

The formulas follow [9–11]. For pointings $p$ with primary beam $A_p$, noise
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

## Noise of the inputs

$\sigma_p$ in the mosaics is the noise of input $p$ after
the steps that change it, $\sigma_p = \sigma_\mathrm{in}\,f_\mathrm{conv}\,f_\mathrm{spec}$.
A convolution to the target beam $T$ with the Gaussian kernel of covariance
$S$ (unit integral) and the flux scale $s$ (see [Resolution](#resolution)) multiplies the noise by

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
per beam, whose noise is correlated over the output pixels).

## Primary beams

The primary beam models, with $\rho$ the
distance from the pointing centre and $D$ the dish diameter, are a Gaussian
of FWHM $k\,\lambda/D$ ($k = 1.13$ by default [12]) and the Airy pattern of a
uniformly illuminated aperture [13]:

$$
A_\mathrm{Gauss} = \exp\left(-4\ln 2\,\frac{\rho^2}{\mathrm{FWHM}^2}\right),\qquad
A_\mathrm{Airy} = \left(\frac{2 J_1(x)}{x}\right)^2,\quad x = \frac{\pi D \sin\rho}{\lambda}.
$$

## Resolution

A Gaussian beam of FWHM $\theta_\mathrm{maj}$,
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

## References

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
