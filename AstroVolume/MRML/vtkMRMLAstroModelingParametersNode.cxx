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

// STD includes
#include <cstring>

// VTK includes

#include <vtkCollection.h>
#include <vtkCollectionIterator.h>
#include <vtkCommand.h>
#include <vtkDoubleArray.h>
#include <vtkIntArray.h>
#include <vtkNew.h>
#include <vtkObjectFactory.h>

// MRML includes
#include <vtkMRMLTableNode.h>
#include <vtkMRMLVolumeNode.h>

// CropModuleMRML includes
#include <vtkMRMLAstroModelingParametersNode.h>

//------------------------------------------------------------------------------
const char* vtkMRMLAstroModelingParametersNode::PARAMS_TABLE_REFERENCE_ROLE = "paramsTable";

//----------------------------------------------------------------------------
vtkMRMLNodeNewMacro(vtkMRMLAstroModelingParametersNode);

//----------------------------------------------------------------------------
vtkMRMLAstroModelingParametersNode::vtkMRMLAstroModelingParametersNode()
{
  this->HideFromEditors = 1;

  this->InputVolumeNodeID = nullptr;
  this->OutputVolumeNodeID = nullptr;
  this->ResidualVolumeNodeID = nullptr;
  this->MaskSegmentationNodeID = nullptr;
  this->MaskSegmentID = nullptr;
  this->MaskActive = false;
  this->OutputSerial = 1;
  this->Mode = nullptr;
  this->SetMode("Automatic");
  this->Normalize = nullptr;
  this->SetNormalize("LOCAL");
  this->RadSep = -1;
  this->XCenter = -1;
  this->YCenter = -1;
  this->SystemicVelocity = -1;
  this->RotationVelocity = -1;
  this->RadialVelocity = 0.;
  this->VerticalVelocity = 0.;
  this->VerticalRotationalGradient = 0.;
  this->VerticalRotationalGradientHeight = 0.;
  this->VelocityDispersion = -1;
  this->Inclination = -1;
  this->InclinationError = 5.;
  this->PositionAngle = -1;
  this->PositionAngleError = 15.;
  this->ScaleHeight = -1;
  this->Distance = -1;
  this->ColumnDensity = 1.;
  this->PositionAngleFit = true;
  this->RotationVelocityFit = true;
  this->RadialVelocityFit = false;
  this->VelocityDispersionFit = true;
  this->InclinationFit = true;
  this->XCenterFit = false;
  this->YCenterFit = false;
  this->SystemicVelocityFit = false;
  this->ScaleHeightFit = false;
  this->ADRIFTCorrection = false;
  this->LayerType = 0;
  this->FittingFunction = 1;
  this->WeightingFunction = 1;
  this->NumberOfClounds = -1;
  this->CloudsColumnDensity = 10.;
  this->Tollerance = 0.001;
  this->TwoStage = true;
  this->RegularizationType = "auto";
  this->Side = "B";
  this->InstrumentalBroadening = -1.;
  this->RotationVelocityError = 1000.;
  this->MinimumVelocityDispersion = 0.1;
  this->MaximumVelocityDispersion = 1000.;
  this->EstimateErrors = false;
  this->StartRing = 0;
  this->BlankWeight = 1.;
  this->NormalizeCube = true;
  this->SearchSNRCut = 4.;
  this->SearchThreshold = 0.;
  this->SearchMinChannels = 2;
  this->SearchGrowthCut = 2.5;
  this->Redshift = 0.;
  this->RestFrequencies = "";
  this->RelativeIntensities = "";
  this->XPosCenterIJK = 0.;
  this->YPosCenterIJK = 0.;
  this->XPosCenterRAS = 0.;
  this->YPosCenterRAS = 0.;
  this->ZPosCenterRAS = 0.;
  this->PVPhi = 0.;
  this->YellowRotOldValue = 0.;
  this->YellowRotValue = 0.;
  this->GreenRotOldValue = 0.;
  this->GreenRotValue = 0.;
  this->Status = 0;
  this->Operation = vtkMRMLAstroModelingParametersNode::ESTIMATE;
  this->FitSuccess = false;
  this->ForceSliceUpdate = true;
  this->NumberOfRings = -1;
  this->ContourLevel = 3.;
}

