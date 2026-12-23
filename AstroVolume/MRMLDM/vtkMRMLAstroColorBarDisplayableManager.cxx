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

#include "vtkMRMLAstroColorBarDisplayableManager.h"

// SlicerAstro includes
#include <vtkAstroUnits.h>

// MRML includes
#include <vtkImageMapToWindowLevelAddon.h>
#include <vtkMRMLAbstractViewNode.h>
#include <vtkMRMLAstroVolumeNode.h>
#include <vtkMRMLColorNode.h>
#include <vtkMRMLScalarVolumeDisplayNode.h>
#include <vtkMRMLScalarVolumeNode.h>
#include <vtkMRMLScene.h>
#include <vtkMRMLSelectionNode.h>
#include <vtkMRMLSliceCompositeNode.h>
#include <vtkMRMLSliceNode.h>
#include <vtkMRMLVolumePropertyNode.h>
#include <vtkMRMLVolumeRenderingDisplayNode.h>

// VTK includes
#include <vtkActor2D.h>
#include <vtkCellArray.h>
#include <vtkCellData.h>
#include <vtkColorTransferFunction.h>
#include <vtkCommand.h>
#include <vtkImageData.h>
#include <vtkLookupTable.h>
#include <vtkNew.h>
#include <vtkObjectFactory.h>
#include <vtkPiecewiseFunction.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper2D.h>
#include <vtkRenderer.h>
#include <vtkRenderWindow.h>
#include <vtkScalarsToColors.h>
#include <vtkSmartPointer.h>
#include <vtkTextActor.h>
#include <vtkTextProperty.h>
#include <vtkUnsignedCharArray.h>
#include <vtkWeakPointer.h>

// STD includes
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <vector>

namespace
{
/// Colours along the bar
const int NumberOfColors = 256;
/// Sizes in points (pixels of a screen of 72 pixels per inch)
const double BarWidth = 12.;
const double TickLength = 5.;
const double MinorTickLength = 2.5;
const double Padding = 8.;
const double SideMargin = 12.;
const double FontSize = 12.;
const double MinimumFontSize = 8.;
/// Smallest distance between two values, and between the ticks without a value
/// (there is always room for five parts of the first)
const double MinimumTickDistance = 17.;
const double MinimumMinorTickDistance = MinimumTickDistance / 5. - 1.E-6;
const double MinimumBarLength = 50.;
const double MaximumBarLength = 300.;
/// Free at the top and at the bottom of a slice view: the compass of the
/// AstroWorkbench and the coordinates along the border
const double SliceTopMargin = 80.;
const double SliceBottomMargin = 40.;
/// The bar has its own renderer, over the axes and the beam (in layer 1)
const int RendererLayer = 2;
/// Narrower colour ranges (relative) have no round values between their ends
const double MinimumRelativeRange = 1.E-9;
/// Difference of two colours (0-1, of a component) that is seen
const double MinimumColorDifference = 0.1;

//---------------------------------------------------------------------------
/// Distance between round values (1, 2 or 5 times a power of 10), at least
/// the one asked for; the decimals of these values and the digit (1, 2 or 5)
double RoundStep(double minimum, int& decimals, int& digit)
{
  int exponent = static_cast<int>(std::floor(std::log10(minimum)));
  digit = 1;
  const double mantissa = minimum / std::pow(10., exponent);
  if (mantissa > 5. * (1. + 1.E-9))
    {
    exponent++;
    }
  else
    {
    digit = mantissa > 2. * (1. + 1.E-9) ? 5 : (mantissa > 1. + 1.E-9 ? 2 : 1);
    }
  decimals = std::max(0, -exponent);
  return digit * std::pow(10., exponent);
}

//---------------------------------------------------------------------------
/// The values written along a bar and the ticks between them
struct Ticks
{
  std::vector<double> Values;
  std::vector<std::string> Labels;
  std::vector<double> Minor;
};

//---------------------------------------------------------------------------
/// As many round values as there is room for; the length of the bar is in points
Ticks MakeTicks(double low, double high, double length)
{
  Ticks ticks;
  int decimals = 0, digit = 1;
  double step = RoundStep((high - low) * MinimumTickDistance / length, decimals, digit);
  if (std::floor(high / step + 1.E-6) - std::ceil(low / step - 1.E-6) < 1.)
    {
    // (at least two values)
    step = RoundStep((high - low) * 0.5 * (1. - 1.E-6) / 2.5, decimals, digit);
    }
  // at least three digits in the largest value: 0.50, 2.50; 20.5; 250
  const double largest = std::max(std::fabs(low), std::fabs(high));
  decimals = std::max(decimals, 2 - static_cast<int>(std::floor(std::log10(largest))));
  const vtkIdType first = static_cast<vtkIdType>(std::ceil(low / step - 1.E-6));
  const vtkIdType last = static_cast<vtkIdType>(std::floor(high / step + 1.E-6));
  for (vtkIdType index = first; index <= last; index++)
    {
    ticks.Values.push_back(index * step);
    char label[64];
    snprintf(label, sizeof(label), "%.*f", decimals, ticks.Values.back());
    ticks.Labels.emplace_back(label);
    }
  // between them, round too: 1 by 0.2, 2 by 0.5, 5 by 1; with less room 1 by
  // 0.5, 2 by 1
  const double stepLength = length * step / (high - low);
  int parts = digit == 2 ? 4 : 5;
  if (stepLength / parts < MinimumMinorTickDistance)
    {
    parts = digit != 5 && stepLength / 2. >= MinimumMinorTickDistance ? 2 : 1;
    }
  const double part = step / parts;
  const vtkIdType firstPart = static_cast<vtkIdType>(std::ceil(low / part - 1.E-6));
  const vtkIdType lastPart = static_cast<vtkIdType>(std::floor(high / part + 1.E-6));
  for (vtkIdType index = firstPart; parts > 1 && index <= lastPart; index++)
    {
    if (index % parts != 0)
      {
      ticks.Minor.push_back(index * part);
      }
    }
  return ticks;
}
}

