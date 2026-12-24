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

  This file was originally developed by Davide Punzo, punzodavide@hotmail.it,
  Kapteyn Astronomical Institute, and was supported through the European
  Research Council grant nr. 291531.

==============================================================================*/

#include <math.h>
#include <vtkAstroWCSErrors.h>
#include <string>
#include <iostream>
#include <sstream>
#include <iomanip>
#include <limits>
#include <type_traits>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <vector>

// MRML includes
#include <vtkMRMLAstroVolumeDisplayNode.h>
#include <vtkMRMLColorNode.h>
#include <vtkMRMLScene.h>
#include <vtkMRMLSelectionNode.h>
#include <vtkMRMLUnitNode.h>
#include <vtkMRMLVolumeNode.h>

// SlicerAstro includes
#include <vtkAstroFrames.h>
#include <vtkFITSReader.h>

// VTK includes
#include <vtkAlgorithm.h>
#include <vtkAlgorithmOutput.h>
#include <vtkCommand.h>
#include <vtkDoubleArray.h>
#include <vtkImageData.h>
#include <vtkImageMapToColors.h>
#include <vtkImageMapToWindowLevelAddon.h>
#include <vtkNew.h>
#include <vtkObjectFactory.h>
#include <vtkPointData.h>
#include <vtkStringArray.h>

//----------------------------------------------------------------------------
const double vtkMRMLAstroVolumeDisplayNode::CONTOURSCOLOR_INVALID[3] = {1., 0.731, 0.078};

//------------------------------------------------------------------------------
vtkMRMLNodeNewMacro(vtkMRMLAstroVolumeDisplayNode);

//----------------------------------------------------------------------------
namespace
{
// Set the entry 0 of the colour table for the blank (NaN) pixels, and at
// least the entry 1 for the valid ones
template <class T>
void KeepFirstEntryForBlanks(vtkImageData* input, vtkImageData* output, int extent[6])
{
  const int components = input->GetNumberOfScalarComponents();
  for (int z = extent[4]; z <= extent[5]; z++)
    {
    for (int y = extent[2]; y <= extent[3]; y++)
      {
      const T* value = static_cast<const T*>(input->GetScalarPointer(extent[0], y, z));
      unsigned char* entry = static_cast<unsigned char*>(output->GetScalarPointer(extent[0], y, z));
      for (int x = extent[0]; x <= extent[1]; x++, value += components, entry++)
        {
        if (std::isnan(*value))
          {
          *entry = 0;
          }
        else if (*entry == 0)
          {
          *entry = 1;
          }
        }
      }
    }
}

// Entries of the colour table for the values of the image. The values below
// the range of the colours have the lowest colour, never the one of the blank
// pixels (the first entry, dark in the table of the velocity fields): data
// are not shown as missing.
class vtkAstroImageMapToWindowLevel : public vtkImageMapToWindowLevelAddon
{
public:
  static vtkAstroImageMapToWindowLevel* New();
  vtkTypeMacro(vtkAstroImageMapToWindowLevel, vtkImageMapToWindowLevelAddon);

protected:
  vtkAstroImageMapToWindowLevel() = default;
  ~vtkAstroImageMapToWindowLevel() override = default;

  void ThreadedRequestData(vtkInformation* request, vtkInformationVector** inputVector,
                           vtkInformationVector* outputVector, vtkImageData*** inData,
                           vtkImageData** outData, int outExt[6], int id) override
  {
    this->Superclass::ThreadedRequestData(request, inputVector, outputVector, inData, outData, outExt, id);
    vtkImageData* input = inData[0][0];
    vtkImageData* output = outData[0];
    if (this->GetLookupTable() || output->GetNumberOfScalarComponents() != 1)
      {
      return;
      }
    if (input->GetScalarType() == VTK_FLOAT)
      {
      KeepFirstEntryForBlanks<float>(input, output, outExt);
      }
    else if (input->GetScalarType() == VTK_DOUBLE)
      {
      KeepFirstEntryForBlanks<double>(input, output, outExt);
      }
  }

private:
  vtkAstroImageMapToWindowLevel(const vtkAstroImageMapToWindowLevel&) = delete;
  void operator=(const vtkAstroImageMapToWindowLevel&) = delete;
};
vtkStandardNewMacro(vtkAstroImageMapToWindowLevel);
} // end of anonymous namespace

//----------------------------------------------------------------------------
vtkMRMLAstroVolumeDisplayNode::vtkMRMLAstroVolumeDisplayNode()
{
  // the filter of the superclass, with the first colour only for the blanks
  vtkImageMapToWindowLevelAddon* mapToWindowLevel = vtkAstroImageMapToWindowLevel::New();
  mapToWindowLevel->SetOutputFormat(this->MapToWindowLevelColors->GetOutputFormat());
  mapToWindowLevel->SetWindow(this->MapToWindowLevelColors->GetWindow());
  mapToWindowLevel->SetLevel(this->MapToWindowLevelColors->GetLevel());
  mapToWindowLevel->SetMappingMode(this->MapToWindowLevelColors->GetMappingMode());
  this->MapToColors->SetInputConnection(mapToWindowLevel->GetOutputPort());
  this->MapToWindowLevelColors->Delete();
  this->MapToWindowLevelColors = mapToWindowLevel;

  this->SpaceQuantities = vtkStringArray::New();
  this->SpaceQuantities->SetName("Tokens");
  this->SpaceQuantities->SetNumberOfValues(3);
  this->SpaceQuantities->SetValue(0, "time");
  this->SpaceQuantities->SetValue(1, "length");
  this->SpaceQuantities->SetValue(2, "velocity");
  this->Space = nullptr;
  this->SetSpace("WCS");
  this->FitSlices = false;
  this->WCSStatus = 0;
  // wcslib uses malloc/free for wcsprm: allocate with calloc and release with free
  this->WCS = static_cast<struct wcsprm*>(calloc(1, sizeof(struct wcsprm)));
  this->WCS->flag = -1;
  wcserr_enable(1);
  if((this->WCSStatus = wcsini(1, 0, this->WCS)))
    {
    vtkErrorMacro(<< vtkAstroWCSErrorMessage("wcsini", this->WCSStatus, this->WCS));
    }
  this->ContoursColor = vtkDoubleArray::New();
  this->ContoursColor->SetNumberOfValues(3);
  this->ContoursColor->SetValue(0, CONTOURSCOLOR_INVALID[0]);
  this->ContoursColor->SetValue(1, CONTOURSCOLOR_INVALID[1]);
  this->ContoursColor->SetValue(2, CONTOURSCOLOR_INVALID[2]);
  this->OpacityShift = 0.;
  this->OldOpacityShift = 0.;
  this->PresetOffset = 0.;
  this->OldPresetOffset = 0.;
  this->PresetStretch = 0.;
  this->OldPresetStretch = 0.;
  this->DisplayWCS = nullptr;
  this->DisplayWCSValid = false;
  this->DisplayWCSNodeTime = 0;
  this->DisplaySkyFrame = vtkMRMLAstroVolumeDisplayNode::AsInFile;
  this->DisplaySexagesimal = true;
  this->DisplaySpectralAxis = vtkMRMLAstroVolumeDisplayNode::SpectralAxisAsInFile;
  this->DisplaySpectralFrame = vtkMRMLAstroVolumeDisplayNode::AsInFile;
  this->DisplayFromSpectralFrame = -1;
  this->DisplayToSpectralFrame = -1;
  this->DisplayFromSkyFrame = -1;
  this->DisplayToSkyFrame = -1;
  this->DisplayFromSkyEquinox = 0.;
  this->DisplayToSkyEquinox = 0.;
  this->DisplaySkyEpoch = 0.;
}

//----------------------------------------------------------------------------
vtkMRMLAstroVolumeDisplayNode::~vtkMRMLAstroVolumeDisplayNode()
{
  if (this->ContoursColor)
    {
    this->ContoursColor->Delete();
    }

  if (this->SpaceQuantities)
    {
    this->SpaceQuantities->Delete();
    }

  if (this->Space)
    {
    delete [] this->Space;
    }

  if(this->WCS)
    {
    if((this->WCSStatus = wcsfree(this->WCS)))
      {
      vtkErrorMacro(<< vtkAstroWCSErrorMessage("wcsfree", this->WCSStatus, this->WCS));
      }
    free(this->WCS);
    this->WCS = nullptr;
    }

  if (this->DisplayWCS)
    {
    wcsfree(this->DisplayWCS);
    free(this->DisplayWCS);
    this->DisplayWCS = nullptr;
    }
}

namespace
{
//----------------------------------------------------------------------------
template <typename T> T StringToNumber(const char* num)
{
  std::stringstream ss;
  ss << (num ? num : "");
  T result;
  return ss >> result ? result : 0;
}

//----------------------------------------------------------------------------
double StringToDouble(const char* str)
{
  return StringToNumber<double>(str);
}

//----------------------------------------------------------------------------
int StringToInt(const char* str)
{
  return StringToNumber<int>(str);
}

//----------------------------------------------------------------------------
template <typename T> std::string NumberToString(T V)
{
  std::string stringValue;
  std::stringstream strstream;
  // floating point: all the significant digits of the WCS values
  if (std::is_floating_point<T>::value)
    {
    strstream << std::setprecision(std::numeric_limits<double>::digits10);
    }
  strstream << V;
  strstream >> stringValue;
  return stringValue;
}

//----------------------------------------------------------------------------
std::string IntToString(int Value)
{
  return NumberToString<int>(Value);
}

//----------------------------------------------------------------------------
std::string DoubleToString(double Value)
{
  return NumberToString<double>(Value);
}

}// end namespace

//----------------------------------------------------------------------------
void vtkMRMLAstroVolumeDisplayNode::WriteXML(ostream& of, int nIndent)
{
  Superclass::WriteXML(of, nIndent);

  vtkIndent indent(nIndent);

  std::string quantities = "";

  of << indent << " FitSlices=\"" << this->FitSlices << "\"";
  // display options of the coordinates
  of << indent << " DisplaySkyFrame=\"" << this->DisplaySkyFrame << "\"";
  of << indent << " DisplaySexagesimal=\"" << (this->DisplaySexagesimal ? 1 : 0) << "\"";
  of << indent << " DisplaySpectralAxis=\"" << this->DisplaySpectralAxis << "\"";
  of << indent << " DisplaySpectralFrame=\"" << this->DisplaySpectralFrame << "\"";

  if (this->ContoursColor)
    {
    for(int i = 0; i < this->ContoursColor->GetNumberOfValues(); i++)
      {
      quantities +=  DoubleToString(this->ContoursColor->GetValue(i));
      quantities += ";";
      }
    }

  of << indent << " ContoursColor=\"" << quantities << "\"";

  quantities.clear();
  if (this->SpaceQuantities)
    {
    for(int i = 0; i < this->SpaceQuantities->GetNumberOfValues(); i++)
      {
      quantities +=  this->SpaceQuantities->GetValue(i) + ";";
      }
    }

  of << indent << " SpaceQuantities=\"" << quantities << "\"";
  of << indent << " Space=\"" << (this->Space ? this->Space : "") << "\"";
  // the 3D color function settings are restored exactly from the scene
  std::streamsize precision = of.precision(std::numeric_limits<double>::max_digits10);
  of << indent << " OldOpacityShift=\"" << this->OldOpacityShift << "\"";
  of << indent << " OpacityShift=\"" << this->OpacityShift << "\"";
  of << indent << " OldPresetOffset=\"" << this->OldPresetOffset << "\"";
  of << indent << " PresetOffset=\"" << this->PresetOffset << "\"";
  of << indent << " OldPresetStretch=\"" << this->OldPresetStretch << "\"";
  of << indent << " PresetStretch=\"" << this->PresetStretch << "\"";
  of.precision(precision);
}

//----------------------------------------------------------------------------
void vtkMRMLAstroVolumeDisplayNode::ClearWCSStruct()
{
  if (!this->WCS)
    {
    return;
    }
  // (wcsfree() releases the arrays but keeps the indices of the axes: the
  // struct has to be initialized again, not to read the released arrays)
  wcsfree(this->WCS);
  this->WCS->flag = -1;
  wcsini(1, 0, this->WCS);
}