//----------------------------------------------------------------------------
vtkMRMLAstroModelingParametersNode::~vtkMRMLAstroModelingParametersNode()
{
  if (this->InputVolumeNodeID)
    {
    delete [] this->InputVolumeNodeID;
    this->InputVolumeNodeID = nullptr;
    }

  if (this->OutputVolumeNodeID)
    {
    delete [] this->OutputVolumeNodeID;
    this->OutputVolumeNodeID = nullptr;
    }

  if (this->ResidualVolumeNodeID)
    {
    delete [] this->ResidualVolumeNodeID;
    this->ResidualVolumeNodeID = nullptr;
    }

  if (this->MaskSegmentationNodeID)
    {
    delete [] this->MaskSegmentationNodeID;
    this->MaskSegmentationNodeID = nullptr;
    }

  if (this->MaskSegmentID)
    {
    delete [] this->MaskSegmentID;
    this->MaskSegmentID = nullptr;
    }

  if (this->Mode)
    {
    delete [] this->Mode;
    this->Mode = nullptr;
    }

  if (this->Normalize)
    {
    delete [] this->Normalize;
    this->Normalize = nullptr;
    }
}

//----------------------------------------------------------------------------
const char *vtkMRMLAstroModelingParametersNode::GetTableNodeReferenceRole()
{
  return vtkMRMLAstroModelingParametersNode::PARAMS_TABLE_REFERENCE_ROLE;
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
int StringToInt(const char* str)
{
  return StringToNumber<int>(str);
}

//----------------------------------------------------------------------------
double StringToDouble(const char* str)
{
  return StringToNumber<double>(str);
}
}// end namespace

