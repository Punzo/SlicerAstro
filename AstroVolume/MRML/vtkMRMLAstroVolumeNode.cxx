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
#include <string>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <math.h>

// VTK includes
#include <vtkCollection.h>
#include <vtkImageData.h>
#include <vtkMath.h>
#include <vtkPoints.h>
#include <vtkNew.h>
#include <vtkObjectFactory.h>
#include <vtkPointData.h>

// AstroVolume includes
#include <vtkSlicerAstroConfigure.h>
#include "vtkSlicerAstroSMPTools.h"

// MRML includes
#include <vtkMRMLMarkupsROINode.h>
#include <vtkMRMLAstroVolumeDisplayNode.h>
#include <vtkMRMLAstroVolumeNode.h>
#include <vector>
#include <cmath>
#include <algorithm>
#include <vtkMRMLAstroVolumeStorageNode.h>
#include <vtkMRMLVolumeNode.h>
#include <vtkMRMLTransformNode.h>
#include <vtkMRMLAbstractViewNode.h>
#include <vtkMRMLFolderDisplayNode.h>
#include <vtkMRMLSegmentationDisplayNode.h>
#include <vtkMRMLSegmentationNode.h>
#include <vtkMRMLSelectionNode.h>
#include <vtkSegmentation.h>
#include <vtkMRMLI18N.h>
#include <vtkMRMLSliceCompositeNode.h>
#include <vtkMRMLSliceNode.h>
#include <vtkMRMLVolumePropertyNode.h>
#include <vtkMRMLVolumeRenderingDisplayNode.h>
#include <functional>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>


//------------------------------------------------------------------------------
const char* vtkMRMLAstroVolumeNode::PRESET_REFERENCE_ROLE = "preset";
const char* vtkMRMLAstroVolumeNode::VOLUMEPROPERTY_REFERENCE_ROLE = "volumeProperty";
const char* vtkMRMLAstroVolumeNode::ROI_REFERENCE_ROLE = "ROI";
const char* vtkMRMLAstroVolumeNode::ROI_ALIGNMENTTRANSFORM_REFERENCE_ROLE = "roiAlignmentTransform";

//----------------------------------------------------------------------------
vtkMRMLNodeNewMacro(vtkMRMLAstroVolumeNode);

//----------------------------------------------------------------------------
vtkMRMLAstroVolumeNode::vtkMRMLAstroVolumeNode()
{
  this->SceneFormat = vtkMRMLAstroVolumeNode::GetCurrentSceneFormat();
}

//----------------------------------------------------------------------------
vtkMRMLAstroVolumeNode::~vtkMRMLAstroVolumeNode()
{
}

//----------------------------------------------------------------------------
const char *vtkMRMLAstroVolumeNode::GetPresetNodeReferenceRole()
{
  return vtkMRMLAstroVolumeNode::PRESET_REFERENCE_ROLE;
}

//----------------------------------------------------------------------------
const char *vtkMRMLAstroVolumeNode::GetVolumePropertyNodeReferenceRole()
{
  return vtkMRMLAstroVolumeNode::VOLUMEPROPERTY_REFERENCE_ROLE;
}

//----------------------------------------------------------------------------
const char *vtkMRMLAstroVolumeNode::GetROINodeReferenceRole()
{
  return vtkMRMLAstroVolumeNode::ROI_REFERENCE_ROLE;
}

