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

// MRMLDisplayableManager includes
#include "vtkMRMLAstroTwoDAxesDisplayableManager.h"

// Qt includes
#include <QColor>

// MRML includes
#include <vtkMRMLAbstractViewNode.h>
#include <vtkMRMLAstroVolumeDisplayNode.h>
#include <vtkMRMLAstroVolumeNode.h>
#include <vtkMRMLSliceCompositeNode.h>
#include <vtkMRMLSliceLayerLogic.h>
#include <vtkMRMLSliceLogic.h>
#include <vtkMRMLSliceNode.h>
#include <vtkMRMLVolumeDisplayNode.h>
#include <vtkMRMLVolumeNode.h>
#include <vtkMRMLViewNode.h>

// VTK includes
#include <vtkRendererCollection.h>
#include <vtkPropCollection.h>
#include <vtkActor2D.h>
#include <vtkActor2DCollection.h>
#include <vtkAxisActor2D.h>
#include <vtkCamera.h>
#include <vtkCellArray.h>
#include <vtkGeneralTransform.h>
#include <vtkImageData.h>
#include <vtkAbstractTransform.h>
#include <vtkMatrix4x4.h>
#include <vtkNew.h>
#include <vtkObjectFactory.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty2D.h>
#include <vtkRenderer.h>
#include <vtkRenderWindow.h>
#include <vtkSmartPointer.h>
#include <vtkPoints.h>
#include <vtkPolyDataMapper2D.h>
#include <vtkLine.h>
#include <vtksys/SystemTools.hxx>
#include <vtkTextActor.h>
#include <vtkTextProperty.h>

// STD includes
#include <sstream>
#include <vtkMath.h>
#include <cstring>
#include <algorithm>
#include <limits>
#include <map>
#include <string>
#include <utility>
#include <cmath>
#include <vector>

// SlicerQt includes
#include <qSlicerApplication.h>

// vtkSlicer includes
#include <vtkSlicerApplicationLogic.h>

// Constants
static const int RENDERER_LAYER = 1; // layer ID where the orientation marker will be displayed
const double PI_2  = PI * 0.5;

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

}// end namespace

//---------------------------------------------------------------------------
class vtkAstroTwoDAxesRendererUpdateObserver : public vtkCommand
{
public:
  static vtkAstroTwoDAxesRendererUpdateObserver *New()
    {
    return new vtkAstroTwoDAxesRendererUpdateObserver;
    }
  vtkAstroTwoDAxesRendererUpdateObserver()
    {
    this->DisplayableManager = nullptr;
    }
  virtual void Execute(vtkObject* vtkNotUsed(wdg), unsigned long vtkNotUsed(event), void* vtkNotUsed(calldata))
    {
    if (this->DisplayableManager)
      {
      this->DisplayableManager->UpdateFromRenderer();
      }
  }
  vtkWeakPointer<vtkMRMLAstroTwoDAxesDisplayableManager> DisplayableManager;
};

//---------------------------------------------------------------------------
vtkStandardNewMacro(vtkMRMLAstroTwoDAxesDisplayableManager);

//---------------------------------------------------------------------------
class vtkMRMLAstroTwoDAxesDisplayableManager::vtkInternal
{
public:
  vtkInternal(vtkMRMLAstroTwoDAxesDisplayableManager * external);
  ~vtkInternal();

  void SetupMarkerRenderer();
  void AddRendererUpdateObserver(vtkRenderer* renderer);
  void RemoveRendererUpdateObserver();

  void SetupAxes();
  void UpdateAxes();
  /// True if an input of the axes changed since the last call (slice node,
  /// slice composite node, volumes and display nodes of the slice layers)
  bool InputsChanged();
  /// Axes of a PV diagram (DATAMODEL PVDIAGRAM): offset along the line
  /// (horizontal) and spectral axis (vertical), as shown for its cube (the
  /// coordinates chosen for the cube: velocity, frequency, their reference
  /// frame). Returns false if not drawn.
  bool UpdatePVDiagramAxes(vtkMRMLSliceLayerLogic* sliceLayerLogic,
                           vtkMRMLAstroVolumeDisplayNode* displayNode,
                           vtkMRMLAstroVolumeNode* pvDiagramVolume,
                           int viewWidthPixel, int viewHeightPixel,
                           int majorTickMin, int majorTickMax,
                           int minorTickMin, int minorTickMax,
                           int rulerType, int fontSize);
  /// Axes of the celestial and spectral orientations (XY, XZ, ZY) and of the
  /// PV slices (PVMajor, PVMinor, Reformat containing the spectral axis):
  /// ticks where the axis lines, near the bottom and left sides of the view,
  /// cross the coordinate values. Returns false if not drawn.
  template <class DisplayNodeType>
  bool UpdateWCSAxes(vtkMRMLSliceNode* sliceNode, vtkMRMLSliceLayerLogic* sliceLayerLogic,
                     DisplayNodeType* displayNode, int viewWidthPixel, int viewHeightPixel,
                     int majorTickMin, int majorTickMax, int minorTickMin, int minorTickMax,
                     int rulerType, int fontSize);
  void AddTick(double x0, double y0, double x1, double y1);
  /// The two axis lines, along the bottom and the left sides of the view at
  /// axisPosition pixels from them, and the look of the lines and ticks (the
  /// same for all the views: sky, position-velocity, maps, PV diagrams)
  void FinishAxes(int viewWidthPixel, int viewHeightPixel, int axisPosition, int rulerType);
  /// Label of a tick: centred below the tick of the horizontal axis (x: tick
  /// position), or right of the vertical axis, centred on the tick (y: tick position)
  void AddAxisLabel(const std::string& text, int x, int y, int fontSize, bool horizontalAxis);
  /// Style of the text of a label
  void SetLabelText(vtkTextActor* textActor, const std::string& text, int fontSize);
  /// Width of a label in pixels
  double GetLabelWidth(const std::string& text, int fontSize);
  /// Labels of the horizontal axis (position of the middle, text) that do not
  /// touch each other
  typedef std::vector<std::pair<double, std::string> > AxisLabels;
  bool DoLabelsFit(const AxisLabels& labels, int fontSize);
  std::map<std::string, double> LabelWidths;
  vtkNew<vtkTextActor> MeasuredLabel;
  void HideUnusedLabels();
  void HideSlicerRuler();
  void ShowActors(bool show);

  vtkSmartPointer<vtkRenderer> MarkerRenderer;
  vtkSmartPointer<vtkAstroTwoDAxesRendererUpdateObserver> RendererUpdateObserver;
  vtkSmartPointer<vtkPoints> twoDAxesPoints;
  vtkSmartPointer<vtkCellArray> twoDAxesCellArray;
  vtkSmartPointer<vtkPolyData> twoDAxesPolyData;
  vtkSmartPointer<vtkActor2D> twoDAxesActor;
  vtkSmartPointer<vtkPolyDataMapper2D> twoDAxesMapper;
  /// (under the lines and ticks)
  vtkSmartPointer<vtkActor2D> OutlineActor;
  vtkSmartPointer<vtkPolyDataMapper2D> OutlineMapper;
  vtkSmartPointer<vtkCollection> col;

  /// text actors of the labels (in MarkerRenderer); the first
  /// NumberOfUsedLabels are shown
  std::vector<vtkSmartPointer<vtkTextActor> > Labels;
  std::size_t NumberOfUsedLabels{0};

  int RendererUpdateObservationId;
  vtkWeakPointer<vtkRenderer> ObservedRenderer;

  /// modification times of the inputs of the last update (InputsChanged);
  /// cleared to force the next update
  std::vector<vtkMTimeType> InputTimes;

  /// Pixels of the window for one of a usual screen (72 per inch): the ticks,
  /// lines and distances grow as the labels on the screens with more pixels
  /// per inch and in the figures of the views
  double PixelScale{1.};
  void UpdatePixelScale();

