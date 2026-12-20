/*==============================================================================

  Copyright (c) Kapteyn Astronomical Institute
  University of Groningen, Groningen, Netherlands. All Rights Reserved.

  See COPYRIGHT.txt
  or http://www.slicer.org/copyright/copyright.txt for details.

  Unless required by applicable law or agreed to in writing, software
  distributed under the License is distributed on an "AS IS" BASIS,
  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
  See the License for the specific language governing permissions and
  limitations under the License.

  This file was originally developed by Davide Punzo, punzodavide@hotmail.it.

==============================================================================*/

#ifndef __vtkAstroReprojector_h
#define __vtkAstroReprojector_h

#include "vtkAstroReprojectExport.h"

// VTK includes
#include <vtkSmartPointer.h>

// STD includes
#include <atomic>
#include <functional>
#include <limits>
#include <string>
#include <vector>

class vtkImageData;
struct wcsprm;

/// \brief Reprojection, regridding and mosaicking of astronomical data cubes
/// and images (C++ only, no MRML).
///
/// The inputs (2D images or 3D cubes with a celestial WCS and optionally a
/// spectral axis) are resampled on an output grid (a WCS and dimensions) and
/// combined. For every output channel:
/// 1. spectral regridding of each input: the output channel is converted to
///    frequency (or velocity, as CASA imregrid specAsVelocity, to align
///    different lines with their rest frequencies), to the spectral frame
///    (SPECSYS) of the input (vtkAstroFrames, as casacore MFrequency, in the
///    direction of the centre of the output) and to the input channels;
///    the input channels are combined with nearest, linear, cubic
///    (Catmull-Rom) weights, or with the overlap of the channels
///    (flux-conserving averaging, for wider output channels: CASA only
///    interpolates and warns);
/// 2. spatial resampling on the output pixels: output pixel -> world ->
///    celestial frame of the input (vtkAstroFrames) -> input pixel; nearest,
///    bilinear, bicubic (Catmull-Rom = casacore Interpolate2D cubic) and
///    Lanczos-3 interpolation, the mean over the area of the output pixel
///    (supersampling), or the exact spherical overlap of the pixels
///    (Montage / astropy reproject algorithm). Jy/pixel data are scaled by
///    the ratio of the pixel areas (exact, from the WCS, at every pixel);
/// 3. combination of the inputs (linear mosaic, Sault, Staveley-Smith &
///    Brouw 1996, as CASA linearmosaic / Miriad linmos):
///    optimal: sum(w A (I A)) / sum(w A^2), pbweight: sum(w (I A)) / sum(w A),
///    mean: sum(w I) / sum(w), with A the primary beam (Gaussian or Airy model
///    of the dish, or a primary beam volume), I the primary beam corrected
///    input and w = 1 or 1 / noise^2.
/// Optionally, every input is first convolved to a target resolution
/// (common beam of the inputs, CASA imsmooth targetres/commonbeam).
/// Blank voxels (NaN) are missing data. The computations run with
/// vtkSMPTools; memory: the output, the spatial maps of the inputs (one plane
/// each) and a few planes.
///
/// \section reproject_why Why a new implementation
///
/// The algorithms are not new: they are those of astropy reproject, CASA
/// (casacore), Miriad and Montage (see below). The code is written for
/// SlicerAstro because none of them could be used as a library here:
/// - astropy reproject (https://reproject.readthedocs.io) is a Python
///   package. SlicerAstro needed the reprojection in C++: it runs in the C++
///   logic of AstroReproject, in a background thread with progress and
///   cancel, with vtkSMPTools on the data in memory, and the C++ modules use
///   it too (the contours of other data in AstroVolume).
/// - CASA (https://casa.nrao.edu) and its C++ libraries, casacore
///   (https://casacore.github.io), have the spectral regridding (imregrid)
///   and the linear mosaics (linearmosaic) of radio data, but they are too
///   big to add as a dependency: a large set of libraries with their own
///   build and data tables (the measures data), for the 3D Slicer extension
///   and SlicerAstroApp on Linux, macOS and Windows.
/// - Montage (http://montage.ipac.caltech.edu) was not used for the mosaics:
///   it is a toolkit of command-line programs working on FITS files on disk,
///   designed for optical and infrared image mosaics (background matching
///   and co-addition). The mosaics of SlicerAstro are linear mosaics of
///   radio data (primary beam and noise weights, Sault weighting, Sault et
///   al. 1996, as CASA linearmosaic and Miriad linmos), with the spectral
///   regridding and the frame conversions, on the data loaded in the scene.
///
/// Credits. The exact spherical overlap of the pixels
/// (ThirdParty/overlap/overlapArea.cxx) is the code of astropy reproject
/// (T. Robitaille, C. Deil, A. Ginsburg et al., ascl:2011.023, BSD-3),
/// derived from Montage (J. Good, Caltech/IPAC; Berriman & Good 2017, PASP
/// 129, 058006, BSD-3); their licences are in ThirdParty/overlap. The
/// spectral regridding, the frame velocities and the linear mosaics follow
/// CASA/casacore and Miriad; the comparison with astropy reproject, casacore
/// ImageRegrid and Montage is in Testing/validation.
///
/// \section reproject_math Computations and references
///
/// Coordinates. Pixel <-> world with WCSLIB (Calabretta & Greisen 2002,
/// "Representations of celestial coordinates in FITS", A&A 395, 1077,
/// https://doi.org/10.1051/0004-6361:20021327; Greisen et al. 2006, paper
/// III below; https://www.atnf.csiro.au/people/mcalabre/WCS/; the framework:
/// Greisen & Calabretta 2002, "Representations of world coordinates in
/// FITS", A&A 395, 1061, https://doi.org/10.1051/0004-6361:20021326, paper
/// I). Celestial frames (ICRS, FK5, FK4, FK4-NO-E, Galactic, supergalactic,
/// mean ecliptic of a Julian equinox, IAU 2006 as ERFA eraEcm06; the RADESYS
/// and EQUINOX defaults of paper II, sect. 3.1) with vtkAstroFrames (ERFA,
/// https://github.com/liberfa/erfa); the FK4 (Besselian) ecliptic and
/// helioecliptic axes (HLON, HLAT) are not converted (only to the same axes).
/// The time of the observation (frame conversions): MJD-AVG, else MJD-OBS
/// (paper III, sect. 7). An output pixel
/// is mapped to an input pixel through the sky: no small-angle or
/// flat-sky approximation.
///
/// Spatial interpolation (voxel centres at integer pixels, t = fractional
/// offset):
/// - bilinear: exact for f = a + b x + c y + d x y;
/// - bicubic: separable cubic convolution of Keys (1981), "Cubic convolution
///   interpolation for digital image processing", IEEE Trans. ASSP 29, 1153,
///   https://doi.org/10.1109/TASSP.1981.1163711, with a = -1/2
///   (Catmull-Rom): weights of the offsets -1, 0, 1, 2
///     (-t^3 + 2t^2 - t)/2, (3t^3 - 5t^2 + 2)/2, (-3t^3 + 4t^2 + t)/2, (t^3 - t^2)/2;
///   third order: exact for quadratics, error f''' t (1-t)(1-2t)/6 on cubics
///   (as casacore Interpolate2D cubic);
/// - Lanczos-3: w(x) = sinc(x) sinc(x/3), |x| < 3 (Duchon 1979, J. Appl.
///   Meteor. 18, 1016, https://doi.org/10.1175/1520-0450(1979)018%3C1016:LFIOAT%3E2.0.CO;2),
///   normalized by the sum of the weights (flat images stay flat);
/// - area average: mean over S x S points of the output pixel (S = 2 per
///   input pixel by default), the coverage is the fraction of the points on
///   data;
/// - exact overlap: area of the spherical polygons (pixel corners joined by
///   great circles) intersecting each output pixel, the algorithm of
///   Montage (Berriman et al., http://montage.ipac.caltech.edu) used by
///   astropy reproject (https://reproject.readthedocs.io): flux conserving
///   on the sphere.
/// Surface brightness (Jy/beam, K) is resampled as is; Jy/pixel is
/// multiplied by the local ratio of the pixel solid angles (the Jacobian of
/// the pixel map, or the exact areas): the total flux is kept.
/// Units (BUNIT, read by vtkAstroUnits: mJy/beam, Jy beam-1, mK...): the
/// output is in the unit of the first input; the other inputs in a unit of
/// the same kind are converted (mJy/beam in Jy/beam: times 0.001, the noise
/// too), in a unit of another kind (K and Jy/beam) they are refused.
///
/// Spectral axes (Greisen et al. 2006, "Representations of spectral
/// coordinates in FITS", A&A 446, 747, https://doi.org/10.1051/0004-6361:20053818,
/// Table 3; WCSLIB spx): with f0 the rest frequency,
///   radio velocity      VRAD = c (f0 - f) / f0,
///   optical velocity    VOPT = c (f0 / f - 1) = c (lambda - lambda0) / lambda0,
///   relativistic        VELO = c (f0^2 - f^2) / (f0^2 + f^2),
///   wavelength          WAVE = c / f.
/// Channels uniform in one quantity and labelled with another use the
/// non-linear algorithm codes of paper III (e.g. VOPT-V2W: optical velocity
/// sampled uniformly in VELO).
/// Spectral frames: the frequency of the observer of frame F is
/// f_F = f_bary * prod D(v_i), with D(v) = sqrt((1 + v/c) / (1 - v/c)) the
/// relativistic Doppler factor of an observer moving towards the source at
/// v_i = -V_i . s (V_i: velocity of the Sun in the frame, s: direction of the
/// source); see vtkAstroFrames for the velocities and their sources.
/// Channel weights: nearest, linear, Catmull-Rom (as above), or the overlap
/// of the channels: w_k = |[l, h] intersect [k - 1/2, k + 1/2]| / covered
/// (flux-conserving resampling, as Carnall 2017, SpectRes,
/// https://arxiv.org/abs/1705.05165): the mean of the covered input channels,
/// the noise of n averaged channels drops by sqrt(n).
///
/// Linear mosaics (Sault, Staveley-Smith & Brouw 1996, "An approach to
/// interferometric mosaicing", A&AS 120, 375, https://doi.org/10.1051/aas:1996287;
/// CASA linearmosaic, https://casadocs.readthedocs.io/en/stable/api/tt/casatools.linearmosaic.html;
/// Miriad linmos, https://www.atnf.csiro.au/computing/software/miriad/doc/linmos.html):
/// for pointings p with primary beam A_p, noise sigma_p, weight
/// w_p = 1 / sigma_p^2 (noise weighting) or 1, and I_p the primary beam
/// corrected image (I_p = I_obs / A_p),
///   optimal (minimum variance):  I = sum(w_p A_p^2 I_p) / sum(w_p A_p^2),
///   primary beam weighted:       I = sum(w_p A_p I_p) / sum(w_p A_p),
///   mean:                        I = sum(w_p I_p) / sum(w_p).
/// The inputs may be corrected (I_p), not corrected (A_p I_p, flat noise) or
/// multiplied by the beam (A_p^2 I_p): the powers of A_p are adapted so that
/// the same estimator is computed. The weight image is the denominator.
/// Noise: the variance of the corrected input is sigma_p^2 / A_p^2, so
///   sigma(I) = sqrt(sum(c_p^2 sigma_p^2 / A_p^2)) / sum(w_p A_p^beta)
/// with c_p the coefficient of I_p; for the optimal mosaic with noise
/// weights sigma(I) = 1 / sqrt(sum(A_p^2 / sigma_p^2)) (the sensitivity
/// image, Miriad linmos options=sensitivity). sigma_p is the noise of the
/// input after the steps that change it:
///   sigma_p = sigma_in f_conv f_spec,
/// - convolution to the target beam T with the kernel S (unit integral,
///   flux scale s): f_conv = s (det B / det(B + 2 S))^(1/4) for data with a
///   beam B (noise correlated as the beam; Condon 1997, PASP 109, 166,
///   https://doi.org/10.1086/133871), i.e. for Jy/beam
///   (Omega_T / Omega_B) (det B / det(2 T - B))^(1/4); s sqrt(sum k_i^2)
///   for data without a beam (independent pixels);
/// - spectral resampling with the channel weights w_j:
///   f_spec = sqrt(sum w_j^2) / sum w_j (independent channels: 1 / sqrt(n)
///   for the mean of n channels).
/// The spatial resampling keeps the noise (noise correlated over several
/// output pixels, e.g. radio data with a few pixels per beam).
/// Sault image (Sault et al. 1996, eq. 2; Miriad linmos options=taper):
///   I_S = I min(1, sqrt(W / W_t)),  W = sum(w_p A_p^2),
/// flux correct where W >= W_t and of uniform noise 1 / sqrt(W_t) outside
/// (for the optimal mosaic with noise weights). Miriad takes
/// W_t = 1 / max(sigma_p)^2, here W_t = SaultFraction * max(W). (CASA
/// linearmosaic saultweightimage scales the image by W or W^2 below the
/// threshold, which is not continuous at the threshold.)
/// Primary beams, rho = angular distance from the pointing centre (OBSRA,
/// OBSDEC, equatorial, converted to the frame of the data; else the
/// reference of the WCS, with a warning), lambda = c / f at the frequency of
/// each output channel (in the spectral frame of the output: it differs from
/// the observed frequency by v/c, at most about 1.3e-3 for the CMB frame,
/// i.e. 0.1% of the beam width):
///   Gaussian: A = exp(-4 ln 2 rho^2 / FWHM^2), FWHM = k lambda / D
///     (k = 1.13 by default, the tapered illumination of the ALMA 12 m
///     antennas, ALMA Technical Handbook, https://almascience.org/documents-and-tools);
///   Airy (uniformly illuminated circular aperture):
///     A = (2 J1(x) / x)^2, x = pi D sin(rho) / lambda, FWHM = 1.029 lambda / D,
///     first null 1.220 lambda / D (Born & Wolf, Principles of Optics, 8.5.2);
///   or a primary beam volume on the grid of the data.
/// Pixels where A < PrimaryBeamCutoff are not used. The frequency of an image
/// without spectral axis: Input::Frequency, else the rest frequency.
///
/// Resolution (vtkAstroBeams): Gaussian beams of FWHM (major, minor) and
/// position angle; area Omega = pi major minor / (4 ln 2). The kernel to
/// reach a target beam is the deconvolution (Wild 1970, Aust. J. Phys. 23,
/// 113, https://ui.adsabs.harvard.edu/abs/1970AuJPh..23..113W) of the target by the beam of the data; Jy/beam data are scaled by
/// Omega_target / Omega_data (point sources keep their peak). Blanks and
/// edges: normalized convolution (Knutsson & Westin 1993, CVPR,
/// https://doi.org/10.1109/CVPR.1993.341081), blank where less than half of
/// the kernel is on data. Kernels narrower than a pixel: the analytic
/// Fourier transform of the Gaussian.
class VTK_ASTRO_REPROJECT_EXPORT vtkAstroReprojector
{
public:
  enum SpatialMethod
    {
    Nearest = 0,
    Bilinear,
    Bicubic,
    Lanczos3,
    AreaAverage,   ///< mean over the output pixel (supersampled)
    ExactOverlap   ///< spherical overlap of the pixels (Montage)
    };

