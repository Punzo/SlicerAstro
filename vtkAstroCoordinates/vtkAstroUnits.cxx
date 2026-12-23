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

#include "vtkAstroUnits.h"

// VTK includes
#include <vtkObjectFactory.h>

// STD includes
#include <cctype>
#include <cmath>
#include <string>

vtkStandardNewMacro(vtkAstroUnits);

namespace
{
/// Powers of the base units of a unit string and its scale
struct Powers
{
  int Jansky = 0;
  int Beam = 0;
  int Pixel = 0;
  int Kelvin = 0;
  int Metre = 0;
  int Second = 0;
  int Steradian = 0; // angles: powers of the radian (sr = rad2)
  double Scale = 1.;
  /// "MJY" in capitals (read as mJy): MJY/BEAM is mJy/beam (radio), but
  /// MJY/SR is MJy/sr (infrared maps; a milli-Jansky per steradian does not
  /// occur): resolved by the kind of the unit
  bool CapitalMJansky = false;
};

enum Base
{
  NoBase,
  JanskyBase,
  BeamBase,
  PixelBase,
  KelvinBase,
  MetreBase,
  SecondBase,
  AngleBase  // an angle (scale: in radians)
};

bool IsMicroSign(const std::string& text, std::size_t pos)
{
  // U+00B5 (micro sign) and U+03BC (Greek small letter mu), UTF-8
  return pos + 1 < text.size() &&
    ((static_cast<unsigned char>(text[pos]) == 0xC2 && static_cast<unsigned char>(text[pos + 1]) == 0xB5) ||
     (static_cast<unsigned char>(text[pos]) == 0xCE && static_cast<unsigned char>(text[pos + 1]) == 0xBC));
}

bool IsMiddleDot(const std::string& text, std::size_t pos)
{
  // U+00B7, UTF-8
  return pos + 1 < text.size() && static_cast<unsigned char>(text[pos]) == 0xC2 &&
         static_cast<unsigned char>(text[pos + 1]) == 0xB7;
}

/// Base unit of a symbol without prefix (capitals); prefixable: the
/// symbol can take a prefix
Base BaseOfSymbol(const std::string& upper, bool& prefixable)
{
  prefixable = false;
  if (upper == "BEAM" || upper == "B")
    {
    return BeamBase;
    }
  if (upper == "PIXEL" || upper == "PIX")
    {
    return PixelBase;
    }
  if (upper == "SEC")
    {
    return SecondBase;
    }
  if (upper == "SR" || upper == "RAD" || upper == "DEG" || upper == "ARCMIN" || upper == "ARCSEC")
    {
    return AngleBase;
    }
  prefixable = true;
  if (upper == "JY")
    {
    return JanskyBase;
    }
  if (upper == "K")
    {
    return KelvinBase;
    }
  if (upper == "M")
    {
    return MetreBase;
    }
  if (upper == "S")
    {
    return SecondBase;
    }
  prefixable = false;
  return NoBase;
}

/// Base unit and scale of a symbol (letters), with its prefix
bool ResolveSymbol(const std::string& symbol, bool micro, Base& base, double& scale)
{
  if (symbol.empty())
    {
    return false;
    }
  bool capitals = true;
  std::string upper = symbol;
  for (char& c : upper)
    {
    if (std::islower(static_cast<unsigned char>(c)))
      {
      capitals = false;
      }
    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
  bool prefixable = false;
  base = BaseOfSymbol(upper, prefixable);
  if (micro)
    {
    scale = 1.e-6;
    return base != NoBase && prefixable;
    }
  if (base != NoBase)
    {
    // angles: the radian; sr is rad2 (the power is doubled by the caller)
    const double degree = 3.14159265358979323846 / 180.;
    scale = upper == "DEG" ? degree : upper == "ARCMIN" ? degree / 60. :
            upper == "ARCSEC" ? degree / 3600. : 1.;
    return true;
    }
  if (symbol.size() < 2)
    {
    return false;
    }
  base = BaseOfSymbol(upper.substr(1), prefixable);
  if (base == NoBase || !prefixable)
    {
    return false;
    }
  // FITS prefixes (case sensitive); in a symbol written in capitals only,
  // M is milli (old capital convention, e.g. MJY/BEAM, MK, MM)
  switch (symbol[0])
    {
    case 'n':
    case 'N':
      scale = 1.e-9;
      return true;
    case 'u':
    case 'U':
      scale = 1.e-6;
      return true;
    case 'm':
      scale = 1.e-3;
      return true;
    case 'M':
      scale = capitals ? 1.e-3 : 1.e6;
      return true;
    case 'k':
    case 'K':
      scale = 1.e3;
      return true;
    case 'G':
      scale = 1.e9;
      return true;
    default:
      return false;
    }
}

void SkipSpaces(const std::string& text, std::size_t& pos)
{
  while (pos < text.size() && std::isspace(static_cast<unsigned char>(text[pos])))
    {
    pos++;
    }
}

/// Integer power after a symbol: -1, 2, ^-1, ^(-1), **-1, **(-1); 1 if none
bool ParsePower(const std::string& text, std::size_t& pos, int& power)
{
  power = 1;
  bool operatorFound = false;
  if (pos < text.size() && text[pos] == '^')
    {
    pos++;
    operatorFound = true;
    }
  else if (text.compare(pos, 2, "**") == 0)
    {
    pos += 2;
    operatorFound = true;
    }
  bool parenthesis = false;
  if (operatorFound && pos < text.size() && text[pos] == '(')
    {
    pos++;
    parenthesis = true;
    }
  int sign = 1;
  bool signFound = false;
  if (pos < text.size() && (text[pos] == '-' || text[pos] == '+'))
    {
    sign = text[pos] == '-' ? -1 : 1;
    signFound = true;
    pos++;
    }
  if (pos >= text.size() || !std::isdigit(static_cast<unsigned char>(text[pos])))
    {
    // a power operator or a sign must be followed by an integer
    return !operatorFound && !signFound;
    }
  int value = 0;
  while (pos < text.size() && std::isdigit(static_cast<unsigned char>(text[pos])))
    {
    value = 10 * value + (text[pos] - '0');
    if (value > 99)
      {
      return false;
      }
    pos++;
    }
  if (parenthesis)
    {
    if (pos >= text.size() || text[pos] != ')')
      {
      return false;
      }
    pos++;
    }
  power = sign * value;
  return true;
}

/// A symbol with its prefix and power, raised to sign (1, or -1 after "/")
bool ParseFactor(const std::string& text, std::size_t& pos, int sign, Powers& powers)
{
  bool micro = false;
  if (IsMicroSign(text, pos))
    {
    micro = true;
    pos += 2;
    }
  std::string symbol;
  while (pos < text.size() && std::isalpha(static_cast<unsigned char>(text[pos])))
    {
    symbol += text[pos++];
    }
  Base base = NoBase;
  double scale = 1.;
  int power = 1;
  if (!ResolveSymbol(symbol, micro, base, scale) || !ParsePower(text, pos, power))
    {
    return false;
    }
  power *= sign;
  if (base == JanskyBase && symbol.size() == 3 && symbol == "MJY")
    {
    powers.CapitalMJansky = true;
    }
  if (base == AngleBase && symbol.size() == 2 &&
      std::toupper(static_cast<unsigned char>(symbol[0])) == 'S' &&
      std::toupper(static_cast<unsigned char>(symbol[1])) == 'R')
    {
    power *= 2; // sr = rad2
    }
  powers.Scale *= std::pow(scale, power);
  switch (base)
    {
    case JanskyBase: powers.Jansky += power; break;
    case BeamBase: powers.Beam += power; break;
    case PixelBase: powers.Pixel += power; break;
    case KelvinBase: powers.Kelvin += power; break;
    case MetreBase: powers.Metre += power; break;
    case SecondBase: powers.Second += power; break;
    case AngleBase: powers.Steradian += power; break;
    default: return false;
    }
  return true;
}

/// A product of factors (to the end, or to the ")" closing a group):
/// separators " ", ".", "*", U+00B7; "/" divides by the next factor or
/// parenthesised product
bool ParseProduct(const std::string& text, std::size_t& pos, int sign, bool group, Powers& powers)
{
  bool any = false;
  while (pos < text.size())
    {
    const char c = text[pos];
    if (std::isspace(static_cast<unsigned char>(c)) || c == '.' || c == '*')
      {
      pos++;
      continue;
      }
    if (IsMiddleDot(text, pos))
      {
      pos += 2;
      continue;
      }
    if (c == ')')
      {
      if (!group)
        {
        return false;
        }
      pos++;
      return any;
      }
    int factorSign = sign;
    if (c == '/')
      {
      factorSign = -sign;
      pos++;
      SkipSpaces(text, pos);
      if (pos >= text.size())
        {
        return false;
        }
      }
    if (text[pos] == '(')
      {
      pos++;
      if (!ParseProduct(text, pos, factorSign, true, powers))
        {
        return false;
        }
      }
    else if (!ParseFactor(text, pos, factorSign, powers))
      {
      return false;
      }
    any = true;
    }
  return !group && any;
}
} // end of anonymous namespace

//----------------------------------------------------------------------------
void vtkAstroUnits::PrintSelf(ostream& os, vtkIndent indent)
{
  this->Superclass::PrintSelf(os, indent);
}

//----------------------------------------------------------------------------
bool vtkAstroUnits::ParseBrightnessUnit(const char* unit, int& kind, double& scale, bool& velocity)
{
  kind = UnknownBrightness;
  scale = 0.;
  velocity = false;
  if (!unit)
    {
    return false;
    }
  const std::string text(unit);
  std::size_t pos = 0;
  Powers powers;
  if (!ParseProduct(text, pos, 1, false, powers) || !(powers.Scale > 0.) || !std::isfinite(powers.Scale))
    {
    return false;
    }
  // velocity factor (length / time), base km/s
  double unitScale = powers.Scale;
  if (powers.Metre == 1 && powers.Second == -1)
    {
    velocity = true;
    unitScale *= 1.e-3;
    }
  else if (powers.Metre != 0 || powers.Second != 0)
    {
    velocity = false;
    return false;
    }
  int result = UnknownBrightness;
  // solid angles: the power of the radian is even (sr = rad2)
  if (powers.Steradian != 0 && powers.Steradian != -2)
    {
    return false;
    }
  if (powers.Steradian == -2)
    {
    if (powers.Jansky == 1 && powers.Kelvin == 0 && powers.Beam == 0 && powers.Pixel == 0)
      {
      result = JanskyPerSteradian;
      if (powers.CapitalMJansky)
        {
        unitScale *= 1.e9; // MJY/SR: mega, not milli
        }
      }
    }
  else if (powers.Jansky == 1 && powers.Kelvin == 0)
    {
    if (powers.Beam == -1 && powers.Pixel == 0)
      {
      result = JanskyPerBeam;
      }
    else if (powers.Pixel == -1 && powers.Beam == 0)
      {
      result = JanskyPerPixel;
      }
    else if (powers.Beam == 0 && powers.Pixel == 0)
      {
      result = Jansky;
      }
    }
  else if (powers.Kelvin == 1 && powers.Jansky == 0 && powers.Beam == 0 && powers.Pixel == 0)
    {
    result = Kelvin;
    }
  if (result == UnknownBrightness)
    {
    velocity = false;
    return false;
    }
  kind = result;
  scale = unitScale;
  return true;
}

//----------------------------------------------------------------------------
std::string vtkAstroUnits::GetReadableUnit(const char* unit, double largest, double& factor)
{
  factor = 1.;
  std::string text = unit ? unit : "";
  const std::size_t first = text.find_first_not_of(" \t'");
  text = first == std::string::npos ? std::string() :
    text.substr(first, text.find_last_not_of(" \t'") - first + 1);
  if (text == "UNDEFINED" || text == "undefined")
    {
    return std::string();
    }
  int kind = UnknownBrightness;
  double scale = 0.;
  bool velocity = false;
  if (!ParseBrightnessUnit(text.c_str(), kind, scale, velocity) || scale != 1.)
    {
    // the units in capitals of older headers
    return text == "KM/S" ? "km/s" : (text == "M/S" ? "m/s" : text);
    }
  std::string prefix;
  if (largest < 0.001)
    {
    prefix = "\xC2\xB5"; // micro sign, UTF-8
    factor = 1.e6;
    }
  else if (largest < 1.)
    {
    prefix = "m";
    factor = 1.e3;
    }
  return prefix + GetBrightnessKindName(kind) + (velocity ? " km/s" : "");
}

//----------------------------------------------------------------------------
int vtkAstroUnits::GetBrightnessKind(const char* unit)
{
  int kind = UnknownBrightness;
  double scale = 0.;
  bool velocity = false;
  ParseBrightnessUnit(unit, kind, scale, velocity);
  return kind;
}

//----------------------------------------------------------------------------
double vtkAstroUnits::GetBrightnessScale(const char* unit)
{
  int kind = UnknownBrightness;
  double scale = 0.;
  bool velocity = false;
  ParseBrightnessUnit(unit, kind, scale, velocity);
  return scale;
}

//----------------------------------------------------------------------------
bool vtkAstroUnits::HasVelocityFactor(const char* unit)
{
  int kind = UnknownBrightness;
  double scale = 0.;
  bool velocity = false;
  ParseBrightnessUnit(unit, kind, scale, velocity);
  return velocity;
}

//----------------------------------------------------------------------------
const char* vtkAstroUnits::GetBrightnessKindName(int kind)
{
  switch (kind)
    {
    case JanskyPerBeam: return "Jy/beam";
    case JanskyPerPixel: return "Jy/pixel";
    case Jansky: return "Jy";
    case Kelvin: return "K";
    case JanskyPerSteradian: return "Jy/sr";
    default: return "";
    }
}
