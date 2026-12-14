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
#include <vtkMRMLAstroMomentMapsParametersNode.h>

//----------------------------------------------------------------------------
vtkMRMLNodeNewMacro(vtkMRMLAstroMomentMapsParametersNode);

//----------------------------------------------------------------------------
vtkMRMLAstroMomentMapsParametersNode::vtkMRMLAstroMomentMapsParametersNode()
{
  this->HideFromEditors = 1;

  this->InputVolumeNodeID = nullptr;
  this->ZeroMomentVolumeNodeID = nullptr;
  this->FirstMomentVolumeNodeID = nullptr;
  this->SecondMomentVolumeNodeID = nullptr;
  this->MaskSegmentationNodeID = nullptr;
  this->MaskSegmentID = nullptr;
  this->Cores = 0;
  this->MaskActive = false;
  this->GenerateZero = true;
  this->GenerateFirst = true;
  this->GenerateSecond = true;
  this->IntensityMin = -1.;
  this->IntensityMax = 1.;
  this->VelocityMin = -1.;
  this->VelocityMax = 1.;
  this->OutputSerial = 1;
  this->Status = 0;
}

//----------------------------------------------------------------------------
vtkMRMLAstroMomentMapsParametersNode::~vtkMRMLAstroMomentMapsParametersNode()
{
  if (this->InputVolumeNodeID)
    {
    delete [] this->InputVolumeNodeID;
    this->InputVolumeNodeID = nullptr;
    }

  if (this->ZeroMomentVolumeNodeID)
    {
    delete [] this->ZeroMomentVolumeNodeID;
    this->ZeroMomentVolumeNodeID = nullptr;
    }

  if (this->FirstMomentVolumeNodeID)
    {
    delete [] this->FirstMomentVolumeNodeID;
    this->FirstMomentVolumeNodeID = nullptr;
    }

  if (this->SecondMomentVolumeNodeID)
    {
    delete [] this->SecondMomentVolumeNodeID;
    this->SecondMomentVolumeNodeID = nullptr;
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
void vtkMRMLAstroMomentMapsParametersNode::ReadXMLAttributes(const char** atts)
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

    if (!strcmp(attName, "ZeroMomentVolumeNodeID"))
      {
      this->SetZeroMomentVolumeNodeID(attValue);
      continue;
      }

    if (!strcmp(attName, "FirstMomentVolumeNodeID"))
      {
      this->SetFirstMomentVolumeNodeID(attValue);
      continue;
      }

    if (!strcmp(attName, "SecondMomentVolumeNodeID"))
      {
      this->SetSecondMomentVolumeNodeID(attValue);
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

    if (!strcmp(attName, "Cores"))
      {
      this->Cores = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "MaskActive"))
      {
      this->MaskActive = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "GenerateZero"))
      {
      this->GenerateZero = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "GenerateFirst"))
      {
      this->GenerateFirst = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "GenerateSecond"))
      {
      this->GenerateSecond = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "IntensityMin"))
      {
      this->IntensityMin = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "IntensityMax"))
      {
      this->IntensityMax = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "VelocityMin"))
      {
      this->VelocityMin = StringToDouble(attValue);
      continue;
      }

    if (!strcmp(attName, "VelocityMax"))
      {
      this->VelocityMax = StringToDouble(attValue);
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
    }
}

//----------------------------------------------------------------------------
void vtkMRMLAstroMomentMapsParametersNode::WriteXML(ostream& of, int nIndent)
{
  Superclass::WriteXML(of, nIndent);

  vtkIndent indent(nIndent);

  if (this->InputVolumeNodeID != nullptr)
    {
    of << indent << " inputVolumeNodeID=\"" << this->InputVolumeNodeID << "\"";
    }

  if (this->ZeroMomentVolumeNodeID != nullptr)
    {
    of << indent << " ZeroMomentVolumeNodeID=\"" << this->ZeroMomentVolumeNodeID << "\"";
    }

  if (this->FirstMomentVolumeNodeID != nullptr)
    {
    of << indent << " FirstMomentVolumeNodeID=\"" << this->FirstMomentVolumeNodeID << "\"";
    }

  if (this->SecondMomentVolumeNodeID != nullptr)
    {
    of << indent << " SecondMomentVolumeNodeID=\"" << this->SecondMomentVolumeNodeID << "\"";
    }

  if (this->MaskSegmentationNodeID != nullptr)
    {
    of << indent << " MaskSegmentationNodeID=\"" << this->MaskSegmentationNodeID << "\"";
    }

  if (this->MaskSegmentID != nullptr)
    {
    of << indent << " MaskSegmentID=\"" << this->MaskSegmentID << "\"";
    }

  of << indent << " Cores=\"" << this->Cores << "\"";
  of << indent << " MaskActive=\"" << this->MaskActive << "\"";
  of << indent << " GenerateZero=\"" << this->GenerateZero << "\"";
  of << indent << " GenerateFirst=\"" << this->GenerateFirst << "\"";
  of << indent << " GenerateSecond=\"" << this->GenerateSecond << "\"";
  of << indent << " IntensityMin=\"" << this->IntensityMin << "\"";
  of << indent << " IntensityMax=\"" << this->IntensityMax << "\"";
  of << indent << " VelocityMin=\"" << this->VelocityMin << "\"";
  of << indent << " VelocityMax=\"" << this->VelocityMax << "\"";
  of << indent << " OutputSerial=\"" << this->OutputSerial << "\"";
  of << indent << " Status=\"" << this->Status << "\"";
}

