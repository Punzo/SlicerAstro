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

#include "vtkMRMLAstroThreeDAxesDisplayableManager.h"

// MRML includes
#include <vtkMRMLAbstractViewNode.h>
#include <vtkMRMLAstroVolumeDisplayNode.h>
#include <vtkMRMLAstroVolumeNode.h>
#include <vtkMRMLDisplayNode.h>
#include <vtkMRMLScene.h>
#include <vtkMRMLSelectionNode.h>
#include <vtkMRMLTransformNode.h>
#include <vtkMRMLUnitNode.h>
#include <vtkMRMLViewNode.h>

// VTK includes
#include <vtkActor.h>
#include <vtkActor2D.h>
#include <vtkCamera.h>
#include <vtkCellArray.h>
#include <vtkCommand.h>
#include <vtkCuller.h>
#include <vtkCoordinate.h>
#include <vtkImageData.h>
#include <vtkMath.h>
#include <vtkMatrix4x4.h>
#include <vtkNew.h>
#include <vtkObjectFactory.h>
#include <vtkOpenGLPolyDataMapper.h>
#include <vtkOpenGLRenderWindow.h>
#include <vtkOpenGLState.h>
#include <vtkPoints.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper2D.h>
#include <vtkProperty.h>
#include <vtkProperty2D.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>
#include <vtkRendererCollection.h>
#include <vtkSmartPointer.h>
#include <vtkTextActor.h>
#include <vtkTextProperty.h>
#include <vtkTexture.h>
#include <vtkUnsignedCharArray.h>
#include <vtkWeakPointer.h>

// STD includes
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <sstream>
#include <string>
#include <vector>

//---------------------------------------------------------------------------
class vtkAstroThreeDAxesRendererUpdateObserver : public vtkCommand
{
public:
  static vtkAstroThreeDAxesRendererUpdateObserver* New()
    {
    return new vtkAstroThreeDAxesRendererUpdateObserver;
    }
  void Execute(vtkObject* vtkNotUsed(caller), unsigned long vtkNotUsed(event), void* vtkNotUsed(callData)) override
    {
    if (this->DisplayableManager)
      {
      this->DisplayableManager->UpdateFromRenderer();
      }
    }
  vtkWeakPointer<vtkMRMLAstroThreeDAxesDisplayableManager> DisplayableManager;
};

//---------------------------------------------------------------------------
/// The display node of the cube is changed: the view is rendered again if it
/// is a change of the coordinates (e.g. in Inspect)
class vtkAstroThreeDAxesDisplayObserver : public vtkAstroThreeDAxesRendererUpdateObserver
{
public:
  static vtkAstroThreeDAxesDisplayObserver* New()
    {
    return new vtkAstroThreeDAxesDisplayObserver;
    }
  void Execute(vtkObject* vtkNotUsed(caller), unsigned long vtkNotUsed(event), void* vtkNotUsed(callData)) override
    {
    if (this->DisplayableManager)
      {
      this->DisplayableManager->UpdateFromDisplayNode();
      }
    }
};

//---------------------------------------------------------------------------
namespace
{
/// Values of the OpenGL standard (no OpenGL header is needed)
const unsigned int GLBlend = 0x0BE2;
const unsigned int GLOne = 1;
const unsigned int GLSourceAlpha = 0x0302;
const unsigned int GLOneMinusSourceAlpha = 0x0303;

//---------------------------------------------------------------------------
/// A text of the axes. VTK draws a text at whole pixels, and draws it again for
/// each angle: while the cube turns the texts would shake beside their ticks,
/// that move by fractions of a pixel. Here the image of the text is moved and
/// turned as it is while the cube moves; at rest it is a text of VTK (sharp).
class vtkAxisTextActor : public vtkTextActor
{
public:
  static vtkAxisTextActor* New();
  vtkTypeMacro(vtkAxisTextActor, vtkTextActor);

  /// Centre in pixels of the view, angle in degrees. 
  void PlaceAt(const double center[2], double angle, bool moving)
    {
    int pixel[2] = {0, 0};
    for (int side = 0; side < 2; side++)
      {
      pixel[side] = static_cast<int>(std::floor(center[side] + 0.5));
      this->Shift[side] = moving ? center[side] - pixel[side] : 0.;
      }
    this->Angle = moving ? vtkMath::RadiansFromDegrees(angle) : 0.;
    this->GetTextProperty()->SetOrientation(moving ? 0. : std::round(angle));
    this->GetTexture()->SetInterpolate(moving);
    this->SetDisplayPosition(pixel[0], pixel[1]);
    }

  int RenderOverlay(vtkViewport* viewport) override
    {
    bool changed = false;
    for (int corner = 0; corner < 4 && this->RectanglePoints->GetNumberOfPoints() == 4; corner++)
      {
      const std::array<double, 2>& from = this->Corners[corner];
      const double point[3] = {from[0] * cos(this->Angle) - from[1] * sin(this->Angle) + this->Shift[0],
                               from[0] * sin(this->Angle) + from[1] * cos(this->Angle) + this->Shift[1], 0.};
      double now[3] = {0., 0., 0.};
      this->RectanglePoints->GetPoint(corner, now);
      if (fabs(now[0] - point[0]) + fabs(now[1] - point[1]) > 1.E-3)
        {
        this->RectanglePoints->SetPoint(corner, point);
        changed = true;
        }
      }
    if (changed)
      {
      this->RectanglePoints->Modified();
      }
    return this->Superclass::RenderOverlay(viewport);
    }

  /// Distance from its axis in the last render
  double Distance{0.};

protected:
  vtkAxisTextActor() = default;
  ~vtkAxisTextActor() override = default;

  /// The image of the text is new: its corners, from the position of the text
  void ComputeRectangle(vtkViewport* viewport) override
    {
    this->Superclass::ComputeRectangle(viewport);
    for (int corner = 0; corner < 4 && this->RectanglePoints->GetNumberOfPoints() == 4; corner++)
      {
      double point[3] = {0., 0., 0.};
      this->RectanglePoints->GetPoint(corner, point);
      this->Corners[corner] = {{point[0], point[1]}};
      }
    }

  std::array<std::array<double, 2>, 4> Corners{};
  double Shift[2]{0., 0.};
  double Angle{0.};

private:
  vtkAxisTextActor(const vtkAxisTextActor&) = delete;
  void operator=(const vtkAxisTextActor&) = delete;
};
vtkStandardNewMacro(vtkAxisTextActor);

//---------------------------------------------------------------------------
/// The walls and the lines of the faces behind the data, drawn before the
/// volumes: blended with the background, and without a depth of their own (an
/// object behind the cube, e.g. another cube, is not hidden by the walls)
class vtkFaceMapper : public vtkOpenGLPolyDataMapper
{
public:
  static vtkFaceMapper* New();
  vtkTypeMacro(vtkFaceMapper, vtkOpenGLPolyDataMapper);
  void RenderPieceDraw(vtkRenderer* renderer, vtkActor* actor) override
    {
    vtkOpenGLRenderWindow* window = vtkOpenGLRenderWindow::SafeDownCast(renderer->GetVTKWindow());
    vtkOpenGLState* state = window ? window->GetState() : nullptr;
    if (state)
      {
      state->Push();
      state->vtkglDepthMask(0);
      state->vtkglEnable(GLBlend);
      state->vtkglBlendFuncSeparate(GLSourceAlpha, GLOneMinusSourceAlpha, GLOne, GLOneMinusSourceAlpha);
      }
    this->Superclass::RenderPieceDraw(renderer, actor);
    if (state)
      {
      state->Pop();
      }
    }

protected:
  vtkFaceMapper() = default;
  ~vtkFaceMapper() override = default;
};
vtkStandardNewMacro(vtkFaceMapper);

//---------------------------------------------------------------------------
/// VTK shares the time of a render among the props by their size on the screen:
/// the walls, as large as the cube and drawn in no time, would take half of the
/// time of the volume rendering (coarser during the interaction with the
/// adaptive quality). After the culler of the renderer, they have none.
class vtkAstroThreeDAxesCuller : public vtkCuller
{
public:
  static vtkAstroThreeDAxesCuller* New();
  vtkTypeMacro(vtkAstroThreeDAxesCuller, vtkCuller);

  double Cull(vtkRenderer* vtkNotUsed(renderer), vtkProp** props, int& numberOfProps, int& initialized) override
  {
    double total = 0.;
    for (int index = 0; index < numberOfProps; index++)
      {
      if (!initialized)
        {
        props[index]->SetRenderTimeMultiplier(1.);
        }
      if (props[index] == this->Walls)
        {
        // (not 0: it would not be drawn)
        props[index]->SetRenderTimeMultiplier(std::min(1.E-4, props[index]->GetRenderTimeMultiplier()));
        }
      total += props[index]->GetRenderTimeMultiplier();
      }
    initialized = 1;
    return total > 0. ? total : 1.;
  }

  vtkWeakPointer<vtkProp> Walls;

protected:
  vtkAstroThreeDAxesCuller() = default;
  ~vtkAstroThreeDAxesCuller() override = default;

private:
  vtkAstroThreeDAxesCuller(const vtkAstroThreeDAxesCuller&) = delete;
  void operator=(const vtkAstroThreeDAxesCuller&) = delete;
};

vtkStandardNewMacro(vtkAstroThreeDAxesCuller);

//---------------------------------------------------------------------------
/// Polygons with the colours of their points. A line is a ribbon whose sides
/// fade in one pixel: smooth with any graphics card (the views of Slicer have
/// no antialiasing by default, and the smooth lines of OpenGL depend on the
/// driver).
class ColoredMesh
{
public:
  ColoredMesh()
    {
    this->Colors->SetNumberOfComponents(4);
    this->PolyData->SetPoints(this->Points);
    this->PolyData->SetPolys(this->Polygons);
    this->PolyData->GetPointData()->SetScalars(this->Colors);
    }
  void Reset()
    {
    this->Points->Reset();
    this->Polygons->Reset();
    this->Colors->Reset();
    }
  void Modified()
    {
    this->Points->Modified();
    this->Polygons->Modified();
    this->Colors->Modified();
    this->PolyData->Modified();
    }
  vtkIdType AddPoint(const double point[3], const double color[3], double opacity)
    {
    this->Colors->InsertNextTuple4(255. * color[0], 255. * color[1], 255. * color[2], 255. * opacity);
    return this->Points->InsertNextPoint(point);
    }
  /// points: 4 corners across the start of the line, then 4 across its end
  void AddRibbon(const double points[8][3], const double color[3], double opacity)
    {
    vtkIdType ids[8];
    for (int index = 0; index < 8; index++)
      {
      ids[index] = this->AddPoint(points[index], color, index % 4 == 0 || index % 4 == 3 ? 0. : opacity);
      }
    for (int strip = 0; strip < 3; strip++)
      {
      const vtkIdType quad[4] = {ids[strip], ids[strip + 1], ids[strip + 5], ids[strip + 4]};
      this->Polygons->InsertNextCell(4, quad);
      }
    }
  /// Distances of the 4 corners from the middle of a line (pixels), and the
  /// opacity of its middle
  static void GetProfile(double width, double offsets[4], double& opacity)
    {
    opacity = std::min(1., width);
    const double shown = std::max(1., width);
    const double corners[4] = {-(shown + 1.) / 2., -(shown - 1.) / 2., (shown - 1.) / 2., (shown + 1.) / 2.};
    std::copy(corners, corners + 4, offsets);
    }

  vtkNew<vtkPoints> Points;
  vtkNew<vtkCellArray> Polygons;
  vtkNew<vtkUnsignedCharArray> Colors;
  vtkNew<vtkPolyData> PolyData;
};
} // end of anonymous namespace

//---------------------------------------------------------------------------
vtkStandardNewMacro(vtkMRMLAstroThreeDAxesDisplayableManager);

