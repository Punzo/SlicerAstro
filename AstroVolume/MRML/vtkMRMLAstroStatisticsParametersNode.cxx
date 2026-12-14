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
#include <vtkMRMLAstroStatisticsParametersNode.h>

//------------------------------------------------------------------------------
const char* vtkMRMLAstroStatisticsParametersNode::TABLE_REFERENCE_ROLE = "Table";
const char* vtkMRMLAstroStatisticsParametersNode::ROI_REFERENCE_ROLE = "ROI";

//----------------------------------------------------------------------------
vtkMRMLNodeNewMacro(vtkMRMLAstroStatisticsParametersNode);

//----------------------------------------------------------------------------
vtkMRMLAstroStatisticsParametersNode::vtkMRMLAstroStatisticsParametersNode()
{
  this->HideFromEditors = 1;

  this->InputVolumeNodeID = nullptr;
  this->MaskSegmentationNodeID = nullptr;
  this->MaskSegmentID = nullptr;
  this->Mode = nullptr;
  this->SetMode("ROI");
  this->Cores = 0;
  this->Max = true;
  this->Mean = true;
  this->Median = true;
  this->Min = true;
  this->Npixels = true;
  this->Std = true;
  this->Sum = true;
  this->TotalFlux = true;
  this->OutputSerial = 1;
  this->Status = 0;
}

//----------------------------------------------------------------------------
vtkMRMLAstroStatisticsParametersNode::~vtkMRMLAstroStatisticsParametersNode()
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

  if (this->Mode)
    {
    delete [] this->Mode;
    this->Mode = nullptr;
    }
}

//----------------------------------------------------------------------------
const char *vtkMRMLAstroStatisticsParametersNode::GetTableNodeReferenceRole()
{
  return vtkMRMLAstroStatisticsParametersNode::TABLE_REFERENCE_ROLE;
}

//----------------------------------------------------------------------------
const char *vtkMRMLAstroStatisticsParametersNode::GetROINodeReferenceRole()
{
  return vtkMRMLAstroStatisticsParametersNode::ROI_REFERENCE_ROLE;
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
void vtkMRMLAstroStatisticsParametersNode::SetTableNode(vtkMRMLTableNode* node)
{
  this->SetNodeReferenceID(this->GetTableNodeReferenceRole(), (node ? node->GetID() : nullptr));
}

//----------------------------------------------------------------------------
vtkMRMLTableNode *vtkMRMLAstroStatisticsParametersNode::GetTableNode()
{
  if (!this->Scene)
    {
    return nullptr;
    }

  return vtkMRMLTableNode::SafeDownCast(this->GetNodeReference(this->GetTableNodeReferenceRole()));
}

//----------------------------------------------------------------------------
void vtkMRMLAstroStatisticsParametersNode::SetROINode(vtkMRMLMarkupsROINode* node)
{
  this->SetNodeReferenceID(this->GetROINodeReferenceRole(), (node ? node->GetID() : nullptr));
}

//----------------------------------------------------------------------------
vtkMRMLMarkupsROINode *vtkMRMLAstroStatisticsParametersNode::GetROINode()
{
  if (!this->Scene)
    {
    return nullptr;
    }

  return vtkMRMLMarkupsROINode::SafeDownCast(this->GetNodeReference(this->GetROINodeReferenceRole()));
}

//----------------------------------------------------------------------------
void vtkMRMLAstroStatisticsParametersNode::ReadXMLAttributes(const char** atts)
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

    if (!strcmp(attName, "Mode"))
      {
      this->SetMode(attValue);
      continue;
      }

    if (!strcmp(attName, "Cores"))
      {
      this->Cores = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "Max"))
      {
      this->Max = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "Mean"))
      {
      this->Mean = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "Median"))
      {
      this->Median = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "Min"))
      {
      this->Min = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "Npixels"))
      {
      this->Npixels = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "Std"))
      {
      this->Std = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "Sum"))
      {
      this->Sum = StringToInt(attValue);
      continue;
      }

    if (!strcmp(attName, "TotalFlux"))
      {
      this->TotalFlux = StringToInt(attValue);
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
void vtkMRMLAstroStatisticsParametersNode::WriteXML(ostream& of, int nIndent)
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

  if (this->Mode != nullptr)
    {
    of << indent << " Mode=\"" << this->Mode << "\"";
    }

  of << indent << " Cores=\"" << this->Cores << "\"";
  of << indent << " Max=\"" << this->Max << "\"";
  of << indent << " Mean=\"" << this->Mean << "\"";
  of << indent << " Median=\"" << this->Median << "\"";
  of << indent << " Min=\"" << this->Min << "\"";
  of << indent << " Npixels=\"" << this->Npixels << "\"";
  of << indent << " Std=\"" << this->Std << "\"";
  of << indent << " Sum=\"" << this->Sum << "\"";
  of << indent << " TotalFlux=\"" << this->TotalFlux << "\"";
  of << indent << " OutputSerial=\"" << this->OutputSerial << "\"";
  of << indent << " Status=\"" << this->Status << "\"";
}