  enum SpectralMethod
    {
    SpectralNearest = 0,
    SpectralLinear,
    SpectralCubic,
    SpectralOverlap, ///< overlap of the channels (flux-conserving average)
    SpectralAuto     ///< overlap for wider output channels, linear otherwise
    };

  enum SpectralMatching
    {
    MatchFrequency = 0,
    MatchVelocity    ///< same velocity (each input with its rest frequency)
    };

  enum Combination
    {
    CombineMean = 0,       ///< sum(w I) / sum(w), the primary beam ignored
    CombineOptimal,        ///< sum(w A (I A)) / sum(w A^2)
    CombinePrimaryBeam     ///< sum(w (I A)) / sum(w A)
    };

  enum InputCorrection
    {
    FluxCorrect = 0,       ///< inputs corrected for the primary beam (I)
    PrimaryBeamWeighted,   ///< inputs not corrected (flat noise, I A)
    PrimaryBeamSquaredWeighted ///< I A^2
    };

  enum PrimaryBeamModel
    {
    NoPrimaryBeam = 0,
    GaussianPrimaryBeam,   ///< FWHM = factor * lambda / D
    AiryPrimaryBeam,       ///< (2 J1(x) / x)^2, x = pi D theta / lambda
    VolumePrimaryBeam      ///< Input::PrimaryBeam (same grid as the data)
    };