//---------------------------------------------------------------------------
namespace
{
/// Samples of the coordinates along each side of a face of the cube
const int SAMPLES = 33;

/// Labels of the ticks closer than this are not shown (points)
const double LABEL_SPACING = 6.;
/// Ticks requested for a long axis
const int MAXIMUM_NUMBER_OF_TICKS = 8;
/// Shorter axes on the screen have no ticks and no labels (pixels)
const double MINIMUM_AXIS_LENGTH = 40.;
const double TICK_LENGTH = 10.;
/// (clearly shorter, and drawn thinner)
const double MINOR_TICK_LENGTH = 5.;
/// Smallest distance between two minor ticks
const double MINOR_TICK_SPACING = 4.;
/// Between a tick and its label (pixels)
const double LABEL_GAP = 5.;
/// A layout that was shown stays while it has this part of the room (and of the
/// length of the axis) that a new one needs; a new one also needs a margin to
/// the borders of the view (points)
const double HOLD_ROOM = 0.4;
const double HOLD_LENGTH = 0.85;
const double LAYOUT_MARGIN = 5.;
/// Distance of a line of the grid from a straight one, to the size of the cube
const double STRAIGHT_TOLERANCE = 5.E-4;

//---------------------------------------------------------------------------
/// The annotations colour of SlicerAstro (axes of the slice views, beam)
const double ANNOTATIONS_COLOR[3] = {1., 0.731, 0.078};
const double WALL_TINT[3] = {0.45, 0.62, 1.};

//---------------------------------------------------------------------------
/// Set on a view while its letters (N, E, S, W) are hidden by the axes
const char* const LETTERS_HIDDEN_ATTRIBUTE = "SlicerAstro.AxisLabelsInAxes";
/// Its value after the user showed the letters while the axes were shown
const char* const LETTERS_OF_USER = "user";

//---------------------------------------------------------------------------
/// The two axes of the faces perpendicular to axis
void FaceAxes(int axis, int& u, int& v)
{
  u = axis == 0 ? 1 : 0;
  v = axis == 2 ? 1 : 2;
}

//---------------------------------------------------------------------------
std::string Trimmed(const std::string& text)
{
  const std::size_t first = text.find_first_not_of(' ');
  const std::size_t last = text.find_last_not_of(' ');
  return first == std::string::npos ? std::string() : text.substr(first, last - first + 1);
}

//---------------------------------------------------------------------------
double TickStep(vtkMRMLAstroVolumeDisplayNode* displayNode, int coordinate, double length, int numberOfTicks)
{
  switch (coordinate)
    {
    case 0: return displayNode->GetWcsTickStepAxisX(length, &numberOfTicks);
    case 1: return displayNode->GetWcsTickStepAxisY(length, &numberOfTicks);
    default: return displayNode->GetWcsTickStepAxisZ(length, &numberOfTicks);
    }
}

//---------------------------------------------------------------------------
double FirstTick(vtkMRMLAstroVolumeDisplayNode* displayNode, int coordinate, double minimum, double maximum,
                 double step)
{
  switch (coordinate)
    {
    case 0: return displayNode->GetFirstWcsTickAxisX(minimum, maximum, step);
    case 1: return displayNode->GetFirstWcsTickAxisY(minimum, maximum, step);
    default: return displayNode->GetFirstWcsTickAxisZ(minimum, maximum, step);
    }
}

//---------------------------------------------------------------------------
/// The unit at the end of all the labels (e.g. 3500.0 km/s) is removed from
/// them and returned
std::string SeparateUnit(std::vector<std::string>& labels)
{
  std::string unit;
  for (std::size_t index = 0; index < labels.size(); index++)
    {
    const std::size_t space = labels[index].rfind(' ');
    const std::string labelUnit = space == std::string::npos ? std::string() : labels[index].substr(space + 1);
    if (labelUnit.empty() || (index && labelUnit != unit))
      {
      return std::string();
      }
    unit = labelUnit;
    }
  for (std::string& label : labels)
    {
    label = Trimmed(label.substr(0, label.rfind(' ')));
    }
  return unit;
}

//---------------------------------------------------------------------------
void Mix(const double a[3], const double b[3], double weight, double result[3])
{
  for (int channel = 0; channel < 3; channel++)
    {
    result[channel] = a[channel] + weight * (b[channel] - a[channel]);
    }
}
} // end of anonymous namespace

//---------------------------------------------------------------------------
class vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal
{
public:
  vtkInternal(vtkMRMLAstroThreeDAxesDisplayableManager* external);
  ~vtkInternal();

  /// A face of the cube: perpendicular to Axis, at its first (0) or last (1)
  /// voxels
  struct Face
    {
    /// Coordinates (3 per sample) on SAMPLES x SAMPLES positions along the
    /// axes u (first) and v of the face; NaN outside the projection
    std::vector<double> World;
    /// Lines of the grid: their two ends, 0 to 1 along the axes of the cube
    std::vector<std::array<double, 6> > Lines;
    bool Visible{false};
    };

  /// Ticks of an axis, all with their label
  struct TickSet
    {
    double Step{0.};
    std::vector<double> Values;
    };

  /// An axis of the cube and its coordinate
  struct Axis
    {
    /// The coordinate shown along the axis (0: longitude, 1: latitude, 2:
    /// spectral): the one that varies along it, e.g. the latitude along the
    /// first axis of a cube rotated by 90 degrees
    int Coordinate{0};
    double Minimum{0.};
    double Maximum{0.};
    /// From many ticks to few; the ones shown (-1: none): the most whose
    /// labels do not overlap
    /// The edge with the labels when it is in the view (-1: none)
    int PreferredEdge{-1};
    std::vector<TickSet> Sets;
    int Set{-1};
    /// Set of the lines of the grid: the last one with labels (e.g. the edge
    /// with them is out of the view, but not the grid)
    int GridSet{-1};
    /// The labels are at the inner side of the edge (the last ones shown: they
    /// go back outside a little later)
    bool Inside{false};
    /// The same in this render (false without labels)
    bool LabelsInside{false};
    std::string Title;
    /// Unit of the numbers, shown alone where there is no room for the title
    std::string Unit;
    /// Labels shown in this render
    std::vector<std::string> Labels;
    /// In pixels of the view, in this render: the ends of the edge and the
    /// direction of the labels, away from the cube
    bool OnScreen{false};
    /// Whether a part of the edge is in the view, and the ends out of it
    bool InView{false};
    bool Clipped[2]{false, false};
    double Ends[2][2]{{0., 0.}, {0., 0.}};
    double Normal[2]{0., 0.};
    /// From the edge to the outer side of the labels
    double LabelsDepth{0.};
    /// The layout of the last render with labels (its edge, side, stacked
    /// labels and ticks): kept while there is room for it, another one needs a
    /// little more room than it takes. Without it the labels at the limit
    /// would come and go while the cube turns
    int LayoutEdge{-1};
    bool LayoutStacked{false};
    std::vector<double> LayoutValues;
    /// Its labels in the boxes of this render: from, to
    std::size_t PlacedLabels[2]{0, 0};
    /// The same for the name (or the unit) and the letters: the way they were
    /// placed (0: not shown)
    int TitlePlace{0};
    bool TitleVertical{false};
    int LetterPlaces[2]{0, 0};
    /// Edge with the labels: end (0, 1) along the two other axes, -1: none
    int EdgeU{-1};
    int EdgeV{-1};
    std::vector<vtkSmartPointer<vtkAxisTextActor> > LabelActors;
    vtkSmartPointer<vtkAxisTextActor> TitleActor;
    std::array<double, 2> TitleSize{{0., 0.}};
    vtkSmartPointer<vtkAxisTextActor> UnitActor;
    std::array<double, 2> UnitSize{{0., 0.}};
    /// Directions of the sky at the first and last voxels (empty: none)
    std::string Letters[2];
    vtkSmartPointer<vtkAxisTextActor> LetterActors[2];
    std::array<double, 2> LetterSizes[2];
    };

  void Update();
  void Hide(bool lettersToo = false);
  /// The letters of the view are at the ends of the axes meanwhile
  void HideLettersOfView(bool hide);
  /// The ruler of Slicer has the same setting of the view node: SlicerAstro
  /// unregisters it, but its renderer stays in the views already created
  void HideSlicerRuler(vtkRenderer* renderer);
  void ObserveDisplayNode(vtkMRMLAstroVolumeDisplayNode* displayNode);
  /// The units of the values (settings of 3D Slicer) are observed too
  void ObserveUnits(vtkMRMLSelectionNode* selectionNode);
  /// What the axes are computed from: changes only with the coordinates and
  /// the geometry of the cube
  const std::string& InputsKey(vtkMRMLAstroVolumeNode* volumeNode);
  /// Voxels to RAS, with the transform of the volume; false if it is not linear
  static bool GetIJKToWorld(vtkMRMLAstroVolumeNode* volumeNode, vtkMatrix4x4* matrix);
  /// Directions (N, E, S, W; +v, -v...) at the last voxel of each axis of the
  /// cube, from its WCS; false without one
  static bool GetLettersOfCube(vtkMRMLAstroVolumeNode* volumeNode, std::array<std::string, 3>& letters);
  /// The opposite direction
  static std::string OppositeLetter(const std::string& letter);
  /// The box and the coordinates on its faces
  bool SampleFaces(vtkMRMLAstroVolumeNode* volumeNode);
  /// The sets of ticks of an axis, with their labels
  void BuildTicks(vtkMRMLAstroVolumeDisplayNode* displayNode, int axis);
  void BuildGrids();
  /// Lines on a face where a coordinate has a value
  void AddIsoLines(Face& face, int faceAxis, int faceEnd, int coordinate, double value);
  /// Colours and size of the texts, by the background and the ruler
  void UpdateStyle(vtkRenderer* renderer, vtkMRMLAbstractViewNode* viewNode);
  void SetText(vtkRenderer* renderer, vtkTextActor* actor, const std::string& text, bool bold,
               std::array<double, 2>& size);

  /// World position of a point of the cube: 0 to 1 along each axis
  void PointToRAS(const double t[3], double ras[3]) const;
  /// Pixels of the view of a point; false behind the camera
  bool PointToDisplay(const double t[3], double display[2]) const;
  /// Choice of the edge of an axis with the labels
  void ChooseEdge(int axis, const double center[2]);
  /// Lines of the grid of an axis: at its labels, if any
  void ChooseGrid(int axis);
  /// Ticks of an axis with their labels: the most that fit
  void PlaceTicks(vtkRenderer* renderer, int axis, const double center[2]);
  /// Labels of some values of an axis: leading fields equal to the ones of
  /// the label before are left out
  std::vector<std::string> GetLabels(int axis, const std::vector<double>& values, double step);
  /// Title of an axis and the letters at its ends, around the labels
  void PlaceTitle(int axis);
  const std::array<double, 2>& GetLabelSize(vtkRenderer* renderer, const std::string& label);
  /// Whether a box is over one of the edges with labels
  bool IsOverAxis(const std::array<double, 4>& box) const;
  bool IsFree(const std::array<double, 4>& box, const std::vector<std::array<double, 4> >& placed,
              double spacingX, double spacingY) const;
  /// Places a text with its side at a distance from a point of the view along
  /// a direction, moved further (up to maximum) until it does not overlap the
  /// others; false, hidden, if there is no room. hold: it was there in the
  /// last render (it needs less room to stay than to come)
  bool PlaceText(vtkAxisTextActor* actor, const std::array<double, 2>& size, const double from[2],
                 const double direction[2], double distance, double maximum, bool keepInView, bool hold);
  /// The first distance that is free, from distance to maximum (-1: none): the
  /// exact one, for a text that follows the cube without steps
  double FirstFree(double distance, double maximum, const std::function<bool(double)>& isFree) const;
  /// Ends of the edge of an axis cut at the borders of the view
  void ClipToView(Axis& axis) const;
  /// Places a text parallel to an axis, outside of its labels; false if there
  /// is no room
  bool PlaceTextAlong(vtkAxisTextActor* actor, const std::array<double, 2>& size, const double middle[2],
                      Axis& axis, double distance, bool hold);
  /// The walls, the grid and the edges for the camera of this render
  void UpdateWalls(vtkRenderer* renderer);
  void AddOverlayLine(double x0, double y0, double x1, double y1, bool major = true);

  vtkMRMLAstroThreeDAxesDisplayableManager* External;
  vtkSmartPointer<vtkAstroThreeDAxesRendererUpdateObserver> RendererObserver;
  vtkWeakPointer<vtkRenderer> ObservedRenderer;
  unsigned long RendererObservationId{0};
  vtkSmartPointer<vtkAstroThreeDAxesDisplayObserver> DisplayObserver;
  vtkWeakPointer<vtkMRMLAstroVolumeDisplayNode> ObservedDisplayNode;
  unsigned long DisplayObservationId{0};
  vtkWeakPointer<vtkMRMLSelectionNode> ObservedSelectionNode;
  unsigned long UnitsObservationId{0};

  /// Faces of axis: Faces[axis][end]
  Face Faces[3][2];
  Axis Axes[3];
  vtkNew<vtkMatrix4x4> PointToRASMatrix;
  std::string InputsTimes;
  std::string Inputs;
  std::string BuiltKey;
  bool Built{false};
  std::string LettersKey;
  std::array<std::string, 6> Letters;
  std::string StyleKey;
  int NumberOfBuilds{0};
  /// The build whose grid is in the actors
  int GridBuild{0};
  bool Shown{false};

  /// Of the render: points of the cube (0 to 1) to clip coordinates, and the
  /// size of the view
  double Projection[16];
  double ViewSize[2]{0., 0.};
  /// Pixels per point (high-density screens)
  double PixelScale{1.};
  /// Style of the labels
  int FontSize{0};
  double TextColor[3]{1., 1., 1.};
  double TitleColor[3]{1., 1., 1.};
  /// Sizes of the labels in this style (pixels)
  std::map<std::string, std::array<double, 2> > LabelSizes;
  vtkNew<vtkTextActor> MeasureActor;
  /// The camera moves (see vtkAxisTextActor)
  bool Moving{false};
  /// Boxes of the texts placed in this render (minimum x, y, maximum x, y)
  std::vector<std::array<double, 4> > Placed;

  /// The faces behind the data, for the camera of the render: walls, grid and
  /// edges
  ColoredMesh Walls;
  vtkNew<vtkActor> WallsActor;
  vtkNew<vtkAstroThreeDAxesCuller> Culler;
  double WallColors[3][3];
  double GridColor[3]{0., 0., 0.};
  double BorderColor[3]{0., 0., 0.};
  double AxisColor[3]{0., 0., 0.};
  double LineWidth{1.};

  /// The edges with the labels and their ticks, in pixels of the view
  ColoredMesh Overlay;
  vtkNew<vtkPolyDataMapper2D> OverlayMapper;
  vtkNew<vtkActor2D> OverlayActor;
};