//----------------------------------------------------------------------------
const char *vtkMRMLAstroVolumeNode::GetROIAlignmentTransformNodeReferenceRole()
{
  return vtkMRMLAstroVolumeNode::ROI_ALIGNMENTTRANSFORM_REFERENCE_ROLE;
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeNode::DoubleToString(double value)
{
  std::string stringValue;
  for (int precision = std::numeric_limits<double>::digits10;
       precision <= std::numeric_limits<double>::max_digits10; precision++)
    {
    std::ostringstream strstream;
    strstream.imbue(std::locale::classic());
    strstream << std::setprecision(precision) << value;
    stringValue = strstream.str();
    std::istringstream readBack(stringValue);
    readBack.imbue(std::locale::classic());
    double readValue = 0.;
    if ((readBack >> readValue) && readValue == value)
      {
      break;
      }
    }
  return stringValue;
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

//----------------------------------------------------------------------------
template <typename T> bool isNaN(T value)
{
  return value != value;
}

}// end namespace

//----------------------------------------------------------------------------
void vtkMRMLAstroVolumeNode::ReadXMLAttributes(const char** atts)
{
  this->Superclass::ReadXMLAttributes(atts);

  // scenes of SlicerAstro before 2.0 have no scene format
  this->SceneFormat = 0;
  for (const char** att = atts; att && *att && *(att + 1); att += 2)
    {
    if (!strcmp(*att, "slicerAstroSceneFormat"))
      {
      this->SceneFormat = atoi(*(att + 1));
      }
    }
}

//----------------------------------------------------------------------------
void vtkMRMLAstroVolumeNode::WriteXML(ostream& of, int nIndent)
{
  this->Superclass::WriteXML(of, nIndent);

  of << " slicerAstroSceneFormat=\"" << vtkMRMLAstroVolumeNode::GetCurrentSceneFormat() << "\"";
}

//----------------------------------------------------------------------------
void vtkMRMLAstroVolumeNode::Copy(vtkMRMLNode *anode)
{
  vtkMRMLAstroVolumeNode *astroVolumeNode = vtkMRMLAstroVolumeNode::SafeDownCast(anode);
  if (!astroVolumeNode)
    {
    return;
    }

  this->Superclass::Copy(astroVolumeNode);
  this->SceneFormat = astroVolumeNode->GetSceneFormat();
}

//----------------------------------------------------------------------------
void vtkMRMLAstroVolumeNode::PrintSelf(ostream& os, vtkIndent indent)
{
  this->Superclass::PrintSelf(os,indent);
}

//---------------------------------------------------------------------------
vtkMRMLAstroVolumeDisplayNode* vtkMRMLAstroVolumeNode::GetAstroVolumeDisplayNode()
{
  return vtkMRMLAstroVolumeDisplayNode::SafeDownCast(this->GetDisplayNode());
}

//---------------------------------------------------------------------------
vtkMRMLAstroVolumeNode* vtkMRMLAstroVolumeNode::GetPVDiagramCube()
{
  const char* dataModel = this->GetAttribute("SlicerAstro.DATAMODEL");
  if (!this->GetScene() || !dataModel || strcmp(dataModel, "PVDIAGRAM") != 0)
    {
    return nullptr;
    }
  std::vector<vtkMRMLNode*> referencingNodes;
  this->GetScene()->GetReferencingNodes(this, referencingNodes);
  for (vtkMRMLNode* node : referencingNodes)
    {
    vtkMRMLAstroVolumeNode* cube = vtkMRMLAstroVolumeNode::SafeDownCast(node);
    if (cube && cube->GetNodeReference(GetPVDiagramReferenceRole()) == this)
      {
      return cube;
      }
    }
  return nullptr;
}

//---------------------------------------------------------------------------
vtkMRMLVolumeRenderingDisplayNode *vtkMRMLAstroVolumeNode::GetAstroVolumeRenderingDisplayNode()
{  
  return vtkMRMLVolumeRenderingDisplayNode::SafeDownCast(this->GetNthDisplayNode(this->GetNumberOfDisplayNodes() - 1));
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroVolumeNode::GetDisplayRange(double range[2])
{
  return vtkMRMLAstroVolumeNode::ComputeClippedWindow(this->GetImageData(),
                                                      vtkMRMLAstroVolumeNode::GetDefaultClipPercentage(), range);
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroVolumeNode::ComputeClippedWindow(vtkImageData* image, double percentage, double window[2],
                                                  vtkIdType maxSamples)
{
  vtkDataArray* scalars = image && image->GetPointData() ? image->GetPointData()->GetScalars() : nullptr;
  if (!scalars || !window)
    {
    return false;
    }
  // a regular sample of the finite voxels
  const vtkIdType count = scalars->GetNumberOfTuples();
  const vtkIdType step = std::max<vtkIdType>(1, count / std::max<vtkIdType>(1, maxSamples));
  std::vector<double> negative, positive;
  double minimum = VTK_DOUBLE_MAX;
  double maximum = -VTK_DOUBLE_MAX;
  bool finite = false;
  for (vtkIdType i = 0; i < count; i += step)
    {
    const double value = scalars->GetComponent(i, 0);
    if (!std::isfinite(value))
      {
      continue;
      }
    finite = true;
    minimum = std::min(minimum, value);
    maximum = std::max(maximum, value);
    if (value < 0.)
      {
      negative.push_back(value);
      }
    else if (value > 0.)
      {
      positive.push_back(value);
      }
    }
  if (!finite)
    {
    return false;
    }
  window[0] = minimum;
  window[1] = maximum;
  const double fraction = std::max(0., std::min(percentage / 100., 1.));
  if (fraction >= 1.)
    {
    return true;
    }
  // quantiles with linear interpolation (as numpy.quantile)
  const std::function<double(std::vector<double>&, double)> quantile = [](std::vector<double>& data, double q)
    {
    std::sort(data.begin(), data.end());
    const double position = q * (data.size() - 1);
    const size_t lower = static_cast<size_t>(std::floor(position));
    const size_t upper = std::min(lower + 1, data.size() - 1);
    return data[lower] + (position - lower) * (data[upper] - data[lower]);
    };
  if (!negative.empty())
    {
    window[0] = quantile(negative, 1. - fraction);
    }
  if (!positive.empty())
    {
    window[1] = quantile(positive, fraction);
    }
  // constant data: the value
  if (!(window[1] > window[0]))
    {
    window[0] = minimum;
    window[1] = maximum;
    }
  return true;
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroVolumeNode::ComputeDataRange(vtkImageData* image, double range[2])
{
  vtkDataArray* array = image && image->GetPointData() ? image->GetPointData()->GetScalars() : nullptr;
  if (!array || !range)
    {
    return false;
    }
  const vtkIdType numElements = image->GetNumberOfPoints();
  // Initial values: kept if all the voxels are blank (NaN)
  double max_val = image->GetScalarTypeMin(), min_val = image->GetScalarTypeMax();
  void* scalars = array->GetVoidPointer(0);
  switch (array->GetDataType())
    {
    case VTK_SHORT:
      vtkSlicerAstroSMPTools::Range(static_cast<short*>(scalars), 0, numElements, min_val, max_val);
      break;
    case VTK_FLOAT:
      vtkSlicerAstroSMPTools::Range(static_cast<float*>(scalars), 0, numElements, min_val, max_val);
      break;
    case VTK_DOUBLE:
      vtkSlicerAstroSMPTools::Range(static_cast<double*>(scalars), 0, numElements, min_val, max_val);
      break;
    default:
      return false;
    }

  // no finite voxel (e.g. all blank): the search did not change the initial
  // values (the limits of the type): an empty range
  if (!(min_val <= max_val) || !std::isfinite(min_val) || !std::isfinite(max_val))
    {
    min_val = max_val = 0.;
    }
  range[0] = min_val;
  range[1] = max_val;
  return true;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroVolumeNode::SetDataRange(const double range[2])
{
  this->SetAttribute("SlicerAstro.DATAMAX", DoubleToString(range[1]).c_str());
  this->SetAttribute("SlicerAstro.DATAMIN", DoubleToString(range[0]).c_str());
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroVolumeNode::UpdateRangeAttributes()
{
  if (!this->GetImageData())
   {
   return false;
   }

  this->GetImageData()->Modified();
  double range[2] = { 0., 0. };
  if (!vtkMRMLAstroVolumeNode::ComputeDataRange(this->GetImageData(), range))
    {
    vtkErrorMacro("vtkMRMLAstroVolumeNode::UpdateRangeAttributes : "
                  "attempt to allocate scalars of type not allowed");
    return false;
    }

  int wasModifying = this->StartModify();
  this->SetDataRange(range);

  vtkMRMLAstroVolumeDisplayNode* displayNode = this->GetAstroVolumeDisplayNode();
  // (the display of a volume of a scene is the saved one)
  if (displayNode && !(this->GetScene() && this->GetScene()->IsImporting()))
    {
    double displayRange[2] = { range[0], range[1] };
    this->GetDisplayRange(displayRange);
    double window = displayRange[1] - displayRange[0];
    double level = 0.5 * (displayRange[1] + displayRange[0]);
    int disModify = displayNode->StartModify();
    displayNode->SetWindowLevel(window, level);
    displayNode->SetThreshold(range[0], range[1]);
    displayNode->EndModify(disModify);
    }

  this->EndModify(wasModifying);


  return true;
}

//---------------------------------------------------------------------------
double vtkMRMLAstroVolumeNode::ComputeNoise(vtkImageData* image, int naxis, const double range[2])
{
  vtkDataArray* array = image && image->GetPointData() ? image->GetPointData()->GetScalars() : nullptr;
  if (!array || (array->GetDataType() != VTK_SHORT && array->GetDataType() != VTK_FLOAT &&
                 array->GetDataType() != VTK_DOUBLE))
    {
    return -1.;
    }

  // Calculate the noise as the std of 6 slices of the datacube.
  // The DisplayThreshold = noise
  // 3D color function starts from 3 times the value of DisplayThreshold.
  int dims[3] = { 1, 1, 1 };
  image->GetDimensions(dims);
  const int DataType = array->GetDataType();
  void* scalars = array->GetVoidPointer(0);

  // RMS of the voxels in [first, last) that are not blank (NaN); negative if
  // all of them are
  const vtkIdType total = array->GetNumberOfValues();
  auto rmsOf = [](auto* data, vtkIdType first, vtkIdType last) -> double
    {
    const vtkIdType count = vtkSlicerAstroSMPTools::FiniteCount(data, first, last);
    if (count <= 0)
      {
      return -1.;
      }
    const double mean = vtkSlicerAstroSMPTools::Sum(data, first, last) / count;
    return sqrt(vtkSlicerAstroSMPTools::SumSquaredDeviations(data, first, last, mean) / count);
    };
  auto rms = [&](vtkIdType first, vtkIdType last) -> double
    {
    switch (DataType)
      {
      case VTK_SHORT:
        return rmsOf(static_cast<short*>(scalars), first, last);
      case VTK_FLOAT:
        return rmsOf(static_cast<float*>(scalars), first, last);
      default:
        return rmsOf(static_cast<double*>(scalars), first, last);
      }
    };

  // the noise of the channels 2-3 and of the last but 2-3 (rows, pixels for
  // 2D/1D data), or of the nearest ones that are not blank (channels blanked
  // at the ends of the band); the whole data when it has fewer than 6 of them
  // (before: reads outside of the data, a crash with 3 channels)
  const vtkIdType nx = dims[0], nxy = static_cast<vtkIdType>(dims[0]) * dims[1];
  const vtkIdType step = naxis == 3 ? nxy : (naxis == 2 ? nx : 1);
  const vtkIdType planes = step > 0 ? total / step : 0;
  double noise1 = -1., noise2 = -1., noise = 0.;
  if (planes >= 6)
    {
    for (vtkIdType plane = 2; noise1 < 0. && plane + 2 <= planes; plane++)
      {
      noise1 = rms(step * plane, step * (plane + 2));
      }
    for (vtkIdType plane = planes - 4; noise2 < 0. && plane >= 0; plane--)
      {
      noise2 = rms(step * plane, step * (plane + 2));
      }
    }
  if (noise1 < 0. || noise2 < 0.)
    {
    noise1 = noise2 = std::max(rms(0, total), 0.);
    }

  noise = (noise1 + noise2) * 0.5;

  // no noise (e.g. the empty channels of a model): below a millionth of the
  // range of the data, as their unit can be small (e.g. erg/s/cm2, with values
  // of 1.E-18), and below 1.E-6 (a single bad voxel can make the range huge)
  if (range && noise <= std::min(1., range[1] - range[0]) * 1.E-6)
    {
    noise = (range[1] - range[0]) * 0.01;
    }
  return noise;
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroVolumeNode::UpdateDisplayThresholdAttributes()
{
  if (!this->GetImageData())
   {
   return false;
   }

  const double range[2] = { StringToDouble(this->GetAttribute("SlicerAstro.DATAMIN")),
                            StringToDouble(this->GetAttribute("SlicerAstro.DATAMAX")) };
  const double noise = vtkMRMLAstroVolumeNode::ComputeNoise(
    this->GetImageData(), StringToInt(this->GetAttribute("SlicerAstro.NAXIS")), range);
  if (noise < 0.)
    {
    vtkErrorMacro("vtkMRMLAstroVolumeNode::UpdateDisplayThresholdAttributes : "
                  "attempt to allocate scalars of type not allowed");
    return false;
    }

  this->SetDisplayThreshold(noise);

  return true;
}

//-----------------------------------------------------------
void vtkMRMLAstroVolumeNode::SetDisplayThreshold(double DisplayThreshold)
{
  this->SetAttribute("SlicerAstro.DisplayThreshold", DoubleToString(DisplayThreshold).c_str());
  this->InvokeCustomModifiedEvent(vtkMRMLAstroVolumeNode::DisplayThresholdModifiedEvent);
}

//----------------------------------------------------------------------------
double vtkMRMLAstroVolumeNode::GetDisplayThreshold()
{
  return StringToDouble(this->GetAttribute("SlicerAstro.DisplayThreshold"));
}

//----------------------------------------------------------------------------
void vtkMRMLAstroVolumeNode::SetROINode(vtkMRMLMarkupsROINode* node)
{
  this->SetNodeReferenceID(this->GetROINodeReferenceRole(), (node ? node->GetID() : nullptr));
}

//----------------------------------------------------------------------------
vtkMRMLMarkupsROINode *vtkMRMLAstroVolumeNode::GetROINode()
{
  return vtkMRMLMarkupsROINode::SafeDownCast(this->GetNodeReference(this->GetROINodeReferenceRole()));
}

//----------------------------------------------------------------------------
void vtkMRMLAstroVolumeNode::SetROIAlignmentTransformNode(vtkMRMLTransformNode* node)
{
  this->SetNodeReferenceID(this->GetROIAlignmentTransformNodeReferenceRole(), (node ? node->GetID() : nullptr));
}

//----------------------------------------------------------------------------
void vtkMRMLAstroVolumeNode::DeleteROIAlignmentTransformNode()
{
  vtkMRMLTransformNode* transformNode = this->GetROIAlignmentTransformNode();
  if (transformNode)
    {
    this->SetROIAlignmentTransformNodeID(nullptr);
    if (this->GetScene())
      {
      this->GetScene()->RemoveNode(transformNode);
      }
    }
}

//----------------------------------------------------------------------------
vtkMRMLTransformNode *vtkMRMLAstroVolumeNode::GetROIAlignmentTransformNode()
{
  return vtkMRMLTransformNode::SafeDownCast(this->GetNodeReference
                                           (this->GetROIAlignmentTransformNodeReferenceRole()));
}

//----------------------------------------------------------------------------
void vtkMRMLAstroVolumeNode::SetROIAlignmentTransformNodeID(const char *nodeID)
{
  this->SetNodeReferenceID(this->GetROIAlignmentTransformNodeReferenceRole(), nodeID);
}

//-----------------------------------------------------------
void vtkMRMLAstroVolumeNode::SetPresetNode(vtkMRMLVolumePropertyNode *node)
{
  this->SetNodeReferenceID(this->GetPresetNodeReferenceRole(), (node ? node->GetID() : nullptr));
}

//-----------------------------------------------------------
void vtkMRMLAstroVolumeNode::SetPresetNode(vtkMRMLNode *node)
{
  this->SetPresetNode(vtkMRMLVolumePropertyNode::SafeDownCast(node));
}

//-----------------------------------------------------------
vtkMRMLNode *vtkMRMLAstroVolumeNode::GetPresetNode()
{
  return this->GetNodeReference(this->GetPresetNodeReferenceRole());
}

//-----------------------------------------------------------
std::string vtkMRMLAstroVolumeNode::GetPresetIdentifier(vtkMRMLNode* presetNode)
{
  if (!presetNode)
    {
    return std::string();
    }
  const char* identifier = presetNode->GetAttribute(GetPresetIdentifierAttributeName());
  if (identifier && *identifier)
    {
    return std::string(identifier);
    }
  // the presets of the MRML scene are singletons "SlicerAstro.Preset.<identifier>"
  // (a scene clear resets their attributes, not their tag)
  const std::string prefix = std::string(GetPresetIdentifierAttributeName()) + ".";
  const char* singletonTag = presetNode->GetSingletonTag();
  if (singletonTag && std::string(singletonTag).compare(0, prefix.size(), prefix) == 0)
    {
    return std::string(singletonTag).substr(prefix.size());
    }
  return presetNode->GetName() ? std::string(presetNode->GetName()) : std::string();
}

//-----------------------------------------------------------
int vtkMRMLAstroVolumeNode::GetPresetIndex()
{
  const std::string identifier = GetPresetIdentifier(this->GetPresetNode());
  // identifiers in the order of the enum (and of presets.xml)
  const char* identifiers[] =
    {
    "LowConstantOpacity", "MediumConstantOpacity", "HighConstantOpacity", "OneSurfaceGreen",
    "OneSurfaceWhite", "TwoSurfaces", "ThreeSurfaces", "BrightSurfaces", "ObservatorySurfaces",
    "ObservatoryShells", "ObservatoryEmission", "MagmaEmission", "ViridisEmission", "EmissionAbsorption"
    };
  for (int index = 0; index < static_cast<int>(sizeof(identifiers) / sizeof(identifiers[0])); index++)
    {
    if (identifier == identifiers[index])
      {
      return index;
      }
    }
  return vtkMRMLAstroVolumeNode::DefaultPreset;
}

//-----------------------------------------------------------
void vtkMRMLAstroVolumeNode::SetVolumePropertyNode(vtkMRMLVolumePropertyNode *node)
{
  this->SetNodeReferenceID(this->GetVolumePropertyNodeReferenceRole(), (node ? node->GetID() : nullptr));
}

//-----------------------------------------------------------
void vtkMRMLAstroVolumeNode::SetVolumePropertyNode(vtkMRMLNode *node)
{
  this->SetVolumePropertyNode(vtkMRMLVolumePropertyNode::SafeDownCast(node));
}

//-----------------------------------------------------------
vtkMRMLNode *vtkMRMLAstroVolumeNode::GetVolumePropertyNode()
{
  return this->GetNodeReference(this->GetVolumePropertyNodeReferenceRole());
}

//-----------------------------------------------------------
void vtkMRMLAstroVolumeNode::CreateNoneNode(vtkMRMLScene *scene)
{
  // Create a None volume RGBA of 0, 0, 0 so the filters won't complain
  // about missing input
  vtkNew<vtkImageData> id;
  id->SetDimensions(1, 1, 1);
  id->AllocateScalars(VTK_DOUBLE, 4);
  id->GetPointData()->GetScalars()->FillComponent(0, 0.0);
  id->GetPointData()->GetScalars()->FillComponent(1, 125.0);
  id->GetPointData()->GetScalars()->FillComponent(2, 0.0);
  id->GetPointData()->GetScalars()->FillComponent(3, 0.0);

  vtkNew<vtkMRMLAstroVolumeNode> n;
  n->SetName("None");
  // the scene will set the id
  n->SetAndObserveImageData(id.GetPointer());
  scene->AddNode(n.GetPointer());
}

//---------------------------------------------------------------------------
vtkMRMLStorageNode* vtkMRMLAstroVolumeNode::CreateDefaultStorageNode()
{
  return vtkMRMLAstroVolumeStorageNode::New();
}

//---------------------------------------------------------------------------
void vtkMRMLAstroVolumeNode::CreateDefaultDisplayNodes()
{
  vtkMRMLAstroVolumeDisplayNode *displayNode = 
    vtkMRMLAstroVolumeDisplayNode::SafeDownCast(this->GetDisplayNode());
  if(displayNode == nullptr)
    {
    if (this->GetScene())
      {
      displayNode = vtkMRMLAstroVolumeDisplayNode::New();
      displayNode->SetScene(this->GetScene());
      this->GetScene()->AddNode(displayNode);
      displayNode->SetDefaultColorMap();
      displayNode->Delete();

      this->SetAndObserveDisplayNodeID(displayNode->GetID());
      }
    }
}

//----------------------------------------------------------------------------
bool vtkMRMLAstroVolumeNode::HasBeam()
{
  const char* keys[3] = {"SlicerAstro.BMAJ", "SlicerAstro.BMIN", "SlicerAstro.BPA"};
  double values[3] = {0., 0., 0.};
  for (int index = 0; index < 3; index++)
    {
    const char* text = this->GetAttribute(keys[index]);
    if (!text || !strcmp(text, "UNDEFINED"))
      {
      return false;
      }
    char* end = nullptr;
    values[index] = strtod(text, &end);
    if (end == text || !std::isfinite(values[index]))
      {
      return false;
      }
    }
  if (!(values[0] > 0.) || !(values[1] > 0.))
    {
    return false;
    }
  vtkMRMLAstroVolumeDisplayNode* displayNode = this->GetAstroVolumeDisplayNode();
  struct wcsprm* wcs = displayNode ? displayNode->GetWCSStruct() : nullptr;
  return wcs && wcs->lng == 0 && wcs->lat == 1 && wcs->naxis <= 4;
}

//----------------------------------------------------------------------------
vtkMRMLAstroVolumeNode* vtkMRMLAstroVolumeNode::GetBeamVolume(vtkMRMLSliceCompositeNode* compositeNode)
{
  vtkMRMLScene* scene = compositeNode ? compositeNode->GetScene() : nullptr;
  if (!scene)
    {
    return nullptr;
    }
  const char* volumeIDs[2] = {compositeNode->GetBackgroundVolumeID(), compositeNode->GetForegroundVolumeID()};
  for (const char* volumeID : volumeIDs)
    {
    vtkMRMLAstroVolumeNode* volume =
      vtkMRMLAstroVolumeNode::SafeDownCast(volumeID ? scene->GetNodeByID(volumeID) : nullptr);
    if (volume && volume->HasBeam())
      {
      return volume;
      }
    }
  return nullptr;
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeNode::GetBeamUnavailableReason(vtkMRMLSliceNode* sliceNode,
                                                             vtkMRMLSliceCompositeNode* compositeNode)
{
  if (!sliceNode || !compositeNode || !compositeNode->GetScene())
    {
    return vtkMRMLTr("vtkMRMLAstroVolumeNode", "No data in this view.");
    }
  if (sliceNode->GetOrientation() != "XY")
    {
    return vtkMRMLTr("vtkMRMLAstroVolumeNode",
                     "The beam is shown only in the views of the sky plane (XY orientation).");
    }
  if (!compositeNode->GetBackgroundVolumeID() && !compositeNode->GetForegroundVolumeID())
    {
    return vtkMRMLTr("vtkMRMLAstroVolumeNode", "No data in this view.");
    }
  if (!vtkMRMLAstroVolumeNode::GetBeamVolume(compositeNode))
    {
    return vtkMRMLTr("vtkMRMLAstroVolumeNode",
                     "The beam is not defined in the FITS header of the data shown in this view "
                     "(BMAJ, BMIN and BPA keywords).");
    }
  return std::string();
}

//----------------------------------------------------------------------------
bool vtkMRMLAstroVolumeNode::GetBeamEllipse(const double centerIJK[3], int numberOfPoints, vtkPoints* ijkPoints)
{
  if (!ijkPoints || numberOfPoints < 3 || !this->HasBeam())
    {
    return false;
    }
  ijkPoints->Reset();
  struct wcsprm* wcs = this->GetAstroVolumeDisplayNode()->GetWCSStruct();
  const double BMAJ = atof(this->GetAttribute("SlicerAstro.BMAJ"));
  const double BMIN = atof(this->GetAttribute("SlicerAstro.BMIN"));
  const double BPA = vtkMath::RadiansFromDegrees(atof(this->GetAttribute("SlicerAstro.BPA")));
  // FITS pixel coordinates (from 1)
  double centerPixel[4] = {centerIJK[0] + 1., centerIJK[1] + 1., centerIJK[2] + 1., 1.};
  double centerWorld[4] = {0., 0., 0., 0.}, imgcrd[4] = {0., 0., 0., 0.}, phi = 0., theta = 0.;
  int centerStatus = 0;
  if (wcsp2s(wcs, 1, 4, centerPixel, imgcrd, &phi, &theta, centerWorld, &centerStatus))
    {
    return false;
    }
  const double cosDeclination = cos(vtkMath::RadiansFromDegrees(centerWorld[1]));
  if (!(cosDeclination > 1.E-6))
    {
    return false;
    }
  std::vector<double> world(numberOfPoints * 4), pixel(numberOfPoints * 4, 0.), imgcrds(numberOfPoints * 4, 0.);
  std::vector<double> phis(numberOfPoints, 0.), thetas(numberOfPoints, 0.);
  std::vector<int> stat(numberOfPoints, 0);
  for (int point = 0; point < numberOfPoints; point++)
    {
    const double t = point * (2. * vtkMath::Pi() / (numberOfPoints - 1));
    const double alongMajor = 0.5 * BMAJ * cos(t);
    const double alongMinor = 0.5 * BMIN * sin(t);
    // offsets (degrees) towards the east and the north
    const double east = alongMajor * sin(BPA) + alongMinor * cos(BPA);
    const double north = alongMajor * cos(BPA) - alongMinor * sin(BPA);
    std::copy(centerWorld, centerWorld + 4, world.begin() + point * 4);
    world[point * 4] = centerWorld[0] + east / cosDeclination;
    world[point * 4 + 1] = centerWorld[1] + north;
    }
  if (wcss2p(wcs, numberOfPoints, 4, world.data(), phis.data(), thetas.data(),
             imgcrds.data(), pixel.data(), stat.data()))
    {
    return false;
    }
  for (int point = 0; point < numberOfPoints; point++)
    {
    // FITS pixel coordinates (from 1) to IJK (voxel centers from 0)
    ijkPoints->InsertNextPoint(pixel[point * 4] - 1., pixel[point * 4 + 1] - 1., centerIJK[2]);
    }
  return true;
}

//----------------------------------------------------------------------------
double vtkMRMLAstroVolumeNode::GetSpectralFWHM()
{
  const char* text = this->GetAttribute("SlicerAstro.SpectralFWHM");
  const double value = text ? atof(text) : 0.;
  return std::isfinite(value) && value > 0. ? value : 1.;
}

//----------------------------------------------------------------------------
bool vtkMRMLAstroVolumeNode::IsRenderedInView(vtkMRMLDisplayNode* displayNode, vtkMRMLAbstractViewNode* viewNode)
{
  return displayNode && viewNode && displayNode->IsA("vtkMRMLVolumeRenderingDisplayNode") &&
    displayNode->GetVisibility() && displayNode->GetVisibility3D() && displayNode->GetOpacity() > 0. &&
    displayNode->IsDisplayableInView(viewNode->GetID()) &&
    (!displayNode->GetFolderDisplayOverrideAllowed() ||
     vtkMRMLFolderDisplayNode::GetHierarchyVisibility(displayNode->GetDisplayableNode()));
}

//----------------------------------------------------------------------------
vtkMRMLAstroVolumeNode* vtkMRMLAstroVolumeNode::GetBeam3DVolume(vtkMRMLAbstractViewNode* viewNode)
{
  vtkMRMLScene* scene = viewNode ? viewNode->GetScene() : nullptr;
  if (!scene || !viewNode->GetID())
    {
    return nullptr;
    }
  vtkSmartPointer<vtkCollection> volumes =
    vtkSmartPointer<vtkCollection>::Take(scene->GetNodesByClass("vtkMRMLAstroVolumeNode"));
  for (int index = 0; index < volumes->GetNumberOfItems(); index++)
    {
    vtkMRMLAstroVolumeNode* volume = vtkMRMLAstroVolumeNode::SafeDownCast(volumes->GetItemAsObject(index));
    vtkImageData* imageData = volume ? volume->GetImageData() : nullptr;
    if (!imageData || imageData->GetDimensions()[2] < 2 || !volume->HasBeam())
      {
      continue;
      }
    for (int displayIndex = 0; displayIndex < volume->GetNumberOfDisplayNodes(); displayIndex++)
      {
      vtkMRMLDisplayNode* displayNode = volume->GetNthDisplayNode(displayIndex);
      if (vtkMRMLAstroVolumeNode::IsRenderedInView(displayNode, viewNode))
        {
        return volume;
        }
      }
    }
  return nullptr;
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeNode::GetBeam3DUnavailableReason(vtkMRMLAbstractViewNode* viewNode)
{
  if (vtkMRMLAstroVolumeNode::GetBeam3DVolume(viewNode))
    {
    return std::string();
    }
  return vtkMRMLTr("vtkMRMLAstroVolumeNode",
                   "No cube with a beam (BMAJ, BMIN and BPA keywords) is rendered in this view.");
}

//----------------------------------------------------------------------------
vtkMRMLAstroVolumeNode* vtkMRMLAstroVolumeNode::GetAxes3DVolume(vtkMRMLAbstractViewNode* viewNode)
{
  vtkMRMLScene* scene = viewNode ? viewNode->GetScene() : nullptr;
  if (!scene || !viewNode->GetID())
    {
    return nullptr;
    }
  const auto withAxes = [](vtkMRMLNode* node) -> vtkMRMLAstroVolumeNode*
    {
    vtkMRMLAstroVolumeNode* volume = vtkMRMLAstroVolumeNode::SafeDownCast(node);
    vtkImageData* imageData = volume ? volume->GetImageData() : nullptr;
    vtkMRMLAstroVolumeDisplayNode* displayNode = volume ? volume->GetAstroVolumeDisplayNode() : nullptr;
    vtkMRMLTransformNode* transformNode = volume ? volume->GetParentTransformNode() : nullptr;
    if (transformNode && !transformNode->IsTransformToWorldLinear())
      {
      return nullptr;
      }
    return imageData && imageData->GetDimensions()[2] > 1 && displayNode && displayNode->GetSpace() &&
      !strcmp(displayNode->GetSpace(), "WCS") && displayNode->GetDisplayWCSStruct() ? volume : nullptr;
    };
  // several cubes in the view: the active one
  vtkMRMLSelectionNode* selectionNode = vtkMRMLSelectionNode::SafeDownCast(
    scene->GetNodeByID("vtkMRMLSelectionNodeSingleton"));
  const char* activeID = selectionNode ? selectionNode->GetActiveVolumeID() : nullptr;
  vtkMRMLAstroVolumeNode* rendered = nullptr;
  std::vector<vtkMRMLNode*> nodes;
  scene->GetNodesByClass("vtkMRMLAstroVolumeNode", nodes);
  for (vtkMRMLNode* node : nodes)
    {
    vtkMRMLAstroVolumeNode* volume = vtkMRMLAstroVolumeNode::SafeDownCast(node);
    const bool active = activeID && volume && volume->GetID() && !strcmp(activeID, volume->GetID());
    for (int index = 0; volume && (active || !rendered) && index < volume->GetNumberOfDisplayNodes(); index++)
      {
      vtkMRMLDisplayNode* displayNode = volume->GetNthDisplayNode(index);
      if (vtkMRMLAstroVolumeNode::IsRenderedInView(displayNode, viewNode) && withAxes(volume))
        {
        rendered = volume;
        break;
        }
      }
    if (active && rendered == volume)
      {
      break;
      }
    }
  if (rendered)
    {
    return rendered;
    }
  // the rendering hidden, a mask of the cube shown (each cube has a mask from
  // the start, without segments)
  const auto hasSegmentShown = [](vtkMRMLSegmentationNode* segmentation, vtkMRMLSegmentationDisplayNode* displayNode)
    {
    vtkSegmentation* segments = segmentation->GetSegmentation();
    for (int index = 0; segments && index < segments->GetNumberOfSegments(); index++)
      {
      const std::string id = segments->GetNthSegmentID(index);
      if (displayNode->GetSegmentVisibility(id) && displayNode->GetSegmentVisibility3D(id))
        {
        return true;
        }
      }
    return false;
    };
  scene->GetNodesByClass("vtkMRMLSegmentationNode", nodes);
  for (vtkMRMLNode* node : nodes)
    {
    vtkMRMLSegmentationNode* segmentation = vtkMRMLSegmentationNode::SafeDownCast(node);
    vtkMRMLSegmentationDisplayNode* displayNode =
      segmentation ? vtkMRMLSegmentationDisplayNode::SafeDownCast(segmentation->GetDisplayNode()) : nullptr;
    if (displayNode && displayNode->GetVisibility() && displayNode->GetVisibility3D() &&
        displayNode->IsDisplayableInView(viewNode->GetID()) && hasSegmentShown(segmentation, displayNode))
      {
      vtkMRMLAstroVolumeNode* volume = withAxes(segmentation->GetNodeReference("referenceImageGeometryRef"));
      if (volume)
        {
        return volume;
        }
      }
    }
  return nullptr;
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroVolumeNode::GetAxes3DUnavailableReason(vtkMRMLAbstractViewNode* viewNode)
{
  if (vtkMRMLAstroVolumeNode::GetAxes3DVolume(viewNode))
    {
    return std::string();
    }
  return vtkMRMLTr("vtkMRMLAstroVolumeNode",
                   "No cube with sky coordinates (WCS) is rendered in this view.");
}