//----------------------------------------------------------------------------
// Copy the node\"s attributes to this object.
// Does NOT copy: ID, FilePrefix, Name, SliceID
void vtkMRMLAstroStatisticsParametersNode::Copy(vtkMRMLNode *anode)
{
  int disabledModify = this->StartModify();
  
  Superclass::Copy(anode);
  vtkMRMLAstroStatisticsParametersNode *node = vtkMRMLAstroStatisticsParametersNode::SafeDownCast(anode);

  this->SetInputVolumeNodeID(node->GetInputVolumeNodeID());
  this->SetMaskSegmentationNodeID(node->GetMaskSegmentationNodeID());
  this->SetMaskSegmentID(node->GetMaskSegmentID());
  this->SetMode(node->GetMode());
  this->SetCores(node->GetCores());
  this->SetMax(node->GetMax());
  this->SetMean(node->GetMean());
  this->SetMedian(node->GetMedian());
  this->SetMin(node->GetMin());
  this->SetNpixels(node->GetNpixels());
  this->SetStd(node->GetStd());
  this->SetSum(node->GetSum());
  this->SetTotalFlux(node->GetTotalFlux());
  this->SetOutputSerial(node->GetOutputSerial());
  this->SetStatus(node->GetStatus());

  this->EndModify(disabledModify);
}

//----------------------------------------------------------------------------
void vtkMRMLAstroStatisticsParametersNode::PrintSelf(ostream& os, vtkIndent indent)
{
  Superclass::PrintSelf(os,indent);

  os << indent << "InputVolumeNodeID: " << ( (this->InputVolumeNodeID) ? this->InputVolumeNodeID : "None" ) << "\n";
  os << indent << "MaskSegmentationNodeID: " << ( (this->MaskSegmentationNodeID) ? this->MaskSegmentationNodeID : "None" ) << "\n";
  os << indent << "MaskSegmentID: " << ( (this->MaskSegmentID) ? this->MaskSegmentID : "None" ) << "\n";
  os << indent << "Mode: " << ( (this->Mode) ? this->Mode : "None" ) << "\n";
  os << indent << "Max: " << this->Max << "\n";
  os << indent << "Mean: " << this->Mean << "\n";
  os << indent << "Median: " << this->Median << "\n";
  os << indent << "Min: " << this->Min << "\n";
  os << indent << "Npixels: " << this->Npixels << "\n";
  os << indent << "Std: " << this->Std << "\n";
  os << indent << "Sum: " << this->Sum << "\n";
  os << indent << "TotalFlux: " << this->TotalFlux << "\n";
  os << indent << "OutputSerial: " << this->OutputSerial << "\n";
  os << indent << "Status: " << this->Status << "\n";
  if (this->Cores != 0)
    {
    os << indent << "Number of CPU cores: "<< this->Cores<< "\n";
    }
}

//----------------------------------------------------------------------------
void vtkMRMLAstroStatisticsParametersNode::UpdateReferenceID(const char *oldID, const char *newID)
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
}