//----------------------------------------------------------------------------
void vtkMRMLAstroModelingParametersNode::ReadXMLAttributes(const char** atts)
{
  Superclass::ReadXMLAttributes(atts);

  const char* attName;
  const char* attValue;
  while (*atts != nullptr)
    {
    attName = *(atts++);
    attValue = *(atts++);
    if (!strcmp(attName, "inputVolumeNodeID"))
      {
      this->SetInputVolumeNodeID(attValue);
      continue;
      }

    if (!strcmp(attName, "outputVolumeNodeID"))
      {
      this->SetOutputVolumeNodeID(attValue);
      continue;
      }

    if (!strcmp(attName, "ResidualVolumeNodeID"))
      {
      this->SetResidualVolumeNodeID(attValue);
      continue;
      }

    if (!strcmp(attName, "MaskSegmentationNodeID"))
      {
      this->SetMaskSegmentationNodeID(attValue);
      continue;
      }

    if (!strcmp(attName, "MaskSegmentID"))
      {
      this->SetMaskSegmentID(attValue);
      continue;
      }

    if (!strcmp(attName, "Mode"))
      {
      this->SetMode(attValue);
      continue;
      }

    if (!strcmp(attName, "Normalize"))
      {
      this->SetNormalize(attValue);
      continue;
      }

    if (!strcmp(attName, "NumberOfRings"))
      {
      this->NumberOfRings = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "RadSep"))
      {
      this->RadSep = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "XCenter"))
      {
      this->XCenter = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "YCenter"))
      {
      this->YCenter = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "SystemicVelocity"))
      {
      this->SystemicVelocity = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "RotationVelocity"))
      {
      this->RotationVelocity = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "RadialVelocity"))
      {
      this->RadialVelocity = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "VerticalVelocity"))
      {
      this->VerticalVelocity = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "VerticalRotationalGradient"))
      {
      this->VerticalRotationalGradient = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "VerticalRotationalGradientHeight"))
      {
      this->VerticalRotationalGradientHeight = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "VelocityDispersion"))
      {
      this->VelocityDispersion = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "Inclination"))
      {
      this->Inclination = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "InclinationError"))
      {
      this->InclinationError = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "PositionAngle"))
      {
      this->PositionAngle = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "PositionAngleError"))
      {
      this->PositionAngleError = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "ScaleHeight"))
      {
      this->ScaleHeight = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "ColumnDensity"))
      {
      this->ColumnDensity = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "Distance"))
      {
      this->Distance = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "PositionAngleFit"))
      {
      this->PositionAngleFit = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "RotationVelocityFit"))
      {
      this->RotationVelocityFit = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "RadialVelocityFit"))
      {
      this->RadialVelocityFit = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "VelocityDispersionFit"))
      {
      this->VelocityDispersionFit = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "InclinationFit"))
      {
      this->InclinationFit = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "XCenterFit"))
      {
      this->XCenterFit = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "YCenterFit"))
      {
      this->YCenterFit = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "SystemicVelocityFit"))
      {
      this->SystemicVelocityFit = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "ScaleHeightFit"))
      {
      this->ScaleHeightFit = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "ADRIFTCorrection"))
      {
      this->ADRIFTCorrection = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "LayerType"))
      {
      this->LayerType = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "FittingFunction"))
      {
      this->FittingFunction = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "WeightingFunction"))
      {
      this->WeightingFunction = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "NumberOfClounds"))
      {
      this->NumberOfClounds = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "CloudsColumnDensity"))
      {
      this->CloudsColumnDensity = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "TwoStage"))
      {
      this->TwoStage = StringToInt(attValue) != 0;
      continue;
      }

    if (!strcmp(attName, "RegularizationType"))
      {
      this->RegularizationType = attValue;
      continue;
      }

    if (!strcmp(attName, "Side"))
      {
      this->Side = attValue;
      continue;
      }

    if (!strcmp(attName, "InstrumentalBroadening"))
      {
      this->InstrumentalBroadening = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "RotationVelocityError"))
      {
      this->RotationVelocityError = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "MinimumVelocityDispersion"))
      {
      this->MinimumVelocityDispersion = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "MaximumVelocityDispersion"))
      {
      this->MaximumVelocityDispersion = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "EstimateErrors"))
      {
      this->EstimateErrors = StringToInt(attValue) != 0;
      continue;
      }

    if (!strcmp(attName, "StartRing"))
      {
      this->StartRing = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "BlankWeight"))
      {
      this->BlankWeight = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "NormalizeCube"))
      {
      this->NormalizeCube = StringToInt(attValue) != 0;
      continue;
      }

    if (!strcmp(attName, "SearchSNRCut"))
      {
      this->SearchSNRCut = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "SearchThreshold"))
      {
      this->SearchThreshold = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "SearchMinChannels"))
      {
      this->SearchMinChannels = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "SearchGrowthCut"))
      {
      this->SearchGrowthCut = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "Redshift"))
      {
      this->Redshift = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "RestFrequencies"))
      {
      this->RestFrequencies = attValue;
      continue;
      }

    if (!strcmp(attName, "RelativeIntensities"))
      {
      this->RelativeIntensities = attValue;
      continue;
      }

    if (!strcmp(attName, "Tollerance"))
      {
      this->Tollerance = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "XPosCenterIJK"))
      {
      this->XPosCenterIJK = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "YPosCenterIJK"))
      {
      this->YPosCenterIJK = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "XPosCenterRAS"))
      {
      this->XPosCenterRAS = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "YPosCenterRAS"))
      {
      this->YPosCenterRAS = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "ZPosCenterRAS"))
      {
      this->ZPosCenterRAS = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "PVPhi"))
      {
      this->PVPhi = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "YellowRotOldValue"))
      {
      this->YellowRotOldValue = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "YellowRotValue"))
      {
      this->YellowRotValue = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "GreenRotOldValue"))
      {
      this->GreenRotOldValue = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "GreenRotValue"))
      {
      this->GreenRotValue = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "OutputSerial"))
      {
      this->OutputSerial = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "Status"))
      {
      this->Status = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "Operation"))
      {
      this->Operation = this->GetOperationFromString(attValue);
      continue;
      }

    if (!strcmp(attName, "FitSuccess"))
      {
      this->FitSuccess = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "MaskActive"))
      {
      this->MaskActive = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "ContourLevel"))
      {
      this->ContourLevel = StringToDouble(attValue);
      continue;
      }
    }
}

