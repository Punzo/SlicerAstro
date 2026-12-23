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

#ifndef __vtkAstroUnits_h
#define __vtkAstroUnits_h

#include "vtkAstroCoordinatesExport.h"

#include <vtkObject.h>

// STD includes
#include <string>

/// \brief Brightness units of astronomical data (FITS BUNIT).
///
/// The unit strings of the FITS standard (Pence et al. 2010, A&A 524, A42,
/// sect. 4.3, https://doi.org/10.1051/0004-6361/201015362; Greisen et al.
/// 2006, WCS paper III, for the units of the spectral axes) and the
/// variants found in the headers of radio data:
/// - prefixes: n, u (or the micro sign), m, k, M, G (mJy/beam, uJy/beam,
///   mK, km/s);
/// - products: separated by spaces, "." or "*" (Jy/beam.km/s,
///   Jy/beam*km/s, Jy/beam km/s);
/// - powers: beam-1, beam^-1, beam**-1, beam^(-1) (Jy beam-1 km s-1);
/// - division: "/" divides by the factor (or the parenthesised product)
///   that follows it, as astropy reads FITS units (Jy/beam km/s is
///   Jy km / (beam s));
/// - "/B", "/PIX" for /beam, /pixel, as written by some packages;
/// - solid angles: sr, deg2, arcmin2, arcsec2 (MJy/sr, Jy/arcsec**2);
/// - the order of the factors is free (beam-1 Jy).
/// Units are case sensitive in the FITS standard (mJy: milli, MJy: mega),
/// but the headers of AIPS, GIPSY, Miriad and other packages often write
/// them in capitals (JY/BEAM, KM/S): a factor written in capitals only is
/// read in the old capital convention, where M is milli (MJY/BEAM: a
/// mega-Jansky per beam is not a brightness of radio data) and U micro.
/// Factors with lowercase letters follow the FITS standard.
class VTK_ASTRO_COORDINATES_EXPORT vtkAstroUnits : public vtkObject
{
public:
  static vtkAstroUnits* New();
  vtkTypeMacro(vtkAstroUnits, vtkObject);
  void PrintSelf(ostream& os, vtkIndent indent) override;

  /// The kind of a brightness unit: its base unit
  enum BrightnessKind
    {
    UnknownBrightness = 0,
    JanskyPerBeam,     ///< Jy/beam: intensity (radio data with a beam)
    JanskyPerPixel,    ///< Jy/pixel: flux per pixel (models, components)
    Jansky,            ///< Jy: flux density (e.g. of a spectrum)
    Kelvin,            ///< K: brightness temperature
    JanskyPerSteradian ///< Jy/sr: surface brightness (MJy/sr of infrared
                       ///< maps, Jy/arcsec2, Jy/deg2)
    };

  /// Kind of a brightness unit (UnknownBrightness for the units not
  /// listed above or not understood, e.g. "counts", "ADU",
  /// "erg/s/cm2/Angstrom", "mag", "UNDEFINED": units that can not be
  /// converted to Jy without a bandpass or a calibration).
  /// The unit may be multiplied by a velocity (km/s, m/s, km s-1): the unit
  /// of a velocity integrated map (moment 0), see HasVelocityFactor.
  static int GetBrightnessKind(const char* unit);
  /// Scale of a brightness unit: the value in the base unit of its kind
  /// (Jy/beam, Jy/pixel, Jy, K, Jy/sr; times km/s with a velocity factor)
  /// of one unit, e.g. 0.001 for mJy/beam, mK, Jy/beam m/s; 1 for JY/BEAM,
  /// Jy beam-1, K km/s; 1e6 for MJy/sr; 4.25e10 for Jy/arcsec2 (sr per
  /// arcsec2: (180 * 3600 / pi)^2). 0 for an unknown unit.
  static double GetBrightnessScale(const char* unit);
  /// True if the brightness unit is multiplied by a velocity (Jy/beam km/s,
  /// K km s-1, mJy/beam.m/s)
  static bool HasVelocityFactor(const char* unit);
  /// Name of a kind: "Jy/beam", "Jy/pixel", "Jy", "K", "Jy/sr" ("" if
  /// unknown)
  static const char* GetBrightnessKindName(int kind);

#ifndef __VTK_WRAP__
  /// All of the above at once (C++): kind, scale and velocity factor.
  /// Returns false (kind UnknownBrightness, scale 0) for an unknown unit.
  static bool ParseBrightnessUnit(const char* unit, int& kind, double& scale, bool& velocity);

  /// The unit in which values up to \a largest (absolute) are easy to read, and
  /// the factor of these values: Jy/beam as mJy/beam (1e3) below 1 and as
  /// uJy/beam (with the micro sign) (1e6) below 0.001; the same for Jy, Jy/pixel, Jy/sr, K and
  /// their products with km/s. Another unit (one with a prefix, a power such as
  /// K^2, counts...) is returned as it is, with a factor of 1.
  static std::string GetReadableUnit(const char* unit, double largest, double& factor);
#endif

protected:
  vtkAstroUnits() = default;
  ~vtkAstroUnits() override = default;

private:
  vtkAstroUnits(const vtkAstroUnits&) = delete;
  void operator=(const vtkAstroUnits&) = delete;
};

#endif