//----------------------------------------------------------------------------
// Copy the node\"s attributes to this object.
// Does NOT copy: ID, FilePrefix, Name, SliceID
void vtkMRMLAstroMomentMapsParametersNode::Copy(vtkMRMLNode *anode)
{
  int disabledModify = this->StartModify();
  
  Superclass::Copy(anode);
  vtkMRMLAstroMomentMapsParametersNode *node = vtkMRMLAstroMomentMapsParametersNode::SafeDownCast(anode);

  this->SetInputVolumeNodeID(node->GetInputVolumeNodeID());
  this->SetZeroMomentVolumeNodeID(node->GetZeroMomentVolumeNodeID());
  this->SetFirstMomentVolumeNodeID(node->GetFirstMomentVolumeNodeID());
  this->SetSecondMomentVolumeNodeID(node->GetSecondMomentVolumeNodeID());
  this->SetMaskSegmentationNodeID(node->GetMaskSegmentationNodeID());
  this->SetMaskSegmentID(node->GetMaskSegmentID());
  this->SetCores(node->GetCores());
  this->SetMaskActive(node->GetMaskActive());
  this->SetGenerateZero(node->GetGenerateZero());
  this->SetGenerateFirst(node->GetGenerateFirst());
  this->SetGenerateSecond(node->GetGenerateSecond());
  this->SetIntensityMin(node->GetIntensityMin());
  this->SetIntensityMax(node->GetIntensityMax());
  this->SetVelocityMin(node->GetVelocityMin());
  this->SetVelocityMax(node->GetVelocityMax());
  this->SetOutputSerial(node->GetOutputSerial());
  this->SetStatus(node->GetStatus());

  this->EndModify(disabledModify);
}

//----------------------------------------------------------------------------
void vtkMRMLAstroMomentMapsParametersNode::PrintSelf(ostream& os, vtkIndent indent)
{
  Superclass::PrintSelf(os,indent);

  os << indent << "InputVolumeNodeID: " << ( (this->InputVolumeNodeID) ? this->InputVolumeNodeID : "None" ) << "\n";
  os << indent << "ZeroMomentVolumeNodeID: " << ( (this->ZeroMomentVolumeNodeID) ? this->ZeroMomentVolumeNodeID : "None" ) << "\n";
  os << indent << "FirstMomentVolumeNodeID: " << ( (this->FirstMomentVolumeNodeID) ? this->FirstMomentVolumeNodeID : "None" ) << "\n";
  os << indent << "SecondMomentVolumeNodeID: " << ( (this->SecondMomentVolumeNodeID) ? this->SecondMomentVolumeNodeID : "None" ) << "\n";
  os << indent << "MaskSegmentationNodeID: " << ( (this->MaskSegmentationNodeID) ? this->MaskSegmentationNodeID : "None" ) << "\n";
  os << indent << "MaskSegmentID: " << ( (this->MaskSegmentID) ? this->MaskSegmentID : "None" ) << "\n";
  os << indent << "MaskActive: " << this->MaskActive << "\n";
  os << indent << "GenerateZero: " << this->GenerateZero << "\n";
  os << indent << "GenerateFirst: " << this->GenerateFirst << "\n";
  os << indent << "GenerateSecond: " << this->GenerateSecond << "\n";
  os << indent << "IntensityMin: " << this->IntensityMin << "\n";
  os << indent << "IntensityMax: " << this->IntensityMax << "\n";
  os << indent << "VelocityMin: " << this->VelocityMin << "\n";
  os << indent << "VelocityMax: " << this->VelocityMax << "\n";
  os << indent << "OutputSerial: " << this->OutputSerial << "\n";
  os << indent << "Status: " << this->Status << "\n";
  if (this->Cores != 0)
    {
    os << indent << "Number of CPU cores: "<< this->Cores<< "\n";
    }
}

//----------------------------------------------------------------------------
void vtkMRMLAstroMomentMapsParametersNode::UpdateReferenceID(const char *oldID, const char *newID)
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
  if (this->ZeroMomentVolumeNodeID && !strcmp(this->ZeroMomentVolumeNodeID, oldID))
    {
    this->SetZeroMomentVolumeNodeID(newID);
    }
  if (this->FirstMomentVolumeNodeID && !strcmp(this->FirstMomentVolumeNodeID, oldID))
    {
    this->SetFirstMomentVolumeNodeID(newID);
    }
  if (this->SecondMomentVolumeNodeID && !strcmp(this->SecondMomentVolumeNodeID, oldID))
    {
    this->SetSecondMomentVolumeNodeID(newID);
    }
  if (this->MaskSegmentationNodeID && !strcmp(this->MaskSegmentationNodeID, oldID))
    {
    this->SetMaskSegmentationNodeID(newID);
    }
}