//----------------------------------------------------------------------------
void vtkMRMLAstroModelingParametersNode::WriteXML(ostream& of, int nIndent)
{
  Superclass::WriteXML(of, nIndent);

  vtkIndent indent(nIndent);

  if (this->InputVolumeNodeID != nullptr)
    {
    of << indent << " inputVolumeNodeID=\"" << this->InputVolumeNodeID << "\"";
    }

  if (this->OutputVolumeNodeID != nullptr)
    {
    of << indent << " outputVolumeNodeID=\"" << this->OutputVolumeNodeID << "\"";
    }

  if (this->ResidualVolumeNodeID != nullptr)
    {
    of << indent << " ResidualVolumeNodeID=\"" << this->ResidualVolumeNodeID << "\"";
    }

  if (this->MaskSegmentationNodeID != nullptr)
    {
    of << indent << " MaskSegmentationNodeID=\"" << this->MaskSegmentationNodeID << "\"";
    }

  if (this->MaskSegmentID != nullptr)
    {
    of << indent << " MaskSegmentID=\"" << this->MaskSegmentID << "\"";
    }

  if (this->Mode != nullptr)
    {
    of << indent << " Mode=\"" << this->Mode << "\"";
    }

  if (this->Normalize != nullptr)
    {
    of << indent << " Normalize=\"" << this->Normalize << "\"";
    }

  of << indent << " MaskActive=\"" << this->MaskActive << "\"";
  of << indent << " OutputSerial=\"" << this->OutputSerial << "\"";
  of << indent << " NumberOfRings=\"" << this->NumberOfRings << "\"";
  of << indent << " RadSep=\"" << this->RadSep << "\"";
  of << indent << " XCenter=\"" << this->XCenter << "\"";
  of << indent << " YCenter=\"" << this->YCenter << "\"";
  of << indent << " SystemicVelocity=\"" << this->SystemicVelocity << "\"";
  of << indent << " RotationVelocity=\"" << this->RotationVelocity << "\"";
  of << indent << " RadialVelocity=\"" << this->RadialVelocity << "\"";
  of << indent << " VerticalVelocity=\"" << this->VerticalVelocity << "\"";
  of << indent << " VerticalRotationalGradient=\"" << this->VerticalRotationalGradient << "\"";
  of << indent << " VerticalRotationalGradientHeight=\"" << this->VerticalRotationalGradientHeight << "\"";
  of << indent << " VelocityDispersion=\"" << this->VelocityDispersion << "\"";
  of << indent << " Inclination=\"" << this->Inclination << "\"";
  of << indent << " InclinationError=\"" << this->InclinationError << "\"";
  of << indent << " PositionAngle=\"" << this->PositionAngle << "\"";
  of << indent << " PositionAngleError=\"" << this->PositionAngleError << "\"";
  of << indent << " ScaleHeight=\"" << this->ScaleHeight << "\"";
  of << indent << " ColumnDensity=\"" << this->ColumnDensity << "\"";
  of << indent << " Distance=\"" << this->Distance << "\"";
  of << indent << " PositionAngleFit=\"" << this->PositionAngleFit << "\"";
  of << indent << " RotationVelocityFit=\"" << this->RotationVelocityFit << "\"";
  of << indent << " RadialVelocityFit=\"" << this->RadialVelocityFit << "\"";
  of << indent << " VelocityDispersionFit=\"" << this->VelocityDispersionFit << "\"";
  of << indent << " InclinationFit=\"" << this->InclinationFit << "\"";
  of << indent << " XCenterFit=\"" << this->XCenterFit << "\"";
  of << indent << " YCenterFit=\"" << this->YCenterFit << "\"";
  of << indent << " SystemicVelocityFit=\"" << this->SystemicVelocityFit << "\"";
  of << indent << " ScaleHeightFit=\"" << this->ScaleHeightFit << "\"";
  of << indent << " ADRIFTCorrection=\"" << this->ADRIFTCorrection << "\"";
  of << indent << " LayerType=\"" << this->LayerType << "\"";
  of << indent << " FittingFunction=\"" << this->FittingFunction << "\"";
  of << indent << " WeightingFunction=\"" << this->WeightingFunction << "\"";
  of << indent << " NumberOfClounds=\"" << this->NumberOfClounds << "\"";
  of << indent << " CloudsColumnDensity=\"" << this->CloudsColumnDensity << "\"";
  of << indent << " Tollerance=\"" << this->Tollerance << "\"";
  of << indent << " TwoStage=\"" << this->TwoStage << "\"";
  of << indent << " RegularizationType=\"" << this->RegularizationType << "\"";
  of << indent << " Side=\"" << this->Side << "\"";
  of << indent << " InstrumentalBroadening=\"" << this->InstrumentalBroadening << "\"";
  of << indent << " RotationVelocityError=\"" << this->RotationVelocityError << "\"";
  of << indent << " MinimumVelocityDispersion=\"" << this->MinimumVelocityDispersion << "\"";
  of << indent << " MaximumVelocityDispersion=\"" << this->MaximumVelocityDispersion << "\"";
  of << indent << " EstimateErrors=\"" << this->EstimateErrors << "\"";
  of << indent << " StartRing=\"" << this->StartRing << "\"";
  of << indent << " BlankWeight=\"" << this->BlankWeight << "\"";
  of << indent << " NormalizeCube=\"" << this->NormalizeCube << "\"";
  of << indent << " SearchSNRCut=\"" << this->SearchSNRCut << "\"";
  of << indent << " SearchThreshold=\"" << this->SearchThreshold << "\"";
  of << indent << " SearchMinChannels=\"" << this->SearchMinChannels << "\"";
  of << indent << " SearchGrowthCut=\"" << this->SearchGrowthCut << "\"";
  of << indent << " Redshift=\"" << this->Redshift << "\"";
  of << indent << " RestFrequencies=\"" << this->RestFrequencies << "\"";
  of << indent << " RelativeIntensities=\"" << this->RelativeIntensities << "\"";
  of << indent << " XPosCenterIJK=\"" << this->XPosCenterIJK << "\"";
  of << indent << " YPosCenterIJK=\"" << this->YPosCenterIJK << "\"";
  of << indent << " XPosCenterRAS=\"" << this->XPosCenterRAS << "\"";
  of << indent << " YPosCenterRAS=\"" << this->YPosCenterRAS << "\"";
  of << indent << " ZPosCenterRAS=\"" << this->ZPosCenterRAS << "\"";
  of << indent << " PVPhi=\"" << this->PVPhi << "\"";
  of << indent << " YellowRotOldValue=\"" << this->YellowRotOldValue << "\"";
  of << indent << " YellowRotValue=\"" << this->YellowRotValue << "\"";
  of << indent << " GreenRotOldValue=\"" << this->GreenRotOldValue << "\"";
  of << indent << " GreenRotValue=\"" << this->GreenRotValue << "\"";
  of << indent << " Status=\"" << this->Status << "\"";
  of << indent << " Operation=\"" << this->GetOperationAsString(this->Operation) << "\"";
  of << indent << " FitSuccess=\"" << this->FitSuccess << "\"";
  of << indent << " ContourLevel=\"" << this->ContourLevel << "\"";
}