//---------------------------------------------------------------------------
class vtkAstroColorBarRendererObserver : public vtkCommand
{
public:
  static vtkAstroColorBarRendererObserver* New()
    {
    return new vtkAstroColorBarRendererObserver;
    }
  void Execute(vtkObject* vtkNotUsed(caller), unsigned long vtkNotUsed(event), void* vtkNotUsed(callData)) override
    {
    if (this->DisplayableManager)
      {
      this->DisplayableManager->UpdateFromRenderer();
      }
    }
  vtkWeakPointer<vtkMRMLAstroColorBarDisplayableManager> DisplayableManager;
};

//---------------------------------------------------------------------------
vtkStandardNewMacro(vtkMRMLAstroColorBarDisplayableManager);

//---------------------------------------------------------------------------
class vtkMRMLAstroColorBarDisplayableManager::vtkInternal
{
public:
  /// The colours of the data shown
  struct Scale
    {
    vtkSmartPointer<vtkScalarsToColors> Colors;
    /// Values at the ends of the bar, and the same ends in the colours
    double Range[2]{0., 1.};
    double ColorRange[2]{0., 1.};
    /// The first colour at the high end (a negative window)
    bool Reversed{false};
    /// From the values to the colours, both from 0 to 1 (linear, logarithm...)
    vtkImageMapToWindowLevelAddon::WindowMappingMode Mapping{
      vtkMRMLScalarVolumeDisplayNode::GetWindowMappingMethodFromIndex(0)};
    std::string Unit;

    /// The colour at a part of the bar (0: low end, 1: high end)
    void GetColor(double t, double rgb[3]) const
      {
      t = vtkImageMapToWindowLevelAddon::mapScalarToWindow(this->Reversed ? 1. - t : t, 0., 1., this->Mapping);
      this->Colors->GetColor(this->ColorRange[0] + t * (this->ColorRange[1] - this->ColorRange[0]), rgb);
      }
    };

  vtkInternal(vtkMRMLAstroColorBarDisplayableManager* external);
  ~vtkInternal();

  /// The colours of a slice view (false: nothing to show)
  bool GetSliceScale(vtkMRMLSliceNode* sliceNode, Scale& scale);
  /// The colours of a 3D view
  bool GetRenderingScale(vtkMRMLAbstractViewNode* viewNode, Scale& scale);
  /// The colours of the view if its bar is on
  bool GetScale(Scale& scale);