  struct Input
    {
    vtkImageData* Data = nullptr;  ///< float or double, one component
    const wcsprm* WCS = nullptr;   ///< celestial axes 1-2, spectral axis 3 (optional)
    std::string Name;
    std::string BUnit;
    double Beam[3] = {0., 0., 0.}; ///< FWHM major, minor (deg), position angle (deg)
    double Noise = 0.;             ///< rms (data units), <= 0: unknown
    vtkImageData* PrimaryBeam = nullptr;
    /// pointing centre (degrees; OBSRA, OBSDEC: equatorial, in the frame of
    /// the RADESYS and EQUINOX of the WCS, also for Galactic or ecliptic
    /// data); NaN: the reference value of the WCS (CRVAL)
    double Pointing[2] = {std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN()};
    /// frame of Pointing (vtkAstroFrames, e.g. from the RADESYS and EQUINOX
    /// of the header) and its equinox; CelestialUnknown (-1): the RADESYS
    /// and EQUINOX of the WCS (cleared by WCSLIB for non-equatorial axes:
    /// ICRS)
    int PointingFrame = -1;
    double PointingEquinox = 0.;
    double DishDiameter = 25.;     ///< metres (with Options::PrimaryBeamFactor)
    /// observed frequency (Hz) of images without a spectral axis (e.g. the
    /// removed single-channel axis of continuum images); 0: unknown
    double Frequency = 0.;
    };

