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
#include <vtkMRMLMarkupsROINode.h>
#include <vtkMRMLTableNode.h>
#include <vtkMRMLTransformNode.h>
#include <vtkMRMLVolumeNode.h>

// CropModuleMRML includes
#include <vtkMRMLAstroMaskingParametersNode.h>

//------------------------------------------------------------------------------
const char* vtkMRMLAstroMaskingParametersNode::ROI_REFERENCE_ROLE = "ROI";

//----------------------------------------------------------------------------
vtkMRMLNodeNewMacro(vtkMRMLAstroMaskingParametersNode);

//----------------------------------------------------------------------------
vtkMRMLAstroMaskingParametersNode::vtkMRMLAstroMaskingParametersNode()
{
  this->HideFromEditors = 1;

  this->InputVolumeNodeID = nullptr;
  this->MaskSegmentationNodeID = nullptr;
  this->MaskSegmentID = nullptr;
  this->OutputVolumeNodeID = nullptr;
  this->Mode = nullptr;
  this->SetMode("ROI");
  this->Operation = nullptr;
  this->SetOperation("Blank");
  this->BlankRegion = nullptr;
  this->SetBlankRegion("Outside");
  this->BlankValue = nullptr;
  this->SetBlankValue("NaN");
  this->OutputSerial = 1;
  this->Status = 0;
}