  void Update();
  bool Place(vtkRenderer* renderer, bool slice, const Scale& scale);
  void Hide();

  void AddQuad(double left, double right, double bottom, double top, const double color[3], double opacity);
  void AddCell(vtkIdType first, const double color[3], double opacity);
  void SetText(vtkRenderer* renderer, vtkTextActor* actor, const std::string& text, double fontSize,
               const double color[3], double size[2]);

  vtkMRMLAstroColorBarDisplayableManager* External;
  vtkSmartPointer<vtkAstroColorBarRendererObserver> Observer;
  vtkWeakPointer<vtkRenderer> ObservedRenderer;
  unsigned long ObservationId{0};
  vtkNew<vtkRenderer> Renderer;

  vtkNew<vtkPoints> Points;
  vtkNew<vtkCellArray> Cells;
  vtkNew<vtkUnsignedCharArray> Colors;
  vtkNew<vtkPolyData> PolyData;
  vtkNew<vtkPolyDataMapper2D> Mapper;
  vtkNew<vtkActor2D> BarActor;
  vtkNew<vtkTextActor> TitleActor;
  std::vector<vtkSmartPointer<vtkTextActor>> LabelActors;

  /// What the bar was made of: made again only if it changes
  std::string Key;
  bool Shown{false};
  std::string Title;
  std::vector<std::string> Labels;
  int NumberOfMinorTicks{0};
  std::array<double, 4> Bounds{{0., 0., 0., 0.}};
};

//---------------------------------------------------------------------------
vtkMRMLAstroColorBarDisplayableManager::vtkInternal::vtkInternal(vtkMRMLAstroColorBarDisplayableManager* external)
  : External(external)
{
  this->Observer = vtkSmartPointer<vtkAstroColorBarRendererObserver>::New();
  this->Observer->DisplayableManager = external;
  this->Colors->SetNumberOfComponents(4);
  this->PolyData->SetPoints(this->Points);
  this->PolyData->SetPolys(this->Cells);
  this->PolyData->GetCellData()->SetScalars(this->Colors);
  this->Mapper->SetInputData(this->PolyData);
  this->Mapper->SetScalarModeToUseCellData();
  this->BarActor->SetMapper(this->Mapper);
  // (drawn in this order)
  this->Renderer->InteractiveOff();
  // the depth of the view is of the data: a renderer of another layer clears
  // it (also without the bar), then nothing is under the mouse in 3D
  this->Renderer->PreserveDepthBufferOn();
  this->Renderer->AddViewProp(this->BarActor);
  this->Renderer->AddViewProp(this->TitleActor);
  this->BarActor->VisibilityOff();
  this->TitleActor->VisibilityOff();
}