//----------------------------------------------------------------------------
// Copy the node\"s attributes to this object.
// Does NOT copy: ID, FilePrefix, Name, SliceID
void vtkMRMLAstroModelingParametersNode::Copy(vtkMRMLNode *anode)
{
  int disabledModify = this->StartModify();
  
  Superclass::Copy(anode);
  vtkMRMLAstroModelingParametersNode *node = vtkMRMLAstroModelingParametersNode::SafeDownCast(anode);

  this->SetInputVolumeNodeID(node->GetInputVolumeNodeID());
  this->SetOutputVolumeNodeID(node->GetOutputVolumeNodeID());
  this->SetResidualVolumeNodeID(node->GetResidualVolumeNodeID());
  this->SetMaskSegmentationNodeID(node->GetMaskSegmentationNodeID());
  this->SetMaskSegmentID(node->GetMaskSegmentID());
  this->SetMaskActive(node->GetMaskActive());
  this->SetMode(node->GetMode());
  this->SetNormalize(node->GetNormalize());
  this->SetNumberOfRings(node->GetNumberOfRings());
  this->SetRadSep(node->GetRadSep());
  this->SetXCenter(node->GetXCenter());
  this->SetYCenter(node->GetYCenter());
  this->SetSystemicVelocity(node->GetSystemicVelocity());
  this->SetRotationVelocity(node->GetRotationVelocity());
  this->SetRadialVelocity(node->GetRadialVelocity());
  this->SetVerticalVelocity(node->GetVerticalVelocity());
  this->SetVerticalRotationalGradient(node->GetVerticalRotationalGradient());
  this->SetVerticalRotationalGradientHeight(node->GetVerticalRotationalGradientHeight());
  this->SetVelocityDispersion(node->GetVelocityDispersion());
  this->SetInclination(node->GetInclination());
  this->SetInclinationError(node->GetInclinationError());
  this->SetPositionAngle(node->GetPositionAngle());
  this->SetPositionAngleError(node->GetPositionAngleError());
  this->SetScaleHeight(node->GetScaleHeight());
  this->SetColumnDensity(node->GetColumnDensity());
  this->SetDistance(node->GetDistance());

  this->SetPositionAngleFit(node->GetPositionAngleFit());
  this->SetRotationVelocityFit(node->GetRotationVelocityFit());
  this->SetRadialVelocityFit(node->GetRadialVelocityFit());
  this->SetVelocityDispersionFit(node->GetVelocityDispersionFit());
  this->SetInclinationFit(node->GetInclinationFit());
  this->SetXCenterFit(node->GetXCenterFit());
  this->SetYCenterFit(node->GetYCenterFit());
  this->SetSystemicVelocityFit(node->GetSystemicVelocityFit());
  this->SetScaleHeightFit(node->GetScaleHeightFit());
  this->SetADRIFTCorrection(node->GetADRIFTCorrection());
  this->SetLayerType(node->GetLayerType());
  this->SetFittingFunction(node->GetFittingFunction());
  this->SetWeightingFunction(node->GetWeightingFunction());
  this->SetNumberOfClounds(node->GetNumberOfClounds());
  this->SetCloudsColumnDensity(node->GetCloudsColumnDensity());
  this->SetTollerance(node->GetTollerance());
  this->SetTwoStage(node->GetTwoStage());
  this->SetRegularizationType(node->GetRegularizationType());
  this->SetSide(node->GetSide());
  this->SetInstrumentalBroadening(node->GetInstrumentalBroadening());
  this->SetRotationVelocityError(node->GetRotationVelocityError());
  this->SetMinimumVelocityDispersion(node->GetMinimumVelocityDispersion());
  this->SetMaximumVelocityDispersion(node->GetMaximumVelocityDispersion());
  this->SetEstimateErrors(node->GetEstimateErrors());
  this->SetStartRing(node->GetStartRing());
  this->SetBlankWeight(node->GetBlankWeight());
  this->SetNormalizeCube(node->GetNormalizeCube());
  this->SetSearchSNRCut(node->GetSearchSNRCut());
  this->SetSearchThreshold(node->GetSearchThreshold());
  this->SetSearchMinChannels(node->GetSearchMinChannels());
  this->SetSearchGrowthCut(node->GetSearchGrowthCut());
  this->SetRedshift(node->GetRedshift());
  this->SetRestFrequencies(node->GetRestFrequencies());
  this->SetRelativeIntensities(node->GetRelativeIntensities());
  this->SetOutputSerial(node->GetOutputSerial());
  this->SetStatus(node->GetStatus());
  this->SetOperation(node->GetOperation());
  this->SetFitSuccess(node->GetFitSuccess());
  this->SetContourLevel(node->GetContourLevel());
  this->SetXPosCenterIJK(node->GetXPosCenterIJK());
  this->SetYPosCenterIJK(node->GetYPosCenterIJK());
  this->SetXPosCenterRAS(node->GetXPosCenterRAS());
  this->SetYPosCenterRAS(node->GetYPosCenterRAS());
  this->SetZPosCenterRAS(node->GetZPosCenterRAS());
  this->SetPVPhi(node->GetPVPhi());
  this->SetYellowRotOldValue(node->GetYellowRotOldValue());
  this->SetYellowRotValue(node->GetYellowRotValue());
  this->SetGreenRotOldValue(node->GetGreenRotOldValue());
  this->SetGreenRotValue(node->GetGreenRotValue());

  this->EndModify(disabledModify);
}