  bool ActorsAddedToRenderer;

  vtkSmartPointer<vtkDoubleArray> Color;
  int RulerColor{-1};     // ruler colour of the view node used for Color
  bool CustomColor{false}; // Color set with SetAnnotationsColor
  static const double COLOR_INVALID[3];

  int fontSize;
  std::string fontStyle;

  vtkMRMLAstroTwoDAxesDisplayableManager* External;

  qSlicerApplication* app;
};

//----------------------------------------------------------------------------
const double vtkMRMLAstroTwoDAxesDisplayableManager::vtkInternal::COLOR_INVALID[3] = {1., 0.731, 0.078};

//---------------------------------------------------------------------------
// vtkInternal methods

//---------------------------------------------------------------------------
vtkMRMLAstroTwoDAxesDisplayableManager::vtkInternal::vtkInternal(vtkMRMLAstroTwoDAxesDisplayableManager * external)
{
  this->External = external;
  this->RendererUpdateObserver = vtkSmartPointer<vtkAstroTwoDAxesRendererUpdateObserver>::New();
  this->RendererUpdateObserver->DisplayableManager = this->External;
  this->RendererUpdateObservationId = 0;
  this->ActorsAddedToRenderer = false;
  this->MarkerRenderer = vtkSmartPointer<vtkRenderer>::New();
  this->twoDAxesPoints = vtkSmartPointer<vtkPoints>::New();
  this->twoDAxesCellArray = vtkSmartPointer<vtkCellArray>::New();
  this->twoDAxesPolyData = vtkSmartPointer<vtkPolyData>::New();
  this->twoDAxesActor = vtkSmartPointer<vtkActor2D>::New();
  this->twoDAxesMapper = vtkSmartPointer<vtkPolyDataMapper2D>::New();
  this->OutlineActor = vtkSmartPointer<vtkActor2D>::New();
  this->OutlineMapper = vtkSmartPointer<vtkPolyDataMapper2D>::New();
  this->col = vtkSmartPointer<vtkCollection>::New();
  this->app = nullptr;
  this->Color = vtkSmartPointer<vtkDoubleArray>::New();
  this->Color->SetNumberOfValues(3);
  this->Color->SetValue(0, COLOR_INVALID[0]);
  this->Color->SetValue(1, COLOR_INVALID[1]);
  this->Color->SetValue(2, COLOR_INVALID[2]);
  this->fontSize = 12;
  this->fontStyle = "Arial";
}

//---------------------------------------------------------------------------
vtkMRMLAstroTwoDAxesDisplayableManager::vtkInternal::~vtkInternal()
{
  RemoveRendererUpdateObserver();
}