//----------------------------------------------------------------------------
vtkMRMLAstroMaskingParametersNode::~vtkMRMLAstroMaskingParametersNode()
{
  if (this->InputVolumeNodeID)
    {
    delete [] this->InputVolumeNodeID;
    this->InputVolumeNodeID = nullptr;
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

  if (this->OutputVolumeNodeID)
    {
    delete [] this->OutputVolumeNodeID;
    this->OutputVolumeNodeID = nullptr;
    }

  if (this->Mode)
    {
    delete [] this->Mode;
    this->Mode = nullptr;
    }

  if (this->Operation)
    {
    delete [] this->Operation;
    this->Operation = nullptr;
    }

  if (this->BlankRegion)
    {
    delete [] this->BlankRegion;
    this->BlankRegion = nullptr;
    }

  if (this->BlankValue)
    {
    delete [] this->BlankValue;
    this->BlankValue = nullptr;
    }
}

//----------------------------------------------------------------------------
const char *vtkMRMLAstroMaskingParametersNode::GetROINodeReferenceRole()
{
  return vtkMRMLAstroMaskingParametersNode::ROI_REFERENCE_ROLE;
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
}// end namespace

//----------------------------------------------------------------------------
void vtkMRMLAstroMaskingParametersNode::SetROINode(vtkMRMLMarkupsROINode* node)
{
  this->SetNodeReferenceID(this->GetROINodeReferenceRole(), (node ? node->GetID() : nullptr));
}

//----------------------------------------------------------------------------
vtkMRMLMarkupsROINode *vtkMRMLAstroMaskingParametersNode::GetROINode()
{
  if (!this->Scene)
    {
    return nullptr;
    }

  return vtkMRMLMarkupsROINode::SafeDownCast(this->GetNodeReference(this->GetROINodeReferenceRole()));
}

//----------------------------------------------------------------------------
void vtkMRMLAstroMaskingParametersNode::ReadXMLAttributes(const char** atts)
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

    if (!strcmp(attName, "outputVolumeNodeID"))
      {
      this->SetOutputVolumeNodeID(attValue);
      continue;
      }

    if (!strcmp(attName, "Mode"))
      {
      this->SetMode(attValue);
      continue;
      }

    if (!strcmp(attName, "Operation"))
      {
      this->SetOperation(attValue);
      continue;
      }

    if (!strcmp(attName, "BlankRegion"))
      {
      this->SetBlankRegion(attValue);
      continue;
      }

    if (!strcmp(attName, "BlankValue"))
      {
      this->SetBlankValue(attValue);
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
void vtkMRMLAstroMaskingParametersNode::WriteXML(ostream& of, int nIndent)
{
  Superclass::WriteXML(of, nIndent);

  vtkIndent indent(nIndent);

  if (this->InputVolumeNodeID != nullptr)
    {
    of << indent << " inputVolumeNodeID=\"" << this->InputVolumeNodeID << "\"";
    }

  if (this->MaskSegmentationNodeID != nullptr)
    {
    of << indent << " MaskSegmentationNodeID=\"" << this->MaskSegmentationNodeID << "\"";
    }

  if (this->MaskSegmentID != nullptr)
    {
    of << indent << " MaskSegmentID=\"" << this->MaskSegmentID << "\"";
    }

  if (this->OutputVolumeNodeID != nullptr)
    {
    of << indent << " outputVolumeNodeID=\"" << this->OutputVolumeNodeID << "\"";
    }

  if (this->Mode != nullptr)
    {
    of << indent << " Mode=\"" << this->Mode << "\"";
    }

  if (this->Operation != nullptr)
    {
    of << indent << " Operation=\"" << this->Operation << "\"";
    }

  if (this->BlankRegion != nullptr)
    {
    of << indent << " BlankRegion=\"" << this->BlankRegion << "\"";
    }

  if (this->BlankValue != nullptr)
    {
    of << indent << " BlankValue=\"" << this->BlankValue << "\"";
    }

  of << indent << " OutputSerial=\"" << this->OutputSerial << "\"";
  of << indent << " Status=\"" << this->Status << "\"";
}

//----------------------------------------------------------------------------
// Copy the node\"s attributes to this object.
// Does NOT copy: ID, FilePrefix, Name, SliceID
void vtkMRMLAstroMaskingParametersNode::Copy(vtkMRMLNode *anode)
{
  int disabledModify = this->StartModify();
  
  Superclass::Copy(anode);
  vtkMRMLAstroMaskingParametersNode *node = vtkMRMLAstroMaskingParametersNode::SafeDownCast(anode);

  this->SetInputVolumeNodeID(node->GetInputVolumeNodeID());
  this->SetMaskSegmentationNodeID(node->GetMaskSegmentationNodeID());
  this->SetMaskSegmentID(node->GetMaskSegmentID());
  this->SetOutputVolumeNodeID(node->GetOutputVolumeNodeID());
  this->SetMode(node->GetMode());
  this->SetOperation(node->GetOperation());
  this->SetBlankRegion(node->GetBlankRegion());
  this->SetBlankValue(node->GetBlankValue());
  this->SetOutputSerial(node->GetOutputSerial());
  this->SetStatus(node->GetStatus());

  this->EndModify(disabledModify);
}

//----------------------------------------------------------------------------
void vtkMRMLAstroMaskingParametersNode::PrintSelf(ostream& os, vtkIndent indent)
{
  Superclass::PrintSelf(os,indent);

  os << indent << "InputVolumeNodeID: " << ( (this->InputVolumeNodeID) ? this->InputVolumeNodeID : "None" ) << "\n";
  os << indent << "MaskSegmentationNodeID: " << ( (this->MaskSegmentationNodeID) ? this->MaskSegmentationNodeID : "None" ) << "\n";
  os << indent << "MaskSegmentID: " << ( (this->MaskSegmentID) ? this->MaskSegmentID : "None" ) << "\n";
  os << indent << "OutputVolumeNodeID: " << ( (this->OutputVolumeNodeID) ? this->OutputVolumeNodeID : "None" ) << "\n";
  os << indent << "Mode: " << ( (this->Mode) ? this->Mode : "None" ) << "\n";
  os << indent << "Operation: " << ( (this->Operation) ? this->Operation : "None" ) << "\n";
  os << indent << "BlankRegion: " << ( (this->BlankRegion) ? this->BlankRegion : "None" ) << "\n";
  os << indent << "BlankValue: " << ( (this->BlankValue) ? this->BlankValue : "None" ) << "\n";
  os << indent << "OutputSerial: " << this->OutputSerial << "\n";
  os << indent << "Status: " << this->Status << "\n";
}

//----------------------------------------------------------------------------
void vtkMRMLAstroMaskingParametersNode::UpdateReferenceID(const char *oldID, const char *newID)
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
  if (this->MaskSegmentationNodeID && !strcmp(this->MaskSegmentationNodeID, oldID))
    {
    this->SetMaskSegmentationNodeID(newID);
    }
  if (this->OutputVolumeNodeID && !strcmp(this->OutputVolumeNodeID, oldID))
    {
    this->SetOutputVolumeNodeID(newID);
    }
}