//----------------------------------------------------------------------------
void vtkMRMLAstroModelingParametersNode::SetYellowRotValue(double rot)
{
  this->YellowRotValue = rot;
  this->InvokeCustomModifiedEvent(vtkMRMLAstroModelingParametersNode::YellowRotationModifiedEvent);
}

//----------------------------------------------------------------------------
void vtkMRMLAstroModelingParametersNode::SetGreenRotValue(double rot)
{
  this->GreenRotValue = rot;
  this->InvokeCustomModifiedEvent(vtkMRMLAstroModelingParametersNode::GreenRotationModifiedEvent);
}

//----------------------------------------------------------------------------
const char *vtkMRMLAstroModelingParametersNode::GetOperationAsString(int id)
{
  switch (id)
    {
    case ESTIMATE: return "Estimate";
    case CREATE: return "Create";
    case FIT: return "Fit";
    case UPDATE: return "Update";
    default:
      // invalid id
      return "";
    }
}

//----------------------------------------------------------------------------
int vtkMRMLAstroModelingParametersNode::GetOperationFromString(const char *name)
{
  if (name == nullptr)
    {
    // invalid name
    return -1;
    }
  for (int ii = ESTIMATE; ii <= UPDATE; ii++)
    {
    if (strcmp(name, GetOperationAsString(ii)) == 0)
      {
      // found a matching name
      return ii;
      }
    }
  // unknown name
  return -1;
}