//----------------------------------------------------------------------------
void vtkMRMLAstroVolumeDisplayNode::SetWCSStruct(struct wcsprm* wcstemp)
{
  if (!strcmp(this->Space, "IJK"))
    {
    return;
    }

  if (!wcstemp)
    {
    vtkErrorMacro("vtkMRMLAstroVolumeDisplayNode::SetWCSStruct: "
                  "wcsprm is invalid!");
    return;
    }

  if (!this->WCS)
    {
    vtkErrorMacro("vtkMRMLAstroVolumeDisplayNode::SetWCSStruct: "
                  "WCS not found!");
    return;
    }

  // release the previous content before reusing the struct

  wcsfree(this->WCS);

  this->WCS->flag = -1;
  if ((this->WCSStatus = wcscopy(1, wcstemp, this->WCS)))
    {
    vtkErrorMacro("vtkMRMLAstroVolumeDisplayNode::SetWCSStruct: "
                  << vtkAstroWCSErrorMessage("wcscopy", this->WCSStatus, this->WCS));
    this->ClearWCSStruct();
    }
  else if ((this->WCSStatus = wcsset(this->WCS)))
    {
    vtkErrorMacro("vtkMRMLAstroVolumeDisplayNode::SetWCSStruct :"
                  << vtkAstroWCSErrorMessage("wcsset", this->WCSStatus, this->WCS));
    }

  this->Modified();
}

//----------------------------------------------------------------------------
wcsprm *vtkMRMLAstroVolumeDisplayNode::GetWCSStruct()
{
  return this->WCS;
}

//----------------------------------------------------------------------------
bool vtkMRMLAstroVolumeDisplayNode::SetRadioVelocityDefinition(bool update /*= true*/)
{
  if (!strcmp(this->Space, "IJK"))
    {
    return false;
    }

  if (!this->WCS)
    {
    vtkErrorMacro("vtkMRMLAstroVolumeDisplayNode::SetRadioVelocityDefinition :"
                  " WCS not found.");
    return false;
    }

  if (this->WCS->naxis < 3)
    {
    // no spectral axis (2D image): no velocities
    return false;
    }

  if (strncmp(this->WCS->ctype[2], "VRAD", 4))
    {
    int index = 2;
    char ctypeS[9];
    strcpy(ctypeS, "VRAD-???");

    if ((this->WCSStatus = wcssptr(this->WCS, &index, ctypeS)))
      {
      vtkErrorMacro("vtkMRMLAstroVolumeDisplayNode::SetRadioVelocityDefinition :"
                    << vtkAstroWCSErrorMessage("wcssptr", this->WCSStatus, this->WCS));
      return false;
      }

    if ((this->WCSStatus = wcsset(this->WCS)))
      {
      vtkErrorMacro("vtkMRMLAstroVolumeDisplayNode::SetRadioVelocityDefinition :"
                    << vtkAstroWCSErrorMessage("wcsset", this->WCSStatus, this->WCS));
      return false;
      }
    }

  if (update)
    {
    this->Modified();
    }

  return true;
}