  struct Options
    {
    int Spatial = Bilinear;
    int Spectral = SpectralAuto;
    int Matching = MatchFrequency;
    int Combine = CombineOptimal;
    int Correction = FluxCorrect;
    int PrimaryBeam = NoPrimaryBeam;
    bool NoiseWeighting = false;     ///< w = 1 / noise^2 (Miriad linmos), else 1
    double PrimaryBeamFactor = 1.13; ///< Gaussian FWHM in lambda / D
    double PrimaryBeamCutoff = 0.2;  ///< primary beam level below which inputs are ignored
    double MinimumCoverage = 0.5;    ///< fraction of an output pixel covered by data
    int Supersampling = 0;           ///< AreaAverage: subpixels per axis (0: automatic)
    bool TargetBeamEnabled = false;  ///< convolve the inputs to TargetBeam
    double TargetBeam[3] = {0., 0., 0.};
    double SaultFraction = 0.;       ///< > 0: Sault image (flux correct above this fraction of the peak weight)
    bool ComputeWeight = false;
    bool ComputeSensitivity = false;
    };

  struct Outputs
    {
    vtkSmartPointer<vtkImageData> Data;
    vtkSmartPointer<vtkImageData> Weight;      ///< sum(w A^2), sum(w A) or sum(w)
    vtkSmartPointer<vtkImageData> Sensitivity; ///< noise of the result (noise weighting)
    vtkSmartPointer<vtkImageData> Sault;       ///< Sault-weighted result
    double Beam[3] = {0., 0., 0.};
    std::string BUnit;
    std::vector<std::string> Warnings;
    std::string Error;
    };