//---------------------------------------------------------------------------
void vtkMRMLAstroTwoDAxesDisplayableManager::vtkInternal::ShowActors(bool show)
{
  if (this->ActorsAddedToRenderer == show)
    {
    // no change
    return;
    }
  if (show)
    {
    this->MarkerRenderer->AddViewProp(this->OutlineActor);
    this->MarkerRenderer->AddViewProp(this->twoDAxesActor);
    }
  else
    {
    this->MarkerRenderer->RemoveViewProp(this->OutlineActor);
    this->MarkerRenderer->RemoveViewProp(this->twoDAxesActor);
    }
  this->ActorsAddedToRenderer = show;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroTwoDAxesDisplayableManager::vtkInternal::AddRendererUpdateObserver(vtkRenderer* renderer)
{
  RemoveRendererUpdateObserver();
  if (renderer)
    {
    this->ObservedRenderer = renderer;
    this->RendererUpdateObservationId = renderer->AddObserver(vtkCommand::StartEvent, this->RendererUpdateObserver);
    }
}

//---------------------------------------------------------------------------
void vtkMRMLAstroTwoDAxesDisplayableManager::vtkInternal::RemoveRendererUpdateObserver()
{
  if (this->ObservedRenderer)
    {
    this->ObservedRenderer->RemoveObserver(this->RendererUpdateObservationId);
    this->RendererUpdateObservationId = 0;
    this->ObservedRenderer = nullptr;
    }
}

//---------------------------------------------------------------------------
void vtkMRMLAstroTwoDAxesDisplayableManager::vtkInternal::SetupMarkerRenderer()
{
  vtkRenderer* renderer = this->External->GetRenderer();
  if (renderer==nullptr)
    {
    vtkErrorWithObjectMacro(this->External, "vtkMRMLAstroTwoDAxesDisplayableManager"
                                            "::vtkInternal::SetupMarkerRenderer() failed: renderer is invalid");
    return;
    }

  this->MarkerRenderer->InteractiveOff();

  vtkRenderWindow* renderWindow = renderer->GetRenderWindow();
  if (renderWindow->GetNumberOfLayers() < RENDERER_LAYER+1)
    {
    renderWindow->SetNumberOfLayers( RENDERER_LAYER+1 );
    }
  this->MarkerRenderer->SetLayer(RENDERER_LAYER);
  renderWindow->AddRenderer(this->MarkerRenderer);

  // updated before each render of the view (UpdateFromRenderer)
  this->AddRendererUpdateObserver(renderer);
}

//---------------------------------------------------------------------------
void vtkMRMLAstroTwoDAxesDisplayableManager::vtkInternal::SetupAxes()
{
  for (vtkActor2D* actor : {this->OutlineActor.GetPointer(), this->twoDAxesActor.GetPointer()})
    {
    actor->PickableOff();
    actor->DragableOff();
    }
}

//---------------------------------------------------------------------------
void vtkMRMLAstroTwoDAxesDisplayableManager::vtkInternal::HideSlicerRuler()
{
  // The WCS axes replace the ruler of Slicer in the slice views (they are
  // controlled by the same ruler settings of the view node). SlicerAstro
  // unregisters vtkMRMLRulerDisplayableManager, but every new slice view
  // registers it again and its instances leave their marker renderer (with
  // the ruler actors) in the render window: do not draw these renderers.
  // vtkMRMLRulerDisplayableManager is the only one using a vtkAxisActor2D.
  vtkRenderer* renderer = this->External->GetRenderer();
  vtkRenderWindow* renderWindow = renderer ? renderer->GetRenderWindow() : nullptr;
  if (!renderWindow)
    {
    return;
    }
  vtkRendererCollection* renderers = renderWindow->GetRenderers();
  vtkCollectionSimpleIterator rendererIt;
  renderers->InitTraversal(rendererIt);
  while (vtkRenderer* otherRenderer = renderers->GetNextRenderer(rendererIt))
    {
    if (otherRenderer == this->MarkerRenderer || !otherRenderer->GetDraw())
      {
      continue;
      }
    vtkPropCollection* props = otherRenderer->GetViewProps();
    vtkCollectionSimpleIterator propIt;
    props->InitTraversal(propIt);
    while (vtkProp* prop = props->GetNextProp(propIt))
      {
      if (prop->IsA("vtkAxisActor2D"))
        {
        otherRenderer->DrawOff();
        break;
        }
      }
    }
}

//---------------------------------------------------------------------------
namespace
{
/// Spectral axis of a PV diagram (axis 2 of its header: the channels of the
/// cube): velocity (WCS units, e.g. m/s) of the rows (IJK, from 0)
class PVDiagramSpectralAxis
{
public:
  explicit PVDiagramSpectralAxis(vtkMRMLAstroVolumeNode* volume)
    {
    this->WCS.flag = -1;
    if (!volume || wcsini(1, 1, &this->WCS))
      {
      return;
      }
    this->Initialized = true;
    const char* ctype = volume->GetAttribute("SlicerAstro.CTYPE2");
    const char* cunit = volume->GetAttribute("SlicerAstro.CUNIT2");
    const char* crval = volume->GetAttribute("SlicerAstro.CRVAL2");
    const char* cdelt = volume->GetAttribute("SlicerAstro.CDELT2");
    const char* crpix = volume->GetAttribute("SlicerAstro.CRPIX2");
    const char* restfreq = volume->GetAttribute("SlicerAstro.RESTFREQ");
    if (!ctype || !crval || !cdelt || !crpix)
      {
      return;
      }
    strncpy(this->WCS.ctype[0], ctype, 71);
    if (cunit)
      {
      strncpy(this->WCS.cunit[0], cunit, 71);
      }
    this->WCS.crval[0] = StringToDouble(crval);
    this->WCS.cdelt[0] = StringToDouble(cdelt);
    this->WCS.crpix[0] = StringToDouble(crpix);
    this->WCS.restfrq = restfreq ? StringToDouble(restfreq) : 0.;
    // non-standard units and AIPS spectral types (e.g. FELO-HEL)
    int fixStatus[NWCSFIX];
    wcsfix(7, nullptr, &this->WCS, fixStatus);
    this->Valid = (wcsset(&this->WCS) == 0) && this->WCS.spec == 0;
    }
  ~PVDiagramSpectralAxis()
    {
    if (this->Initialized)
      {
      wcsfree(&this->WCS);
      }
    }
  bool IsValid() const
    {
    return this->Valid;
    }
  bool RowToVelocity(double row, double& velocity)
    {
    double pixel[1] = {row + 1.}, imgcrd[1] = {0.}, phi[1] = {0.}, theta[1] = {0.}, world[1] = {0.};
    int stat[1] = {0};
    if (!this->Valid || wcsp2s(&this->WCS, 1, 1, pixel, imgcrd, phi, theta, world, stat))
      {
      return false;
      }
    velocity = world[0];
    return true;
    }
private:
  struct wcsprm WCS;
  bool Initialized{false};
  bool Valid{false};
};
//---------------------------------------------------------------------------
// Signed angular offset (degrees) for the labels of the position axis of PV
// slices and PV diagrams: unit from the tick step (degrees, arcmin, arcsec),
// one decimal if the step is not a whole number of the unit; 0 at the center.
std::string FormatAngularOffset(double offsetDegrees, double stepDegrees)
{
  double factor = 3600.;
  const char* unit = "\x22";
  if (stepDegrees >= 1. - 1.E-9)
    {
    factor = 1.;
    unit = "\u00B0";
    }
  else if (stepDegrees >= 1. / 60. - 1.E-9)
    {
    factor = 60.;
    unit = "\x27";
    }
  const double step = stepDegrees * factor;
  double value = offsetDegrees * factor;
  if (fabs(value) < 1.E-6 * std::max(step, 1.))
    {
    value = 0.;
    }
  std::ostringstream label;
  label.setf(std::ios::fixed, std::ios::floatfield);
  label.precision(fabs(step - std::round(step)) > 1.E-6 ? 1 : 0);
  label << value << unit;
  return label.str();
}

} // end of anonymous namespace

//---------------------------------------------------------------------------
void vtkMRMLAstroTwoDAxesDisplayableManager::vtkInternal::AddAxisLabel(const std::string& text,
                                                                       int x, int y, int fontSize,
                                                                       bool horizontalAxis)
{
  if (this->NumberOfUsedLabels == this->Labels.size())
    {
    vtkSmartPointer<vtkTextActor> newTextActor = vtkSmartPointer<vtkTextActor>::New();
    newTextActor->PickableOff();
    newTextActor->DragableOff();
    this->MarkerRenderer->AddViewProp(newTextActor);
    this->Labels.push_back(newTextActor);
    }
  vtkTextActor* textActor = this->Labels[this->NumberOfUsedLabels];
  this->NumberOfUsedLabels++;
  // (the setters do nothing if the value is unchanged: the texture of the
  // label is updated only if its text or style changed)
  vtkTextProperty* textProperty = textActor->GetTextProperty();
  // justified on the tick, whatever the length of the label
  if (horizontalAxis)
    {
    textProperty->SetJustificationToCentered();
    textProperty->SetVerticalJustificationToBottom();
    }
  else
    {
    textProperty->SetJustificationToLeft();
    textProperty->SetVerticalJustificationToCentered();
    }
  this->SetLabelText(textActor, text, fontSize);
  textActor->SetDisplayPosition(x, y);
  textActor->VisibilityOn();
}

//---------------------------------------------------------------------------
void vtkMRMLAstroTwoDAxesDisplayableManager::vtkInternal::SetLabelText(vtkTextActor* textActor,
                                                                       const std::string& text, int fontSize)
{
  vtkTextProperty* textProperty = textActor->GetTextProperty();
  textProperty->SetFontSize(fontSize);
  // (readable over bright emission)
  textProperty->ShadowOn();
  const int shadow = std::max(1, static_cast<int>(std::lround(this->PixelScale)));
  textProperty->SetShadowOffset(shadow, -shadow);
  if (!this->fontStyle.compare("Courier"))
    {
    textProperty->SetFontFamilyToCourier();
    }
  else if (!this->fontStyle.compare("Times"))
    {
    textProperty->SetFontFamilyToTimes();
    }
  else
    {
    textProperty->SetFontFamilyToArial();
    }
  textActor->GetProperty()->SetColor(this->Color->GetValue(0),
                                     this->Color->GetValue(1),
                                     this->Color->GetValue(2));
  // without the padding of the coordinate strings (e.g. "  10h      "): the
  // visible text is centred
  const std::size_t first = text.find_first_not_of(' ');
  const std::size_t last = text.find_last_not_of(' ');
  textActor->SetInput(first == std::string::npos ? "" : text.substr(first, last - first + 1).c_str());
}

//---------------------------------------------------------------------------
double vtkMRMLAstroTwoDAxesDisplayableManager::vtkInternal::GetLabelWidth(const std::string& text, int fontSize)
{
  const std::string key = this->fontStyle + "|" + std::to_string(fontSize) + "|" +
    std::to_string(std::lround(72. * this->PixelScale)) + "|" + text;
  const std::map<std::string, double>::const_iterator known = this->LabelWidths.find(key);
  if (known != this->LabelWidths.end())
    {
    return known->second;
    }
  if (this->LabelWidths.size() > 5000)
    {
    this->LabelWidths.clear();
    }
  this->SetLabelText(this->MeasuredLabel, text, fontSize);
  double size[2] = {0., 0.};
  this->MeasuredLabel->GetSize(this->MarkerRenderer, size);
  this->LabelWidths[key] = size[0];
  return size[0];
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroTwoDAxesDisplayableManager::vtkInternal::DoLabelsFit(const AxisLabels& labels, int fontSize)
{
  AxisLabels sorted = labels;
  std::sort(sorted.begin(), sorted.end());
  for (std::size_t index = 1; index < sorted.size(); index++)
    {
    const double room = (this->GetLabelWidth(sorted[index - 1].second, fontSize) +
                         this->GetLabelWidth(sorted[index].second, fontSize)) / 2. + 0.8 * fontSize * this->PixelScale;
    if (sorted[index].first - sorted[index - 1].first < room)
      {
      return false;
      }
    }
  return true;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroTwoDAxesDisplayableManager::vtkInternal::HideUnusedLabels()
{
  for (std::size_t labelIndex = this->NumberOfUsedLabels; labelIndex < this->Labels.size(); labelIndex++)
    {
    this->Labels[labelIndex]->VisibilityOff();
    }
}

//---------------------------------------------------------------------------
void vtkMRMLAstroTwoDAxesDisplayableManager::vtkInternal::AddTick(double x0, double y0, double x1, double y1)
{
  vtkIdType ids[2];
  ids[0] = this->twoDAxesPoints->InsertNextPoint(x0, y0, 0.);
  ids[1] = this->twoDAxesPoints->InsertNextPoint(x1, y1, 0.);
  this->twoDAxesCellArray->InsertNextCell(2, ids);
}

//---------------------------------------------------------------------------
void vtkMRMLAstroTwoDAxesDisplayableManager::vtkInternal::FinishAxes(int viewWidthPixel, int viewHeightPixel,
                                                                     int axisPosition, int rulerType)
{
  this->AddTick(axisPosition, axisPosition, viewWidthPixel, axisPosition);
  this->AddTick(axisPosition, axisPosition, axisPosition, viewHeightPixel);

  this->twoDAxesPoints->Modified();
  this->twoDAxesCellArray->Modified();
  this->twoDAxesPolyData->SetPoints(this->twoDAxesPoints);
  this->twoDAxesPolyData->SetLines(this->twoDAxesCellArray);
  this->twoDAxesPolyData->Modified();
  this->twoDAxesMapper->SetInputData(this->twoDAxesPolyData);
  this->twoDAxesActor->SetMapper(this->twoDAxesMapper);
  const double lineWidth =
    std::max(1., (rulerType == vtkMRMLAbstractViewNode::RulerTypeThick ? 3. : 1.) * this->PixelScale);
  this->twoDAxesActor->GetProperty()->SetLineWidth(lineWidth);
  const double* color = this->Color->GetPointer(0);
  this->twoDAxesActor->GetProperty()->SetColor(color[0], color[1], color[2]);

  // an outline, as the shadow of the labels: lines and ticks are readable over
  // bright emission too
  this->OutlineMapper->SetInputData(this->twoDAxesPolyData);
  this->OutlineActor->SetMapper(this->OutlineMapper);
  this->OutlineActor->GetProperty()->SetLineWidth(lineWidth + 2. * std::max(1., this->PixelScale));
  const double outline = 0.299 * color[0] + 0.587 * color[1] + 0.114 * color[2] > 0.4 ? 0. : 1.;
  this->OutlineActor->GetProperty()->SetColor(outline, outline, outline);
  this->OutlineActor->GetProperty()->SetOpacity(0.6);
}

//---------------------------------------------------------------------------
namespace
{
//---------------------------------------------------------------------------
/// Values of a coordinate along an axis line (near the bottom or the left side
/// of the view), sampled every few pixels: positions (pixels along the side) and
/// values (NaN where the WCS is not defined)
struct SideSamples
{
  std::vector<double> Positions;
  std::vector<double> Values;
};

const double SIDE_SAMPLING_PIXELS = 8.;

/// Distance of the labels from the bottom (labels of the horizontal axis) and
/// from the left side (vertical axis) of the view
const int HORIZONTAL_LABEL_PIXELS = 18;
const int VERTICAL_LABEL_PIXELS = 23;

//---------------------------------------------------------------------------
/// Display coordinates (the display options of the coordinates: sky frame,
/// spectral axis and frame; one call for all the samples) of the points of an
/// axis line, axisPosition pixels from the bottom (horizontal) or left side
template <class DisplayNodeType>
bool SampleSideWorld(DisplayNodeType* displayNode, vtkGeneralTransform* xyToIJK,
                     bool horizontal, int axisPosition, int lengthPixel,
                     std::vector<double>& positions, std::vector<double>& world)
{
  if (!displayNode->GetDisplayWCSStruct() || lengthPixel <= 0)
    {
    return false;
    }
  const int numberOfSamples = static_cast<int>(lengthPixel / SIDE_SAMPLING_PIXELS) + 2;
  positions.resize(numberOfSamples);
  std::vector<double> pixel(numberOfSamples * 4, 0.);
  std::vector<int> stat(numberOfSamples, 0);
  world.assign(numberOfSamples * 4, 0.);
  for (int sample = 0; sample < numberOfSamples; sample++)
    {
    const double position = std::min(sample * SIDE_SAMPLING_PIXELS, static_cast<double>(lengthPixel));
    positions[sample] = position;
    double xyz[3] = {horizontal ? position : axisPosition, horizontal ? axisPosition : position, 0.};
    double ijk[3] = {0., 0., 0.};
    xyToIJK->TransformPoint(xyz, ijk);
    // IJK (voxel centers from 0) to FITS pixel coordinates (from 1)
    for (int axis = 0; axis < 3; axis++)
      {
      pixel[sample * 4 + axis] = ijk[axis] + 1.;
      }
    pixel[sample * 4 + 3] = 1.;
    }
  // points outside the domain of the projection: NaN (not an error)
  return displayNode->GetDisplayWorld(numberOfSamples, pixel.data(), world.data(), stat.data());
}

//---------------------------------------------------------------------------
/// Angular distance (degrees) between two points of the sky (degrees)
double AngularDistance(double longitudeA, double latitudeA, double longitudeB, double latitudeB)
{
  const double latA = vtkMath::RadiansFromDegrees(latitudeA);
  const double latB = vtkMath::RadiansFromDegrees(latitudeB);
  const double sinHalfLatitude = sin((latB - latA) / 2.);
  const double sinHalfLongitude = sin(vtkMath::RadiansFromDegrees(longitudeB - longitudeA) / 2.);
  const double haversine = sinHalfLatitude * sinHalfLatitude +
                           cos(latA) * cos(latB) * sinHalfLongitude * sinHalfLongitude;
  return vtkMath::DegreesFromRadians(2. * asin(std::min(1., sqrt(haversine))));
}

//---------------------------------------------------------------------------
/// Positions along a side where the sampled values cross value (several
/// crossings are possible, e.g. near a celestial pole)
void FindCrossings(const SideSamples& side, double value, std::vector<double>& crossings)
{
  crossings.clear();
  for (std::size_t sample = 0; sample + 1 < side.Values.size(); sample++)
    {
    const double a = side.Values[sample];
    const double b = side.Values[sample + 1];
    if (!std::isfinite(a) || !std::isfinite(b) || a == b)
      {
      continue;
      }
    // half-open intervals: a value equal to a sample is found once
    if ((a <= value && value < b) || (b < value && value <= a))
      {
      const double t = (value - a) / (b - a);
      crossings.push_back(side.Positions[sample] + t * (side.Positions[sample + 1] - side.Positions[sample]));
      }
    }
}

//---------------------------------------------------------------------------
bool ValueRange(const SideSamples& side, double& minimum, double& maximum)
{
  minimum = std::numeric_limits<double>::max();
  maximum = -std::numeric_limits<double>::max();
  for (double value : side.Values)
    {
    if (std::isfinite(value))
      {
      minimum = std::min(minimum, value);
      maximum = std::max(maximum, value);
      }
    }
  return maximum > minimum;
}

} // end of anonymous namespace

//---------------------------------------------------------------------------
bool vtkMRMLAstroTwoDAxesDisplayableManager::vtkInternal::UpdatePVDiagramAxes(
  vtkMRMLSliceLayerLogic* sliceLayerLogic, vtkMRMLAstroVolumeDisplayNode* displayNode,
  vtkMRMLAstroVolumeNode* pvDiagramVolume, int viewWidthPixel, int viewHeightPixel,
  int majorTickMin, int majorTickMax, int minorTickMin, int minorTickMax,
  int rulerType, int fontSize)
{
  if (!sliceLayerLogic || !displayNode || !pvDiagramVolume)
    {
    return false;
    }

  // Horizontal: offset along the line (degrees), CDELT1 per pixel
  const char* cdelt1Attribute = pvDiagramVolume->GetAttribute("SlicerAstro.CDELT1");
  const char* crpix1Attribute = pvDiagramVolume->GetAttribute("SlicerAstro.CRPIX1");
  const double cdelt1 = cdelt1Attribute ? StringToDouble(cdelt1Attribute) : 0.;
  const double crpix1 = crpix1Attribute ? StringToDouble(crpix1Attribute) : 1.;
  if (cdelt1 <= 0.)
    {
    return false;
    }

  vtkGeneralTransform* xyToIJK = sliceLayerLogic->GetXYToIJKTransform();
  vtkAbstractTransform* ijkToXY = xyToIJK->GetInverse();

  double xyz[3] = {0., 0., 0.}, ijkA[3] = {0., 0., 0.}, ijkB[3] = {0., 0., 0.};
  xyToIJK->TransformPoint(xyz, ijkA);
  xyz[0] = viewWidthPixel;
  xyToIJK->TransformPoint(xyz, ijkB);

  // offsets at the left and right sides of the view
  const double offsetA = (ijkA[0] + 1. - crpix1) * cdelt1;
  const double offsetB = (ijkB[0] + 1. - crpix1) * cdelt1;

  // Vertical: the rows are the channels of the cube. Their values are those
  // shown for the cube, at the centre of the field, as in the other views and
  // in the channel scrubber: its spectral axis and reference frame (display
  // options of the coordinates). A PV diagram without its cube (e.g. loaded
  // from a file): the spectral axis of its header.
  vtkMRMLAstroVolumeNode* cube = pvDiagramVolume->GetPVDiagramCube();
  vtkMRMLAstroVolumeDisplayNode* cubeDisplay = cube ? cube->GetAstroVolumeDisplayNode() : nullptr;
  SideSamples spectral;
  std::vector<double> pixels;
  const int numberOfSamples = static_cast<int>(viewHeightPixel / SIDE_SAMPLING_PIXELS) + 2;
  const double centre[2] = {
    cube && cube->GetImageData() ? cube->GetImageData()->GetDimensions()[0] * 0.5 : 0.,
    cube && cube->GetImageData() ? cube->GetImageData()->GetDimensions()[1] * 0.5 : 0.};
  for (int sample = 0; sample < numberOfSamples; sample++)
    {
    const double position = std::min(sample * SIDE_SAMPLING_PIXELS, static_cast<double>(viewHeightPixel));
    double xy[3] = {0., position, 0.}, ijk[3] = {0., 0., 0.};
    xyToIJK->TransformPoint(xy, ijk);
    spectral.Positions.push_back(position);
    // FITS pixel coordinates (from 1) of the channel in the cube
    pixels.insert(pixels.end(), {centre[0] + 1., centre[1] + 1., ijk[1] + 1., 1.});
    }
  std::vector<double> world(numberOfSamples * 4, 0.);
  std::vector<int> stat(numberOfSamples, 0);
  vtkMRMLAstroVolumeDisplayNode* spectralDisplay = displayNode;
  if (cubeDisplay && !cubeDisplay->GetDisplaySpectralType().empty() &&
      cubeDisplay->GetDisplayWorld(numberOfSamples, pixels.data(), world.data(), stat.data()))
    {
    spectralDisplay = cubeDisplay;
    for (int sample = 0; sample < numberOfSamples; sample++)
      {
      spectral.Values.push_back(stat[sample] ? std::numeric_limits<double>::quiet_NaN() : world[sample * 4 + 2]);
      }
    }
  else
    {
    PVDiagramSpectralAxis spectralAxis(pvDiagramVolume);
    if (!spectralAxis.IsValid())
      {
      return false;
      }
    for (int sample = 0; sample < numberOfSamples; sample++)
      {
      double value = 0.;
      spectral.Values.push_back(spectralAxis.RowToVelocity(pixels[sample * 4 + 2] - 1., value) ?
                                value : std::numeric_limits<double>::quiet_NaN());
      }
    }
  double minimum = 0., maximum = 0.;
  if (!ValueRange(spectral, minimum, maximum))
    {
    return false;
    }

  int numberOfPointsHorizontal = std::max(5, static_cast<int>(viewWidthPixel / (150. * this->PixelScale)) + 1);
  int numberOfPointsVertical = std::max(5, static_cast<int>(viewHeightPixel / (150. * this->PixelScale)) + 1);
  // the most ticks whose labels do not touch each other
  double offsetStep = 0., firstOffset = 0.;
  AxisLabels offsetLabels;
  for (int requested = numberOfPointsHorizontal; requested > 0; requested--)
    {
    numberOfPointsHorizontal = requested;
    offsetStep = displayNode->GetWcsTickStepAxisY(fabs(offsetB - offsetA), &numberOfPointsHorizontal);
    firstOffset = displayNode->GetFirstWcsTickAxisY(offsetA, offsetB, offsetStep);
    offsetLabels.clear();
    for (int i = 0; i < numberOfPointsHorizontal && offsetStep > 0.; i++)
      {
      const double offset = firstOffset + offsetStep * i;
      double ijk[3] = {offset / cdelt1 + crpix1 - 1., ijkA[1], 0.}, xy[3] = {0., 0., 0.};
      ijkToXY->TransformPoint(ijk, xy);
      const std::string label = FormatAngularOffset(offset, offsetStep);
      const double half = std::max(30. * this->PixelScale, this->GetLabelWidth(label, fontSize) / 2. + 4. * this->PixelScale);
      if (xy[0] >= half && xy[0] <= viewWidthPixel - half)
        {
        offsetLabels.emplace_back(xy[0], label);
        }
      }
    if (this->DoLabelsFit(offsetLabels, fontSize))
      {
      break;
      }
    }
  const double spectralStep = spectralDisplay->GetWcsTickStepAxisZ(maximum - minimum, &numberOfPointsVertical);
  const double firstValue = spectralDisplay->GetFirstWcsTickAxisZ(minimum, maximum, spectralStep);
  if (!(offsetStep > 0.) || !(spectralStep > 0.) || (maximum - minimum) / spectralStep > 1000.)
    {
    return false;
    }

  const double rowA = ijkA[1];

  // major tick and three minor ticks per step
  for (int i = 0; i < numberOfPointsHorizontal; i++)
    {
    const double offset = firstOffset + offsetStep * i;
    for (int quarter = 0; quarter < 4; quarter++)
      {
      double ijk[3] = {(offset + offsetStep * quarter / 4.) / cdelt1 + crpix1 - 1., rowA, 0.};
      double xy[3] = {0., 0., 0.};
      ijkToXY->TransformPoint(ijk, xy);
      if (xy[0] < majorTickMin)
        {
        continue;
        }
      this->AddTick(xy[0], quarter == 0 ? majorTickMin : minorTickMin,
                    xy[0], quarter == 0 ? majorTickMax : minorTickMax);
      }
    }
  for (const std::pair<double, std::string>& label : offsetLabels)
    {
    this->AddAxisLabel(label.second, static_cast<int>(label.first), static_cast<int>(HORIZONTAL_LABEL_PIXELS * this->PixelScale), fontSize, true);
    }

  double fields[3] = {0., -1., 0.};
  std::vector<double> crossings;
  for (int tick = 0; firstValue + spectralStep * tick <= maximum + spectralStep; tick++)
    {
    const double value = firstValue + spectralStep * tick;
    for (int quarter = 0; quarter < 4; quarter++)
      {
      FindCrossings(spectral, value + spectralStep * quarter / 4., crossings);
      for (double position : crossings)
        {
        if (position < majorTickMin)
          {
          continue;
          }
        this->AddTick(quarter == 0 ? majorTickMin : minorTickMin, position,
                      quarter == 0 ? majorTickMax : minorTickMax, position);
        // labels away from the corners of the view
        if (quarter == 0 && position >= 50. * this->PixelScale &&
            position <= viewHeightPixel - fontSize * this->PixelScale / 2.)
          {
          this->AddAxisLabel(spectralDisplay->GetTickLabel(2, value, spectralStep, fields),
                             static_cast<int>(VERTICAL_LABEL_PIXELS * this->PixelScale), static_cast<int>(position), fontSize, false);
          }
        }
      }
    }

  this->FinishAxes(viewWidthPixel, viewHeightPixel, majorTickMin, rulerType);
  return true;
}

//---------------------------------------------------------------------------
namespace
{
/// Coordinate along a side of the view: a world axis (0: longitude, 1:
/// latitude, 2: spectral) or the angular offset from the center of the side
const int ANGULAR_OFFSET = -1;

//---------------------------------------------------------------------------
template <class DisplayNodeType>
double TickStep(DisplayNodeType* displayNode, int coordinate, double length, int* numberOfTicks)
{
  switch (coordinate)
    {
    case 0: return displayNode->GetWcsTickStepAxisX(length, numberOfTicks);
    case 2: return displayNode->GetWcsTickStepAxisZ(length, numberOfTicks);
    default: return displayNode->GetWcsTickStepAxisY(length, numberOfTicks); // latitude, offset (degrees)
    }
}

//---------------------------------------------------------------------------
template <class DisplayNodeType>
double FirstTick(DisplayNodeType* displayNode, int coordinate, double minimum, double maximum, double step)
{
  switch (coordinate)
    {
    case 0: return displayNode->GetFirstWcsTickAxisX(minimum, maximum, step);
    case 2: return displayNode->GetFirstWcsTickAxisZ(minimum, maximum, step);
    default: return displayNode->GetFirstWcsTickAxisY(minimum, maximum, step);
    }
}

//---------------------------------------------------------------------------
template <class DisplayNodeType>
std::string TickLabel(DisplayNodeType* displayNode, int coordinate, double value, double step,
                      double fields[3], bool horizontal)
{
  return coordinate == ANGULAR_OFFSET ? FormatAngularOffset(value, step) :
    displayNode->GetTickLabel(coordinate, value, step, fields, horizontal);
}
} // end of anonymous namespace

//---------------------------------------------------------------------------
template <class DisplayNodeType>
bool vtkMRMLAstroTwoDAxesDisplayableManager::vtkInternal::UpdateWCSAxes(
  vtkMRMLSliceNode* sliceNode, vtkMRMLSliceLayerLogic* sliceLayerLogic,
  DisplayNodeType* displayNode, int viewWidthPixel, int viewHeightPixel,
  int majorTickMin, int majorTickMax, int minorTickMin, int minorTickMax,
  int rulerType, int fontSize)
{
  vtkGeneralTransform* xyToIJK = sliceLayerLogic ? sliceLayerLogic->GetXYToIJKTransform() : nullptr;
  if (!sliceNode || !displayNode || !xyToIJK || viewWidthPixel <= 0 || viewHeightPixel <= 0)
    {
    return false;
    }

  // coordinates along the bottom (horizontal) and left (vertical) sides
  const std::string& orientation = sliceNode->GetOrientation();
  int horizontalCoordinate = 0, verticalCoordinate = 1;
  if (orientation == "XY")
    {
    horizontalCoordinate = 0;
    verticalCoordinate = 1;
    }
  else if (orientation == "XZ")
    {
    horizontalCoordinate = 0;
    verticalCoordinate = 2;
    }
  else if (orientation == "ZY")
    {
    horizontalCoordinate = 2;
    verticalCoordinate = 1;
    }
  else if (orientation == "PVMajor" || orientation == "PVMinor" || orientation == "Reformat")
    {
    // slices containing the spectral axis (vertical): angular offset along
    // the slice. A reformatted slice is shown only if its left side is
    // along the spectral axis.
    if (orientation == "Reformat")
      {
      double xyz[3] = {0., 0., 0.}, ijkBottom[3] = {0., 0., 0.}, ijkTop[3] = {0., 0., 0.};
      xyToIJK->TransformPoint(xyz, ijkBottom);
      xyz[1] = viewHeightPixel;
      xyToIJK->TransformPoint(xyz, ijkTop);
      if (static_cast<int>(ijkBottom[1]) != static_cast<int>(ijkTop[1]))
        {
        return false;
        }
      }
    horizontalCoordinate = ANGULAR_OFFSET;
    verticalCoordinate = 2;
    }
  else
    {
    return false;
    }

  // longitude (unwrapped across 0/360 degrees) and latitude of a celestial WCS
  struct wcsprm* wcs = displayNode->GetDisplayWCSStruct();
  const bool celestial = wcs && wcs->lng == 0 && wcs->lat == 1;

  // (a rotated cube: the coordinate that varies along each axis, as in the 3D
  // views)
  vtkMRMLVolumeNode* volumeNode = sliceLayerLogic->GetVolumeNode();
  if (celestial && volumeNode && volumeNode->GetImageData())
    {
    const int* dimensions = volumeNode->GetImageData()->GetDimensions();
    const double centerIJK[3] = {(dimensions[0] - 1) / 2., (dimensions[1] - 1) / 2., (dimensions[2] - 1) / 2.};
    if (displayNode->AreSkyAxesSwapped(centerIJK))
      {
      for (int* coordinate : {&horizontalCoordinate, &verticalCoordinate})
        {
        *coordinate = *coordinate == 0 ? 1 : (*coordinate == 1 ? 0 : *coordinate);
        }
      }
    }

  bool drawn = false;
  for (int side = 0; side < 2; side++)
    {
    const bool horizontal = (side == 0);
    const int coordinate = horizontal ? horizontalCoordinate : verticalCoordinate;
    const int lengthPixel = horizontal ? viewWidthPixel : viewHeightPixel;

    std::vector<double> world;
    SideSamples samples;
    if (!SampleSideWorld(displayNode, xyToIJK, horizontal, majorTickMin, lengthPixel, samples.Positions, world))
      {
      continue;
      }
    const std::size_t numberOfSamples = samples.Positions.size();
    samples.Values.resize(numberOfSamples);
    if (coordinate == ANGULAR_OFFSET)
      {
      if (!celestial)
        {
        continue;
        }
      // great-circle distance from the center of the side, negative on the left
      const std::size_t center = numberOfSamples / 2;
      const double centerLongitude = world[center * 4];
      const double centerLatitude = world[center * 4 + 1];
      const double centerPosition = samples.Positions[center];
      for (std::size_t sample = 0; sample < numberOfSamples; sample++)
        {
        const double distance = AngularDistance(centerLongitude, centerLatitude,
                                                world[sample * 4], world[sample * 4 + 1]);
        samples.Values[sample] = samples.Positions[sample] < centerPosition ? -distance : distance;
        }
      }
    else
      {
      double previous = std::numeric_limits<double>::quiet_NaN();
      for (std::size_t sample = 0; sample < numberOfSamples; sample++)
        {
        double value = world[sample * 4 + coordinate];
        if (coordinate == 0 && celestial && std::isfinite(value) && std::isfinite(previous))
          {
          while (value - previous > 180.)
            {
            value -= 360.;
            }
          while (value - previous < -180.)
            {
            value += 360.;
            }
          }
        if (std::isfinite(value))
          {
          previous = value;
          }
        samples.Values[sample] = value;
        }
      }

    double minimum = 0., maximum = 0.;
    if (!ValueRange(samples, minimum, maximum))
      {
      continue;
      }
    // the most ticks whose labels do not touch each other
    double step = 0., first = 0.;
    AxisLabels labels;
    std::vector<double> crossings;
    for (int requested = std::max(5, static_cast<int>(lengthPixel / (150. * this->PixelScale)) + 1); requested > 0; requested--)
      {
      int numberOfTicks = requested;
      step = TickStep(displayNode, coordinate, maximum - minimum, &numberOfTicks);
      if (!(step > 0.) || (maximum - minimum) / step > 1000.)
        {
        step = 0.;
        break;
        }
      first = FirstTick(displayNode, coordinate, minimum, maximum, step);
      // (increasing values: the repeated leading fields of the sexagesimal
      // labels are not shown)
      double fields[3] = {0., -1., 0.};
      labels.clear();
      for (int tick = 0; first + step * tick <= maximum + step; tick++)
        {
        FindCrossings(samples, first + step * tick, crossings);
        for (double position : crossings)
          {
          double labelFields[3] = {fields[0], fields[1], fields[2]};
          const std::string label =
            TickLabel(displayNode, coordinate, first + step * tick, step, labelFields, horizontal);
          // labels away from the corners of the view
          const double start = horizontal ? std::max(30. * this->PixelScale, this->GetLabelWidth(label, fontSize) / 2. + 4. * this->PixelScale) : 50. * this->PixelScale;
          const double end = horizontal ? viewWidthPixel - start : viewHeightPixel - fontSize * this->PixelScale / 2.;
          if (position < start || position > end)
            {
            continue;
            }
          std::copy(labelFields, labelFields + 3, fields);
          labels.emplace_back(position, label);
          }
        }
      if (!horizontal || this->DoLabelsFit(labels, fontSize))
        {
        break;
        }
      }
    if (!(step > 0.))
      {
      continue;
      }

    // major tick, three minor ticks per step; labels of the major ticks
    for (int tick = 0; first + step * tick <= maximum + step; tick++)
      {
      const double majorValue = first + step * tick;
      for (int quarter = 0; quarter < 4; quarter++)
        {
        FindCrossings(samples, majorValue + step * quarter / 4., crossings);
        const double tickMin = quarter == 0 ? majorTickMin : minorTickMin;
        const double tickMax = quarter == 0 ? majorTickMax : minorTickMax;
        for (double position : crossings)
          {
          if (position < majorTickMin)
            {
            continue;
            }
          if (horizontal)
            {
            this->AddTick(position, tickMin, position, tickMax);
            }
          else
            {
            this->AddTick(tickMin, position, tickMax, position);
            }
          drawn = true;
          }
        }
      }
    for (const std::pair<double, std::string>& label : labels)
      {
      const int position = static_cast<int>(label.first);
      this->AddAxisLabel(label.second, horizontal ? position : static_cast<int>(VERTICAL_LABEL_PIXELS * this->PixelScale),
                         horizontal ? static_cast<int>(HORIZONTAL_LABEL_PIXELS * this->PixelScale) : position, fontSize, horizontal);
      }
    }

  if (!drawn)
    {
    return false;
    }
  this->FinishAxes(viewWidthPixel, viewHeightPixel, majorTickMin, rulerType);
  return true;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroTwoDAxesDisplayableManager::vtkInternal::UpdatePixelScale()
{
  vtkRenderer* renderer = this->External->GetRenderer();
  vtkRenderWindow* renderWindow = renderer ? renderer->GetRenderWindow() : nullptr;
  this->PixelScale = renderWindow && renderWindow->GetDPI() > 0 ? renderWindow->GetDPI() / 72. : 1.;
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroTwoDAxesDisplayableManager::vtkInternal::InputsChanged()
{
  std::vector<vtkMTimeType> inputTimes;
  this->UpdatePixelScale();
  inputTimes.push_back(static_cast<vtkMTimeType>(std::lround(72. * this->PixelScale)));
  vtkMRMLSliceNode* sliceNode = vtkMRMLSliceNode::SafeDownCast(this->External->GetMRMLDisplayableNode());
  inputTimes.push_back(sliceNode ? sliceNode->GetMTime() : 0);
  qSlicerApplication* application = qSlicerApplication::application();
  vtkMRMLSliceLogic* sliceLogic = (sliceNode && application && application->applicationLogic()) ?
    application->applicationLogic()->GetSliceLogic(sliceNode) : nullptr;
  if (sliceLogic)
    {
    vtkMRMLSliceCompositeNode* compositeNode = sliceLogic->GetSliceCompositeNode();
    inputTimes.push_back(compositeNode ? compositeNode->GetMTime() : 0);
    vtkMRMLSliceLayerLogic* layers[3] =
      { sliceLogic->GetBackgroundLayer(), sliceLogic->GetForegroundLayer(), sliceLogic->GetLabelLayer() };
    for (vtkMRMLSliceLayerLogic* layer : layers)
      {
      vtkMRMLVolumeNode* volumeNode = layer ? layer->GetVolumeNode() : nullptr;
      vtkMRMLDisplayNode* displayNode = volumeNode ? volumeNode->GetDisplayNode() : nullptr;
      inputTimes.push_back(volumeNode ? volumeNode->GetMTime() : 0);
      inputTimes.push_back(displayNode ? displayNode->GetMTime() : 0);
      // a PV diagram shows the spectral axis of its cube
      vtkMRMLAstroVolumeNode* astroVolume = vtkMRMLAstroVolumeNode::SafeDownCast(volumeNode);
      vtkMRMLAstroVolumeNode* cube = astroVolume ? astroVolume->GetPVDiagramCube() : nullptr;
      vtkMRMLDisplayNode* cubeDisplay = cube ? cube->GetDisplayNode() : nullptr;
      inputTimes.push_back(cube ? cube->GetMTime() : 0);
      inputTimes.push_back(cubeDisplay ? cubeDisplay->GetMTime() : 0);
      }
    }
  if (inputTimes == this->InputTimes)
    {
    return false;
    }
  this->InputTimes = inputTimes;
  return true;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroTwoDAxesDisplayableManager::vtkInternal::UpdateAxes()
{
  this->HideSlicerRuler();
  this->UpdatePixelScale();

  // the layers of the slice logic are added below: the collection may still
  // hold the layers of a previous update that returned early
  this->col->RemoveAllItems();

  // the ticks and labels of this update (the labels not used are hidden when
  // the update ends, also at the early returns)
  this->twoDAxesPoints->Reset();
  this->twoDAxesCellArray->Reset();
  this->NumberOfUsedLabels = 0;
  struct HideUnusedLabelsAtExit
    {
    vtkInternal* Internal;
    ~HideUnusedLabelsAtExit() { this->Internal->HideUnusedLabels(); }
    } hideUnusedLabelsAtExit{this};

  vtkMRMLAbstractViewNode* viewNode =
      vtkMRMLAbstractViewNode::SafeDownCast
      (this->External->GetMRMLDisplayableNode());
  if (!viewNode || !viewNode->GetRulerEnabled())
    {
    vtkErrorWithObjectMacro(this->External,
                            "vtkMRMLAstroTwoDAxesDisplayableManager::UpdateAxes()"
                            " failed: view node is invalid.");
    this->ShowActors(false);
    return;
    }

  vtkMRMLSliceNode* sliceNode = vtkMRMLSliceNode::SafeDownCast(viewNode);
  if (!sliceNode)
    {
    vtkErrorWithObjectMacro(this->External,
                            "vtkMRMLAstroTwoDAxesDisplayableManager::UpdateAxes()"
                            " failed: displayable node is invalid.");
    this->ShowActors(false);
    return;
    }

  // The colour follows the ruler colour of the view (menu of the slice view
  // controller); a custom colour (SetAnnotationsColor) is used until the
  // ruler colour is changed again.
  const int rulerColor = viewNode->GetRulerColor();
  if (rulerColor != this->RulerColor)
    {
    if (this->RulerColor != -1 || !this->CustomColor)
      {
      switch (rulerColor)
        {
        case vtkMRMLAbstractViewNode::RulerColorWhite:
          this->Color->SetValue(0, 1.);
          this->Color->SetValue(1, 1.);
          this->Color->SetValue(2, 1.);
          break;
        case vtkMRMLAbstractViewNode::RulerColorBlack:
          this->Color->SetValue(0, 0.);
          this->Color->SetValue(1, 0.);
          this->Color->SetValue(2, 0.);
          break;
        default: // yellow: the SlicerAstro annotations colour
          this->Color->SetValue(0, COLOR_INVALID[0]);
          this->Color->SetValue(1, COLOR_INVALID[1]);
          this->Color->SetValue(2, COLOR_INVALID[2]);
          break;
        }
      this->CustomColor = false;
      }
    this->RulerColor = rulerColor;
    }

  if (sliceNode->GetOrientation().compare("XY") &&
      sliceNode->GetOrientation().compare("ZY") &&
      sliceNode->GetOrientation().compare("XZ") &&
      sliceNode->GetOrientation().compare("PVMajor") &&
      sliceNode->GetOrientation().compare("PVMinor") &&
      sliceNode->GetOrientation().compare("PVDiagram") &&
      sliceNode->GetOrientation().compare("Reformat"))
    {
    this->ShowActors(false);
    return;
    }

  int type = viewNode->GetRulerType();
  if (type == vtkMRMLAbstractViewNode::RulerTypeNone)
    {
    // ruler not visible, no updates are needed
    this->ShowActors(false);
    return;
    }

  int viewWidthPixel = sliceNode->GetDimensions()[0];
  int viewHeightPixel = sliceNode->GetDimensions()[1];
  // get the Logics
  this->app = qSlicerApplication::application();

  vtkMRMLSliceLogic* sliceLogic =
    this->app->applicationLogic()->GetSliceLogic(sliceNode);

  if (!sliceLogic)
    {
    vtkErrorWithObjectMacro(this->External,
                            "vtkMRMLAstroTwoDAxesDisplayableManager::UpdateAxes()"
                            " failed: sliceLogic node is invalid.");
    this->ShowActors(false);
    return;
    }

  this->col->AddItem(sliceLogic->GetBackgroundLayer());
  this->col->AddItem(sliceLogic->GetForegroundLayer());
  this->col->AddItem(sliceLogic->GetLabelLayer());

  bool hasDisplay = false;

  for (int layer = 0; layer < this->col->GetNumberOfItems(); layer++)
    {
    vtkMRMLSliceLayerLogic* sliceLayerLogic =
      vtkMRMLSliceLayerLogic::SafeDownCast
        (this->col->GetItemAsObject(layer));

    if(!sliceLayerLogic)
      {
      return;
      }

    // from the side of the view: the axis lines (at the minimum) are not under
    // the frame of the active view
    int MinorTickMin = 0, MinorTickMax = 0, MajorTickMin = 0, MajorTickMax = 0;
    int internalFontSize = this->fontSize;
    switch (type)
      {
      case vtkMRMLAbstractViewNode::RulerTypeThin:
        MinorTickMin = 5;
        MinorTickMax = 10;
        MajorTickMin = 5;
        MajorTickMax = 15;
        break;
      case vtkMRMLAbstractViewNode::RulerTypeThick:
        MinorTickMin = 6;
        MinorTickMax = 12;
        MajorTickMin = 6;
        MajorTickMax = 17;
        internalFontSize *= 1.5;
        break;
      }
    for (int* length : {&MinorTickMin, &MinorTickMax, &MajorTickMin, &MajorTickMax})
      {
      *length = static_cast<int>(std::lround(*length * this->PixelScale));
      }

    // the display node of the volume, not the copy of the layer: the copy has
    // no volume, whose attributes are needed (e.g. the spectral axis as it is
    // in the file)
    vtkMRMLVolumeNode* layerVolume = sliceLayerLogic->GetVolumeNode();
    vtkMRMLAstroVolumeDisplayNode* displayNode =
      vtkMRMLAstroVolumeDisplayNode::SafeDownCast
        (layerVolume ? layerVolume->GetDisplayNode() : nullptr);

    if (displayNode)
      {
      vtkMRMLAstroVolumeNode* astroVolume =
        vtkMRMLAstroVolumeNode::SafeDownCast
          (sliceLayerLogic->GetVolumeNode());

      // PV diagram: offset along the line and velocity (no celestial WCS)
      const char* dataModel = astroVolume ? astroVolume->GetAttribute("SlicerAstro.DATAMODEL") : nullptr;
      const bool pvDiagram = dataModel && !strcmp(dataModel, "PVDIAGRAM");

      if (!pvDiagram && strcmp(displayNode->GetSpace(), "WCS") != 0)
        {
        continue;
        }

      hasDisplay = true;

      // (the transforms of the slice layer are up to date: updating them
      // here modified the slice logic, which rendered the view again)
      if (pvDiagram || !sliceNode->GetOrientation().compare("PVDiagram"))
        {
        this->ShowActors(pvDiagram &&
          this->UpdatePVDiagramAxes(sliceLayerLogic, displayNode, astroVolume,
                                    viewWidthPixel, viewHeightPixel,
                                    MajorTickMin, MajorTickMax, MinorTickMin, MinorTickMax,
                                    type, internalFontSize));
        return;
        }

      this->ShowActors(this->UpdateWCSAxes(sliceNode, sliceLayerLogic, displayNode,
                                           viewWidthPixel, viewHeightPixel,
                                           MajorTickMin, MajorTickMax, MinorTickMin, MinorTickMax,
                                           type, internalFontSize));
      break;
      }
    }

  this->col->RemoveAllItems();

  if (!hasDisplay)
    {
    this->ShowActors(false);
    }
}

//---------------------------------------------------------------------------
// vtkMRMLRulerDisplayableManager methods

//---------------------------------------------------------------------------
vtkMRMLAstroTwoDAxesDisplayableManager::vtkMRMLAstroTwoDAxesDisplayableManager()
{
  this->Internal = new vtkInternal(this);
}

//---------------------------------------------------------------------------
vtkMRMLAstroTwoDAxesDisplayableManager::~vtkMRMLAstroTwoDAxesDisplayableManager()
{
  delete this->Internal;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroTwoDAxesDisplayableManager::PrintSelf(ostream& os, vtkIndent indent)
{
  this->Superclass::PrintSelf(os, indent);
}

//---------------------------------------------------------------------------
vtkRenderer *vtkMRMLAstroTwoDAxesDisplayableManager::vtkMarkerRenderer()
{
  return this->Internal->MarkerRenderer;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroTwoDAxesDisplayableManager::SetAnnotationsColor(double red,
                                                                 double green,
                                                                 double blue)
{
  this->Internal->CustomColor = true;
  this->Internal->Color->SetValue(0, red);
  this->Internal->Color->SetValue(1, green);
  this->Internal->Color->SetValue(2, blue);
  this->Internal->InputTimes.clear();
  this->RequestRender();
}

//---------------------------------------------------------------------------
void vtkMRMLAstroTwoDAxesDisplayableManager::SetAnnotationsFontStyle(const char *font)
{
  if (!font)
    {
    return;
    }

  this->Internal->fontStyle = font;
  this->Internal->InputTimes.clear();
  this->RequestRender();
}

//---------------------------------------------------------------------------
void vtkMRMLAstroTwoDAxesDisplayableManager::SetAnnotationsFontSize(int size)
{
  this->Internal->fontSize = size;
  this->Internal->InputTimes.clear();
  this->RequestRender();
}

//---------------------------------------------------------------------------
void vtkMRMLAstroTwoDAxesDisplayableManager::Create()
{
  this->Internal->SetupMarkerRenderer();
  this->Internal->SetupAxes();
  this->Superclass::Create();
}

//---------------------------------------------------------------------------
void vtkMRMLAstroTwoDAxesDisplayableManager::UpdateFromViewNode()
{
  // The view node is changed (e.g. the marker type, size or orientation, or
  // the slice position on every mouse move while panning): the view is
  // rendered again and the axes are updated before the render
  // (UpdateFromRenderer), once per render. Updating them here, for every
  // modification, made panning slow when the mouse moves are not compressed
  // (Qt on Wayland); requesting a render here made a second render.
}

//---------------------------------------------------------------------------
void vtkMRMLAstroTwoDAxesDisplayableManager::OnMRMLDisplayableNodeModifiedEvent(vtkObject* vtkNotUsed(caller))
{
  // view node is changed
  this->UpdateFromViewNode();
}

//---------------------------------------------------------------------------
void vtkMRMLAstroTwoDAxesDisplayableManager::UpdateFromRenderer()
{
  // Rendering is performed: update the axes if the view or the data changed
  // (not for renders of e.g. the crosshair or the data probe)
  if (this->Internal->InputsChanged())
    {
    this->Internal->UpdateAxes();
    }
}