//----------------------------------------------------------------------------
bool vtkMRMLAstroVolumeDisplayNode::SetOpticalVelocityDefinition(bool update /*= true*/)
{
  if (!strcmp(this->Space, "IJK"))
    {
    return false;
    }

  if (!this->WCS)
    {
    vtkErrorMacro("vtkMRMLAstroVolumeDisplayNode::SetOpticalVelocityDefinition :"
                  " WCS not found.");
    return false;
    }

  if (this->WCS->naxis < 3)
    {
    // no spectral axis (2D image): no velocities
    return false;
    }

  if (strncmp(this->WCS->ctype[2], "VOPT", 4))
    {
    int index = 2;
    char ctypeS[9];
    strcpy(ctypeS, "VOPT-???");

    if ((this->WCSStatus = wcssptr(this->WCS, &index, ctypeS)))
      {
      vtkErrorMacro("vtkMRMLAstroVolumeDisplayNode::SetOpticalVelocityDefinition"
                    " : " << vtkAstroWCSErrorMessage("wcssptr", this->WCSStatus, this->WCS));
      return false;
      }

    if ((this->WCSStatus = wcsset(this->WCS)))
      {
      vtkErrorMacro("vtkMRMLAstroVolumeDisplayNode::SetOpticalVelocityDefinition"
                    " : " << vtkAstroWCSErrorMessage("wcsset", this->WCSStatus, this->WCS));
      return false;
      }
    }

  if (update)
    {
    this->Modified();
    }

  return true;
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeDisplayNode::GetVelocityDefinition()
{
  if (!strcmp(this->Space, "IJK"))
    {
    return "";
    }

  if (!this->WCS)
    {
    vtkErrorMacro("vtkMRMLAstroVolumeDisplayNode::GetVelocityDefinition :"
                  " WCS not found.");
    return "";
    }

  if (this->WCS->naxis < 3)
    {
    return "";
    }

  return std::string(this->WCS->ctype[2]);
}

//----------------------------------------------------------------------------
bool vtkMRMLAstroVolumeDisplayNode::HasSpectralAxis()
{
  return this->WCS && this->WCS->naxis > 2;
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeDisplayNode::GetSpectralAxisUnit()
{
  return this->HasSpectralAxis() ? std::string(this->WCS->cunit[2]) : std::string();
}

//----------------------------------------------------------------------------
bool vtkMRMLAstroVolumeDisplayNode::IsWavelengthAxis()
{
  if (!this->WCS || this->WCS->naxis < 3 || !strcmp(this->Space, "IJK"))
    {
    return false;
    }
  return !strncmp(this->WCS->ctype[2], "WAVE", 4) || !strncmp(this->WCS->ctype[2], "AWAV", 4);
}

//----------------------------------------------------------------------------
namespace
{
/// The type of the longitude axis of a WCS (e.g. "RA", "GLON"), empty
/// without celestial axes
std::string LongitudeType(const struct wcsprm* wcs)
{
  if (!wcs || wcs->lng < 0 || wcs->lng >= wcs->naxis)
    {
    return std::string();
    }
  std::string type(wcs->ctype[wcs->lng], 4);
  const std::string::size_type dash = type.find('-');
  return dash == std::string::npos ? type : type.substr(0, dash);
}
} // end of anonymous namespace

//----------------------------------------------------------------------------
bool vtkMRMLAstroVolumeDisplayNode::IsLongitudeRightAscension()
{
  struct wcsprm* displayWCS = this->GetDisplayWCSStruct();
  const std::string type = LongitudeType(displayWCS ? displayWCS : this->WCS);
  return type.empty() || type == "RA";
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeDisplayNode::GetLongitudeName()
{
  struct wcsprm* displayWCS = this->GetDisplayWCSStruct();
  const std::string type = LongitudeType(displayWCS ? displayWCS : this->WCS);
  if (type.empty() || type == "RA")
    {
    return "RA";
    }
  if (type == "GLON")
    {
    return "l";
    }
  if (type == "ELON" || type == "HLON")
    {
    return "\u03BB";
    }
  if (type == "SLON")
    {
    return "SGL";
    }
  return type;
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeDisplayNode::GetLatitudeName()
{
  struct wcsprm* displayWCS = this->GetDisplayWCSStruct();
  struct wcsprm* wcs = displayWCS ? displayWCS : this->WCS;
  const std::string type = LongitudeType(wcs);
  if (type.empty() || type == "RA")
    {
    return "Dec";
    }
  if (type == "GLON")
    {
    return "b";
    }
  if (type == "ELON" || type == "HLON")
    {
    return "\u03B2";
    }
  if (type == "SLON")
    {
    return "SGB";
    }
  return wcs && wcs->lat >= 0 ? std::string(wcs->ctype[wcs->lat], 4) : type;
}

//----------------------------------------------------------------------------
bool vtkMRMLAstroVolumeDisplayNode::GetReferenceSpace(const double ijk[3],
                                                      double SpaceCoordinates[3])
{
  if (!strcmp(this->Space, "IJK"))
    {
    return false;
    }

  if (!this->WCS)
    {
    vtkErrorMacro("vtkMRMLAstroVolumeDisplayNode::GetReferenceSpace :"
                  " WCS not found.");
    return false;
    }

  if (!strcmp(this->Space, "WCS"))
    {
    double phi[1], imgcrd[4], theta[1], ijkm [] = {0., 0., 0., 0.}, SpaceCoordinatesM [] = {0., 0., 0., 0.};
    int stati[1];

    // IJK (voxel centers from 0) to FITS pixel coordinates (from 1)
    for (int axis = 0; axis < 3; axis++)
      {
      ijkm[axis] = ijk[axis] + 1.;
      }

    if ((this->WCSStatus = wcsp2s(this->WCS, 1, 4, ijkm, imgcrd, phi, theta, SpaceCoordinatesM, stati)))
      {
      // coordinates outside the domain of the projection: not an error
      if (!vtkAstroWCSIsInvalidCoordinate(this->WCSStatus))
        {
        vtkErrorMacro("vtkMRMLAstroVolumeDisplayNode::GetReferenceSpace : "
                      << vtkAstroWCSErrorMessage("wcsp2s", WCSStatus, WCS));
        }
      return false;
      }

    std::copy(SpaceCoordinatesM, SpaceCoordinatesM + 3, SpaceCoordinates);
    }
  else
    {
    return false;
    }

  return true;
}

//----------------------------------------------------------------------------
bool vtkMRMLAstroVolumeDisplayNode::GetIJKSpace(const double SpaceCoordinates[3],
                                                double ijk[3])
{
  if (!strcmp(this->Space, "IJK"))
    {
    return false;
    }

  if (!this->WCS)
    {
    vtkErrorMacro("vtkMRMLAstroVolumeDisplayNode::GetIJKSpace :"
                  " WCS not found.");
    return false;
    }

  if (!strcmp(this->Space, "WCS"))
    {
    double phi[1], imgcrd[4], theta[1], ijkm [] = {0., 0., 0., 0.}, SpaceCoordinatesM [] = {0., 0., 0., 0.};
    int stati[1];

    std::copy(SpaceCoordinates, SpaceCoordinates + 3, SpaceCoordinatesM);

    if ((this->WCSStatus = wcss2p(this->WCS, 1, 4, SpaceCoordinatesM, phi, theta, imgcrd, ijkm, stati)))
      {
      // coordinates outside the domain of the projection: not an error
      if (!vtkAstroWCSIsInvalidCoordinate(this->WCSStatus))
        {
        vtkErrorMacro("vtkMRMLAstroVolumeDisplayNode::GetIJKSpace : "
                      << vtkAstroWCSErrorMessage("wcss2p", WCSStatus, WCS));
        }
      return false;
      }
    // FITS pixel coordinates (from 1) to IJK (voxel centers from 0)
    for (int axis = 0; axis < 3; axis++)
      {
      ijk[axis] = ijkm[axis] - 1.;
      }
    }
  else
    {
    return false;
    }

  return true;
}

//----------------------------------------------------------------------------
// Display options of the coordinates (of each volume)
//----------------------------------------------------------------------------
namespace
{

const double SPEED_OF_LIGHT = 299792458.;

/// The first four letters of a CTYPE, without quotes, spaces and dashes,
/// in upper case (e.g. "VOPT-F2W" -> "VOPT", "'FREQ    '" -> "FREQ")
std::string SpectralCode(const char* ctype)
{
  std::string type = ctype ? ctype : "";
  type.erase(0, type.find_first_not_of(" '"));
  type = type.substr(0, 4);
  const std::string::size_type dash = type.find_first_of("- '");
  if (dash != std::string::npos)
    {
    type = type.substr(0, dash);
    }
  std::transform(type.begin(), type.end(), type.begin(), ::toupper);
  return type;
}

/// Spectral types the display shows
bool IsDisplaySpectralType(const std::string& type)
{
  return type == "FREQ" || type == "VRAD" || type == "VOPT" || type == "WAVE" || type == "AWAV" ||
         type == "VELO" || type == "ZOPT";
}

/// Celestial frame of a WCS (vtkAstroFrames) and its equinox
int CelestialFrameOf(const struct wcsprm* wcs, double& equinox)
{
  equinox = 0.;
  if (!wcs || wcs->lng < 0 || wcs->lat < 0)
    {
    return vtkAstroFrames::CelestialUnknown;
    }
  const double headerEquinox = (wcs->equinox == UNDEFINED || !(wcs->equinox > 0.)) ? 0. : wcs->equinox;
  return vtkAstroFrames::GetCelestialFrame(wcs->ctype[wcs->lng], wcs->radesys, headerEquinox, equinox);
}

/// Representative time of the observation (MJD, UTC): MJD-AVG, else MJD-OBS
/// (as vtkAstroReprojector), 0 if unknown
double ObservationMJD(const struct wcsprm* wcs)
{
  if (!wcs)
    {
    return 0.;
    }
  if (wcs->mjdavg != UNDEFINED && wcs->mjdavg > 0.)
    {
    return wcs->mjdavg;
    }
  if (wcs->mjdobs != UNDEFINED && wcs->mjdobs > 0.)
    {
    return wcs->mjdobs;
    }
  return 0.;
}

/// Rest frequency (Hz) and rest wavelength (m) of a WCS, one from the other
/// if only one is given (0 if none)
void RestFrequencyAndWavelength(const struct wcsprm* wcs, double& restFrequency, double& restWavelength)
{
  restFrequency = wcs && wcs->restfrq > 0. ? wcs->restfrq : 0.;
  restWavelength = wcs && wcs->restwav > 0. ? wcs->restwav : 0.;
  if (restFrequency <= 0. && restWavelength > 0.)
    {
    restFrequency = SPEED_OF_LIGHT / restWavelength;
    }
  if (restWavelength <= 0. && restFrequency > 0.)
    {
    restWavelength = SPEED_OF_LIGHT / restFrequency;
    }
}

/// Spectral value (SI units of WCSLIB) of a type -> frequency (Hz)
bool SpectralToFrequency(const std::string& type, double value, double restFrequency, double restWavelength,
                         double& frequency)
{
  int stat[1] = {0};
  double wavelength = 0.;
  if (type == "FREQ")
    {
    frequency = value;
    return true;
    }
  if (type == "VRAD")
    {
    return restFrequency > 0. && !vradfreq(restFrequency, 1, 1, 1, &value, &frequency, stat) && !stat[0];
    }
  if (type == "VELO")
    {
    return restFrequency > 0. && !velofreq(restFrequency, 1, 1, 1, &value, &frequency, stat) && !stat[0];
    }
  if (type == "VOPT")
    {
    return restWavelength > 0. && !voptwave(restWavelength, 1, 1, 1, &value, &wavelength, stat) && !stat[0] &&
           !wavefreq(0., 1, 1, 1, &wavelength, &frequency, stat) && !stat[0];
    }
  if (type == "ZOPT")
    {
    return restWavelength > 0. && !zoptwave(restWavelength, 1, 1, 1, &value, &wavelength, stat) && !stat[0] &&
           !wavefreq(0., 1, 1, 1, &wavelength, &frequency, stat) && !stat[0];
    }
  if (type == "WAVE")
    {
    return !wavefreq(0., 1, 1, 1, &value, &frequency, stat) && !stat[0];
    }
  if (type == "AWAV")
    {
    return !awavfreq(0., 1, 1, 1, &value, &frequency, stat) && !stat[0];
    }
  return false;
}

/// Frequency (Hz) -> spectral value of a type
bool FrequencyToSpectral(const std::string& type, double frequency, double restFrequency, double restWavelength,
                         double& value)
{
  int stat[1] = {0};
  double wavelength = 0.;
  if (type == "FREQ")
    {
    value = frequency;
    return true;
    }
  if (type == "VRAD")
    {
    return restFrequency > 0. && !freqvrad(restFrequency, 1, 1, 1, &frequency, &value, stat) && !stat[0];
    }
  if (type == "VELO")
    {
    return restFrequency > 0. && !freqvelo(restFrequency, 1, 1, 1, &frequency, &value, stat) && !stat[0];
    }
  if (type == "VOPT")
    {
    return restWavelength > 0. && !freqwave(0., 1, 1, 1, &frequency, &wavelength, stat) && !stat[0] &&
           !wavevopt(restWavelength, 1, 1, 1, &wavelength, &value, stat) && !stat[0];
    }
  if (type == "ZOPT")
    {
    return restWavelength > 0. && !freqwave(0., 1, 1, 1, &frequency, &wavelength, stat) && !stat[0] &&
           !wavezopt(restWavelength, 1, 1, 1, &wavelength, &value, stat) && !stat[0];
    }
  if (type == "WAVE")
    {
    return !freqwave(0., 1, 1, 1, &frequency, &value, stat) && !stat[0];
    }
  if (type == "AWAV")
    {
    return !freqawav(0., 1, 1, 1, &frequency, &value, stat) && !stat[0];
    }
  return false;
}

/// Spectral axis of a WCS changed to a type (WCSLIB wcssptr; the spectral
/// step of a CD matrix moved to PC/CDELT first). False if not possible.
bool ChangeSpectralType(struct wcsprm* wcs, const std::string& type)
{
  if (!wcs || wcs->spec < 0)
    {
    return false;
    }
  if (SpectralCode(wcs->ctype[wcs->spec]) == type)
    {
    return true;
    }
  if ((wcs->altlin & 2) && !(wcs->altlin & 1))
    {
    vtkFITSReader::ConvertCDMatrixToPC(wcs);
    if (wcsset(wcs))
      {
      return false;
      }
    }
  int index = wcs->spec;
  char ctypeS[9];
  snprintf(ctypeS, sizeof(ctypeS), "%s-???", type.c_str());
  return !wcssptr(wcs, &index, ctypeS) && !wcsset(wcs);
}

/// A copy of a WCS (wcsprm allocated with calloc, released with FreeWCS)
struct wcsprm* CopyWCSStruct(const struct wcsprm* source)
{
  if (!source)
    {
    return nullptr;
    }
  struct wcsprm* copy = static_cast<struct wcsprm*>(calloc(1, sizeof(struct wcsprm)));
  copy->flag = -1;
  if (wcssub(1, source, nullptr, nullptr, copy) || wcsset(copy))
    {
    wcsfree(copy);
    free(copy);
    return nullptr;
    }
  return copy;
}

void FreeWCSStruct(struct wcsprm* wcs)
{
  if (wcs)
    {
    wcsfree(wcs);
    free(wcs);
    }
}

/// CTYPE codes of the celestial axes, RADESYS and EQUINOX of a frame
void CelestialAxisCodes(int frame, const char*& longitude, const char*& latitude, const char*& radesys,
                        double& equinox)
{
  longitude = "RA";
  latitude = "DEC";
  radesys = nullptr;
  equinox = 0.;
  switch (frame)
    {
    case vtkAstroFrames::ICRS:
      radesys = "ICRS";
      break;
    case vtkAstroFrames::FK5:
      radesys = "FK5";
      equinox = 2000.;
      break;
    case vtkAstroFrames::FK4:
      radesys = "FK4";
      equinox = 1950.;
      break;
    case vtkAstroFrames::Galactic:
      longitude = "GLON";
      latitude = "GLAT";
      break;
    case vtkAstroFrames::Supergalactic:
      longitude = "SLON";
      latitude = "SLAT";
      break;
    case vtkAstroFrames::Ecliptic:
      longitude = "ELON";
      latitude = "ELAT";
      equinox = 2000.;
      break;
    default:
      break;
    }
}

/// Decimal degrees: precision > 0 (readouts) precision + 3 decimals; 0 the
/// shortest form, up to 6 decimals
std::string DecimalDegreesString(double value, int precision)
{
  std::ostringstream stream;
  stream.setf(std::ios::fixed, std::ios::floatfield);
  stream.precision(precision > 0 ? precision + 3 : 6);
  stream << value;
  std::string text = stream.str();
  if (precision <= 0 && text.find('.') != std::string::npos)
    {
    text.erase(text.find_last_not_of('0') + 1);
    if (!text.empty() && text.back() == '.')
      {
      text.pop_back();
      }
    }
  if (text == "-0")
    {
    text = "0";
    }
  return text + "°";
}

/// The three fields of a sexagesimal value, rounded to the decimals shown
/// (never 60 seconds or minutes); the sign is the one of the rounded value
struct SexagesimalFields
{
  bool Negative{false};
  long long First{0};
  int Second{0};
  double Third{0.};
};

SexagesimalFields ToSexagesimal(double value, int precision)
{
  const long long scale = static_cast<long long>(std::llround(pow(10., precision)));
  long long units = std::llround(fabs(value) * 3600. * scale);
  SexagesimalFields fields;
  fields.Negative = value < 0. && units != 0;
  fields.First = units / (3600 * scale);
  units -= fields.First * 3600 * scale;
  fields.Second = static_cast<int>(units / (60 * scale));
  units -= fields.Second * 60 * scale;
  fields.Third = static_cast<double>(units) / scale;
  return fields;
}

/// Text of a sexagesimal value: the leading fields that are the same as in the
/// previous values are left out (previous[1] < 0: no previous value, all the
/// fields are shown), and the fields after numberOfFields. The sign belongs to
/// the first field (-0 and 0 are different). The fields of the value (the
/// first one with its sign) are written in output.
std::string SexagesimalString(double value, bool hours, int precision, int numberOfFields,
                              const double previous[3], double output[3], bool additionalSpace)
{
  precision = std::min(std::max(precision, 0), 9);
  SexagesimalFields fields = ToSexagesimal(hours ? value / 15. : value, precision);
  if (hours && fields.First >= 24)
    {
    // (e.g. 23h 59m 59.99s rounded)
    fields.First -= 24;
    }
  const double first = fields.Negative ? -static_cast<double>(fields.First) : static_cast<double>(fields.First);
  const bool noPrevious = previous[1] < 0.;
  const bool showFirst = noPrevious || previous[0] != first || std::signbit(previous[0]) != fields.Negative;
  const bool showSecond = numberOfFields > 1 && (showFirst || previous[1] != fields.Second || numberOfFields == 2);
  output[0] = first;
  output[1] = fields.Second;
  output[2] = fields.Third;

  std::ostringstream text;
  text.setf(std::ios::fixed, std::ios::floatfield);
  if (showFirst || numberOfFields == 1)
    {
    text << (fields.Negative ? "-" : "") << fields.First << (hours ? "h" : "\u00B0");
    }
  else if (additionalSpace)
    {
    text << "  ";
    }
  if (showSecond)
    {
    text << " " << std::setw(2) << fields.Second << (hours ? "m" : "'");
    }
  else if (additionalSpace && numberOfFields > 2)
    {
    text << "   ";
    }
  if (numberOfFields > 2)
    {
    text << " " << std::setw(precision > 0 ? precision + 3 : 2) << std::setprecision(precision) << fields.Third
         << (hours ? "s" : "\"");
    }
  return text.str();
}

/// Decimals needed to write the multiples of a step (1, 2, 5 x 10^n)
int DecimalsOfStep(double step)
{
  return step > 0. && step < 1. ? std::min(12, static_cast<int>(std::ceil(-log10(step) - 1.E-6))) : 0;
}

/// The step of a list closest to a length, in proportion
double ClosestStep(double length, const std::vector<double>& steps)
{
  double closest = 0., distance = std::numeric_limits<double>::max();
  for (double step : steps)
    {
    const double difference = fabs(log(length / step));
    if (difference < distance)
      {
      distance = difference;
      closest = step;
      }
    }
  return closest;
}

/// A round step close to a length: 1, 2, 5 x 10^n
double RoundTickStep(double length)
{
  const double power = pow(10., floor(log10(length)));
  return ClosestStep(length, {power, 2. * power, 5. * power, 10. * power});
}

/// A round step close to a length of more than one hour or degree: the ones
/// that divide the circle
double CircleTickStep(double length, bool hours)
{
  return hours ? ClosestStep(length, {1., 2., 3., 6., 12.}) :
    ClosestStep(length, {1., 2., 5., 10., 15., 30., 45., 90.});
}

/// A round step close to a length, in degrees or hours: 1, 2, 5, 10, 15, 20,
/// 30 seconds or minutes; 1, 2, 5 x 10^n for fractions of a second
double SexagesimalTickStep(double length, bool hours)
{
  const double seconds = length * 3600.;
  if (seconds < 1.)
    {
    return RoundTickStep(seconds) / 3600.;
    }
  if (length > 1.)
    {
    return CircleTickStep(length, hours);
    }
  std::vector<double> steps;
  for (double unit : {1., 60.})
    {
    for (double step : {1., 2., 5., 10., 15., 20., 30.})
      {
      steps.push_back(unit * step);
      }
    }
  steps.push_back(3600.);
  return ClosestStep(seconds, steps) / 3600.;
}

bool HasDisplayHint(vtkMRMLUnitNode* node, const char* hint)
{
  const char* nodeHint = node ? node->GetAttribute("DisplayHint") : nullptr;
  return nodeHint && !strcmp(nodeHint, hint);
}

/// A round step (1, 2, 5 x 10^n) for the axis labels in decimal degrees
double DecimalTickStep(double length)
{
  if (!(length > 0.))
    {
    return 0.;
    }
  if (length > 5.)
    {
    return CircleTickStep(length, false);
    }
  const double power = pow(10., floor(log10(length)));
  const double mantissa = length / power;
  const double rounded = mantissa <= 1. ? 1. : (mantissa <= 2. ? 2. : (mantissa <= 5. ? 5. : 10.));
  return rounded * power;
}
} // end of anonymous namespace

//----------------------------------------------------------------------------
void vtkMRMLAstroVolumeDisplayNode::SetDisplaySkyFrame(int frame)
{
  if (frame != vtkMRMLAstroVolumeDisplayNode::AsInFile && frame != vtkAstroFrames::ICRS &&
      frame != vtkAstroFrames::FK5 && frame != vtkAstroFrames::FK4 && frame != vtkAstroFrames::Galactic &&
      frame != vtkAstroFrames::Supergalactic && frame != vtkAstroFrames::Ecliptic)
    {
    return;
    }
  if (this->DisplaySkyFrame != frame)
    {
    this->DisplaySkyFrame = frame;
    this->Modified();
    }
}

//----------------------------------------------------------------------------
int vtkMRMLAstroVolumeDisplayNode::GetDisplaySkyFrame()
{
  return this->DisplaySkyFrame;
}

//----------------------------------------------------------------------------
void vtkMRMLAstroVolumeDisplayNode::SetDisplaySexagesimal(bool sexagesimal)
{
  if (this->DisplaySexagesimal != sexagesimal)
    {
    this->DisplaySexagesimal = sexagesimal;
    this->Modified();
    }
}

//----------------------------------------------------------------------------
bool vtkMRMLAstroVolumeDisplayNode::GetDisplaySexagesimal()
{
  return this->DisplaySexagesimal;
}

//----------------------------------------------------------------------------
void vtkMRMLAstroVolumeDisplayNode::SetDisplaySpectralAxis(int option)
{
  if (option < vtkMRMLAstroVolumeDisplayNode::SpectralAxisAsInFile ||
      option > vtkMRMLAstroVolumeDisplayNode::SpectralAxisOpticalVelocity)
    {
    return;
    }
  if (this->DisplaySpectralAxis != option)
    {
    this->DisplaySpectralAxis = option;
    this->Modified();
    }
}

//----------------------------------------------------------------------------
int vtkMRMLAstroVolumeDisplayNode::GetDisplaySpectralAxis()
{
  return this->DisplaySpectralAxis;
}

//----------------------------------------------------------------------------
void vtkMRMLAstroVolumeDisplayNode::SetDisplaySpectralFrame(int frame)
{
  if (frame != vtkMRMLAstroVolumeDisplayNode::AsInFile &&
      (frame < vtkAstroFrames::Topocentric || frame > vtkAstroFrames::Galactocentric))
    {
    return;
    }
  if (this->DisplaySpectralFrame != frame)
    {
    this->DisplaySpectralFrame = frame;
    this->Modified();
    }
}

//----------------------------------------------------------------------------
int vtkMRMLAstroVolumeDisplayNode::GetDisplaySpectralFrame()
{
  return this->DisplaySpectralFrame;
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeDisplayNode::GetFileSpectralType()
{
  if (!this->WCS || this->WCS->spec < 0)
    {
    return std::string();
    }
  // the spectral axis of the data after loading (the reader converts e.g.
  // FREQ to VRAD) and the one of the file (vtkMRMLAstroVolumeStorageNode)
  vtkMRMLVolumeNode* volume = this->GetVolumeNode();
  const char* converted = volume ? volume->GetAttribute("FITSConverted.CTYPE3") : nullptr;
  const char* original = volume ? volume->GetAttribute("FITSOriginal.CTYPE3") : nullptr;
  const std::string readerType = converted ? SpectralCode(converted) : SpectralCode(this->WCS->ctype[this->WCS->spec]);
  if (!original)
    {
    return readerType;
    }
  std::string fileType = original;
  fileType.erase(0, fileType.find_first_not_of(" '"));
  std::transform(fileType.begin(), fileType.end(), fileType.begin(), ::toupper);
  // AIPS convention (VELO-LSR, FELO-HEL...): the velocity definition the
  // reader translated it to
  if (fileType.size() >= 8 && fileType[4] == '-' &&
      (fileType.compare(0, 4, "VELO") == 0 || fileType.compare(0, 4, "FELO") == 0))
    {
    const std::string suffix = fileType.substr(5, 3);
    if (suffix == "LSR" || suffix == "HEL" || suffix == "OBS")
      {
      return readerType;
      }
    }
  const std::string code = SpectralCode(fileType.c_str());
  return IsDisplaySpectralType(code) ? code : readerType;
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeDisplayNode::GetSkyFrameUnavailableReason(int frame)
{
  if (frame == vtkMRMLAstroVolumeDisplayNode::AsInFile)
    {
    return std::string();
    }
  if (!this->WCS || !this->Space || strcmp(this->Space, "WCS") || this->WCS->lng < 0 || this->WCS->lat < 0)
    {
    return "no celestial axes";
    }
  double equinox = 0.;
  if (CelestialFrameOf(this->WCS, equinox) == vtkAstroFrames::CelestialUnknown)
    {
    return "celestial frame of the file not supported";
    }
  return std::string();
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeDisplayNode::GetSpectralAxisUnavailableReason(int option)
{
  if (!this->WCS || !this->Space || strcmp(this->Space, "WCS") || this->WCS->spec < 0)
    {
    return "no spectral axis";
    }
  if (option == vtkMRMLAstroVolumeDisplayNode::SpectralAxisAsInFile)
    {
    return std::string();
    }
  if (option != vtkMRMLAstroVolumeDisplayNode::SpectralAxisFrequency && this->IsWavelengthAxis())
    {
    return "no rest wavelength: set the line";
    }
  const std::string type = option == vtkMRMLAstroVolumeDisplayNode::SpectralAxisFrequency ? "FREQ" :
    (option == vtkMRMLAstroVolumeDisplayNode::SpectralAxisRadioVelocity ? "VRAD" : "VOPT");
  struct wcsprm* trial = CopyWCSStruct(this->WCS);
  const bool possible = trial && ChangeSpectralType(trial, type);
  FreeWCSStruct(trial);
  return possible ? std::string() : "spectral axis not convertible (rest frequency?)";
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeDisplayNode::GetSpectralFrameUnavailableReason(int frame)
{
  if (!this->WCS || !this->Space || strcmp(this->Space, "WCS") || this->WCS->spec < 0)
    {
    return "no spectral axis";
    }
  if (frame == vtkMRMLAstroVolumeDisplayNode::AsInFile)
    {
    return std::string();
    }
  const int fileFrame = vtkAstroFrames::GetSpectralFrame(this->WCS->specsys);
  if (fileFrame == vtkAstroFrames::SpectralUnknown)
    {
    return "no spectral frame in the file (SPECSYS)";
    }
  if (fileFrame == frame)
    {
    return std::string();
    }
  double equinox = 0.;
  const int celestial = CelestialFrameOf(this->WCS, equinox);
  if (celestial == vtkAstroFrames::CelestialUnknown)
    {
    return "no sky position";
    }
  double direction[2] = {0., 0.}, frequency = 0.;
  const double mjd = ObservationMJD(this->WCS);
  if (!vtkAstroFrames::ConvertCelestial(this->WCS->crval[this->WCS->lng], this->WCS->crval[this->WCS->lat],
                                        celestial, equinox, vtkAstroFrames::ICRS, 0., mjd, direction) ||
      !vtkAstroFrames::ConvertFrequency(1.e9, fileFrame, frame, direction[0], direction[1], mjd,
                                        this->WCS->obsgeo, frequency))
    {
    return "no date or position of the observation (MJD-OBS, OBSGEO)";
    }
  return std::string();
}

//----------------------------------------------------------------------------
bool vtkMRMLAstroVolumeDisplayNode::UpdateDisplayWCS()
{
  if (!this->WCS || !this->Space || strcmp(this->Space, "WCS") || this->WCS->naxis < 1)
    {
    this->DisplayWCSValid = false;
    return false;
    }
  // (the options are members: they change the time of the node)
  if (this->DisplayWCS && this->DisplayWCSNodeTime == this->GetMTime())
    {
    return this->DisplayWCSValid;
    }
  this->DisplayWCSNodeTime = this->GetMTime();
  this->DisplayFromSpectralFrame = -1;
  this->DisplayToSpectralFrame = -1;
  this->DisplayFromSkyFrame = -1;
  this->DisplayToSkyFrame = -1;

  FreeWCSStruct(this->DisplayWCS);
  this->DisplayWCS = CopyWCSStruct(this->WCS);
  this->DisplayWCSValid = this->DisplayWCS != nullptr;
  if (!this->DisplayWCSValid)
    {
    return false;
    }

  // sky frame: the display WCS is a rotation of the celestial coordinates
  // (WCSLIB wcsccs, the poles of the two frames from vtkAstroFrames: the
  // names and the types of the axes); the coordinates of each point are
  // converted exactly by GetDisplayWorld (vtkAstroFrames: e.g. the E-terms
  // of aberration of FK4, not a rotation)
  const int skyFrame = this->DisplaySkyFrame;
  if (skyFrame != vtkMRMLAstroVolumeDisplayNode::AsInFile && this->GetSkyFrameUnavailableReason(skyFrame).empty())
    {
    double fromEquinox = 0.;
    const int fromFrame = CelestialFrameOf(this->WCS, fromEquinox);
    const char *longitude = nullptr, *latitude = nullptr, *radesys = nullptr;
    double toEquinox = 0.;
    CelestialAxisCodes(skyFrame, longitude, latitude, radesys, toEquinox);
    const bool sameFrame = fromFrame == skyFrame &&
      (fromEquinox == toEquinox || skyFrame == vtkAstroFrames::ICRS || skyFrame == vtkAstroFrames::Galactic ||
       skyFrame == vtkAstroFrames::Supergalactic);
    double pole1In2[2] = {0., 0.}, pole2In1[2] = {0., 0.};
    const double epoch = ObservationMJD(this->WCS);
    if (!sameFrame &&
        vtkAstroFrames::ConvertCelestial(0., 90., fromFrame, fromEquinox, skyFrame, toEquinox, epoch, pole1In2) &&
        vtkAstroFrames::ConvertCelestial(0., 90., skyFrame, toEquinox, fromFrame, fromEquinox, epoch, pole2In1))
      {
      struct wcsprm* rotated = CopyWCSStruct(this->DisplayWCS);
      if (rotated && !wcsccs(rotated, pole1In2[0], pole1In2[1], pole2In1[0], longitude, latitude, radesys,
                             toEquinox, nullptr))
        {
        FreeWCSStruct(this->DisplayWCS);
        this->DisplayWCS = rotated;
        this->DisplayFromSkyFrame = fromFrame;
        this->DisplayFromSkyEquinox = fromEquinox;
        this->DisplayToSkyFrame = skyFrame;
        this->DisplayToSkyEquinox = toEquinox;
        this->DisplaySkyEpoch = epoch;
        }
      else
        {
        FreeWCSStruct(rotated);
        vtkWarningMacro("UpdateDisplayWCS: the celestial coordinates could not be shown in the "
                        << vtkAstroFrames::GetCelestialFrameName(skyFrame) << " frame.");
        }
      }
    }

  // spectral axis (WCSLIB wcssptr)
  if (this->DisplayWCS->spec >= 0)
    {
    std::string type;
    switch (this->DisplaySpectralAxis)
      {
      case vtkMRMLAstroVolumeDisplayNode::SpectralAxisFrequency: type = "FREQ"; break;
      case vtkMRMLAstroVolumeDisplayNode::SpectralAxisRadioVelocity: type = "VRAD"; break;
      case vtkMRMLAstroVolumeDisplayNode::SpectralAxisOpticalVelocity: type = "VOPT"; break;
      default: type = this->GetFileSpectralType(); break;
      }
    if (!type.empty() && type != SpectralCode(this->DisplayWCS->ctype[this->DisplayWCS->spec]) &&
        (this->DisplaySpectralAxis == vtkMRMLAstroVolumeDisplayNode::SpectralAxisAsInFile ||
         this->GetSpectralAxisUnavailableReason(this->DisplaySpectralAxis).empty()))
      {
      struct wcsprm* converted = CopyWCSStruct(this->DisplayWCS);
      if (converted && ChangeSpectralType(converted, type))
        {
        FreeWCSStruct(this->DisplayWCS);
        this->DisplayWCS = converted;
        }
      else
        {
        FreeWCSStruct(converted);
        }
      }
    }

  // spectral reference frame: converted per position (GetDisplayWorld)
  const int spectralFrame = this->DisplaySpectralFrame;
  if (this->DisplayWCS->spec >= 0 && spectralFrame != vtkMRMLAstroVolumeDisplayNode::AsInFile &&
      this->GetSpectralFrameUnavailableReason(spectralFrame).empty())
    {
    const int fileFrame = vtkAstroFrames::GetSpectralFrame(this->WCS->specsys);
    if (fileFrame != spectralFrame)
      {
      this->DisplayFromSpectralFrame = fileFrame;
      this->DisplayToSpectralFrame = spectralFrame;
      }
    snprintf(this->DisplayWCS->specsys, 72, "%s", vtkAstroFrames::GetSpectralFrameName(spectralFrame));
    }
  return true;
}

//----------------------------------------------------------------------------
struct wcsprm* vtkMRMLAstroVolumeDisplayNode::GetDisplayWCSStruct()
{
  return this->UpdateDisplayWCS() ? this->DisplayWCS : nullptr;
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeDisplayNode::GetDisplayCoordinatesKey()
{
  std::ostringstream key;
  key.precision(17);
  const std::string quantity = this->GetDisplaySpectralQuantity();
  key << (this->Space ? this->Space : "") << "|" << this->DisplaySkyFrame << "|" << this->DisplaySexagesimal << "|"
      << this->DisplaySpectralAxis << "|" << this->DisplaySpectralFrame << "|" << quantity;
  // the unit of the values (settings of the units of 3D Slicer)
  vtkMRMLSelectionNode* selectionNode = this->GetScene() ? vtkMRMLSelectionNode::SafeDownCast(
    this->GetScene()->GetNodeByID("vtkMRMLSelectionNodeSingleton")) : nullptr;
  vtkMRMLUnitNode* unitNode = selectionNode ? selectionNode->GetUnitNode(quantity.c_str()) : nullptr;
  if (unitNode)
    {
    key << "|" << (unitNode->GetPrefix() ? unitNode->GetPrefix() : "") << "|"
        << (unitNode->GetSuffix() ? unitNode->GetSuffix() : "") << "|" << unitNode->GetDisplayCoefficient() << "|"
        << unitNode->GetDisplayOffset() << "|" << unitNode->GetPrecision();
    }
  if (!this->UpdateDisplayWCS())
    {
    return key.str();
    }
  key << "|" << this->DisplayFromSkyFrame << "|" << this->DisplayFromSkyEquinox << "|" << this->DisplayToSkyFrame
      << "|" << this->DisplayToSkyEquinox << "|" << this->DisplaySkyEpoch << "|" << this->DisplayFromSpectralFrame
      << "|" << this->DisplayToSpectralFrame;
  for (const struct wcsprm* wcs : {this->WCS, this->DisplayWCS})
    {
    for (int axis = 0; axis < wcs->naxis; axis++)
      {
      key << "|" << wcs->ctype[axis] << "|" << wcs->cunit[axis] << "|" << wcs->crval[axis] << "|" << wcs->crpix[axis]
          << "|" << wcs->cdelt[axis];
      for (int other = 0; other < wcs->naxis; other++)
        {
        key << "|" << wcs->pc[axis * wcs->naxis + other];
        }
      }
    for (int index = 0; index < wcs->npv; index++)
      {
      key << "|" << wcs->pv[index].i << "," << wcs->pv[index].m << "," << wcs->pv[index].value;
      }
    key << "|" << wcs->lonpole << "|" << wcs->latpole << "|" << wcs->restfrq << "|" << wcs->restwav << "|"
        << wcs->radesys << "|" << wcs->equinox << "|" << wcs->specsys << "|" << wcs->mjdobs << "|" << wcs->mjdavg;
    for (int index = 0; index < 3; index++)
      {
      key << "|" << wcs->obsgeo[index];
      }
    }
  return key.str();
}

//----------------------------------------------------------------------------
bool vtkMRMLAstroVolumeDisplayNode::ConvertDisplaySpectralFrame(double& spectral, double longitude, double latitude)
{
  double equinox = 0.;
  const int celestial = CelestialFrameOf(this->WCS, equinox);
  const double mjd = ObservationMJD(this->WCS);
  double direction[2] = {0., 0.};
  if (!std::isfinite(spectral) ||
      !vtkAstroFrames::ConvertCelestial(longitude, latitude, celestial, equinox, vtkAstroFrames::ICRS, 0., mjd,
                                        direction))
    {
    return false;
    }
  const std::string type = SpectralCode(this->DisplayWCS->ctype[this->DisplayWCS->spec]);
  double restFrequency = 0., restWavelength = 0.;
  RestFrequencyAndWavelength(this->DisplayWCS, restFrequency, restWavelength);
  double frequency = 0., converted = 0.;
  if (!SpectralToFrequency(type, spectral, restFrequency, restWavelength, frequency) ||
      !vtkAstroFrames::ConvertFrequency(frequency, this->DisplayFromSpectralFrame, this->DisplayToSpectralFrame,
                                        direction[0], direction[1], mjd, this->WCS->obsgeo, converted) ||
      !FrequencyToSpectral(type, converted, restFrequency, restWavelength, spectral))
    {
    return false;
    }
  return true;
}

//----------------------------------------------------------------------------
bool vtkMRMLAstroVolumeDisplayNode::GetDisplayWorld(int numberOfPoints, const double* pixel,
                                                    double* world, int* stat)
{
  if (numberOfPoints <= 0 || !pixel || !world || !stat || !this->UpdateDisplayWCS())
    {
    return false;
    }
  const int naxis = this->DisplayWCS->naxis;
  if (naxis > 4)
    {
    return false;
    }
  std::vector<double> imgcrd(numberOfPoints * 4, 0.), phi(numberOfPoints, 0.), theta(numberOfPoints, 0.);
  std::fill(world, world + numberOfPoints * 4, 0.);
  // points outside the domain of the projection have stat != 0 (not an error)
  const int status = wcsp2s(this->DisplayWCS, numberOfPoints, 4, pixel, imgcrd.data(), phi.data(),
                            theta.data(), world, stat);
  if (status && status != WCSERR_BAD_PIX)
    {
    return false;
    }
  const int spec = this->DisplayWCS->spec;
  std::vector<double> data;
  std::vector<int> dataStat;
  const bool spectralConversion = this->DisplayFromSpectralFrame >= 0 && spec >= 0 && spec < 4;
  const bool skyConversion = this->DisplayToSkyFrame >= 0 && this->WCS->lng >= 0 && this->WCS->lat >= 0 &&
                             this->DisplayWCS->lng == this->WCS->lng && this->DisplayWCS->lat == this->WCS->lat;
  if (spectralConversion || skyConversion)
    {
    // the direction of each point from the WCS of the data
    data.assign(numberOfPoints * 4, 0.);
    dataStat.assign(numberOfPoints, 0);
    const int dataStatus = wcsp2s(this->WCS, numberOfPoints, 4, pixel, imgcrd.data(), phi.data(),
                                  theta.data(), data.data(), dataStat.data());
    if (dataStatus && dataStatus != WCSERR_BAD_PIX)
      {
      data.clear();
      }
    }
  for (int point = 0; point < numberOfPoints; point++)
    {
    bool valid = stat[point] == 0;
    const bool direction = !data.empty() && !dataStat[point];
    if (valid && skyConversion)
      {
      double converted[2] = {0., 0.};
      valid = direction &&
        vtkAstroFrames::ConvertCelestial(data[point * 4 + this->WCS->lng], data[point * 4 + this->WCS->lat],
                                         this->DisplayFromSkyFrame, this->DisplayFromSkyEquinox,
                                         this->DisplayToSkyFrame, this->DisplayToSkyEquinox, this->DisplaySkyEpoch,
                                         converted);
      if (valid)
        {
        world[point * 4 + this->WCS->lng] = converted[0];
        world[point * 4 + this->WCS->lat] = converted[1];
        }
      }
    if (valid && spectralConversion)
      {
      valid = direction &&
        this->ConvertDisplaySpectralFrame(world[point * 4 + spec], data[point * 4 + this->WCS->lng],
                                          data[point * 4 + this->WCS->lat]);
      }
    if (!valid)
      {
      // (the spectral coordinate has a value outside the projection of the sky
      // too, unless its conversion depends on the direction)
      const bool withSpectral = spec >= 0 && spec < 4 && !spectralConversion && !(stat[point] & (1 << spec));
      const double spectral = withSpectral ? world[point * 4 + spec] : 0.;
      stat[point] = stat[point] ? stat[point] : 1;
      for (int axis = 0; axis < 4; axis++)
        {
        world[point * 4 + axis] = std::numeric_limits<double>::quiet_NaN();
        }
      if (withSpectral)
        {
        world[point * 4 + spec] = spectral;
        }
      }
    }
  return true;
}

//----------------------------------------------------------------------------
bool vtkMRMLAstroVolumeDisplayNode::GetDisplaySpace(const double ijk[3], double world[3])
{
  // IJK (voxel centers from 0) to FITS pixel coordinates (from 1)
  double pixel[4] = {ijk[0] + 1., ijk[1] + 1., ijk[2] + 1., 1.}, displayWorld[4] = {0., 0., 0., 0.};
  int stat[1] = {0};
  if (!this->GetDisplayWorld(1, pixel, displayWorld, stat) || stat[0])
    {
    return false;
    }
  std::copy(displayWorld, displayWorld + 3, world);
  return true;
}

//----------------------------------------------------------------------------
bool vtkMRMLAstroVolumeDisplayNode::AreSkyAxesSwapped(const double ijk[3])
{
  if (!this->UpdateDisplayWCS() || this->DisplayWCS->lng != 0 || this->DisplayWCS->lat != 1)
    {
    return false;
    }
  // the change of the longitude and of the latitude along the two axes (over a
  // voxel): both have the same factor cos(latitude) in the comparison
  double change[2][2] = {{0., 0.}, {0., 0.}};
  for (int axis = 0; axis < 2; axis++)
    {
    double before[3] = {ijk[0], ijk[1], ijk[2]}, after[3] = {ijk[0], ijk[1], ijk[2]};
    double beforeWorld[3] = {0., 0., 0.}, afterWorld[3] = {0., 0., 0.};
    before[axis] -= 0.5;
    after[axis] += 0.5;
    if (!this->GetDisplaySpace(before, beforeWorld) || !this->GetDisplaySpace(after, afterWorld))
      {
      return false;
      }
    change[axis][0] = afterWorld[0] - beforeWorld[0];
    change[axis][0] -= 360. * std::round(change[axis][0] / 360.);
    change[axis][1] = afterWorld[1] - beforeWorld[1];
    }
  // (45 degrees: not swapped, whatever the rounding)
  return fabs(change[0][1] * change[1][0]) > (1. + 1.E-6) * fabs(change[0][0] * change[1][1]);
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeDisplayNode::GetDisplaySpectralType()
{
  struct wcsprm* wcs = this->GetDisplayWCSStruct();
  return wcs && wcs->spec >= 0 ? SpectralCode(wcs->ctype[wcs->spec]) : std::string();
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeDisplayNode::GetDisplaySpectralQuantity()
{
  const std::string type = this->GetDisplaySpectralType();
  if (type == "FREQ")
    {
    return "frequency";
    }
  if (type == "WAVE" || type == "AWAV")
    {
    return "wavelength";
    }
  if (type == "VRAD" || type == "VOPT" || type == "VELO")
    {
    return "velocity";
    }
  // no spectral axis in the WCS (e.g. PV diagrams: the spectral axis is in
  // the attributes) or other types: as the data
  return this->SpaceQuantities->GetValue(2);
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeDisplayNode::GetDisplaySpectralFrameName()
{
  struct wcsprm* wcs = this->GetDisplayWCSStruct();
  if (!wcs)
    {
    return std::string();
    }
  std::string frame = wcs->specsys;
  frame.erase(frame.find_last_not_of(' ') + 1);
  return frame;
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeDisplayNode::AddDisplaySpectralInfoToStringZ(std::string value)
{
  const std::string type = this->GetDisplaySpectralType();
  if (type.empty())
    {
    return value;
    }
  const std::string frame = this->GetDisplaySpectralFrameName();
  return value + " (" + type + (frame.empty() ? std::string() : ", " + frame) + ")";
}

//----------------------------------------------------------------------------
double vtkMRMLAstroVolumeDisplayNode::GetFirstWcsTickAxis(const double worldA,
                                                          const double worldB,
                                                          const double wcsStep,
                                                          vtkMRMLUnitNode *node)
{
  if(!node)
    {
    return 0.;
    }

  double temp;

  if(worldA < worldB)
    {
    temp = worldA;
    }
  else
    {
    temp = worldB;
    }

  return temp - fmod(temp, wcsStep) - wcsStep;
}

//----------------------------------------------------------------------------
double vtkMRMLAstroVolumeDisplayNode::GetFirstWcsTickAxisX(const double worldA,
                                                           const double worldB,
                                                           const double wcsStep)
{
  vtkMRMLSelectionNode* selectionNode =  vtkMRMLSelectionNode::SafeDownCast(
              this->GetScene()->GetNodeByID("vtkMRMLSelectionNodeSingleton"));
  if (selectionNode)
    {
    // sexagesimal right ascension in hours; the other longitudes and the
    // decimal format in degrees
    vtkMRMLUnitNode* unitNode = selectionNode->GetUnitNode(
      this->DisplaySexagesimal && this->IsLongitudeRightAscension() ? "time" : "length");
    return vtkMRMLAstroVolumeDisplayNode::GetFirstWcsTickAxis(worldA, worldB, wcsStep, unitNode);
    }
  return 0.;
}

//----------------------------------------------------------------------------
double vtkMRMLAstroVolumeDisplayNode::GetFirstWcsTickAxisY(const double worldA,
                                                           const double worldB,
                                                           const double wcsStep)
{
  vtkMRMLSelectionNode* selectionNode =  vtkMRMLSelectionNode::SafeDownCast(
              this->GetScene()->GetNodeByID("vtkMRMLSelectionNodeSingleton"));
  if (selectionNode)
    {
    vtkMRMLUnitNode* unitNode = selectionNode->GetUnitNode(this->SpaceQuantities->GetValue(1).c_str());
    return vtkMRMLAstroVolumeDisplayNode::GetFirstWcsTickAxis(worldA, worldB, wcsStep, unitNode);
    }
  return 0.;
}

//----------------------------------------------------------------------------
double vtkMRMLAstroVolumeDisplayNode::GetFirstWcsTickAxisZ(const double worldA,
                                                           const double worldB,
                                                           const double wcsStep)
{
  vtkMRMLSelectionNode* selectionNode =  vtkMRMLSelectionNode::SafeDownCast(
              this->GetScene()->GetNodeByID("vtkMRMLSelectionNodeSingleton"));
  if (selectionNode)
    {
    // wavelengths have no unit node: the ticks are rounded as velocities
    // (plain numbers, in the units of the WCS)
    const std::string displayQuantity = this->GetDisplaySpectralQuantity();
    const std::string quantity = displayQuantity == "wavelength" ? std::string("velocity") : displayQuantity;
    vtkMRMLUnitNode* unitNode = selectionNode->GetUnitNode(quantity.c_str());
    return vtkMRMLAstroVolumeDisplayNode::GetFirstWcsTickAxis(worldA, worldB, wcsStep, unitNode);
    }
  return 0.;
}

//----------------------------------------------------------------------------
double vtkMRMLAstroVolumeDisplayNode::GetWcsTickStepAxis(const double wcsLength,
                                                          int* numberOfPoints,
                                                          vtkMRMLUnitNode *node)
{
  if (!node || !(wcsLength > 0.) || *numberOfPoints <= 0)
    {
    return 0.;
    }

  const double length = wcsLength / *numberOfPoints;
  *numberOfPoints += 3;
  if (HasDisplayHint(node, "hoursAsMinutesSeconds"))
    {
    return SexagesimalTickStep(length / 15., true) * 15.;
    }
  if (HasDisplayHint(node, "DegreeAsArcMinutesArcSeconds"))
    {
    return SexagesimalTickStep(length, false);
    }
  return RoundTickStep(length);
}

//----------------------------------------------------------------------------
double vtkMRMLAstroVolumeDisplayNode::GetWcsTickStepAxisX(const double wcsLength,
                                                          int* numberOfPoints)
{
  vtkMRMLSelectionNode* selectionNode =  vtkMRMLSelectionNode::SafeDownCast(
              this->GetScene()->GetNodeByID("vtkMRMLSelectionNodeSingleton"));
  if (!this->DisplaySexagesimal)
    {
    // decimal degrees: 1, 2, 5 x 10^n
    const int requested = std::max(1, *numberOfPoints);
    *numberOfPoints = requested + 3;
    return DecimalTickStep(wcsLength / requested);
    }
  if (selectionNode)
    {
    // sexagesimal right ascension in hours, the other longitudes in degrees
    vtkMRMLUnitNode* unitNode = selectionNode->GetUnitNode(this->IsLongitudeRightAscension() ? "time" : "length");
    return vtkMRMLAstroVolumeDisplayNode::GetWcsTickStepAxis(wcsLength, numberOfPoints, unitNode);
    }
  return 0.;
}

//----------------------------------------------------------------------------
double vtkMRMLAstroVolumeDisplayNode::GetWcsTickStepAxisY(const double wcsLength,
                                                          int* numberOfPoints)
{
  vtkMRMLSelectionNode* selectionNode =  vtkMRMLSelectionNode::SafeDownCast(
              this->GetScene()->GetNodeByID("vtkMRMLSelectionNodeSingleton"));
  if (!this->DisplaySexagesimal)
    {
    // decimal degrees: 1, 2, 5 x 10^n
    const int requested = std::max(1, *numberOfPoints);
    *numberOfPoints = requested + 3;
    return DecimalTickStep(wcsLength / requested);
    }
  if (selectionNode)
    {
    vtkMRMLUnitNode* unitNode = selectionNode->GetUnitNode(this->SpaceQuantities->GetValue(1).c_str());
    return vtkMRMLAstroVolumeDisplayNode::GetWcsTickStepAxis(wcsLength, numberOfPoints, unitNode);
    }
  return 0.;
}

//----------------------------------------------------------------------------
double vtkMRMLAstroVolumeDisplayNode::GetWcsTickStepAxisZ(const double wcsLength,
                                                          int* numberOfPoints)
{
  vtkMRMLSelectionNode* selectionNode =  vtkMRMLSelectionNode::SafeDownCast(
              this->GetScene()->GetNodeByID("vtkMRMLSelectionNodeSingleton"));
  if (selectionNode)
    {
    const std::string displayQuantity = this->GetDisplaySpectralQuantity();
    const std::string quantity = displayQuantity == "wavelength" ? std::string("velocity") : displayQuantity;
    vtkMRMLUnitNode* unitNode = selectionNode->GetUnitNode(quantity.c_str());
    return vtkMRMLAstroVolumeDisplayNode::GetWcsTickStepAxis(wcsLength, numberOfPoints, unitNode);
    }
  return 0.;
}

//----------------------------------------------------------------------------
void vtkMRMLAstroVolumeDisplayNode::ReadXMLAttributes(const char** atts)
{
  Superclass::ReadXMLAttributes(atts);

  const char* attName;
  const char* attValue;

  while (*atts != nullptr)
    {
    attName = *(atts++);
    attValue = *(atts++);

    if (!strcmp(attName, "FitSlices"))
      {
      this->FitSlices = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "DisplaySkyFrame"))
      {
      this->SetDisplaySkyFrame(StringToInt(attValue));
      continue;
      }

    if (!strcmp(attName, "DisplaySexagesimal"))
      {
      this->SetDisplaySexagesimal(StringToInt(attValue) != 0);
      continue;
      }

    if (!strcmp(attName, "DisplaySpectralAxis"))
      {
      this->SetDisplaySpectralAxis(StringToInt(attValue));
      continue;
      }

    if (!strcmp(attName, "DisplaySpectralFrame"))
      {
      this->SetDisplaySpectralFrame(StringToInt(attValue));
      continue;
      }

    if (!strcmp(attName, "SpaceQuantities"))
      {
      std::istringstream f(attValue);
      std::string s;
      int i = 0;
      while (std::getline(f, s, ';'))
        {
        this->SetSpaceQuantity(i, s.c_str());
        i++;
        }
      continue;
      }

    if (!strcmp(attName, "ContoursColor"))
      {
      std::istringstream f(attValue);
      std::string s;
      int i = 0;
      while (std::getline(f, s, ';'))
        {
        this->SetContoursColor(i, StringToDouble(s.c_str()));
        i++;
        }
      continue;
      }

    if (!strcmp(attName, "Space"))
      {
      this->SetSpace(attValue);
      continue;
      }

    if (!strcmp(attName, "OldOpacityShift"))
      {
      this->SetOldOpacityShift(StringToDouble(attValue));
      continue;
      }

    if (!strcmp(attName, "OpacityShift"))
      {
      this->SetOpacityShift(StringToDouble(attValue));
      continue;
      }

    if (!strcmp(attName, "OldPresetOffset"))
      {
      this->SetOldPresetOffset(StringToDouble(attValue));
      continue;
      }

    if (!strcmp(attName, "PresetOffset"))
      {
      this->SetPresetOffset(StringToDouble(attValue));
      continue;
      }

    if (!strcmp(attName, "OldPresetStretch"))
      {
      this->SetOldPresetStretch(StringToDouble(attValue));
      continue;
      }

    if (!strcmp(attName, "PresetStretch"))
      {
      this->SetPresetStretch(StringToDouble(attValue));
      continue;
      }
    }
}

//----------------------------------------------------------------------------
// Copy the node\"s attributes to this object.
// Does NOT copy: ID, FilePrefix, Name, VolumeID
void vtkMRMLAstroVolumeDisplayNode::Copy(vtkMRMLNode *anode)
{
  int disabledModify = this->StartModify();

  Superclass::Copy(anode);

  vtkMRMLAstroVolumeDisplayNode *node =
      vtkMRMLAstroVolumeDisplayNode::SafeDownCast(anode);

  this->UpdateImageDataPipeline();

  if (!node)
    {
    return;
    }

  this->SetInputImageDataConnection(node->GetInputImageDataConnection());
  this->SetFitSlices(node->GetFitSlices());
  this->SetDisplaySkyFrame(node->GetDisplaySkyFrame());
  this->SetDisplaySexagesimal(node->GetDisplaySexagesimal());
  this->SetDisplaySpectralAxis(node->GetDisplaySpectralAxis());
  this->SetDisplaySpectralFrame(node->GetDisplaySpectralFrame());
  this->SetContoursColor(node->GetContoursColor());
  this->SetSpaceQuantities(node->GetSpaceQuantities());
  this->SetSpace(node->GetSpace());
  this->SetAttribute("SlicerAstro.NAXIS", node->GetAttribute("SlicerAstro.NAXIS"));
  this->SetOldOpacityShift(node->GetOldOpacityShift());
  this->SetOpacityShift(node->GetOpacityShift());
  this->SetOldPresetOffset(node->GetOldPresetOffset());
  this->SetPresetOffset(node->GetPresetOffset());
  this->SetOldPresetStretch(node->GetOldPresetStretch());
  this->SetPresetStretch(node->GetPresetStretch());
  this->CopyWCS(node);

  this->EndModify(disabledModify);
}

//----------------------------------------------------------------------------
void vtkMRMLAstroVolumeDisplayNode::CopyWCS(vtkMRMLNode *node)
{
  if (!node || strcmp(this->Space, "WCS"))
    {
    return;
    }

  wcsprm *WCSNew = nullptr;

  vtkMRMLAstroVolumeDisplayNode *AstroVolumeDisplayNode =
      vtkMRMLAstroVolumeDisplayNode::SafeDownCast(node);
  if (!AstroVolumeDisplayNode)
    {
    return;
    }
  WCSNew = AstroVolumeDisplayNode->GetWCSStruct();

  if (!this->WCS || !WCSNew)
    {
    vtkErrorMacro("vtkMRMLAstroVolumeDisplayNode::CopyWCS :"
                  " WCS structs not found.");
    return;
    }

  if (WCSNew->naxis < 1)
    {
    // The file of the volume is not read yet, e.g. the views copy the display
    // nodes while a scene is loaded: no coordinates here either, until the
    // node is copied again (reading the file modifies it)
    if (this->WCS->naxis > 0)
      {
      this->ClearWCSStruct();
      this->Modified();
      }
    return;
    }

  int thisAxis = StringToInt(this->GetAttribute("SlicerAstro.NAXIS"));
  int nodeAxis = StringToInt(node->GetAttribute("SlicerAstro.NAXIS"));

  int nsub = 3;
  int axes[3];

  if (thisAxis == 3 && nodeAxis >= 3)
    {
    nsub = 3;
    axes[0] = WCSSUB_LONGITUDE;
    axes[1] = WCSSUB_LATITUDE;
    axes[2] = WCSSUB_SPECTRAL;
    }
  else if (thisAxis == 2 && nodeAxis >= 2)
    {
    nsub = 2;
    axes[0] = WCSSUB_LONGITUDE;
    axes[1] = WCSSUB_LATITUDE;
    axes[2] = -WCSSUB_SPECTRAL;
    }
  else if (thisAxis == 1 && nodeAxis >= 1)
    {
    // 1D volumes are spectra (e.g. profiles): keep the spectral axis.
    // (A lone celestial axis is rejected by wcsset in WCSLIB >= 8.)
    nsub = 1;
    axes[0] = WCSSUB_SPECTRAL;
    axes[1] = -WCSSUB_LONGITUDE;
    axes[2] = -WCSSUB_LATITUDE;
    }
  else
    {
    vtkErrorMacro("vtkMRMLAstroVolumeDisplayNode::CopyWCS: "
                  "it is not possible to copy WCS from a volume with "
                  "naxis < than the naxis of the current volume. ");
    return;
    }

  // release the previous content before reusing the struct

  wcsfree(this->WCS);

  this->WCS->flag = -1;
  if ((this->WCSStatus = wcssub(1, WCSNew, &nsub, axes, this->WCS)))
    {
    vtkErrorMacro("vtkMRMLAstroVolumeDisplayNode::CopyWCS: "
                  << vtkAstroWCSErrorMessage("wcssub", this->WCSStatus, this->WCS));
    this->ClearWCSStruct();
    this->SetSpace("IJK");
    return;
    }

  if ((this->WCSStatus = wcsset(this->WCS)))
    {
    vtkErrorMacro("vtkMRMLAstroVolumeDisplayNode::CopyWCS : "
                  << vtkAstroWCSErrorMessage("wcsset", this->WCSStatus, this->WCS));
    this->ClearWCSStruct();
    this->SetSpace("IJK");
    return;
    }

  this->Modified();
}

//----------------------------------------------------------------------------
bool vtkMRMLAstroVolumeDisplayNode::SetSpaceQuantity(int ind, const char *name)
{
  if (ind >= this->SpaceQuantities->GetNumberOfValues())
    {
    this->SpaceQuantities->SetNumberOfValues(ind + 1);
    }

  vtkStdString SpaceQuantities(name);
  if (this->SpaceQuantities->GetValue(ind) != SpaceQuantities)
    {
    this->SpaceQuantities->SetValue(ind, SpaceQuantities);
    this->Modified();
    return true;
    }
  return false;
}

//----------------------------------------------------------------------------
void vtkMRMLAstroVolumeDisplayNode::SetContoursColor(int ind, double color)
{
  if (ind >= this->ContoursColor->GetNumberOfValues())
    {
    this->ContoursColor->SetNumberOfValues(ind + 1);
    }

  this->ContoursColor->SetValue(ind, color);
  this->Modified();
}

//----------------------------------------------------------------------------
void vtkMRMLAstroVolumeDisplayNode::SetFitSlices(bool fit)
{
  this->FitSlices = fit;
  this->InvokeCustomModifiedEvent(vtkMRMLAstroVolumeDisplayNode::FitSlicesModifiedEvent);
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeDisplayNode::GetPixelString(double *ijk)
{
  if (!this->GetVolumeNode() || !this->GetVolumeNode()->GetImageData())
    {
    return "No Image";
    }

  for (int i = 0; i < 3; i++)
    {
    if(ijk[i] < 0 or ijk[i] >=  this->GetVolumeNode()->GetImageData()->GetDimensions()[i])
      {
      return "Out of Frame";
      }
    }

  int numberOfComponents = this->GetVolumeNode()->GetImageData()->GetNumberOfScalarComponents();
  if (numberOfComponents > 3)
    {
    std::string s = IntToString(numberOfComponents) + " components";
    return s.c_str();
    }

  std::string pixel;
  const char* dataModel = this->GetVolumeNode()->GetAttribute("SlicerAstro.DATAMODEL");
  std::string type = dataModel ? dataModel : "";
  size_t found = type.find("MOMENTMAP");
  if (found!=std::string::npos)
    {
    double component = this->GetVolumeNode()->GetImageData()->
        GetScalarComponentAsDouble(ijk[0],ijk[1],ijk[2],0);

    const char* bunit = this->GetVolumeNode()->GetAttribute("SlicerAstro.BUNIT");
    pixel = DoubleToString(component) + " " + (bunit ? bunit : "");
    // the velocity definition of the cube of the map (e.g. " (VOPT)"; BTYPE
    // is the quantity of the values: Intensity, Velocity...)
    const char* definition = this->GetVolumeNode()->GetAttribute(GetVelocityDefinitionAttributeName());
    pixel += definition ? definition : "";
    }
  else
    {
    for(int ii = 0; ii < numberOfComponents; ii++)
      {
      double component = this->GetVolumeNode()->GetImageData()->
          GetScalarComponentAsDouble(ijk[0], ijk[1], ijk[2], ii);

      const char* bunit = this->GetVolumeNode()->GetAttribute("SlicerAstro.BUNIT");
      pixel += DoubleToString(component) + "  " + (bunit ? bunit : "");
      pixel += ",";
      }

    pixel.erase(pixel.size()-1);
    }

  return pixel;
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeDisplayNode::GetDisplayStringFromValue(const double world,
                                                                     vtkMRMLUnitNode *node,
                                                                     int precision,
                                                                     const double oldOutputValues[3],
                                                                     double outputValues[3],
                                                                     bool additionalSpace /* = false */)
{
  if (!node)
    {
    return std::string();
    }
  const bool hours = HasDisplayHint(node, "hoursAsMinutesSeconds");
  if (hours || HasDisplayHint(node, "DegreeAsArcMinutesArcSeconds"))
    {
    return SexagesimalString(world, hours, precision, 3, oldOutputValues, outputValues, additionalSpace);
    }
  return node->GetDisplayStringFromValue(world);
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeDisplayNode::GetTickLabel(int axis, double value, double step, double fields[3],
                                                        bool additionalSpace /* = false */)
{
  if (axis == 0 || axis == 1)
    {
    if (axis == 0)
      {
      // longitude in [0, 360)
      value -= 360. * floor(value / 360. + 1.E-12);
      value = std::max(value, 0.);
      }
    if (!this->DisplaySexagesimal)
      {
      // the same decimals for all the ticks (43.20, 43.25), as the spectral
      // axis (sums of steps: 0 may be e.g. 1e-17)
      std::ostringstream text;
      text.setf(std::ios::fixed, std::ios::floatfield);
      text.precision(DecimalsOfStep(step));
      text << (fabs(value) < 1.E-6 * step ? 0. : value) << "°";
      return text.str();
      }
    const bool hours = axis == 0 && this->IsLongitudeRightAscension();
    // the fields and the decimals the step needs
    const double seconds = step * 3600. / (hours ? 15. : 1.);
    const int numberOfFields = seconds > 3599.99 ? 1 : (seconds > 59.99 ? 2 : 3);
    const double previous[3] = {fields[0], fields[1], fields[2]};
    return SexagesimalString(value, hours, DecimalsOfStep(seconds), numberOfFields, previous, fields,
                             additionalSpace);
    }

  std::string unit;
  double factor = 1.;
  const std::string quantity = this->GetDisplaySpectralQuantity();
  if (quantity == "wavelength")
    {
    unit = "\u00C5";
    factor = 1.E10;
    }
  else
    {
    vtkMRMLSelectionNode* selectionNode = this->GetScene() ? vtkMRMLSelectionNode::SafeDownCast(
      this->GetScene()->GetNodeByID("vtkMRMLSelectionNodeSingleton")) : nullptr;
    vtkMRMLUnitNode* unitNode = selectionNode ? selectionNode->GetUnitNode(quantity.c_str()) : nullptr;
    if (!unitNode)
      {
      return std::string();
      }
    factor = unitNode->GetDisplayCoefficient();
    unit = unitNode->GetSuffix() ? unitNode->GetSuffix() : "";
    }
  const double shown = value * factor;
  const double shownStep = step * fabs(factor);
  std::ostringstream text;
  text.setf(std::ios::fixed, std::ios::floatfield);
  text.precision(DecimalsOfStep(shownStep));
  text << (fabs(shown) < 1.E-6 * shownStep ? 0. : shown) << " " << unit;
  return text.str();
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeDisplayNode::GetDisplayStringFromValueX(const double world,
                                                                      const double oldOutputValues[3],
                                                                      double outputValues[3],
                                                                      int precision /* = 0 */,
                                                                      bool additionalSpace /* = false*/)
{
  vtkMRMLSelectionNode* selectionNode =  vtkMRMLSelectionNode::SafeDownCast(
              this->GetScene()->GetNodeByID("vtkMRMLSelectionNodeSingleton"));
  if (!selectionNode)
    {
    return "";
    }

  double RightAscensionDegree = world;
  while (RightAscensionDegree < 0.)
    {
    RightAscensionDegree += 360.;
    }

  while (RightAscensionDegree > 360.)
    {
    RightAscensionDegree -= 360.;
    }

  if (!this->DisplaySexagesimal)
    {
    std::copy(oldOutputValues, oldOutputValues + 3, outputValues);
    return DecimalDegreesString(RightAscensionDegree, precision);
    }
  // sexagesimal right ascension in h m s, the other longitudes in d m s
  vtkMRMLUnitNode* unitNode = selectionNode->GetUnitNode(this->IsLongitudeRightAscension() ? "time" : "length");
  return this->GetDisplayStringFromValue(RightAscensionDegree, unitNode, precision, oldOutputValues, outputValues,
                                         additionalSpace);
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeDisplayNode::GetDisplayStringFromValueY(const double world,
                                                                      const double oldOutputValues[3],
                                                                      double outputValues[3],
                                                                      int precision /* = 0 */,
                                                                      bool additionalSpace /* = false*/)
{
  vtkMRMLSelectionNode* selectionNode =  vtkMRMLSelectionNode::SafeDownCast(
              this->GetScene()->GetNodeByID("vtkMRMLSelectionNodeSingleton"));
  if (!selectionNode)
    {
    return "";
    }

  double DeclinationDegree = world;
  if (DeclinationDegree < -90. || DeclinationDegree > 90.)
    {
    vtkErrorMacro("vtkMRMLAstroVolumeDisplayNode::GetDisplayStringFromValueY :"
                  " declination coordinate out of range.");
    return "";
    }

  if (!this->DisplaySexagesimal)
    {
    std::copy(oldOutputValues, oldOutputValues + 3, outputValues);
    return DecimalDegreesString(DeclinationDegree, precision);
    }
   vtkMRMLUnitNode* unitNode = selectionNode->GetUnitNode(this->SpaceQuantities->GetValue(1).c_str());
   return this->GetDisplayStringFromValue(DeclinationDegree, unitNode, precision, oldOutputValues, outputValues, additionalSpace);
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeDisplayNode::GetDisplayStringFromValueZ(const double world,
                                                                      const double oldOutputValues[3],
                                                                      double outputValues[3],
                                                                      int precision /* = 0 */,
                                                                      bool additionalSpace /* = false*/)
{
  vtkMRMLSelectionNode* selectionNode =  vtkMRMLSelectionNode::SafeDownCast(
              this->GetScene()->GetNodeByID("vtkMRMLSelectionNodeSingleton"));
  if (!selectionNode)
    {
    return "";
    }

  // wavelengths (m for WCSLIB) in Angstrom: formatted here (Slicer's unit
  // nodes and their settings do not take the factor 1e10)
  const std::string quantity = this->GetDisplaySpectralQuantity();
  if (quantity == "wavelength")
    {
    std::ostringstream stream;
    stream.setf(std::ios::fixed, std::ios::floatfield);
    stream.precision(2);
    stream << world * 1.e10 << " \u00C5";
    return stream.str();
    }
  vtkMRMLUnitNode* unitNode = selectionNode->GetUnitNode(quantity.c_str());
  return this->GetDisplayStringFromValue(world, unitNode, precision, oldOutputValues, outputValues, additionalSpace);
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeDisplayNode::AddVelocityInfoToDisplayStringZ(std::string value)
{
  if (!strcmp(this->Space, "IJK"))
    {
    return "";
    }

  if (!this->WCS)
    {
    vtkErrorMacro("vtkMRMLAstroVolumeDisplayNode::AddVelocityInfoToDisplayStringZ : "
                  "WCS not found!");
    return "";
    }

  if (this->WCS->naxis > 2 &&
      (!this->SpaceQuantities->GetValue(2).compare("velocity") ||
       !this->SpaceQuantities->GetValue(2).compare("wavelength")))
    {
    value = value + " (" + this->WCS->ctype[2] + ")";
    }
  return value;
}



//----------------------------------------------------------------------------
void vtkMRMLAstroVolumeDisplayNode::PrintSelf(ostream& os, vtkIndent indent)
{
  Superclass::PrintSelf(os,indent);
  std::string quantities = "";
  int i,j,k;

  os << indent << "FitSlices: " << this->FitSlices << "\n";

  if (this->ContoursColor)
    {
    for(i = 0; i < this->ContoursColor->GetNumberOfValues(); i++)
      {
      quantities +=  DoubleToString(this->ContoursColor->GetValue(i));
      quantities += ";";
      }
    }

  os << indent << "ContoursColor=\"" << quantities << "\n";

  quantities.clear();
  if (this->SpaceQuantities)
    {
    for(i = 0; i < this->SpaceQuantities->GetNumberOfValues(); i++)
      {
      quantities +=  this->SpaceQuantities->GetValue(i) + ";";
      }
    }

  os << indent << "SpaceQuantities=\"" << quantities << "\n";
  os << indent << "Space: " << (this->Space ? this->Space : "(none)") << "\n";

  if (this->Space)
    {
    if (!strcmp(this->Space, "IJK"))
      {
      os << indent << "no WCS coordinates available. " << "\n";
      return;
      }
    }

  os << indent << "OldOpacityShift: " << this->OldOpacityShift << "\n";
  os << indent << "OpacityShift: " << this->OpacityShift << "\n";
  os << indent << "OldPresetOffset: " << this->OldPresetOffset << "\n";
  os << indent << "PresetOffset: " << this->PresetOffset << "\n";
  os << indent << "OldPresetStretch: " << this->OldPresetStretch << "\n";
  os << indent << "PresetStretch: " << this->PresetStretch << "\n";


  if (!this->WCS)
    {
    vtkErrorMacro("vtkMRMLAstroVolumeDisplayNode::PrintSelf :"
                  " WCS not found.");
    return;
    }

  std::string pre=" SlicerAstro.WCS.";
  std::string und="UNDEFINED";

  os << indent << pre << "flag:   " << this->WCS->flag <<std::endl;
  os << indent << pre << "naxis:   " << this->WCS->naxis <<std::endl;
  for (i = 0; i < this->WCS->naxis; i++)
    {
    os << indent << pre << "crpix"<<i<<":   " << this->WCS->crpix[i] <<std::endl;
    }

  // Linear transformation.
  k = 0;
  for (i = 0; i < this->WCS->naxis; i++)
    {
    for (j = 0; j < this->WCS->naxis; j++)
      {
      os << indent << pre << "pc"<<k<<":   " << this->WCS->pc[k] <<std::endl;
      k++;
      }
    }

  // Coordinate increment at reference point.
  for (i = 0; i < this->WCS->naxis; i++)
    {
    os << indent << pre << "cdelt"<<i<<":   " << this->WCS->cdelt[i] <<std::endl;
    }

  // Coordinate value at reference point.
  for (i = 0; i < this->WCS->naxis; i++)
    {
    os << indent << pre << "crval"<<i<<":   " << this->WCS->crval[i] <<std::endl;
    }

  // Coordinate units and type.
  for (i = 0; i < this->WCS->naxis; i++)
    {
    os << indent << pre << "cunit"<<i<<":   " << this->WCS->cunit[i] <<std::endl;
    }

  for (i = 0; i < this->WCS->naxis; i++)
    {
    os << indent << pre << "ctype"<<i<<":   " << this->WCS->ctype[i] <<std::endl;
    }

  // Celestial and spectral transformation parameters.
  os << indent << pre << "lonpole:   " << this->WCS->lonpole <<std::endl;
  os << indent << pre << "latpole:   " << this->WCS->latpole <<std::endl;
  os << indent << pre << "restfrq:   " << this->WCS->restfrq <<std::endl;
  os << indent << pre << "restwav:   " << this->WCS->restwav <<std::endl;
  os << indent << pre << "npv:   " << this->WCS->npv <<std::endl;
  os << indent << pre << "npvmax:   " << this->WCS->npvmax <<std::endl;

  for (i = 0; i < this->WCS->npv; i++)
    {
    os << indent << pre << "pvi"<<i<<":   " << (this->WCS->pv[i]).i <<std::endl;
    os << indent << pre << "pvvalue"<<i<<":   " << (this->WCS->pv[i]).value <<std::endl;
    }

  os << indent << pre << "nps:   " << this->WCS->nps <<std::endl;
  os << indent << pre << "npsmax:   " << this->WCS->npsmax <<std::endl;

  for (i = 0; i < this->WCS->nps; i++)
    {
    os << indent << pre << "pvi"<<i<<":   " << (this->WCS->ps[i]).i <<std::endl;
    os << indent << pre << "pvvalue"<<i<<":   " << (this->WCS->ps[i]).value <<std::endl;
    }

  // Alternate linear transformations.
  k = 0;
  if (this->WCS->cd)
    {
    for (i = 0; i < this->WCS->naxis; i++)
      {
      for (j = 0; j < this->WCS->naxis; j++)
        {
        os << indent << pre << "cd"<<k<<":   " << this->WCS->cd[k] <<std::endl;
        k++;
        }
      }
    }

  if (this->WCS->crota)
    {
    for (i = 0; i < this->WCS->naxis; i++)
      {
      os << indent << pre << "crota"<<i<<":   " << this->WCS->crota[i] <<std::endl;
      }
    }

  os << indent << pre << "altlin:   " << this->WCS->altlin <<std::endl;
  os << indent << pre << "velref:   " << this->WCS->velref <<std::endl;
  os << indent << pre << "alt:   " << this->WCS->alt <<std::endl;
  os << indent << pre << "colnum:   " << this->WCS->colnum <<std::endl;

  if (this->WCS->colax)
    {
    for (i = 0; i < this->WCS->naxis; i++)
      {
      os << indent << pre << "colax"<<i<<":   " << this->WCS->colax[i] <<std::endl;
      }
    }

  if (this->WCS->wcsname[0] == '\0')
    {
    os << indent << pre << "wcsname:   " << und <<std::endl;
    }
  else
    {
    os << indent << pre << "wcsname:   " << this->WCS->wcsname <<std::endl;
    }

  if (this->WCS->cname)
    {
    for (i = 0; i < this->WCS->naxis; i++)
      {
      if (this->WCS->cname[i][0] == '\0')
        {
        os << indent << pre << "cname"<<i<<":   " << und <<std::endl;
        }
      else
        {
        os << indent << pre << "cname"<<i<<":   " << this->WCS->cname[i] <<std::endl;
        }
      }
    }

  if (this->WCS->crder)
    {
    for (i = 0; i < this->WCS->naxis; i++)
      {
      if (undefined(this->WCS->crder[i]))
        {
        os << indent << pre << "crder"<<i<<":   " << und <<std::endl;
        }
      else
        {
        os << indent << pre << "crder"<<i<<":   " << this->WCS->crder[i] <<std::endl;
        }
      }
    }

  if (this->WCS->csyer)
    {
    for (i = 0; i < this->WCS->naxis; i++)
      {
      if (undefined(this->WCS->csyer[i]))
        {
        os << indent << pre << "csyer"<<i<<":   " << und <<std::endl;
        }
      else
        {
        os << indent << pre << "csyer"<<i<<":   " << this->WCS->csyer[i] <<std::endl;
        }
      }
    }

  if (this->WCS->radesys[0] == '\0')
    {
    os << indent << pre << "radesys:   " << und <<std::endl;
    }
  else
    {
    os << indent << pre << "radesys:   " << this->WCS->radesys <<std::endl;
    }

  if (undefined(this->WCS->equinox))
    {
    os << indent << pre << "equinox:   " << und <<std::endl;
    }
  else
    {
    os << indent << pre << "equinox:   " << this->WCS->equinox <<std::endl;
    }

  if (this->WCS->specsys[0] == '\0')
    {
    os << indent << pre << "specsys:   " << und <<std::endl;
    }
  else
    {
    os << indent << pre << "specsys:   " << this->WCS->specsys <<std::endl;
    }

  if (this->WCS->ssysobs[0] == '\0')
    {
    os << indent << pre << "ssysobs:   " << und <<std::endl;
    }
  else
    {
    os << indent << pre << "ssysobs:   " << this->WCS->ssysobs <<std::endl;
    }

  if (undefined(this->WCS->velosys))
    {
    os << indent << pre << "velosys:   " << und <<std::endl;
    }
  else
    {
    os << indent << pre << "velosys:   " << this->WCS->velosys <<std::endl;
    }

  if (this->WCS->ssyssrc[0] == '\0')
    {
    os << indent << pre << "ssyssrc:   " << und <<std::endl;
    }
  else
    {
    os << indent << pre << "ssyssrc:   " << this->WCS->ssyssrc <<std::endl;
    }

  if (undefined(this->WCS->zsource))
    {
    os << indent << pre << "zsource:   " << und <<std::endl;
    }
  else
    {
    os << indent << pre << "zsource:   " << this->WCS->zsource <<std::endl;
    }

  for (i = 0; i < 3; i++)
    {
    if (undefined(this->WCS->obsgeo[i]))
      {
      os << indent << pre << "obsgeo"<<i<<":   " << und <<std::endl;
      }
    else
      {
      os << indent << pre << "obsgeo"<<i<<":   " << this->WCS->obsgeo[i] <<std::endl;
      }
    }

  if (this->WCS->dateobs[0] == '\0')
    {
    os << indent << pre << "dateobs:   " << und <<std::endl;
    }
  else
    {
    os << indent << pre << "dateobs:   " << this->WCS->dateobs <<std::endl;
    }

  if (this->WCS->dateavg[0] == '\0')
    {
    os << indent << pre << "dateavg:   " << und <<std::endl;
    }
  else
    {
    os << indent << pre << "dateavg:   " << this->WCS->dateavg <<std::endl;
    }

  if (undefined(this->WCS->mjdobs))
    {
    os << indent << pre << "mjdobs:   " << und <<std::endl;
    }
  else
    {
    os << indent << pre << "mjdobs:   " << this->WCS->mjdobs <<std::endl;
    }

  if (undefined(this->WCS->mjdavg))
    {
    os << indent << pre << "mjdavg:   " << und <<std::endl;
    }
  else
    {
    os << indent << pre << "mjdavg:   " << this->WCS->mjdavg <<std::endl;
    }
}