//----------------------------------------------------------------------------
vtkMRMLTableNode *vtkMRMLAstroModelingParametersNode::GetParamsTableNode()
{
  if (!this->Scene)
    {
    return nullptr;
    }

  return vtkMRMLTableNode::SafeDownCast(this->GetNodeReference(this->GetTableNodeReferenceRole()));
}

//----------------------------------------------------------------------------
void vtkMRMLAstroModelingParametersNode::SetParamsTableNode(vtkMRMLTableNode* node)
{
  this->SetNodeReferenceID(this->GetTableNodeReferenceRole(), (node ? node->GetID() : nullptr));
}

//----------------------------------------------------------------------------
void vtkMRMLAstroModelingParametersNode::PrintSelf(ostream& os, vtkIndent indent)
{
  Superclass::PrintSelf(os,indent);

  os << "InputVolumeNodeID: " << ( (this->InputVolumeNodeID) ? this->InputVolumeNodeID : "None" ) << "\n";
  os << "OutputVolumeNodeID: " << ( (this->OutputVolumeNodeID) ? this->OutputVolumeNodeID : "None" ) << "\n";
  os << "ResidualVolumeNodeID: " << ( (this->ResidualVolumeNodeID) ? this->ResidualVolumeNodeID : "None" ) << "\n";
  os << "MaskSegmentationNodeID: " << ( (this->MaskSegmentationNodeID) ? this->MaskSegmentationNodeID : "None" ) << "\n";
  os << "MaskSegmentID: " << ( (this->MaskSegmentID) ? this->MaskSegmentID : "None" ) << "\n";
  os << "MaskActive: " << this->MaskActive << "\n";
  os << "Mode: " << ( (this->Mode) ? this->Mode : "None" ) << "\n";
  os << "Normalize: " << ( (this->Normalize) ? this->Normalize : "None" ) << "\n";
  os << "OutputSerial: " << this->OutputSerial << "\n";
  os << "NumberOfRings: " << this->NumberOfRings << "\n";
  os << "RadSep: " << this->RadSep << "\n";
  os << "XCenter: " << this->XCenter << "\n";
  os << "YCenter: " << this->YCenter << "\n";
  os << "SystemicVelocity: " << this->SystemicVelocity << "\n";
  os << "RotationVelocity: " << this->RotationVelocity << "\n";
  os << "RadialVelocity: " << this->RadialVelocity << "\n";
  os << "VerticalVelocity: " << this->VerticalVelocity << "\n";
  os << "VerticalRotationalGradient: " << this->VerticalRotationalGradient << "\n";
  os << "VerticalRotationalGradientHeight: " << this->VerticalRotationalGradientHeight << "\n";
  os << "VelocityDispersion: " << this->VelocityDispersion << "\n";
  os << "InclinationError: " << this->InclinationError << "\n";
  os << "PositionAngle: " << this->PositionAngle << "\n";
  os << "PositionAngleError: " << this->PositionAngleError << "\n";
  os << "ScaleHeight: " << this->ScaleHeight << "\n";
  os << "ColumnDensity: " << this->ColumnDensity << "\n";
  os << "Distance: " << this->Distance << "\n";

  os << "PositionAngleFit: " << this->PositionAngleFit << "\n";
  os << "RotationVelocityFit: " << this->RotationVelocityFit << "\n";
  os << "RadialVelocityFit: " << this->RadialVelocityFit << "\n";
  os << "VelocityDispersionFit: " << this->VelocityDispersionFit << "\n";
  os << "InclinationFit: " << this->InclinationFit << "\n";
  os << "XCenterFit: " << this->XCenterFit << "\n";
  os << "YCenterFit: " << this->YCenterFit << "\n";
  os << "SystemicVelocityFit: " << this->SystemicVelocityFit << "\n";
  os << "ScaleHeightFit: " << this->ScaleHeightFit << "\n";
  os << "ADRIFTCorrection: " << this->ADRIFTCorrection << "\n";
  os << "LayerType: " << this->LayerType << "\n";
  os << "FittingFunction: " << this->FittingFunction << "\n";
  os << "WeightingFunction: " << this->WeightingFunction << "\n";
  os << "NumberOfClounds: " << this->NumberOfClounds << "\n";
  os << "CloudsColumnDensity: " << this->CloudsColumnDensity << "\n";
  os << "Tollerance: " << this->Tollerance << "\n";
  os << "TwoStage: " << this->TwoStage << "\n";
  os << "RegularizationType: " << this->RegularizationType << "\n";
  os << "Side: " << this->Side << "\n";
  os << "InstrumentalBroadening: " << this->InstrumentalBroadening << "\n";
  os << "RotationVelocityError: " << this->RotationVelocityError << "\n";
  os << "MinimumVelocityDispersion: " << this->MinimumVelocityDispersion << "\n";
  os << "MaximumVelocityDispersion: " << this->MaximumVelocityDispersion << "\n";
  os << "EstimateErrors: " << this->EstimateErrors << "\n";
  os << "StartRing: " << this->StartRing << "\n";
  os << "BlankWeight: " << this->BlankWeight << "\n";
  os << "NormalizeCube: " << this->NormalizeCube << "\n";
  os << "SearchSNRCut: " << this->SearchSNRCut << "\n";
  os << "SearchThreshold: " << this->SearchThreshold << "\n";
  os << "SearchMinChannels: " << this->SearchMinChannels << "\n";
  os << "SearchGrowthCut: " << this->SearchGrowthCut << "\n";
  os << "Redshift: " << this->Redshift << "\n";
  os << "RestFrequencies: " << this->RestFrequencies << "\n";
  os << "RelativeIntensities: " << this->RelativeIntensities << "\n";
  os << "Status: " << this->Status << "\n";
  os << "Operation: " << this->GetOperationAsString(this->Operation) << "\n";
  os << "FitSuccess: " << this->FitSuccess << "\n";
  os << "ContourLevel: " << this->ContourLevel << "\n";
  os << "XPosCenterIJK: " << this->XPosCenterIJK << "\n";
  os << "YPosCenterIJK: " << this->YPosCenterIJK << "\n";
  os << "XPosCenterRAS: " << this->XPosCenterRAS << "\n";
  os << "YPosCenterRAS: " << this->YPosCenterRAS << "\n";
  os << "ZPosCenterRAS: " << this->ZPosCenterRAS << "\n";
  os << "PVPhi: " << this->PVPhi << "\n";
  os << "YellowRotOldValue: " << this->YellowRotOldValue << "\n";
  os << "YellowRotValue: " << this->YellowRotValue << "\n";
  os << "GreenRotOldValue: " << this->GreenRotOldValue << "\n";
  os << "GreenRotValue: " << this->GreenRotValue << "\n";
}

//----------------------------------------------------------------------------
void vtkMRMLAstroModelingParametersNode::UpdateReferenceID(const char *oldID, const char *newID)
{
  this->Superclass::UpdateReferenceID(oldID, newID);
  if (!oldID || !newID)
    {
    return;
    }
  if (this->InputVolumeNodeID && !strcmp(this->InputVolumeNodeID, oldID))
    {
    this->SetInputVolumeNodeID(newID);
    }
  if (this->OutputVolumeNodeID && !strcmp(this->OutputVolumeNodeID, oldID))
    {
    this->SetOutputVolumeNodeID(newID);
    }
  if (this->ResidualVolumeNodeID && !strcmp(this->ResidualVolumeNodeID, oldID))
    {
    this->SetResidualVolumeNodeID(newID);
    }
  if (this->MaskSegmentationNodeID && !strcmp(this->MaskSegmentationNodeID, oldID))
    {
    this->SetMaskSegmentationNodeID(newID);
    }
}
