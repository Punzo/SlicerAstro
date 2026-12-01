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

#ifndef __vtkMRMLAstroMaskingParametersNode_h
#define __vtkMRMLAstroMaskingParametersNode_h

// MRML includes
#include <vtkMRML.h>
#include <vtkMRMLScene.h>
#include <vtkMRMLNode.h>

// Export includes
#include <vtkSlicerAstroVolumeModuleMRMLExport.h>

class vtkMRMLMarkupsROINode;
class vtkMRMLTableNode;
class vtkMRMLTransformNode;

/// \brief MRML parameter node for the AstroMasking module.
///
/// \ingroup SlicerAstro_QtModules_AstroMasking
class VTK_MRML_ASTRO_EXPORT vtkMRMLAstroMaskingParametersNode : public vtkMRMLNode
{
  public:

  static vtkMRMLAstroMaskingParametersNode *New();
  vtkTypeMacro(vtkMRMLAstroMaskingParametersNode,vtkMRMLNode);
  void PrintSelf(ostream& os, vtkIndent indent) override;

  virtual vtkMRMLNode* CreateNodeInstance() override;

  /// Set node attributes
  virtual void ReadXMLAttributes( const char** atts) override;

  /// Write this node's information to a MRML file in XML format.
  virtual void WriteXML(ostream& of, int indent) override;

  /// Copy the node's attributes to this object
  virtual void Copy(vtkMRMLNode *node) override;

  /// Update the IDs of the referenced nodes (stored as strings) when they
  /// change, e.g. when a scene is imported and node IDs are renamed
  virtual void UpdateReferenceID(const char *oldID, const char *newID) override;

  /// Get node XML tag name (like Volume, Model)
  virtual const char* GetNodeTagName() override {return "AstroMaskingParameters";};

  /// Set/Get the InputVolumeNodeID.
  /// \sa SetInputVolumeNodeID(), GetInputVolumeNodeID()
  vtkSetStringMacro(InputVolumeNodeID);
  vtkGetStringMacro(InputVolumeNodeID);

  /// Set/Get the MaskSegmentationNodeID: segmentation of the input mask.
  /// \sa SetMaskSegmentationNodeID(), GetMaskSegmentationNodeID()
  vtkSetStringMacro(MaskSegmentationNodeID);
  vtkGetStringMacro(MaskSegmentationNodeID);

  /// Set/Get the MaskSegmentID: segment of the input mask (in the
  /// segmentation MaskSegmentationNodeID).
  /// \sa SetMaskSegmentID(), GetMaskSegmentID()
  vtkSetStringMacro(MaskSegmentID);
  vtkGetStringMacro(MaskSegmentID);

  /// Set/Get the OutputVolumeNodeID.
  /// \sa SetOutputVolumeNodeID(), GetOutputVolumeNodeID()
  vtkSetStringMacro(OutputVolumeNodeID);
  vtkGetStringMacro(OutputVolumeNodeID);

  /// Get MRML ROI node
  vtkMRMLMarkupsROINode* GetROINode();

  /// Set MRML ROI node
  void SetROINode(vtkMRMLMarkupsROINode* node);

  /// Set/Get the Mode.
  /// Default is "ROI"
  /// \sa SetMode(), GetMode()
  vtkSetStringMacro(Mode);
  vtkGetStringMacro(Mode);

  /// Set/Get the Operation.
  /// Default is "Blank"
  /// \sa SetOperation(), GetOperation()
  vtkSetStringMacro(Operation);
  vtkGetStringMacro(Operation);

  /// Set/Get the BlankRegion.
  /// Default is "Outside"
  /// \sa SetBlankRegion(), GetBlankRegion()
  vtkSetStringMacro(BlankRegion);
  vtkGetStringMacro(BlankRegion);

  /// Set/Get the BlankValue.
  /// Default is "NaN"
  /// \sa SetBlankValue(), GetBlankValue()
  vtkSetStringMacro(BlankValue);
  vtkGetStringMacro(BlankValue);

  /// Set/Get the OutputSerial.
  /// \sa SetOutputSerial(), GetOutputSerial()
  vtkSetMacro(OutputSerial,int);
  vtkGetMacro(OutputSerial,int);

  /// Set/Get the Status.
  /// \sa SetStatus(), GetStatus()
  vtkSetMacro(Status,int);
  vtkGetMacro(Status,int);

protected:
  vtkMRMLAstroMaskingParametersNode();
  ~vtkMRMLAstroMaskingParametersNode() override;

  vtkMRMLAstroMaskingParametersNode(const vtkMRMLAstroMaskingParametersNode&);
  void operator=(const vtkMRMLAstroMaskingParametersNode&);

  static const char* ROI_REFERENCE_ROLE;
  const char *GetROINodeReferenceRole();

  static const char* ROI_ALIGNMENTTRANSFORM_REFERENCE_ROLE;
  const char *GetROIAlignmentTransformNodeReferenceRole();

  char *InputVolumeNodeID;
  char *MaskSegmentationNodeID;
  char *MaskSegmentID;
  char *OutputVolumeNodeID;
  char *Mode;
  char *Operation;
  char *BlankRegion;
  char *BlankValue;

  int OutputSerial;
  int Status;
};

#endif