//---------------------------------------------------------------------------
vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::vtkInternal(vtkMRMLAstroThreeDAxesDisplayableManager* external)
  : External(external)
{
  this->RendererObserver = vtkSmartPointer<vtkAstroThreeDAxesRendererUpdateObserver>::New();
  this->RendererObserver->DisplayableManager = external;
  this->DisplayObserver = vtkSmartPointer<vtkAstroThreeDAxesDisplayObserver>::New();
  this->DisplayObserver->DisplayableManager = external;
  std::fill(this->Projection, this->Projection + 16, 0.);
  vtkNew<vtkFaceMapper> mapper;
  mapper->SetInputData(this->Walls.PolyData);
  mapper->SetScalarModeToUsePointData();
  mapper->SetColorModeToDirectScalars();
  this->WallsActor->SetMapper(mapper);
  this->WallsActor->PickableOff();
  this->WallsActor->DragableOff();
  this->WallsActor->VisibilityOff();
  // the colours as they are, drawn before the volumes (see the mapper): as
  // translucent geometry it would make Slicer render the volumes many times
  // (depth peeling)
  this->WallsActor->GetProperty()->LightingOff();
  this->WallsActor->ForceOpaqueOn();
  this->Culler->Walls = this->WallsActor;
  for (Axis& axis : this->Axes)
    {
    for (vtkSmartPointer<vtkAxisTextActor>* actor : {&axis.TitleActor, &axis.UnitActor, &axis.LetterActors[0],
                                                &axis.LetterActors[1]})
      {
      *actor = vtkSmartPointer<vtkAxisTextActor>::New();
      (*actor)->PickableOff();
      (*actor)->DragableOff();
      (*actor)->VisibilityOff();
      }
    }
  this->OverlayMapper->SetInputData(this->Overlay.PolyData);
  this->OverlayMapper->SetScalarModeToUsePointData();
  this->OverlayMapper->SetColorModeToDirectScalars();
  this->OverlayActor->SetMapper(this->OverlayMapper);
  this->OverlayActor->PickableOff();
  this->OverlayActor->DragableOff();
  this->OverlayActor->VisibilityOff();
}