  typedef std::function<void(double)> ProgressFunction; ///< fraction 0-1

  /// Resample the inputs on the output grid (WCS with 2 or 3 axes, the
  /// dimensions of the output data) and combine them. cancel: set to true
  /// (by another thread) to stop. Returns false on error (Outputs::Error).
  static bool Run(const std::vector<Input>& inputs, const wcsprm* outputWCS, const int outputDimensions[3],
                  const Options& options, Outputs& outputs,
                  const ProgressFunction& progress = ProgressFunction(),
                  const std::atomic<bool>* cancel = nullptr);

  /// Celestial grid: frame ("ICRS", "FK5", "FK4", "GALACTIC",
  /// "SUPERGALACTIC", "ECLIPTIC"), equinox (FK5/FK4/ECLIPTIC), projection code ("TAN", "SIN",
  /// "ARC", "ZEA", "CAR", "AIT", "SFL", ...), centre (degrees, at the centre
  /// of the image), pixel sizes (degrees, positive: the longitude increases
  /// to the left), rotation (degrees, as the FITS CROTA2: the +y axis is at
  /// -Rotation from north through east) and size (pixels).
  struct CelestialGrid
    {
    std::string Frame = "ICRS";
    double Equinox = 0.;
    std::string Projection = "SIN";
    double Center[2] = {0., 0.};
    double PixelSize[2] = {1. / 3600., 1. / 3600.};
    double Rotation = 0.;
    int Size[2] = {100, 100};
    };