//---------------------------------------------------------------------------
vtkMRMLAstroColorBarDisplayableManager::vtkInternal::~vtkInternal()
{
  if (this->ObservedRenderer)
    {
    this->ObservedRenderer->RemoveObserver(this->ObservationId);
    }
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroColorBarDisplayableManager::vtkInternal::GetSliceScale(vtkMRMLSliceNode* sliceNode, Scale& scale)
{
  vtkMRMLScene* scene = sliceNode->GetScene();
  vtkMRMLSliceCompositeNode* composite = nullptr;
  std::vector<vtkMRMLNode*> nodes;
  scene->GetNodesByClass("vtkMRMLSliceCompositeNode", nodes);
  for (vtkMRMLNode* node : nodes)
    {
    vtkMRMLSliceCompositeNode* candidate = vtkMRMLSliceCompositeNode::SafeDownCast(node);
    if (candidate && candidate->GetLayoutName() && sliceNode->GetLayoutName() &&
        !strcmp(candidate->GetLayoutName(), sliceNode->GetLayoutName()))
      {
      composite = candidate;
      break;
      }
    }
  if (!composite)
    {
    return false;
    }
  const auto volumeNode = [scene](const char* id)
    {
    return vtkMRMLScalarVolumeNode::SafeDownCast(id ? scene->GetNodeByID(id) : nullptr);
    };
  vtkMRMLScalarVolumeNode* volume = volumeNode(composite->GetForegroundVolumeID());
  if (!volume || composite->GetForegroundOpacity() <= 0.5)
    {
    volume = volumeNode(composite->GetBackgroundVolumeID());
    }
  vtkMRMLScalarVolumeDisplayNode* displayNode =
    volume ? vtkMRMLScalarVolumeDisplayNode::SafeDownCast(volume->GetDisplayNode()) : nullptr;
  vtkMRMLColorNode* colorNode = displayNode ? displayNode->GetColorNode() : nullptr;
  if (!volume || !volume->GetImageData() || volume->GetImageData()->GetNumberOfScalarComponents() != 1 || !colorNode)
    {
    return false;
    }
  // the colours of the image itself (inverted or not)
  scale.Colors = displayNode->GetLookupTable();
  if (!scale.Colors)
    {
    return false;
    }
  if (displayNode->GetScalarRangeFlag() == vtkMRMLDisplayNode::UseDirectMapping)
    {
    // the colours are for the values, not for the window
    const double* colorRange = scale.Colors->GetRange();
    std::copy(colorRange, colorRange + 2, scale.ColorRange);
    std::copy(colorRange, colorRange + 2, scale.Range);
    }
  else
    {
    // the window is mapped to 0-255, the input of the colours
    scale.ColorRange[0] = 0.;
    scale.ColorRange[1] = 255.;
    scale.Range[0] = displayNode->GetWindowLevelMin();
    scale.Range[1] = displayNode->GetWindowLevelMax();
    scale.Mapping = vtkMRMLScalarVolumeDisplayNode::GetWindowMappingMethodFromIndex(
      displayNode->GetWindowMappingMethod());
    if (scale.Range[1] < scale.Range[0])
      {
      std::swap(scale.Range[0], scale.Range[1]);
      scale.Reversed = true;
      }
    }
  const char* unit = volume->GetAttribute("SlicerAstro.BUNIT");
  scale.Unit = unit ? unit : "";
  return true;
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroColorBarDisplayableManager::vtkInternal::GetRenderingScale(vtkMRMLAbstractViewNode* viewNode,
                                                                            Scale& scale)
{
  // the volume rendered in this view, the active one if there are several
  vtkMRMLScene* scene = viewNode->GetScene();
  vtkMRMLSelectionNode* selectionNode = vtkMRMLSelectionNode::SafeDownCast(
    scene->GetNodeByID("vtkMRMLSelectionNodeSingleton"));
  const char* activeID = selectionNode ? selectionNode->GetActiveVolumeID() : nullptr;
  vtkMRMLVolumeRenderingDisplayNode* rendering = nullptr;
  vtkMRMLVolumeNode* volume = nullptr;
  std::vector<vtkMRMLNode*> nodes;
  scene->GetNodesByClass("vtkMRMLVolumeRenderingDisplayNode", nodes);
  for (vtkMRMLNode* node : nodes)
    {
    vtkMRMLVolumeRenderingDisplayNode* displayNode = vtkMRMLVolumeRenderingDisplayNode::SafeDownCast(node);
    vtkMRMLVolumeNode* candidate = displayNode ? displayNode->GetVolumeNode() : nullptr;
    if (!candidate || !displayNode->GetVolumePropertyNode() ||
        !vtkMRMLAstroVolumeNode::IsRenderedInView(displayNode, viewNode))
      {
      continue;
      }
    const bool active = activeID && candidate->GetID() && !strcmp(activeID, candidate->GetID());
    if (!rendering || active)
      {
      rendering = displayNode;
      volume = candidate;
      }
    if (active)
      {
      break;
      }
    }
  vtkMRMLVolumePropertyNode* propertyNode = rendering ? rendering->GetVolumePropertyNode() : nullptr;
  vtkColorTransferFunction* colors = propertyNode ? propertyNode->GetColor() : nullptr;
  vtkPiecewiseFunction* opacity = propertyNode ? propertyNode->GetScalarOpacity() : nullptr;
  if (!colors || !opacity || !colors->GetSize() || !opacity->GetSize())
    {
    return false;
    }

  // the values that are not transparent
  const int size = opacity->GetSize();
  std::vector<std::array<double, 4>> points(size);
  int first = size, last = -1;
  for (int index = 0; index < size; index++)
    {
    opacity->GetNodeValue(index, points[index].data());
    if (points[index][1] > 0.)
      {
      first = std::min(first, index);
      last = index;
      }
    }
  if (last < 0)
    {
    return false;
    }
  scale.Range[0] = points[std::max(0, first - 1)][0];
  scale.Range[1] = points[std::min(size - 1, last + 1)][0];

  // up to the last change of the colours: the same colour beyond it
  std::array<double, 6> color, end;
  colors->GetNodeValue(colors->GetSize() - 1, end.data());
  double lastChange = end[0];
  for (int index = colors->GetSize() - 2; index >= 0; index--)
    {
    colors->GetNodeValue(index, color.data());
    if (!std::equal(color.begin() + 1, color.begin() + 4, end.begin() + 1))
      {
      break;
      }
    lastChange = color[0];
    }
  // (only if the colours change before it: a surface has about one colour from
  // its level on, all its range is shown)
  double low[3] = {0., 0., 0.};
  colors->GetColor(scale.Range[0], low);
  double difference = 0.;
  for (int component = 0; component < 3; component++)
    {
    difference = std::max(difference, std::fabs(low[component] - end[component + 1]));
    }
  if (difference > MinimumColorDifference && lastChange > scale.Range[0] && lastChange < scale.Range[1])
    {
    scale.Range[1] = lastChange;
    }
  std::copy(scale.Range, scale.Range + 2, scale.ColorRange);
  scale.Colors = colors;
  const char* unit = volume->GetAttribute("SlicerAstro.BUNIT");
  scale.Unit = unit ? unit : "";
  return true;
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroColorBarDisplayableManager::vtkInternal::GetScale(Scale& scale)
{
  vtkMRMLAbstractViewNode* viewNode = vtkMRMLAbstractViewNode::SafeDownCast(this->External->GetMRMLDisplayableNode());
  const char* visible = viewNode ?
    viewNode->GetAttribute(vtkMRMLAstroColorBarDisplayableManager::GetVisibleAttributeName()) : nullptr;
  if (!visible || strcmp(visible, "on") || !viewNode->GetScene())
    {
    return false;
    }
  vtkMRMLSliceNode* sliceNode = vtkMRMLSliceNode::SafeDownCast(viewNode);
  return (sliceNode ? this->GetSliceScale(sliceNode, scale) : this->GetRenderingScale(viewNode, scale)) &&
    std::isfinite(scale.Range[0]) && std::isfinite(scale.Range[1]) && scale.Range[1] - scale.Range[0] >
      MinimumRelativeRange * std::max(std::fabs(scale.Range[0]), std::fabs(scale.Range[1]));
}

//---------------------------------------------------------------------------
void vtkMRMLAstroColorBarDisplayableManager::vtkInternal::Update()
{
  vtkRenderer* renderer = this->External->GetRenderer();
  vtkMRMLAbstractViewNode* viewNode = vtkMRMLAbstractViewNode::SafeDownCast(this->External->GetMRMLDisplayableNode());
  if (!renderer || !viewNode)
    {
    return;
    }
  Scale scale;
  if (!this->GetScale(scale))
    {
    this->Hide();
    return;
    }

  // (a slice view with several slices: in the first one)
  this->Renderer->SetViewport(renderer->GetViewport());
  double background[3] = {0., 0., 0.};
  renderer->GetBackground(background);
  const int* size = renderer->GetSize();
  std::ostringstream key;
  key.precision(17);
  key << size[0] << "|" << size[1] << "|" << renderer->GetRenderWindow()->GetDPI() << "|" << background[0] << "|"
      << background[1] << "|" << background[2] << "|" << scale.Colors.Get() << "|" << scale.Colors->GetMTime() << "|"
      << scale.Range[0] << "|" << scale.Range[1] << "|" << scale.ColorRange[0] << "|" << scale.ColorRange[1] << "|"
      << static_cast<int>(scale.Mapping) << "|" << scale.Reversed << "|" << scale.Unit;
  if (this->Key == key.str())
    {
    return;
    }
  this->Hide();
  this->Shown = this->Place(renderer, viewNode->IsA("vtkMRMLSliceNode"), scale);
  if (!this->Shown)
    {
    this->Hide();
    }
  this->Key = key.str();
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroColorBarDisplayableManager::vtkInternal::Place(vtkRenderer* renderer, bool slice, const Scale& scale)
{
  const double point = std::max(1., renderer->GetRenderWindow()->GetDPI() / 72.);
  const double width = renderer->GetSize()[0];
  const double height = renderer->GetSize()[1];

  // light on a dark background, dark on a light one: always readable
  double background[3] = {0., 0., 0.};
  renderer->GetBackground(background);
  const double luminance = 0.299 * background[0] + 0.587 * background[1] + 0.114 * background[2];
  const double level = luminance < 0.5 ? 1. : 0.;
  const double foreground[3] = {level, level, level};

  // the title, with smaller letters if the unit is long
  double factor = 1.;
  this->Title = vtkMRMLAstroColorBarDisplayableManager::GetDisplayUnit(scale.Unit, scale.Range[0], scale.Range[1],
                                                                       factor);
  double titleSize[2] = {0., 0.};
  for (double fontSize = FontSize; !this->Title.empty() && fontSize >= MinimumFontSize; fontSize -= 1.)
    {
    this->SetText(renderer, this->TitleActor, this->Title, fontSize * point, foreground, titleSize);
    if (titleSize[0] <= 0.3 * width)
      {
      break;
      }
    }
  double lineSize[2] = {0., 0.};
  if (this->LabelActors.empty())
    {
    this->LabelActors.emplace_back(vtkSmartPointer<vtkTextActor>::New());
    this->Renderer->AddViewProp(this->LabelActors.back());
    }
  this->SetText(renderer, this->LabelActors.front(), "0", FontSize * point, foreground, lineSize);
  this->LabelActors.front()->VisibilityOff();

  // the length of the bar: about half of the view, in the free part of it (a
  // small view: all of it)
  const double around = 2. * Padding * point + lineSize[1] + (this->Title.empty() ? 0. : titleSize[1] + 6. * point);
  double bottom = slice ? SliceBottomMargin * point : SideMargin * point;
  double top = height - (slice ? SliceTopMargin * point : SideMargin * point);
  if (top - bottom - around < 2. * MinimumBarLength * point)
    {
    bottom = SideMargin * point;
    top = height - SideMargin * point;
    }
  const double length = std::min({top - bottom - around, std::max(0.45 * height, 2. * MinimumBarLength * point),
                                  MaximumBarLength * point});
  if (length < MinimumBarLength * point)
    {
    return false;
    }

  // round values, as many as there is room for
  const double low = scale.Range[0] * factor, high = scale.Range[1] * factor;
  const Ticks ticks = MakeTicks(low, high, length / point);
  const std::vector<double>& values = ticks.Values;
  this->Labels = ticks.Labels;
  double labelsWidth = 0.;
  while (this->LabelActors.size() < values.size())
    {
    this->LabelActors.emplace_back(vtkSmartPointer<vtkTextActor>::New());
    this->Renderer->AddViewProp(this->LabelActors.back());
    }
  for (std::size_t index = 0; index < values.size(); index++)
    {
    double size[2] = {0., 0.};
    this->SetText(renderer, this->LabelActors[index], this->Labels[index], FontSize * point, foreground, size);
    labelsWidth = std::max(labelsWidth, size[0]);
    }

  // placed at the right side, in the middle of the free part
  const double content = std::max(titleSize[0], (BarWidth + TickLength + 3.) * point + labelsWidth);
  const double right = std::round(width - SideMargin * point);
  const double left = std::round(right - content - 2. * Padding * point);
  if (left < 0. || right - left > 0.6 * width)
    {
    return false;
    }
  const double plateBottom = std::round((bottom + top - length - around) / 2.);
  const double plateTop = std::round(plateBottom + length + around);
  this->Bounds = {{left, right, plateBottom, plateTop}};

  this->Points->Reset();
  this->Cells->Reset();
  this->Colors->Reset();
  // (readable over the data)
  this->AddQuad(left, right, plateBottom, plateTop, background, 0.8);

  const double barLeft = left + Padding * point;
  const double barRight = std::round(barLeft + BarWidth * point);
  const double barBottom = std::round(plateBottom + Padding * point + lineSize[1] / 2.);
  const double barTop = barBottom + length;
  // a thin outline: the ends of the bar may have the colour of the background
  double outline[3];
  for (int element = 0; element < 3; element++)
    {
    outline[element] = background[element] + 0.55 * (foreground[element] - background[element]);
    }
  this->AddQuad(barLeft - point, barRight + point, barBottom - point, barTop + point, outline, 1.);
  double rgb[3] = {0., 0., 0.};
  for (int index = 0; index < NumberOfColors; index++)
    {
    scale.GetColor((index + 0.5) / NumberOfColors, rgb);
    this->AddQuad(barLeft, barRight, barBottom + length * index / NumberOfColors,
                  barBottom + length * (index + 1) / NumberOfColors, rgb, 1.);
    }
  for (std::size_t index = 0; index < values.size(); index++)
    {
    const double y = barBottom + length * (values[index] - low) / (high - low);
    this->AddQuad(barRight, barRight + TickLength * point, y - 0.5 * point, y + 0.5 * point, foreground, 1.);
    vtkTextActor* actor = this->LabelActors[index];
    actor->GetTextProperty()->SetJustificationToLeft();
    actor->GetTextProperty()->SetVerticalJustificationToCentered();
    actor->SetPosition(barRight + (TickLength + 3.) * point, y);
    actor->VisibilityOn();
    }
  // shorter ticks between the values, without a number
  for (double value : ticks.Minor)
    {
    const double y = barBottom + length * (value - low) / (high - low);
    this->AddQuad(barRight, barRight + MinorTickLength * point, y - 0.5 * point, y + 0.5 * point, foreground, 1.);
    }
  this->NumberOfMinorTicks = static_cast<int>(ticks.Minor.size());
  if (!this->Title.empty())
    {
    this->TitleActor->GetTextProperty()->SetJustificationToLeft();
    this->TitleActor->GetTextProperty()->SetVerticalJustificationToTop();
    this->TitleActor->SetPosition(barLeft, plateTop - Padding * point);
    this->TitleActor->VisibilityOn();
    }
  this->Points->Modified();
  this->Cells->Modified();
  this->Colors->Modified();
  this->PolyData->Modified();
  this->BarActor->VisibilityOn();
  return true;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroColorBarDisplayableManager::vtkInternal::Hide()
{
  this->Key.clear();
  this->Shown = false;
  this->Title.clear();
  this->Labels.clear();
  this->NumberOfMinorTicks = 0;
  this->Bounds = {{0., 0., 0., 0.}};
  this->BarActor->VisibilityOff();
  this->TitleActor->VisibilityOff();
  for (vtkTextActor* actor : this->LabelActors)
    {
    actor->VisibilityOff();
    }
}

//---------------------------------------------------------------------------
void vtkMRMLAstroColorBarDisplayableManager::vtkInternal::AddCell(vtkIdType first, const double color[3],
                                                                  double opacity)
{
  const vtkIdType size = this->Points->GetNumberOfPoints() - first;
  this->Cells->InsertNextCell(static_cast<int>(size));
  for (vtkIdType index = 0; index < size; index++)
    {
    this->Cells->InsertCellPoint(first + index);
    }
  this->Colors->InsertNextTuple4(std::round(255. * color[0]), std::round(255. * color[1]),
                                 std::round(255. * color[2]), std::round(255. * opacity));
}

//---------------------------------------------------------------------------
void vtkMRMLAstroColorBarDisplayableManager::vtkInternal::AddQuad(double left, double right, double bottom, double top,
                                                                  const double color[3], double opacity)
{
  const vtkIdType first = this->Points->InsertNextPoint(left, bottom, 0.);
  this->Points->InsertNextPoint(right, bottom, 0.);
  this->Points->InsertNextPoint(right, top, 0.);
  this->Points->InsertNextPoint(left, top, 0.);
  this->AddCell(first, color, opacity);
}

//---------------------------------------------------------------------------
void vtkMRMLAstroColorBarDisplayableManager::vtkInternal::SetText(vtkRenderer* renderer, vtkTextActor* actor,
                                                                  const std::string& text, double fontSize,
                                                                  const double color[3], double size[2])
{
  // (the text actors follow the DPI of the window themselves)
  const double point = std::max(1., renderer->GetRenderWindow()->GetDPI() / 72.);
  vtkTextProperty* property = actor->GetTextProperty();
  property->SetFontFamilyToArial();
  property->SetFontSize(static_cast<int>(std::lround(fontSize / point)));
  property->SetColor(color[0], color[1], color[2]);
  actor->SetInput(text.c_str());
  actor->GetSize(renderer, size);
}

//---------------------------------------------------------------------------
vtkMRMLAstroColorBarDisplayableManager::vtkMRMLAstroColorBarDisplayableManager()
{
  this->Internal = new vtkInternal(this);
}

//---------------------------------------------------------------------------
vtkMRMLAstroColorBarDisplayableManager::~vtkMRMLAstroColorBarDisplayableManager()
{
  vtkRenderer* renderer = this->GetRenderer();
  if (renderer && renderer->GetRenderWindow())
    {
    renderer->GetRenderWindow()->RemoveRenderer(this->Internal->Renderer);
    }
  delete this->Internal;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroColorBarDisplayableManager::PrintSelf(ostream& os, vtkIndent indent)
{
  this->Superclass::PrintSelf(os, indent);
  os << indent << "Shown: " << this->IsShown() << "\n";
  os << indent << "Title: " << this->GetTitle() << "\n";
  os << indent << "Labels: " << this->GetLabels() << "\n";
}

//---------------------------------------------------------------------------
std::string vtkMRMLAstroColorBarDisplayableManager::GetDisplayUnit(const std::string& unit, double minimum,
                                                                   double maximum, double& factor)
{
  const double largest = std::max(std::fabs(minimum), std::fabs(maximum));
  std::string text = vtkAstroUnits::GetReadableUnit(unit.c_str(), largest, factor);
  if (!(largest > 0.) || !std::isfinite(largest))
    {
    return text;
    }
  const double scaled = largest * factor;
  if (scaled < 1.E-2 || scaled >= 1.E5)
    {
    // e.g. the flux of optical data, 1e-17 erg/s/cm2/Angstrom
    const int exponent = static_cast<int>(std::floor(std::log10(scaled)));
    factor *= std::pow(10., -exponent);
    text = "1e" + std::to_string(exponent) + (text.empty() ? "" : " ") + text;
    }
  return text;
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroColorBarDisplayableManager::IsShown()
{
  return this->Internal->Shown;
}

//---------------------------------------------------------------------------
std::string vtkMRMLAstroColorBarDisplayableManager::GetTitle()
{
  return this->Internal->Title;
}

//---------------------------------------------------------------------------
std::string vtkMRMLAstroColorBarDisplayableManager::GetLabels()
{
  std::string labels;
  for (const std::string& label : this->Internal->Labels)
    {
    labels += (labels.empty() ? "" : "|") + label;
    }
  return labels;
}

//---------------------------------------------------------------------------
int vtkMRMLAstroColorBarDisplayableManager::GetNumberOfMinorTicks()
{
  return this->Internal->NumberOfMinorTicks;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroColorBarDisplayableManager::GetBounds(double bounds[4])
{
  std::copy(this->Internal->Bounds.begin(), this->Internal->Bounds.end(), bounds);
}

//---------------------------------------------------------------------------
void vtkMRMLAstroColorBarDisplayableManager::Create()
{
  vtkRenderer* renderer = this->GetRenderer();
  if (renderer && renderer->GetRenderWindow())
    {
    vtkRenderWindow* window = renderer->GetRenderWindow();
    window->SetNumberOfLayers(std::max(window->GetNumberOfLayers(), RendererLayer + 1));
    this->Internal->Renderer->SetLayer(RendererLayer);
    window->AddRenderer(this->Internal->Renderer);
    this->Internal->ObservedRenderer = renderer;
    this->Internal->ObservationId = renderer->AddObserver(vtkCommand::StartEvent, this->Internal->Observer);
    }
  this->Superclass::Create();
}

//---------------------------------------------------------------------------
void vtkMRMLAstroColorBarDisplayableManager::OnMRMLDisplayableNodeModifiedEvent(vtkObject* vtkNotUsed(caller))
{
  this->RequestRender();
}

//---------------------------------------------------------------------------
void vtkMRMLAstroColorBarDisplayableManager::UpdateFromRenderer()
{
  this->Internal->Update();
}