//---------------------------------------------------------------------------
vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::~vtkInternal()
{
  if (this->ObservedRenderer)
    {
    this->ObservedRenderer->RemoveObserver(this->RendererObservationId);
    }
  this->ObserveDisplayNode(nullptr);
  this->ObserveUnits(nullptr);
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::ObserveUnits(vtkMRMLSelectionNode* selectionNode)
{
  if (this->ObservedSelectionNode == selectionNode)
    {
    return;
    }
  if (this->ObservedSelectionNode)
    {
    this->ObservedSelectionNode->RemoveObserver(this->UnitsObservationId);
    }
  this->ObservedSelectionNode = selectionNode;
  this->UnitsObservationId =
    selectionNode ? selectionNode->AddObserver(vtkMRMLSelectionNode::UnitModifiedEvent, this->DisplayObserver) : 0;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::ObserveDisplayNode(
  vtkMRMLAstroVolumeDisplayNode* displayNode)
{
  if (this->ObservedDisplayNode == displayNode)
    {
    return;
    }
  if (this->ObservedDisplayNode)
    {
    this->ObservedDisplayNode->RemoveObserver(this->DisplayObservationId);
    }
  this->ObservedDisplayNode = displayNode;
  this->DisplayObservationId =
    displayNode ? displayNode->AddObserver(vtkCommand::ModifiedEvent, this->DisplayObserver) : 0;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::HideLettersOfView(bool hide)
{
  vtkMRMLViewNode* viewNode = vtkMRMLViewNode::SafeDownCast(this->External->GetMRMLDisplayableNode());
  const char* attribute = viewNode ? viewNode->GetAttribute(LETTERS_HIDDEN_ATTRIBUTE) : nullptr;
  const bool hidden = attribute != nullptr;
  if (!viewNode)
    {
    return;
    }
  if (hidden && strcmp(attribute, LETTERS_OF_USER) && viewNode->GetAxisLabelsVisible())
    {
    // shown by the user meanwhile: from now on it is their choice, until the
    // axes are hidden
    viewNode->SetAttribute(LETTERS_HIDDEN_ATTRIBUTE, LETTERS_OF_USER);
    attribute = viewNode->GetAttribute(LETTERS_HIDDEN_ATTRIBUTE);
    }
  if (hidden && !strcmp(attribute, LETTERS_OF_USER))
    {
    if (!hide)
      {
      viewNode->SetAttribute(LETTERS_HIDDEN_ATTRIBUTE, nullptr);
      }
    return;
    }
  if (hidden == hide || (hide && !viewNode->GetAxisLabelsVisible()))
    {
    return;
    }
  MRMLNodeModifyBlocker blocker(viewNode);
  viewNode->SetAttribute(LETTERS_HIDDEN_ATTRIBUTE, hide ? "1" : nullptr);
  viewNode->SetAxisLabelsVisible(!hide);
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::HideSlicerRuler(vtkRenderer* renderer)
{
  vtkRendererCollection* renderers = renderer->GetRenderWindow() ? renderer->GetRenderWindow()->GetRenderers() : nullptr;
  vtkCollectionSimpleIterator rendererIt;
  if (renderers)
    {
    renderers->InitTraversal(rendererIt);
    }
  while (vtkRenderer* other = renderers ? renderers->GetNextRenderer(rendererIt) : nullptr)
    {
    // (only vtkMRMLRulerDisplayableManager has a vtkAxisActor2D)
    vtkPropCollection* props = other->GetViewProps();
    vtkCollectionSimpleIterator propIt;
    props->InitTraversal(propIt);
    while (vtkProp* prop = other != renderer ? props->GetNextProp(propIt) : nullptr)
      {
      if (prop->IsA("vtkAxisActor2D"))
        {
        other->DrawOff();
        break;
        }
      }
    }
}

//---------------------------------------------------------------------------
const std::string& vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::InputsKey(
  vtkMRMLAstroVolumeNode* volumeNode)
{
  // (the nodes change for many other reasons, e.g. the window and level of the
  // slice views: the coordinates are compared then)
  vtkMRMLAstroVolumeDisplayNode* displayNode = volumeNode->GetAstroVolumeDisplayNode();
  vtkMRMLTransformNode* transformNode = volumeNode->GetParentTransformNode();
  std::ostringstream times;
  times << volumeNode->GetID() << "|" << volumeNode->GetMTime() << "|"
        << (displayNode ? displayNode->GetMTime() : 0) << "|"
        << (transformNode ? transformNode->GetTransformToWorldMTime() : 0) << "|"
        << (volumeNode->GetImageData() ? volumeNode->GetImageData()->GetMTime() : 0);
  std::vector<vtkMRMLUnitNode*> units;
  if (this->ObservedSelectionNode)
    {
    this->ObservedSelectionNode->GetUnitNodes(units);
    }
  for (vtkMRMLUnitNode* unit : units)
    {
    times << "|" << (unit ? unit->GetMTime() : 0);
    }
  if (times.str() == this->InputsTimes)
    {
    return this->Inputs;
    }
  this->InputsTimes = times.str();
  std::ostringstream key;
  key.precision(17);
  key << volumeNode->GetID() << "|" << (displayNode ? displayNode->GetDisplayCoordinatesKey() : std::string()) << "|"
      << (transformNode ? transformNode->GetTransformToWorldMTime() : 0);
  int dimensions[3] = {0, 0, 0};
  if (volumeNode->GetImageData())
    {
    volumeNode->GetImageData()->GetDimensions(dimensions);
    }
  key << "|" << dimensions[0] << "x" << dimensions[1] << "x" << dimensions[2];
  vtkNew<vtkMatrix4x4> matrix;
  volumeNode->GetIJKToRASMatrix(matrix);
  for (int element = 0; element < 16; element++)
    {
    key << "|" << matrix->GetElement(element / 4, element % 4);
    }
  this->Inputs = key.str();
  return this->Inputs;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::PointToRAS(const double t[3], double ras[3]) const
{
  const double point[4] = {t[0], t[1], t[2], 1.};
  double result[4] = {0., 0., 0., 1.};
  this->PointToRASMatrix->MultiplyPoint(point, result);
  std::copy(result, result + 3, ras);
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::PointToDisplay(const double t[3], double display[2]) const
{
  double clip[4] = {0., 0., 0., 0.};
  for (int row = 0; row < 4; row++)
    {
    const double* element = this->Projection + 4 * row;
    clip[row] = element[0] * t[0] + element[1] * t[1] + element[2] * t[2] + element[3];
    }
  // (also NaN)
  if (!(clip[3] >= 1.E-6))
    {
    return false;
    }
  display[0] = (clip[0] / clip[3] + 1.) / 2. * this->ViewSize[0];
  display[1] = (clip[1] / clip[3] + 1.) / 2. * this->ViewSize[1];
  return true;
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::SampleFaces(vtkMRMLAstroVolumeNode* volumeNode)
{
  this->NumberOfBuilds++;
  vtkMRMLAstroVolumeDisplayNode* displayNode = volumeNode->GetAstroVolumeDisplayNode();
  int dimensions[3] = {0, 0, 0};
  volumeNode->GetImageData()->GetDimensions(dimensions);

  // 0 to 1 along each axis, from side to side of the voxels, to RAS
  vtkNew<vtkMatrix4x4> matrix;
  if (!vtkInternal::GetIJKToWorld(volumeNode, matrix))
    {
    return false;
    }
  vtkNew<vtkMatrix4x4> pointToIJK;
  for (int axis = 0; axis < 3; axis++)
    {
    pointToIJK->SetElement(axis, axis, dimensions[axis]);
    pointToIJK->SetElement(axis, 3, -0.5);
    }
  vtkMatrix4x4::Multiply4x4(matrix, pointToIJK, this->PointToRASMatrix);

  struct wcsprm* wcs = displayNode->GetDisplayWCSStruct();
  const bool celestial = wcs && wcs->lng == 0 && wcs->lat == 1;

  // the coordinates of all the samples in one call
  const int faceSize = SAMPLES * SAMPLES;
  const int numberOfPoints = 6 * faceSize + 1;
  std::vector<double> pixel(4 * numberOfPoints, 1.);
  std::vector<double> world(4 * numberOfPoints, 0.);
  std::vector<int> stat(numberOfPoints, 0);
  int point = 0;
  for (int faceAxis = 0; faceAxis < 3; faceAxis++)
    {
    int u = 0, v = 0;
    FaceAxes(faceAxis, u, v);
    for (int end = 0; end < 2; end++)
      {
      for (int sample = 0; sample < faceSize; sample++, point++)
        {
        double t[3] = {0., 0., 0.};
        t[faceAxis] = end;
        t[u] = static_cast<double>(sample % SAMPLES) / (SAMPLES - 1);
        t[v] = static_cast<double>(sample / SAMPLES) / (SAMPLES - 1);
        for (int axis = 0; axis < 3; axis++)
          {
          // FITS pixel coordinates: 1 at the centre of the first voxel
          pixel[4 * point + axis] = t[axis] * dimensions[axis] + 0.5;
          }
        }
      }
    }
  for (int axis = 0; axis < 3; axis++)
    {
    pixel[4 * point + axis] = 0.5 * dimensions[axis] + 0.5;
    }
  if (!displayNode->GetDisplayWorld(numberOfPoints, pixel.data(), world.data(), stat.data()))
    {
    return false;
    }
  const double centerLongitude = world[4 * point];

  // the coordinate along each axis of the cube
  const double centerIJK[3] = {(dimensions[0] - 1) / 2., (dimensions[1] - 1) / 2., (dimensions[2] - 1) / 2.};
  const bool swapped = celestial && displayNode->AreSkyAxesSwapped(centerIJK);
  this->Axes[0].Coordinate = swapped ? 1 : 0;
  this->Axes[1].Coordinate = swapped ? 0 : 1;
  this->Axes[2].Coordinate = 2;

  // the directions of the sky at the two ends of each axis of the cube (the
  // spectral one has values)
  std::array<std::string, 3> letters;
  const bool withLetters = vtkInternal::GetLettersOfCube(volumeNode, letters);
  for (int axis = 0; axis < 3; axis++)
    {
    const bool sky = withLetters && axis < 2;
    this->Axes[axis].Letters[0] = sky ? vtkInternal::OppositeLetter(letters[axis]) : std::string();
    this->Axes[axis].Letters[1] = sky ? letters[axis] : std::string();
    }

  Axis* axisOfCoordinate[3] = {nullptr, nullptr, nullptr};
  for (Axis& axis : this->Axes)
    {
    axis.Minimum = std::numeric_limits<double>::max();
    axis.Maximum = -std::numeric_limits<double>::max();
    axisOfCoordinate[axis.Coordinate] = &axis;
    }
  point = 0;
  for (int faceAxis = 0; faceAxis < 3; faceAxis++)
    {
    int u = 0, v = 0;
    FaceAxes(faceAxis, u, v);
    for (int end = 0; end < 2; end++)
      {
      Face& face = this->Faces[faceAxis][end];
      face.World.resize(3 * faceSize);
      for (int sample = 0; sample < faceSize; sample++, point++)
        {
        for (int coordinate = 0; coordinate < 3; coordinate++)
          {
          double value = world[4 * point + coordinate];
          if (coordinate == 0 && celestial && std::isfinite(centerLongitude))
            {
            // continuous across 0/360 degrees
            value -= 360. * std::round((value - centerLongitude) / 360.);
            }
          face.World[3 * sample + coordinate] = value;
          if (std::isfinite(value))
            {
            Axis* axis = axisOfCoordinate[coordinate];
            axis->Minimum = std::min(axis->Minimum, value);
            axis->Maximum = std::max(axis->Maximum, value);
            }
          }
        }
      }
    }
  for (int axis = 0; axis < 3; axis++)
    {
    this->BuildTicks(displayNode, axis);
    }
  return true;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::BuildTicks(vtkMRMLAstroVolumeDisplayNode* displayNode,
                                                                       int axisIndex)
{
  Axis& axis = this->Axes[axisIndex];
  const int coordinate = axis.Coordinate;
  axis.Sets.clear();
  axis.Set = axis.GridSet = axis.LayoutEdge = -1;
  axis.TitlePlace = axis.LetterPlaces[0] = axis.LetterPlaces[1] = 0;
  axis.Title.clear();
  axis.Unit.clear();
  if (coordinate < 2)
    {
    axis.Title = coordinate == 0 ? displayNode->GetLongitudeName() : displayNode->GetLatitudeName();
    }
  else
    {
    axis.Title = displayNode->GetDisplaySpectralQuantity();
    if (!axis.Title.empty())
      {
      axis.Title[0] = static_cast<char>(toupper(static_cast<unsigned char>(axis.Title[0])));
      }
    }
  const double length = axis.Maximum - axis.Minimum;
  for (int requested = length > 0. ? MAXIMUM_NUMBER_OF_TICKS : 0; requested > 0; requested--)
    {
    TickSet set;
    set.Step = TickStep(displayNode, coordinate, length, requested);
    if (!(set.Step > 0.) || length / set.Step > 100. ||
        (!axis.Sets.empty() && set.Step <= axis.Sets.back().Step * (1. + 1.E-9)))
      {
      continue;
      }
    const double first = FirstTick(displayNode, coordinate, axis.Minimum, axis.Maximum, set.Step);
    for (int tick = 0; first + set.Step * tick <= axis.Maximum; tick++)
      {
      const double value = first + set.Step * tick;
      if (value >= axis.Minimum)
        {
        set.Values.push_back(value);
        }
      }
    if (set.Values.empty())
      {
      continue;
      }
    // two steps with as many ticks (e.g. 0 and 200, 0 and 250): only the longer
    // one, with more room for the labels; the axis would change between the two
    if (!axis.Sets.empty() && set.Values.size() >= axis.Sets.back().Values.size())
      {
      axis.Sets.pop_back();
      }
    axis.Sets.push_back(set);
    }
  if (coordinate == 2 && !axis.Sets.empty())
    {
    // the unit once, in the title
    double fields[3] = {0., -1., 0.};
    std::vector<std::string> labels(
      1, Trimmed(displayNode->GetTickLabel(coordinate, axis.Sets[0].Values[0], axis.Sets[0].Step, fields)));
    const std::string unit = SeparateUnit(labels);
    axis.Title += unit.empty() ? "" : " (" + unit + ")";
    axis.Unit = unit;
    }
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::AddIsoLines(
  Face& face, int faceAxis, int faceEnd, int axisIndex, double value)
{
  const int coordinate = this->Axes[axisIndex].Coordinate;
  int u = 0, v = 0;
  FaceAxes(faceAxis, u, v);
  // two triangles for each cell of the samples: a line where the value is
  // between the ones of its corners
  const int triangles[2][3][2] = {{{0, 0}, {1, 0}, {1, 1}}, {{0, 0}, {1, 1}, {0, 1}}};
  std::vector<std::array<double, 6> > lines;
  const double limit = 0.5 * (this->Axes[axisIndex].Maximum - this->Axes[axisIndex].Minimum);
  for (int row = 0; row < SAMPLES - 1; row++)
    {
    for (int column = 0; column < SAMPLES - 1; column++)
      {
      for (const auto& triangle : triangles)
        {
        double values[3] = {0., 0., 0.};
        for (int corner = 0; corner < 3; corner++)
          {
          const int sample = (row + triangle[corner][1]) * SAMPLES + column + triangle[corner][0];
          values[corner] = face.World[3 * sample + coordinate];
          }
        // (NaN outside the projection; a jump, e.g. of the longitude at the
        // pole, is not a line)
        const double minimum = std::min({values[0], values[1], values[2]});
        const double maximum = std::max({values[0], values[1], values[2]});
        if (!std::isfinite(values[0] + values[1] + values[2]) || value < minimum || value >= maximum ||
            maximum - minimum > limit)
          {
          continue;
          }
        std::array<double, 6> line = {{0., 0., 0., 0., 0., 0.}};
        int numberOfEnds = 0;
        for (int corner = 0; corner < 3 && numberOfEnds < 2; corner++)
          {
          const int next = (corner + 1) % 3;
          const double a = values[corner], b = values[next];
          if (!((a <= value && value < b) || (b <= value && value < a)))
            {
            continue;
            }
          const double weight = (value - a) / (b - a);
          double* t = line.data() + 3 * numberOfEnds++;
          t[faceAxis] = faceEnd;
          t[u] = (column + triangle[corner][0] + weight * (triangle[next][0] - triangle[corner][0])) / (SAMPLES - 1);
          t[v] = (row + triangle[corner][1] + weight * (triangle[next][1] - triangle[corner][1])) / (SAMPLES - 1);
          }
        if (numberOfEnds == 2)
          {
          lines.push_back(line);
          }
        }
      }
    }

  // one line if they are along a straight one (usual, but for large fields)
  std::array<double, 6> all = {{0., 0., 0., 0., 0., 0.}};
  double longest = 0., extent = 0.;
  for (int side : {u, v})
    {
    double minimum = 2., maximum = -1.;
    std::array<double, 6> ends = {{0., 0., 0., 0., 0., 0.}};
    for (const std::array<double, 6>& line : lines)
      {
      for (int end = 0; end < 2; end++)
        {
        const double* t = line.data() + 3 * end;
        if (t[side] < minimum)
          {
          minimum = t[side];
          std::copy(t, t + 3, ends.begin());
          }
        if (t[side] > maximum)
          {
          maximum = t[side];
          std::copy(t, t + 3, ends.begin() + 3);
          }
        }
      }
    if (maximum - minimum > longest)
      {
      longest = maximum - minimum;
      all = ends;
      }
    }
  bool straight = longest > 0.;
  const double direction[2] = {all[3 + u] - all[u], all[3 + v] - all[v]};
  const double length = std::hypot(direction[0], direction[1]);
  for (const std::array<double, 6>& line : lines)
    {
    extent += std::hypot(line[3 + u] - line[u], line[3 + v] - line[v]);
    for (int end = 0; end < 2 && straight; end++)
      {
      const double* t = line.data() + 3 * end;
      const double distance = fabs((t[u] - all[u]) * direction[1] - (t[v] - all[v]) * direction[0]) / length;
      straight = distance < STRAIGHT_TOLERANCE;
      }
    }
  // (and without gaps, e.g. where the projection is not defined)
  if (straight && extent > 0.999 * length)
    {
    lines.assign(1, all);
    }
  face.Lines.insert(face.Lines.end(), lines.begin(), lines.end());
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::BuildGrids()
{
  for (int faceAxis = 0; faceAxis < 3; faceAxis++)
    {
    int sides[2] = {0, 0};
    FaceAxes(faceAxis, sides[0], sides[1]);
    for (int end = 0; end < 2; end++)
      {
      Face& face = this->Faces[faceAxis][end];
      face.Lines.clear();
      for (int side : sides)
        {
        // (a line of the grid for each label)
        const Axis& axis = this->Axes[side];
        if (axis.GridSet < 0)
          {
          continue;
          }
        for (double value : axis.Sets[axis.GridSet].Values)
          {
          this->AddIsoLines(face, faceAxis, end, side, value);
          }
        }
      }
    }
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::UpdateStyle(vtkRenderer* renderer,
                                                                        vtkMRMLAbstractViewNode* viewNode)
{
  const bool thick = viewNode->GetRulerType() == vtkMRMLAbstractViewNode::RulerTypeThick;
  const bool yellow = viewNode->GetRulerColor() == vtkMRMLAbstractViewNode::RulerColorYellow;
  double background[3] = {0., 0., 0.};
  renderer->GetBackground(background);
  if (renderer->GetGradientBackground())
    {
    Mix(background, renderer->GetBackground2(), 0.5, background);
    }
  std::ostringstream key;
  key << thick << yellow << "|" << background[0] << "|" << background[1] << "|" << background[2] << "|"
      << this->PixelScale << "|" << this->NumberOfBuilds;
  if (key.str() == this->StyleKey)
    {
    return;
    }
  this->StyleKey = key.str();

  // light on a dark background, dark on a light one: always readable
  const double luminance = 0.299 * background[0] + 0.587 * background[1] + 0.114 * background[2];
  const bool dark = luminance < 0.5;
  const double foreground[3] = {dark ? 1. : 0., dark ? 1. : 0., dark ? 1. : 0.};
  // walls and grid: a cool tint of the background
  double tint[3];
  Mix(foreground, WALL_TINT, 0.6, tint);
  Mix(background, tint, dark ? 0.26 : 0.22, this->GridColor);
  Mix(background, tint, 0.42, this->BorderColor);
  Mix(background, foreground, 0.88, this->TitleColor);
  std::copy(foreground, foreground + 3, this->TextColor);
  if (yellow)
    {
    // the colour of the axes of the slice views (darker on a light background)
    Mix(ANNOTATIONS_COLOR, foreground, dark ? 0. : 0.45, this->TextColor);
    }
  Mix(background, this->TextColor, 0.9, this->AxisColor);

  this->LineWidth = this->PixelScale * (thick ? 2. : 1.);
  for (int axis = 0; axis < 3; axis++)
    {
    // (each pair of faces with its own shade: the corners are seen)
    Mix(background, tint, (dark ? 0.045 : 0.05) + 0.025 * axis, this->WallColors[axis]);
    }

  // (as in the slice views)
  this->FontSize = thick ? 18 : 12;
  this->LabelSizes.clear();
  for (Axis& axis : this->Axes)
    {
    this->SetText(renderer, axis.TitleActor, axis.Title, true, axis.TitleSize);
    this->SetText(renderer, axis.UnitActor, axis.Unit, true, axis.UnitSize);
    for (int end = 0; end < 2; end++)
      {
      this->SetText(renderer, axis.LetterActors[end], axis.Letters[end], true, axis.LetterSizes[end]);
      }
    }
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::SetText(vtkRenderer* renderer, vtkTextActor* actor,
                                                                    const std::string& text, bool bold,
                                                                    std::array<double, 2>& size)
{
  vtkTextProperty* property = actor->GetTextProperty();
  property->SetFontFamilyToArial();
  property->SetFontSize(this->FontSize);
  property->SetBold(bold);
  property->SetOrientation(0.);
  // (readable over the data)
  property->ShadowOn();
  property->SetShadowOffset(1, -1);
  property->SetJustificationToCentered();
  property->SetVerticalJustificationToCentered();
  property->SetColor(bold ? this->TitleColor : this->TextColor);
  actor->SetInput(text.c_str());
  size = {{0., 0.}};
  if (renderer && !text.empty())
    {
    actor->GetSize(renderer, size.data());
    }
}

//---------------------------------------------------------------------------
const std::array<double, 2>& vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::GetLabelSize(
  vtkRenderer* renderer, const std::string& label)
{
  const auto found = this->LabelSizes.find(label);
  if (found != this->LabelSizes.end())
    {
    return found->second;
    }
  std::array<double, 2>& size = this->LabelSizes[label];
  this->SetText(renderer, this->MeasureActor, label, false, size);
  return size;
}

//---------------------------------------------------------------------------
std::vector<std::string> vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::GetLabels(
  int axisIndex, const std::vector<double>& values, double step)
{
  const int coordinate = this->Axes[axisIndex].Coordinate;
  std::vector<std::string> labels;
  double fields[3] = {0., -1., 0.};
  for (double value : values)
    {
    labels.push_back(this->ObservedDisplayNode ?
      Trimmed(this->ObservedDisplayNode->GetTickLabel(coordinate, value, step, fields)) : std::string());
    }
  if (coordinate == 2)
    {
    SeparateUnit(labels);
    }
  return labels;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::ChooseEdge(int axisIndex, const double center[2])
{
  Axis& axis = this->Axes[axisIndex];
  int u = 0, v = 0;
  FaceAxes(axisIndex, u, v);
  // the edges on the outline of the cube, between a face behind and one in
  // front; below for the horizontal edges, at the left for the vertical ones
  bool candidate[4] = {false, false, false, false};
  double scores[4] = {0., 0., 0., 0.}, outside[4] = {0., 0., 0., 0.}, size = 0.;
  for (int edge = 0; edge < 4; edge++)
    {
    const int endU = edge % 2, endV = edge / 2;
    double t0[3] = {0., 0., 0.}, t1[3] = {0., 0., 0.}, a[2] = {0., 0.}, b[2] = {0., 0.};
    t0[u] = t1[u] = endU;
    t0[v] = t1[v] = endV;
    t1[axisIndex] = 1.;
    if (this->Faces[u][endU].Visible == this->Faces[v][endV].Visible || !this->PointToDisplay(t0, a) ||
        !this->PointToDisplay(t1, b))
      {
      continue;
      }
    candidate[edge] = true;
    const double middle[2] = {(a[0] + b[0]) / 2., (a[1] + b[1]) / 2.};
    const double length = std::hypot(b[0] - a[0], b[1] - a[1]);
    const double slope = length > 0. ? fabs(b[1] - a[1]) / length : 0.;
    scores[edge] = (1. - slope) * (center[1] - middle[1]) + slope * (center[0] - middle[0]);
    outside[edge] = std::max({0., -middle[0], middle[0] - this->ViewSize[0]}) +
      std::max({0., -middle[1], middle[1] - this->ViewSize[1]});
    size = std::max(size, std::hypot(middle[0] - center[0], middle[1] - center[1]));
    }
  // no jumps for a small motion of the camera (in proportion to the cube on
  // the screen: a zoom changes nothing)
  const double hold = 0.3 * size;
  const auto best = [&](const std::function<double(int)>& score) -> int
    {
    int chosen = -1;
    for (int edge = 0; edge < 4; edge++)
      {
      if (candidate[edge] && (chosen < 0 || score(edge) > score(chosen)))
        {
        chosen = edge;
        }
      }
    return chosen;
    };
  axis.PreferredEdge = best([&](int edge) { return scores[edge] + (edge == axis.PreferredEdge ? hold : 0.); });
  // out of the view (a zoom on the data): another one, as long as it is so
  int chosen = axis.PreferredEdge;
  if (chosen >= 0 && outside[chosen] > 0.)
    {
    const int current = axis.EdgeU < 0 ? -1 : axis.EdgeU + 2 * axis.EdgeV;
    chosen = best([&](int edge) { return scores[edge] - 4. * outside[edge] + (edge == current ? hold : 0.); });
    }
  const int bestU = chosen < 0 ? -1 : chosen % 2, bestV = chosen < 0 ? -1 : chosen / 2;
  axis.EdgeU = bestU;
  axis.EdgeV = bestV;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::AddOverlayLine(
  double x0, double y0, double x1, double y1, bool major)
{
  const double length = std::hypot(x1 - x0, y1 - y0);
  if (!(length > 0.))
    {
    return;
    }
  double offsets[4], opacity = 1., points[8][3];
  ColoredMesh::GetProfile((major ? 1.4 : 1.) * this->LineWidth, offsets, opacity);
  for (int corner = 0; corner < 8; corner++)
    {
    const double offset = offsets[corner % 4];
    points[corner][0] = (corner < 4 ? x0 : x1) - offset * (y1 - y0) / length;
    points[corner][1] = (corner < 4 ? y0 : y1) + offset * (x1 - x0) / length;
    points[corner][2] = 0.;
    }
  this->Overlay.AddRibbon(points, this->AxisColor, (major ? 1. : 0.9) * opacity);
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::IsFree(
  const std::array<double, 4>& box, const std::vector<std::array<double, 4> >& placed,
  double spacingX, double spacingY) const
{
  for (const std::array<double, 4>& other : placed)
    {
    if (box[0] < other[2] + spacingX && box[2] > other[0] - spacingX &&
        box[1] < other[3] + spacingY && box[3] > other[1] - spacingY)
      {
      return false;
      }
    }
  return true;
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::IsOverAxis(const std::array<double, 4>& box) const
{
  for (const Axis& axis : this->Axes)
    {
    // the part of the edge with the labels in the box
    double start = 0., end = 1.;
    bool over = axis.OnScreen && axis.InView;
    for (int side = 0; side < 2 && over; side++)
      {
      const double from = axis.Ends[0][side], direction = axis.Ends[1][side] - from;
      if (direction == 0.)
        {
        over = from >= box[side] && from <= box[2 + side];
        continue;
        }
      const double first = (box[side] - from) / direction, second = (box[2 + side] - from) / direction;
      start = std::max(start, std::min(first, second));
      end = std::min(end, std::max(first, second));
      over = start <= end;
      }
    if (over)
      {
      return true;
      }
    }
  return false;
}

//---------------------------------------------------------------------------
double vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::FirstFree(
  double distance, double maximum, const std::function<bool(double)>& isFree) const
{
  const double step = 3. * this->PixelScale;
  for (double current = distance; current <= maximum; current += step)
    {
    if (!isFree(current))
      {
      continue;
      }
    double overlaps = current - step;
    for (int iteration = 0; iteration < 6 && current > distance; iteration++)
      {
      const double middle = (overlaps + current) / 2.;
      (isFree(middle) ? current : overlaps) = middle;
      }
    return current;
    }
  return -1.;
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::PlaceText(
  vtkAxisTextActor* actor, const std::array<double, 2>& size, const double from[2], const double direction[2],
  double distance, double maximum, bool keepInView, bool hold)
{
  const double spacing = LABEL_SPACING * this->PixelScale;
  // (where it was it needs less room than anywhere else: no jumps to and from
  // the gaps that open and close while the cube turns)
  const double last = actor->Distance;
  const auto stays = [&](double current) { return hold && fabs(current - last) <= 4. * this->PixelScale; };
  const double half = fabs(direction[0]) * size[0] / 2. + fabs(direction[1]) * size[1] / 2.;
  double center[2] = {0., 0.};
  std::array<double, 4> box = {{0., 0., 0., 0.}};
  const auto moveTo = [&](double current)
    {
    for (int side = 0; side < 2; side++)
      {
      center[side] = from[side] + direction[side] * (current + half);
      const double margin = size[side] / 2. + spacing;
      if (keepInView && this->ViewSize[side] > 2. * margin)
        {
        center[side] = std::min(std::max(center[side], margin), this->ViewSize[side] - margin);
        }
      box[side] = center[side] - size[side] / 2.;
      box[2 + side] = center[side] + size[side] / 2.;
      }
    };
  const double free = this->FirstFree(distance, maximum, [&](double current) -> bool
    {
    moveTo(current);
    const double room = stays(current) ? HOLD_ROOM : 1.;
    const double border = stays(current) || keepInView ? 0. : LAYOUT_MARGIN * this->PixelScale;
    return box[0] >= border && box[1] >= border && box[2] <= this->ViewSize[0] - border &&
      box[3] <= this->ViewSize[1] - border && this->IsFree(box, this->Placed, room * spacing, room * spacing / 2.) &&
      (!keepInView || !this->IsOverAxis(box));
    });
  if (free < 0.)
    {
    return false;
    }
  // (the last distance tried is not always the one found)
  moveTo(free);
  this->Placed.push_back(box);
  actor->Distance = free;
  actor->PlaceAt(center, 0., this->Moving);
  actor->VisibilityOn();
  return true;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::ClipToView(Axis& axis) const
{
  double start = 0., end = 1.;
  const double from[2] = {axis.Ends[0][0], axis.Ends[0][1]};
  const double direction[2] = {axis.Ends[1][0] - from[0], axis.Ends[1][1] - from[1]};
  axis.InView = true;
  for (int side = 0; side < 2; side++)
    {
    if (direction[side] == 0.)
      {
      axis.InView = axis.InView && from[side] >= 0. && from[side] <= this->ViewSize[side];
      continue;
      }
    const double atStart = -from[side] / direction[side];
    const double atEnd = (this->ViewSize[side] - from[side]) / direction[side];
    start = std::max(start, std::min(atStart, atEnd));
    end = std::min(end, std::max(atStart, atEnd));
    }
  axis.InView = axis.InView && start < end;
  axis.Clipped[0] = start > 0.;
  axis.Clipped[1] = end < 1.;
  if (axis.InView)
    {
    for (int side = 0; side < 2; side++)
      {
      axis.Ends[0][side] = from[side] + start * direction[side];
      axis.Ends[1][side] = from[side] + end * direction[side];
      }
    }
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::PlaceTicks(vtkRenderer* renderer, int axisIndex,
                                                                       const double center[2])
{
  Axis& axis = this->Axes[axisIndex];
  for (vtkTextActor* actor : axis.LabelActors)
    {
    actor->VisibilityOff();
    }
  const int previousSet = axis.Set;
  axis.Set = -1;
  axis.OnScreen = false;
  axis.LabelsInside = false;
  axis.PlacedLabels[0] = axis.PlacedLabels[1] = 0;
  axis.Labels.clear();
  if (axis.EdgeU < 0)
    {
    return;
    }
  int u = 0, v = 0;
  FaceAxes(axisIndex, u, v);
  double t[3] = {0., 0., 0.};
  double *a = axis.Ends[0], *b = axis.Ends[1], *normal = axis.Normal;
  t[u] = axis.EdgeU;
  t[v] = axis.EdgeV;
  const bool startVisible = this->PointToDisplay(t, a);
  t[axisIndex] = 1.;
  const bool endVisible = this->PointToDisplay(t, b);
  const double length = std::hypot(b[0] - a[0], b[1] - a[1]);
  // (behind the camera, or an axis almost along the line of sight)
  if (!startVisible || !endVisible ||
      length < (previousSet >= 0 ? HOLD_LENGTH : 1.) * MINIMUM_AXIS_LENGTH * this->PixelScale)
    {
    return;
    }
  axis.OnScreen = true;
  axis.LabelsDepth = TICK_LENGTH * this->PixelScale;
  // away from the cube, perpendicular to the edge
  normal[0] = (a[1] - b[1]) / length;
  normal[1] = (b[0] - a[0]) / length;
  if (normal[0] * (a[0] - center[0]) + normal[1] * (a[1] - center[1]) < 0.)
    {
    normal[0] = -normal[0];
    normal[1] = -normal[1];
    }
  this->AddOverlayLine(a[0], a[1], b[0], b[1]);
  this->ClipToView(axis);

  // the coordinate along the edge: a side of one of its two faces
  const Face& face = this->Faces[u][axis.EdgeU];
  int faceU = 0, faceV = 0;
  FaceAxes(u, faceU, faceV);
  const int stride = axisIndex == faceU ? 1 : SAMPLES;
  const int offset = axis.EdgeV * (SAMPLES - 1) * (axisIndex == faceU ? SAMPLES : 1);
  // where the tick of a value is on the screen
  const auto findTick = [&](double value, double display[2]) -> bool
    {
    for (int sample = 0; sample < SAMPLES - 1; sample++)
      {
      const double from = face.World[3 * (offset + stride * sample) + axis.Coordinate];
      const double to = face.World[3 * (offset + stride * (sample + 1)) + axis.Coordinate];
      // (a jump of the longitude, e.g. beyond the pole, has no ticks)
      if (fabs(to - from) > 0.5 * (axis.Maximum - axis.Minimum))
        {
        continue;
        }
      if ((from <= value && value < to) || (to < value && value <= from) || (sample == SAMPLES - 2 && value == to))
        {
        t[axisIndex] = (sample + (from == to ? 0. : (value - from) / (to - from))) / (SAMPLES - 1);
        return this->PointToDisplay(t, display);
        }
      }
    return false;
    };

  // The most ticks whose labels do not overlap: a tick has always its label.
  // If there is none (the labels of another axis near a corner), without the
  // ticks that overlap the other axes.
  const double tickLength = TICK_LENGTH * this->PixelScale;
  const double distance = tickLength + LABEL_GAP * this->PixelScale;
  const auto isInView = [&](const std::array<double, 4>& box, double border = 0.) -> bool
    {
    return box[0] >= border && box[1] >= border && box[2] <= this->ViewSize[0] - border &&
      box[3] <= this->ViewSize[1] - border;
    };
  const auto getBox = [&](const std::array<double, 2>& onEdge, const std::array<double, 2>& size)
    {
    const double away = distance + fabs(normal[0]) * size[0] / 2. + fabs(normal[1]) * size[1] / 2.;
    const double x = onEdge[0] + normal[0] * away, y = onEdge[1] + normal[1] * away;
    return std::array<double, 4>{{x - size[0] / 2., y - size[1] / 2., x + size[0] / 2., y + size[1] / 2.}};
    };
  // Labels of the ticks of a set at the side of the normal; none if they
  // overlap. Left out: the ticks whose label is out of the view, and the ones
  // at the ends that overlap another axis (all of them with dropOverlapping).
  // Stacked: the first field of a label with more fields above the others
  struct Placement
    {
    /// Ticks of the set in the view, with a label or not
    std::size_t NumberOfTicks{0};
    std::vector<double> Values;
    std::vector<std::array<double, 2> > Positions;
    std::vector<std::string> Labels;
    std::vector<std::array<double, 4> > Boxes;
    };
  // The labels of the last render need less room to stay than the others to
  // come (no labels that come and go while the cube turns)
  const int edge = axis.EdgeU + 2 * axis.EdgeV;
  const bool wasInside = axis.Inside;
  const bool wasStacked = axis.LayoutStacked;
  const std::vector<double> shownValues = axis.LayoutEdge == edge && previousSet >= 0 ? axis.LayoutValues :
    std::vector<double>();
  const auto stack = [](std::string label)
    {
    const std::size_t space = label.find(' ', label.find_first_not_of(' '));
    const std::size_t next = space != std::string::npos ? label.find_first_not_of(' ', space) : std::string::npos;
    if (next != std::string::npos)
      {
      label.replace(space, next - space, "\n");
      }
    return label;
    };
  const auto placeLabels = [&](std::size_t setIndex, double spacing, bool dropOverlapping, bool stacked, bool inner)
    {
    const TickSet& set = axis.Sets[setIndex];
    const bool sameLayout = !shownValues.empty() && static_cast<int>(setIndex) == previousSet &&
      stacked == wasStacked && inner == wasInside;
    const auto wasShown = [&](double value) -> bool
      {
      return sameLayout && std::any_of(shownValues.begin(), shownValues.end(), [&](double shown)
        { return fabs(shown - value) < 0.25 * set.Step; });
      };
    Placement placement;
    for (double value : set.Values)
      {
      std::array<double, 2> onEdge = {{0., 0.}};
      if (findTick(value, onEdge.data()) && isInView({{onEdge[0], onEdge[1], onEdge[0], onEdge[1]}}))
        {
        placement.Values.push_back(value);
        placement.Positions.push_back(onEdge);
        }
      }
    placement.NumberOfTicks = placement.Values.size();
    // (again after a tick is left out: the label of the next one may be longer)
    while (!placement.Values.empty())
      {
      placement.Labels = this->GetLabels(axisIndex, placement.Values, set.Step);
      for (std::string& label : placement.Labels)
        {
        label = stacked ? stack(label) : label;
        }
      placement.Boxes.clear();
      std::size_t leftOut = placement.Values.size();
      for (std::size_t tick = 0; tick < placement.Values.size(); tick++)
        {
        const std::array<double, 4> box =
          getBox(placement.Positions[tick], this->GetLabelSize(renderer, placement.Labels[tick]));
        // (without labels before: the room they need)
        const bool stays = wasShown(placement.Values[tick]);
        if (!isInView(box, stays || shownValues.empty() ? 0. : LAYOUT_MARGIN * this->PixelScale))
          {
          leftOut = tick;
          break;
          }
        const double room = (stays ? HOLD_ROOM : 1.) * LABEL_SPACING * this->PixelScale;
        const bool freeOfOthers = this->IsFree(box, this->Placed, room, room / 3.);
        if (!freeOfOthers && (dropOverlapping || tick == 0 || tick + 1 == placement.Values.size()))
          {
          leftOut = tick;
          break;
          }
        if (!freeOfOthers || !this->IsFree(box, placement.Boxes, spacing, 0.8 * spacing))
          {
          return Placement();
          }
        placement.Boxes.push_back(box);
        }
      if (leftOut == placement.Values.size())
        {
        return placement;
        }
      // (the first label has all the fields: the next one gets them, and may
      // be out of the view too)
      placement.Values.erase(placement.Values.begin() + leftOut);
      placement.Positions.erase(placement.Positions.begin() + leftOut);
      }
    return Placement();
    };
  // First at the outer side only, with fewer ticks if needed (passes 0 and 1):
  // at the inner one the labels are over the data
  for (int pass = 0; pass < 4 && axis.Set < 0; pass++)
    {
    const bool outerOnly = pass < 2;
    const bool dropOverlapping = pass % 2 > 0;
    for (std::size_t setIndex = 0; setIndex < axis.Sets.size() && axis.Set < 0; setIndex++)
      {
      const TickSet& set = axis.Sets[setIndex];
      // more ticks than now need more room: no changes back and forth for a
      // small motion of the camera
      const bool more = previousSet >= 0 && static_cast<int>(setIndex) < previousSet;
      const double spacing = (more ? 3. : 1.8) * LABEL_SPACING * this->PixelScale;

      // At the outer side of the edge, stacked if they are too wide for it; at
      // the inner one, over the data, only if most of the labels would be out
      // of the view (a zoom on the data)
      Placement placement = placeLabels(setIndex, spacing, dropOverlapping, false, false);
      bool stacked = false;
      if (placement.Values.size() < set.Values.size())
        {
        Placement inTwoLines = placeLabels(setIndex, spacing, dropOverlapping, true, false);
        if (inTwoLines.Values.size() > placement.Values.size())
          {
          placement = inTwoLines;
          stacked = true;
          }
        }
      // (back outside a little later than inside: no changes back and forth)
      bool inside = false;
      if (outerOnly)
        {
        if ((axis.Inside ? 3 : 4) * placement.Values.size() < 2 * placement.NumberOfTicks)
          {
          continue;
          }
        }
      else
        {
        normal[0] = -normal[0];
        normal[1] = -normal[1];
        Placement inner = placeLabels(setIndex, spacing, dropOverlapping, false, true);
        inside = 2 * inner.Values.size() > (axis.Inside ? 3 : 4) * placement.Values.size();
        if (inside)
          {
          placement = inner;
          stacked = false;
          }
        else
          {
          normal[0] = -normal[0];
          normal[1] = -normal[1];
          }
        }
      if (placement.Values.empty())
        {
        continue;
        }
      axis.Inside = axis.LabelsInside = inside;
      axis.LayoutEdge = edge;
      axis.LayoutStacked = stacked;
      axis.LayoutValues = placement.Values;
      const std::vector<double>& values = placement.Values;
      const std::vector<std::array<double, 2> >& positions = placement.Positions;
      const std::vector<std::string>& labels = placement.Labels;
      const std::vector<std::array<double, 4> >& boxes = placement.Boxes;

      axis.Set = static_cast<int>(setIndex);
      axis.Labels = labels;
      for (std::string& label : axis.Labels)
        {
        std::replace(label.begin(), label.end(), '\n', ' ');
        }
      while (axis.LabelActors.size() < labels.size())
        {
        vtkNew<vtkAxisTextActor> actor;
        actor->PickableOff();
        actor->DragableOff();
        renderer->AddViewProp(actor);
        axis.LabelActors.push_back(actor);
        }
      // minor ticks, as in the slice views: three between two labels (one or
      // none if there is no room)
      const double pixelsPerStep = set.Step / (axis.Maximum - axis.Minimum) * length;
      int divisions = 4;
      while (divisions > 1 && pixelsPerStep / divisions < MINOR_TICK_SPACING * this->PixelScale)
        {
        divisions /= 2;
        }
      const double minorStep = set.Step / divisions;
      const int before = static_cast<int>(std::ceil((set.Values.front() - axis.Minimum) / minorStep));
      const int after = static_cast<int>(std::ceil((axis.Maximum - set.Values.front()) / minorStep));
      for (int minor = -before; divisions > 1 && minor <= after; minor++)
        {
        const double value = set.Values.front() + minor * minorStep;
        std::array<double, 2> onEdge = {{0., 0.}};
        const bool major = std::any_of(values.begin(), values.end(), [&](double labelled)
          { return fabs(labelled - value) < 0.25 * minorStep; });
        if (!major && findTick(value, onEdge.data()) && isInView({{onEdge[0], onEdge[1], onEdge[0], onEdge[1]}}))
          {
          const double minorLength = MINOR_TICK_LENGTH * this->PixelScale;
          this->AddOverlayLine(onEdge[0], onEdge[1], onEdge[0] + normal[0] * minorLength,
                               onEdge[1] + normal[1] * minorLength, false);
          }
        }
      axis.PlacedLabels[0] = this->Placed.size();
      axis.PlacedLabels[1] = this->Placed.size() + labels.size();
      for (std::size_t tick = 0; tick < labels.size(); tick++)
        {
        const std::array<double, 4>& box = boxes[tick];
        const std::array<double, 2>& onEdge = positions[tick];
        this->AddOverlayLine(onEdge[0], onEdge[1], onEdge[0] + normal[0] * tickLength,
                             onEdge[1] + normal[1] * tickLength);
        vtkAxisTextActor* actor = axis.LabelActors[tick];
        std::array<double, 2> size;
        this->SetText(nullptr, actor, labels[tick], false, size);
        const double middle[2] = {(box[0] + box[2]) / 2., (box[1] + box[3]) / 2.};
        actor->PlaceAt(middle, 0., this->Moving);
        actor->VisibilityOn();
        this->Placed.push_back(box);
        }
      // the room for all the labels of the set, not only for the ones shown now:
      // the name beside them does not move when one of them comes or goes
      for (const std::string& label : this->GetLabels(axisIndex, set.Values, set.Step))
        {
        const std::array<double, 2>& size = this->GetLabelSize(renderer, stacked ? stack(label) : label);
        axis.LabelsDepth = std::max(axis.LabelsDepth,
                                    distance + fabs(normal[0]) * size[0] + fabs(normal[1]) * size[1]);
        }
      }
    }
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::PlaceTextAlong(
  vtkAxisTextActor* actor, const std::array<double, 2>& size, const double middle[2], Axis& axis, double distance,
  bool hold)
{
  double direction[2] = {axis.Ends[1][0] - axis.Ends[0][0], axis.Ends[1][1] - axis.Ends[0][1]};
  const double length = std::hypot(direction[0], direction[1]);
  if (size[0] > (hold ? 1.3 : 1.15) * length)
    {
    return false;
    }
  // read from left to right; almost vertical: from the bottom to the top
  const bool vertical = fabs(direction[0]) < (axis.TitleVertical ? 0.35 : 0.25) * length;
  const double sign = (vertical ? direction[1] : direction[0]) < 0. ? -1. : 1.;
  direction[0] *= sign / length;
  direction[1] *= sign / length;
  const double half = size[1] / 2.;
  // the text as a row of squares, for the overlaps
  const int numberOfSquares = std::max(1, static_cast<int>(std::ceil(size[0] / size[1])));
  // (the text begins beyond the labels of its own axis)
  std::vector<std::array<double, 4> > others(this->Placed.begin(), this->Placed.begin() + axis.PlacedLabels[0]);
  others.insert(others.end(), this->Placed.begin() + axis.PlacedLabels[1], this->Placed.end());
  const double last = actor->Distance;
  distance += LABEL_GAP * this->PixelScale + half;
  double center[2] = {0., 0.};
  std::vector<std::array<double, 4> > boxes(numberOfSquares);
  const auto moveTo = [&](double current)
    {
    center[0] = middle[0] + axis.Normal[0] * current;
    center[1] = middle[1] + axis.Normal[1] * current;
    for (int square = 0; square < numberOfSquares; square++)
      {
      const double along = numberOfSquares > 1 ?
        (static_cast<double>(square) / (numberOfSquares - 1) - 0.5) * (size[0] - size[1]) : 0.;
      const double x = center[0] + along * direction[0], y = center[1] + along * direction[1];
      boxes[square] = {{x - half, y - half, x + half, y + half}};
      }
    };
  const double free = this->FirstFree(distance, distance + 21. * this->PixelScale, [&](double current) -> bool
    {
    moveTo(current);
    const bool stays = hold && fabs(current - last) <= 4. * this->PixelScale;
    const double room = (stays ? HOLD_ROOM : 1.) * this->PixelScale;
    const double border = stays ? 0. : LAYOUT_MARGIN * this->PixelScale;
    return std::all_of(boxes.begin(), boxes.end(), [&](const std::array<double, 4>& box)
      {
      return box[0] >= border && box[1] >= border && box[2] <= this->ViewSize[0] - border &&
        box[3] <= this->ViewSize[1] - border && this->IsFree(box, others, LABEL_SPACING * room, 2. * room) &&
        !this->IsOverAxis(box);
      });
    });
  if (free < 0.)
    {
    return false;
    }
  // (the last distance tried is not always the one found)
  moveTo(free);
  this->Placed.insert(this->Placed.end(), boxes.begin(), boxes.end());
  axis.TitleVertical = vertical;
  actor->Distance = free;
  actor->PlaceAt(center, vtkMath::DegreesFromRadians(atan2(direction[1], direction[0])), this->Moving);
  actor->VisibilityOn();
  return true;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::ChooseGrid(int axisIndex)
{
  Axis& axis = this->Axes[axisIndex];
  if (axis.Set >= 0)
    {
    axis.GridSet = axis.Set;
    return;
    }
  // no labels in this render: the lines stay; the first time a few of them
  const std::size_t few = 5;
  for (std::size_t set = 0; set < axis.Sets.size() && axis.GridSet < 0; set++)
    {
    if (axis.Sets[set].Values.size() <= few || set + 1 == axis.Sets.size())
      {
      axis.GridSet = static_cast<int>(set);
      }
    }
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::PlaceTitle(int axisIndex)
{
  Axis& axis = this->Axes[axisIndex];
  axis.TitleActor->VisibilityOff();
  axis.UnitActor->VisibilityOff();
  axis.LetterActors[0]->VisibilityOff();
  axis.LetterActors[1]->VisibilityOff();
  if (!axis.OnScreen)
    {
    return;
    }
  // (the part of the edge in the view)
  const double *a = axis.Ends[0], *b = axis.Ends[1];
  const double length = std::hypot(b[0] - a[0], b[1] - a[1]);
  if (!axis.InView || !(length > 0.))
    {
    return;
    }
  // (labels at the inner side: the letters and the name rather at the outer
  // one, not over the data)
  const double inner[2] = {axis.Normal[0], axis.Normal[1]};
  const auto setSide = [&axis, &inner](bool outer)
    {
    axis.Normal[0] = outer ? -inner[0] : inner[0];
    axis.Normal[1] = outer ? -inner[1] : inner[1];
    };
  for (int end = 0; end < 2; end++)
    {
    const int before = axis.LetterPlaces[end];
    axis.LetterPlaces[end] = 0;
    // (north and east, as the compass of the slice views)
    if (axis.Clipped[end] || (axis.Letters[end] != "N" && axis.Letters[end] != "E"))
      {
      continue;
      }
    // beside the end, in line with the labels (1: at the other side of them, 2:
    // at their side), or beyond it (3)
    const double *from = end ? b : a, *other = end ? a : b;
    const double along[2] = {(from[0] - other[0]) / length, (from[1] - other[1]) / length};
    const double distance = (TICK_LENGTH + LABEL_GAP) * this->PixelScale;
    for (int place = axis.LabelsInside ? 1 : 2; place < 4 && !axis.LetterPlaces[end]; place++)
      {
      setSide(place == 1);
      if (this->PlaceText(axis.LetterActors[end], axis.LetterSizes[end], from, place == 3 ? along : axis.Normal,
                          distance, place == 3 ? 40. * this->PixelScale : distance, false, place == before))
        {
        axis.LetterPlaces[end] = place;
        }
      }
    setSide(false);
    }
  const double middle[2] = {(a[0] + b[0]) / 2., (a[1] + b[1]) / 2.};
  // along the axis (1: at the side without labels, 2: beyond them); no room
  // (e.g. a narrow view, a short axis): horizontal, beyond them too, not in a
  // gap between two labels that closes when the cube turns (3). The unit alone
  // (4 to 6) if there is no room for the name either
  const int before = axis.TitlePlace;
  axis.TitlePlace = 0;
  // (a name without values means nothing)
  for (int place = 1; place < (axis.Unit.empty() ? 4 : 7) && !axis.Labels.empty() && !axis.TitlePlace; place++)
    {
    const bool unit = place > 3;
    const int way = unit ? place - 3 : place;
    if (way == 1 && !axis.LabelsInside)
      {
      continue;
      }
    vtkAxisTextActor* actor = unit ? axis.UnitActor : axis.TitleActor;
    const std::array<double, 2>& size = unit ? axis.UnitSize : axis.TitleSize;
    setSide(way == 1);
    const bool placed = way < 3 ?
      this->PlaceTextAlong(actor, size, middle, axis, way == 1 ? 0. : axis.LabelsDepth, place == before) :
      this->PlaceText(actor, size, middle, axis.Normal, axis.LabelsDepth + 1.2 * LABEL_SPACING * this->PixelScale,
                      200. * this->PixelScale, true, place == before);
    axis.TitlePlace = placed ? place : 0;
    }
  // the unit after a number, on its line, as in the slice views (7 and more:
  // the same number as before if possible)
  const int numberOfLabels = static_cast<int>(axis.Labels.size());
  for (int turn = 0; turn <= numberOfLabels && !axis.Unit.empty() && !axis.TitlePlace; turn++)
    {
    const int label = turn == 0 ? before - 7 : turn - 1;
    if (label < 0 || label >= numberOfLabels)
      {
      continue;
      }
    const std::array<double, 4> box = this->Placed[axis.PlacedLabels[0] + label];
    const double from[2] = {box[2], (box[1] + box[3]) / 2.}, right[2] = {1., 0.};
    const double distance = LABEL_SPACING * this->PixelScale;
    if (this->PlaceText(axis.UnitActor, axis.UnitSize, from, right, distance, distance + 2. * this->PixelScale, true,
                        turn == 0))
      {
      axis.TitlePlace = 7 + label;
      }
    }
  setSide(false);
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::UpdateWalls(vtkRenderer* renderer)
{
  this->Walls.Reset();
  // a pixel to the right and upwards at a point, in RAS
  vtkCamera* camera = renderer->GetActiveCamera();
  vtkMatrix4x4* view = camera->GetViewTransformMatrix();
  vtkMatrix4x4* projection = camera->GetProjectionTransformMatrix(renderer->GetTiledAspectRatio(), 0., 1.);
  double offsets[4], opacity = 1.;
  ColoredMesh::GetProfile(this->LineWidth, offsets, opacity);
  const auto addLine = [&](const double t0[3], const double t1[3], const double color[3])
    {
    double display[2][2], ras[2][3], pixel[2];
    double ends[2][3] = {{t0[0], t0[1], t0[2]}, {t1[0], t1[1], t1[2]}};
    // (the camera in the cube: only the part of the line before it)
    double depths[2] = {0., 0.};
    const double* row = this->Projection + 12;
    for (int end = 0; end < 2; end++)
      {
      depths[end] = row[0] * ends[end][0] + row[1] * ends[end][1] + row[2] * ends[end][2] + row[3];
      }
    const double nearest = 0.01 * std::max(depths[0], depths[1]);
    if (!(nearest > 0.))
      {
      // all of it behind the camera
      return;
      }
    for (int end = 0; end < 2; end++)
      {
      if (depths[end] < nearest)
        {
        const double weight = (nearest - depths[end]) / (depths[1 - end] - depths[end]);
        for (int axis = 0; axis < 3; axis++)
          {
          ends[end][axis] += weight * (ends[1 - end][axis] - ends[end][axis]);
          }
        }
      }
    if (!this->PointToDisplay(ends[0], display[0]) || !this->PointToDisplay(ends[1], display[1]))
      {
      return;
      }
    this->PointToRAS(ends[0], ras[0]);
    this->PointToRAS(ends[1], ras[1]);
    const double across[2] = {display[0][1] - display[1][1], display[1][0] - display[0][0]};
    const double length = std::hypot(across[0], across[1]);
    if (length < 0.5)
      {
      return;
      }
    double points[8][3];
    for (int corner = 0; corner < 8; corner++)
      {
      const double* point = ras[corner / 4];
      // (homogeneous coordinate of the projection: the depth, or 1)
      double depth = 0.;
      for (int column = 0; column < 4; column++)
        {
        double inView = 0.;
        for (int axis = 0; axis < 4; axis++)
          {
          inView += view->GetElement(column, axis) * (axis < 3 ? point[axis] : 1.);
          }
        depth += projection->GetElement(3, column) * inView;
        }
      for (int side = 0; side < 2; side++)
        {
        pixel[side] = offsets[corner % 4] * across[side] / length * 2. * depth /
          (this->ViewSize[side] * projection->GetElement(side, side));
        }
      for (int axis = 0; axis < 3; axis++)
        {
        points[corner][axis] = point[axis] + pixel[0] * view->GetElement(0, axis) + pixel[1] * view->GetElement(1, axis);
        }
      }
    this->Walls.AddRibbon(points, color, opacity);
    };

  for (int axis = 0; axis < 3; axis++)
    {
    int u = 0, v = 0;
    FaceAxes(axis, u, v);
    for (int end = 0; end < 2; end++)
      {
      if (!this->Faces[axis][end].Visible)
        {
        continue;
        }
      vtkIdType ids[4];
      for (int corner = 0; corner < 4; corner++)
        {
        double t[3] = {0., 0., 0.}, ras[3] = {0., 0., 0.};
        t[axis] = end;
        t[u] = corner == 1 || corner == 2;
        t[v] = corner / 2;
        this->PointToRAS(t, ras);
        ids[corner] = this->Walls.AddPoint(ras, this->WallColors[axis], 1.);
        }
      this->Walls.Polygons->InsertNextCell(4, ids);
      }
    }
  for (const auto& faces : this->Faces)
    {
    for (const Face& face : faces)
      {
      for (std::size_t line = 0; face.Visible && line < face.Lines.size(); line++)
        {
        addLine(face.Lines[line].data(), face.Lines[line].data() + 3, this->GridColor);
        }
      }
    }
  // the edges of these faces, each once; the ones with labels are drawn over
  for (int axis = 0; axis < 3; axis++)
    {
    int u = 0, v = 0;
    FaceAxes(axis, u, v);
    for (int edge = 0; edge < 4; edge++)
      {
      const int endU = edge % 2, endV = edge / 2;
      if ((!this->Faces[u][endU].Visible && !this->Faces[v][endV].Visible) ||
          (this->Axes[axis].OnScreen && this->Axes[axis].EdgeU == endU && this->Axes[axis].EdgeV == endV))
        {
        continue;
        }
      double t0[3] = {0., 0., 0.}, t1[3] = {0., 0., 0.};
      t0[u] = t1[u] = endU;
      t0[v] = t1[v] = endV;
      t1[axis] = 1.;
      addLine(t0, t1, this->BorderColor);
      }
    }
  this->Walls.Modified();
  this->WallsActor->SetVisibility(this->Walls.Points->GetNumberOfPoints() > 0);
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::Hide(bool lettersToo)
{
  // (also at the first render of a scene saved with the axes)
  this->HideLettersOfView(lettersToo);
  if (!this->Shown)
    {
    return;
    }
  this->Shown = false;
  for (auto& faces : this->Faces)
    {
    faces[0].Visible = faces[1].Visible = false;
    }
  this->WallsActor->VisibilityOff();
  for (Axis& axis : this->Axes)
    {
    axis.Labels.clear();
    axis.EdgeU = axis.EdgeV = -1;
    axis.TitleActor->VisibilityOff();
    axis.UnitActor->VisibilityOff();
    axis.LetterActors[0]->VisibilityOff();
    axis.LetterActors[1]->VisibilityOff();
    for (vtkTextActor* actor : axis.LabelActors)
      {
      actor->VisibilityOff();
      }
    }
  this->OverlayActor->VisibilityOff();
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::Update()
{
  vtkRenderer* renderer = this->External->GetRenderer();
  vtkMRMLAbstractViewNode* viewNode = vtkMRMLAbstractViewNode::SafeDownCast(this->External->GetMRMLDisplayableNode());
  if (!renderer || !viewNode)
    {
    return;
    }
  vtkMRMLAstroVolumeNode* volumeNode = vtkMRMLAstroVolumeNode::GetAxes3DVolume(viewNode);
  // the letters of the view, also without the axes
  this->ObserveDisplayNode(volumeNode ? volumeNode->GetAstroVolumeDisplayNode() : nullptr);
  this->ObserveUnits(volumeNode ? vtkMRMLSelectionNode::SafeDownCast(
    volumeNode->GetScene()->GetNodeByID("vtkMRMLSelectionNodeSingleton")) : nullptr);
  if (volumeNode && this->InputsKey(volumeNode) != this->LettersKey)
    {
    this->LettersKey = this->InputsKey(volumeNode);
    this->Letters = vtkMRMLAstroThreeDAxesDisplayableManager::GetSkyLabels(volumeNode);
    }
  if (volumeNode)
    {
    // (the labels of the view may have been reset, e.g. a scene closed)
    vtkMRMLAstroThreeDAxesDisplayableManager::SetSkyLabels(viewNode, this->Letters);
    }
  if (!volumeNode || viewNode->GetRulerType() == vtkMRMLAbstractViewNode::RulerTypeNone)
    {
    // the last data removed: the letters of a cube that is no more there would
    // stay around an empty box
    vtkMRMLScene* scene = viewNode->GetScene();
    this->Hide(!volumeNode && !this->LettersKey.empty() && scene && !scene->GetFirstNodeByClass("vtkMRMLVolumeNode"));
    return;
    }
  if (this->InputsKey(volumeNode) != this->BuiltKey)
    {
    this->BuiltKey = this->InputsKey(volumeNode);
    this->Built = this->SampleFaces(volumeNode);
    }
  if (!this->Built)
    {
    // (e.g. a transform that is not linear)
    this->Hide();
    return;
    }
  if (!this->Shown)
    {
    this->HideSlicerRuler(renderer);
    }
  const bool wasShown = this->Shown;
  this->Shown = true;
  this->HideLettersOfView(true);

  // the camera of this render
  const int* size = renderer->GetSize();
  const bool sameSize = this->ViewSize[0] == size[0] && this->ViewSize[1] == size[1];
  this->ViewSize[0] = size[0];
  this->ViewSize[1] = size[1];
  vtkRenderWindow* renderWindow = renderer->GetRenderWindow();
  this->PixelScale = renderWindow && renderWindow->GetDPI() > 0 ? std::max(1., renderWindow->GetDPI() / 72.) : 1.;
  vtkCamera* camera = renderer->GetActiveCamera();
  vtkNew<vtkMatrix4x4> projection;
  vtkMatrix4x4::Multiply4x4(camera->GetCompositeProjectionTransformMatrix(renderer->GetTiledAspectRatio(), 0., 1.),
                            this->PointToRASMatrix, projection);
  // (a frame of a movie may be drawn more than once)
  const char* recording = viewNode->GetAttribute(vtkMRMLAstroThreeDAxesDisplayableManager::GetRecordingAttributeName());
  this->Moving = (recording && !strcmp(recording, "on")) || (wasShown && sameSize &&
    !std::equal(this->Projection, this->Projection + 16, projection->GetData()));
  std::copy(projection->GetData(), projection->GetData() + 16, this->Projection);

  // the faces behind the data are shown
  double middle[3] = {0.5, 0.5, 0.5}, centerRAS[3] = {0., 0., 0.}, viewpoint[3] = {0., 0., 0.};
  this->PointToRAS(middle, centerRAS);
  camera->GetPosition(viewpoint);
  for (int axis = 0; axis < 3; axis++)
    {
    for (int end = 0; end < 2; end++)
      {
      double t[3] = {0.5, 0.5, 0.5}, onFace[3] = {0., 0., 0.}, outwards[3] = {0., 0., 0.}, toCamera[3] = {0., 0., 0.};
      t[axis] = end;
      this->PointToRAS(t, onFace);
      // the perpendicular of the face, away from the cube (the axes of the
      // cube are not perpendicular with a transform that skews it)
      double fromCenter[3] = {0., 0., 0.}, sides[2][3];
      vtkMath::Subtract(onFace, centerRAS, fromCenter);
      for (int side = 0; side < 2; side++)
        {
        for (int element = 0; element < 3; element++)
          {
          sides[side][element] = this->PointToRASMatrix->GetElement(element, (axis + 1 + side) % 3);
          }
        }
      vtkMath::Cross(sides[0], sides[1], outwards);
      if (vtkMath::Dot(outwards, fromCenter) < 0.)
        {
        vtkMath::MultiplyScalar(outwards, -1.);
        }
      if (camera->GetParallelProjection())
        {
        camera->GetDirectionOfProjection(toCamera);
        vtkMath::MultiplyScalar(toCamera, -1.);
        }
      else
        {
        vtkMath::Subtract(viewpoint, onFace, toCamera);
        }
      vtkMath::Normalize(outwards);
      vtkMath::Normalize(toCamera);
      Face& face = this->Faces[axis][end];
      face.Visible = vtkMath::Dot(outwards, toCamera) <= 1.E-6;
      }
    }

  double center[2] = {this->ViewSize[0] / 2., this->ViewSize[1] / 2.};
  this->PointToDisplay(middle, center);

  this->UpdateStyle(renderer, viewNode);

  this->Overlay.Reset();
  this->Placed.clear();
  bool gridChanged = false;
  for (int axis = 0; axis < 3; axis++)
    {
    const int previousSet = this->Axes[axis].GridSet;
    this->ChooseEdge(axis, center);
    this->PlaceTicks(renderer, axis, center);
    this->ChooseGrid(axis);
    gridChanged = gridChanged || this->Axes[axis].GridSet != previousSet;
    }
  for (int axis = 0; axis < 3; axis++)
    {
    this->PlaceTitle(axis);
    }
  if (gridChanged || this->GridBuild != this->NumberOfBuilds)
    {
    this->GridBuild = this->NumberOfBuilds;
    this->BuildGrids();
    }
  this->Overlay.Modified();
  this->OverlayActor->SetVisibility(this->Overlay.Points->GetNumberOfPoints() > 0);
  this->UpdateWalls(renderer);
}

//---------------------------------------------------------------------------
vtkMRMLAstroThreeDAxesDisplayableManager::vtkMRMLAstroThreeDAxesDisplayableManager()
{
  this->Internal = new vtkInternal(this);
}

//---------------------------------------------------------------------------
vtkMRMLAstroThreeDAxesDisplayableManager::~vtkMRMLAstroThreeDAxesDisplayableManager()
{
  vtkRenderer* renderer = this->GetRenderer();
  if (renderer)
    {
    renderer->RemoveViewProp(this->Internal->WallsActor);
    renderer->RemoveCuller(this->Internal->Culler);
    for (vtkInternal::Axis& axis : this->Internal->Axes)
      {
      renderer->RemoveViewProp(axis.TitleActor);
      renderer->RemoveViewProp(axis.UnitActor);
      renderer->RemoveViewProp(axis.LetterActors[0]);
      renderer->RemoveViewProp(axis.LetterActors[1]);
      for (vtkTextActor* actor : axis.LabelActors)
        {
        renderer->RemoveViewProp(actor);
        }
      }
    renderer->RemoveViewProp(this->Internal->OverlayActor);
    }
  delete this->Internal;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::PrintSelf(ostream& os, vtkIndent indent)
{
  this->Superclass::PrintSelf(os, indent);
  os << indent << "NumberOfVisibleFaces: " << this->GetNumberOfVisibleFaces() << "\n";
  os << indent << "NumberOfBuilds: " << this->GetNumberOfBuilds() << "\n";
}

//---------------------------------------------------------------------------
std::array<std::string, 6> vtkMRMLAstroThreeDAxesDisplayableManager::GetSkyLabels(vtkMRMLAstroVolumeNode* volumeNode)
{
  // (Slicer draws these labels with plain letters only: no Greek ones)
  std::array<std::string, 6> labels = {{"W", "E", "-v", "+v", "S", "N"}};
  std::array<std::string, 3> letters;
  vtkNew<vtkMatrix4x4> matrix;
  if (!vtkInternal::GetLettersOfCube(volumeNode, letters))
    {
    return labels;
    }
  if (!vtkInternal::GetIJKToWorld(volumeNode, matrix))
    {
    volumeNode->GetIJKToRASMatrix(matrix);
    }
  // each axis of the view has the letters of the axis of the cube closest to
  // it (a different one for each)
  const int orders[6][3] = {{0, 1, 2}, {0, 2, 1}, {1, 0, 2}, {1, 2, 0}, {2, 0, 1}, {2, 1, 0}};
  int best = 0;
  double bestAlignment = -1.;
  for (int order = 0; order < 6; order++)
    {
    double alignment = 0.;
    for (int axis = 0; axis < 3; axis++)
      {
      const double column[3] = {matrix->GetElement(0, axis), matrix->GetElement(1, axis), matrix->GetElement(2, axis)};
      const double length = vtkMath::Norm(column);
      alignment += length > 0. ? fabs(column[orders[order][axis]]) / length : 0.;
      }
    if (alignment > bestAlignment + 1.E-9)
      {
      bestAlignment = alignment;
      best = order;
      }
    }
  for (int axis = 0; axis < 3; axis++)
    {
    const int viewAxis = orders[best][axis];
    const bool forwards = matrix->GetElement(viewAxis, axis) > 0.;
    labels[2 * viewAxis + (forwards ? 1 : 0)] = letters[axis];
    labels[2 * viewAxis + (forwards ? 0 : 1)] = vtkInternal::OppositeLetter(letters[axis]);
    }
  return labels;
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::GetIJKToWorld(vtkMRMLAstroVolumeNode* volumeNode,
                                                                          vtkMatrix4x4* matrix)
{
  volumeNode->GetIJKToRASMatrix(matrix);
  vtkMRMLTransformNode* transformNode = volumeNode->GetParentTransformNode();
  if (!transformNode)
    {
    return true;
    }
  if (!transformNode->IsTransformToWorldLinear())
    {
    return false;
    }
  vtkNew<vtkMatrix4x4> toWorld;
  transformNode->GetMatrixTransformToWorld(toWorld);
  vtkMatrix4x4::Multiply4x4(toWorld, matrix, matrix);
  return true;
}

//---------------------------------------------------------------------------
std::string vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::OppositeLetter(const std::string& letter)
{
  if (letter.size() > 1)
    {
    return (letter[0] == '+' ? "-" : "+") + letter.substr(1);
    }
  return letter == "N" ? "S" : (letter == "S" ? "N" : (letter == "E" ? "W" : "E"));
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::GetLettersOfCube(vtkMRMLAstroVolumeNode* volumeNode,
                                                                             std::array<std::string, 3>& letters)
{
  vtkImageData* imageData = volumeNode ? volumeNode->GetImageData() : nullptr;
  vtkMRMLAstroVolumeDisplayNode* displayNode = volumeNode ? volumeNode->GetAstroVolumeDisplayNode() : nullptr;
  struct wcsprm* wcs = displayNode ? displayNode->GetWCSStruct() : nullptr;
  if (!imageData || !wcs || wcs->lng != 0 || wcs->lat != 1 || !displayNode->GetSpace() ||
      strcmp(displayNode->GetSpace(), "WCS"))
    {
    return false;
    }
  int dimensions[3] = {0, 0, 0};
  imageData->GetDimensions(dimensions);
  const double center[3] = {(dimensions[0] - 1) / 2., (dimensions[1] - 1) / 2., (dimensions[2] - 1) / 2.};

  // the third axis: the quantity shown, and whether it increases
  const std::string quantity = displayNode->GetDisplaySpectralQuantity();
  double first[3] = {center[0], center[1], center[2] - 0.5}, second[3] = {center[0], center[1], center[2] + 0.5};
  double firstWorld[3] = {0., 0., 0.}, secondWorld[3] = {0., 0., 0.};
  const bool decreasing = displayNode->GetDisplaySpace(first, firstWorld) &&
    displayNode->GetDisplaySpace(second, secondWorld) && secondWorld[2] < firstWorld[2];
  letters[2] = std::string(decreasing ? "-" : "+") +
    (quantity == "frequency" ? "f" : (quantity == "wavelength" ? "w" : "v"));

  // unit vector to a position on the sky
  const auto toSky = [displayNode](const double ijk[3], double vector[3]) -> bool
    {
    double world[3] = {0., 0., 0.};
    if (!displayNode->GetReferenceSpace(ijk, world) || !std::isfinite(world[0] + world[1]))
      {
      return false;
      }
    const double longitude = vtkMath::RadiansFromDegrees(world[0]);
    const double latitude = vtkMath::RadiansFromDegrees(world[1]);
    vector[0] = cos(latitude) * cos(longitude);
    vector[1] = cos(latitude) * sin(longitude);
    vector[2] = sin(latitude);
    return true;
    };
  const double pole[3] = {0., 0., 1.};
  double sky[3] = {0., 0., 0.}, east[3] = {0., 0., 0.}, north[3] = {0., 0., 0.};
  if (!toSky(center, sky))
    {
    return false;
    }
  vtkMath::Cross(pole, sky, east);
  if (vtkMath::Normalize(east) < 1.E-9)
    {
    // the pole at the centre: no directions there
    return false;
    }
  vtkMath::Cross(sky, east, north);

  // the motion on the sky along the two axes of the cube on it
  double motionEast[2] = {0., 0.}, motionNorth[2] = {0., 0.};
  for (int axis = 0; axis < 2; axis++)
    {
    double ijk[3] = {center[0], center[1], center[2]}, moved[3] = {0., 0., 0.};
    ijk[axis] += 1.;
    if (!toSky(ijk, moved))
      {
      return false;
      }
    vtkMath::Subtract(moved, sky, moved);
    motionEast[axis] = vtkMath::Dot(moved, east);
    motionNorth[axis] = vtkMath::Dot(moved, north);
    }
  // north along the axis closest to it, east along the other one
  const int northAxis = fabs(motionNorth[0]) > fabs(motionNorth[1]) ? 0 : 1;
  const int eastAxis = 1 - northAxis;
  letters[northAxis] = motionNorth[northAxis] > 0. ? "N" : "S";
  letters[eastAxis] = motionEast[eastAxis] > 0. ? "E" : "W";
  return true;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::SetSkyLabels(vtkMRMLAbstractViewNode* viewNode,
                                                            const std::array<std::string, 6>& labels)
{
  if (!viewNode)
    {
    return;
    }
  MRMLNodeModifyBlocker blocker(viewNode);
  for (int index = 0; index < 6; index++)
    {
    const char* label = viewNode->GetAxisLabel(index);
    if (!label || labels[index] != label)
      {
      viewNode->SetAxisLabel(index, labels[index].c_str());
      viewNode->Modified();
      }
    }
}

//---------------------------------------------------------------------------
std::string vtkMRMLAstroThreeDAxesDisplayableManager::GetTickLabels(int axisIndex)
{
  std::string labels;
  if (axisIndex >= 0 && axisIndex < 3)
    {
    for (const std::string& label : this->Internal->Axes[axisIndex].Labels)
      {
      labels += (labels.empty() ? "" : "|") + label;
      }
    }
  return labels;
}

//---------------------------------------------------------------------------
std::string vtkMRMLAstroThreeDAxesDisplayableManager::GetTitle(int axisIndex)
{
  if (axisIndex < 0 || axisIndex > 2)
    {
    return std::string();
    }
  const auto& axis = this->Internal->Axes[axisIndex];
  return axis.TitleActor->GetVisibility() ? axis.Title :
    (axis.UnitActor->GetVisibility() ? axis.Unit : std::string());
}

//---------------------------------------------------------------------------
int vtkMRMLAstroThreeDAxesDisplayableManager::GetNumberOfVisibleFaces()
{
  int visible = 0;
  for (const auto& faces : this->Internal->Faces)
    {
    visible += (faces[0].Visible ? 1 : 0) + (faces[1].Visible ? 1 : 0);
    }
  return visible;
}

//---------------------------------------------------------------------------
int vtkMRMLAstroThreeDAxesDisplayableManager::GetNumberOfGridLines()
{
  std::size_t lines = 0;
  for (const auto& faces : this->Internal->Faces)
    {
    lines += faces[0].Lines.size() + faces[1].Lines.size();
    }
  return static_cast<int>(lines);
}

//---------------------------------------------------------------------------
int vtkMRMLAstroThreeDAxesDisplayableManager::GetNumberOfBuilds()
{
  return this->Internal->NumberOfBuilds;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::Create()
{
  vtkRenderer* renderer = this->GetRenderer();
  if (renderer)
    {
    renderer->AddViewProp(this->Internal->WallsActor);
    renderer->AddCuller(this->Internal->Culler);
    renderer->AddViewProp(this->Internal->OverlayActor);
    for (vtkInternal::Axis& axis : this->Internal->Axes)
      {
      renderer->AddViewProp(axis.TitleActor);
      renderer->AddViewProp(axis.UnitActor);
      renderer->AddViewProp(axis.LetterActors[0]);
      renderer->AddViewProp(axis.LetterActors[1]);
      }
    this->Internal->ObservedRenderer = renderer;
    this->Internal->RendererObservationId =
      renderer->AddObserver(vtkCommand::StartEvent, this->Internal->RendererObserver);
    }
  this->Superclass::Create();
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::OnMRMLDisplayableNodeModifiedEvent(vtkObject* vtkNotUsed(caller))
{
  this->RequestRender();
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::UpdateFromDisplayNode()
{
  vtkMRMLAstroVolumeNode* volumeNode = vtkMRMLAstroVolumeNode::GetAxes3DVolume(
    vtkMRMLAbstractViewNode::SafeDownCast(this->GetMRMLDisplayableNode()));
  if (volumeNode && this->Internal->InputsKey(volumeNode) != this->Internal->LettersKey)
    {
    this->RequestRender();
    }
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::UpdateFromRenderer()
{
  this->Internal->Update();
}