  /// Spectral grid: type ("FREQ", "VRAD", "VOPT", "WAVE", "VELO"), SPECSYS,
  /// rest frequency (Hz), value of the first channel and step (SI units:
  /// Hz, m/s, m), number of channels.
  struct SpectralGrid
    {
    std::string Type = "VRAD";
    std::string SpecSys = "BARYCENT";
    double RestFrequency = 1.420405751768e9;
    double Start = 0.;
    double Step = 1000.;
    int Count = 1;
    };

  /// New WCS (wcsfree + free it, or use FreeWCS) of a celestial grid and
  /// optionally a spectral axis (spectral = nullptr: 2D). The observation
  /// date and position (MJD-OBS, OBSGEO) are copied from like (optional).
  static wcsprm* MakeWCS(const CelestialGrid& celestial, const SpectralGrid* spectral,
                         const wcsprm* like = nullptr);
  static void FreeWCS(wcsprm* wcs);

  /// Celestial grid of a WCS (frame, centre of the image of size
  /// dimensions, pixel sizes and rotation); false if not celestial.
  static bool GetCelestialGrid(const wcsprm* wcs, const int dimensions[2], CelestialGrid& grid);

  /// Spectral grid of a WCS with dimensions[2] channels (type and SPECSYS
  /// of the WCS, or of type/specsys if given)
  static bool GetSpectralGrid(const wcsprm* wcs, int channels, SpectralGrid& grid);

  /// Spectral grid covering the channels of all the inputs (union) or their
  /// common range (intersection), with the narrowest channel width (step > 0
  /// to impose it), in the type, frame and rest frequency of grid (in/out).
  static bool FitSpectralGrid(const std::vector<Input>& inputs, bool unionOfInputs, double step,
                              SpectralGrid& grid, std::string& error);

  /// Celestial grid covering all the inputs (union) or their common area
  /// (intersection), in the frame, projection, pixel size and rotation of
  /// grid (in/out: Center and Size are computed). pixelSize <= 0: the
  /// smallest pixel of the inputs.
  static bool FitCelestialGrid(const std::vector<Input>& inputs, bool unionOfInputs, double pixelSize,
                               CelestialGrid& grid, std::string& error);

  /// Value (in the spectral type of the WCS) of a frequency, and frequency of
  /// a spectral value (SI units); false if not possible (no rest frequency).
  static bool SpectralValueToFrequency(const char* type, double value, double restFrequency, double& frequency);
  static bool FrequencyToSpectralValue(const char* type, double frequency, double restFrequency, double& value);
};

#endif
