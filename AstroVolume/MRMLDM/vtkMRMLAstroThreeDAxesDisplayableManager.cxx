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
#include <utility>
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
/// Ticks with a number, at most: of the longest side of the cube, and of a short
/// one (in proportion between them: a similar distance along the three axes)
const int MAXIMUM_NUMBER_OF_TICKS = 6;
const int MAXIMUM_NUMBER_OF_TICKS_SHORT = 4;
/// Shorter axes on the screen, almost along the line of sight, are not shown
/// (pixels)
const double MINIMUM_AXIS_LENGTH = 24.;
/// The numbers that have no room along the axis are inclined, away from it, but
/// not more than this (degrees)
const double MAXIMUM_INCLINATION = 60.;
const double TICK_LENGTH = 10.;
/// (clearly shorter, and drawn thinner)
const double MINOR_TICK_LENGTH = 5.;
/// Between two ticks with a number, as in the slice views
const int MINOR_TICKS = 3;
/// Distances between two minor ticks: closer than the first one they are not
/// drawn, farther than the second one they are opaque (points)
const double MINOR_TICK_SPACING[2] = {2., 5.};
/// Between a tick and its label (pixels)
const double LABEL_GAP = 5.;
/// A text that was shown stays while it has this part of the room (and of the
/// length of the axis) that a new one needs: it does not come and go at the
/// limit while the cube turns
const double HOLD_ROOM = 0.4;
const double HOLD_LENGTH = 0.85;
/// The name of an axis moves away from it, gradually, where a text that would
/// be under it is closer than this along the axis (points)
const double TITLE_REACH = 30.;
/// Labels of an axis, at least: with one, the values of the other ticks are
/// not known
const std::size_t MINIMUM_NUMBER_OF_LABELS = 2;
/// Ticks of an axis, where its range has them
const std::size_t MINIMUM_NUMBER_OF_TICKS = 3;
/// The axes are placed from the shortest one on the screen, with the fewest
/// ticks to choose from; two of them change their order beyond this ratio
const double HOLD_ORDER = 0.85;
/// Room between the labels, in parts of LABEL_SPACING: of the ones shown, of
/// others, and of more labels than now. Only a little apart: with all the
/// labels where there is room for them
const double SPACING_SHOWN = 0.8;
const double SPACING_NEW = 1.1;
const double SPACING_MORE = 1.5;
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

  /// Ticks of an axis: they belong to the cube, as the marks of a ruler, and do
  /// not change with the camera
  struct TickSet
    {
    double Step{0.};
    std::vector<double> Values;
    };

  /// An axis as it was in the last render of a size of the view: what is shown
  /// needs less room to stay
  struct AxisMemory
    {
    /// The edge with the labels
    int PreferredEdge{-1};
    /// The edge is inside the outline of the cube (ChooseInnerEdge), and the
    /// side of its numbers
    bool Inner{false};
    bool InnerToRight{true};
    int ShownEdge{-1};
    int ShownChoice{0};
    std::vector<double> ShownValues;
    bool TitleVertical{false};
    /// The numbers inclined, and to the right of their ticks
    bool Inclined{false};
    bool InclinedToRight{true};
    };

  /// An axis of the cube and its coordinate
  struct Axis : AxisMemory
    {
    /// The coordinate shown along the axis (0: longitude, 1: latitude, 2:
    /// spectral): the one that varies along it, e.g. the latitude along the
    /// first axis of a cube rotated by 90 degrees
    int Coordinate{0};
    double Minimum{0.};
    double Maximum{0.};
    TickSet Ticks;
    /// Which ticks have a label, from all of them (1) to two: a short axis on
    /// the screen has no room for all (0: the axis is not shown)
    int Choice{0};
    /// The ticks that could have one: on the edge with the labels, in the view
    int NumberOfTicksOnEdge{0};
    std::string Title;
    /// Labels of this render, their values, their centres on the screen and
    /// their boxes (an inclined one: a row of them); the angle of all of them
    std::vector<std::string> Labels;
    std::vector<double> Values;
    std::vector<std::array<double, 2> > Centers;
    std::vector<std::vector<std::array<double, 4> > > Boxes;
    double Angle{0.};
    /// In pixels of the view, in this render: the ends of the edge and the
    /// direction of the labels, away from the cube
    bool OnScreen{false};
    /// Whether a part of the edge is in the view, and the ends out of it
    bool InView{false};
    bool Clipped[2]{false, false};
    double Edge[2][2]{{0., 0.}, {0., 0.}};
    /// (of its part in the view)
    double Ends[2][2]{{0., 0.}, {0., 0.}};
    double Normal[2]{0., 0.};
    /// Of the whole edge
    double Length{0.};
    /// Edge with the labels: end (0, 1) along the two other axes, -1: none
    int EdgeU{-1};
    int EdgeV{-1};
    std::vector<vtkSmartPointer<vtkAxisTextActor> > LabelActors;
    vtkSmartPointer<vtkAxisTextActor> TitleActor;
    std::array<double, 2> TitleSize{{0., 0.}};
    /// Directions of the sky at the first and last voxels (empty: none)
    std::string Letters[2];
    vtkSmartPointer<vtkAxisTextActor> LetterActors[2];
    std::array<double, 2> LetterSizes[2];
    };

  struct View
    {
    std::array<double, 2> Size;
    double Scale;
    int Build;
    AxisMemory Axes[3];
    };
  /// A text of this render
  struct PlacedText
    {
    std::array<double, 4> Box;
    int Axis;
    /// (of a letter: the least important texts)
    vtkAxisTextActor* Letter;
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
  /// The ticks of an axis, and its name
  void BuildTicks(vtkMRMLAstroVolumeDisplayNode* displayNode, int axis);
  void BuildGrids();
  /// Lines on a face where the coordinate of an axis has a value
  void AddIsoLines(Face& face, int faceAxis, int faceEnd, int axis, double value);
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
  /// The edge of an axis that has none on the outline of the cube, or only
  /// almost along the line of sight: seen from about the front, the perspective
  /// shows its edges inside the outline. The other two axes have to be chosen
  /// before.
  void ChooseInnerEdge(int axis, int previousEdge);
  /// The length of an edge on the screen, 0 if it is behind the camera
  double GetEdgeLength(int axis, int edge, double from[2], double to[2]) const;
  /// Enough for its ticks and two numbers; an edge in use stays a bit longer
  bool IsLongEnough(double length, bool inUse) const;
  /// The edge of an axis on the screen
  void PlaceEdge(int axis, const double center[2]);
  /// The texts have fixed places, they do not look for free room: the labels in
  /// a line at a distance from their ticks, the name along the axis beyond
  /// them, a letter at its corner. They may be cut by the borders of the view.
  /// Of two labels that overlap one is left out. An axis has always its name
  /// and two labels: they are inclined where they have no room along the axis
  void ChooseLabels(vtkRenderer* renderer, int axis);
  /// Position of the tick of a value of an axis on the screen
  bool FindTick(int axis, double value, double display[2]) const;
  void PlaceLetters(int axis);
  void PlaceLabels(vtkRenderer* renderer, int axis);
  void PlaceTitle(int axis);
  void DrawTicks(int axis);
  /// Labels of some values of an axis: leading fields equal to the ones of
  /// the label before are left out
  std::vector<std::string> GetLabels(int axis, const std::vector<double>& values, double step);
  const std::array<double, 2>& GetLabelSize(vtkRenderer* renderer, const std::string& label);
  /// Centre of the label of a tick, at the outer side of the edge, and its boxes
  void PlaceLabel(const Axis& axis, const std::array<double, 2>& tick, const std::array<double, 2>& size,
                  std::array<double, 2>& center, std::vector<std::array<double, 4> >& boxes) const;
  /// An inclined text as a row of squares, for the overlaps
  static std::vector<std::array<double, 4> > GetSquares(const double center[2], double angle,
                                                        const std::array<double, 2>& size);
  /// Whether a box does not overlap the texts of the other axes
  bool IsFreeOfOthers(const std::array<double, 4>& box, int axis, double spacingX, double spacingY,
                      bool overLetters = false) const;
  /// A letter is left out
  void RemoveLetters(const std::function<bool(const PlacedText&)>& condition);
  static bool Overlap(const std::array<double, 4>& box, const std::array<double, 4>& other,
                      double spacingX, double spacingY);
  /// Ends of the edge of an axis cut at the borders of the view
  void ClipToView(Axis& axis) const;
  /// The walls, the grid and the edges for the camera of this render
  void UpdateWalls(vtkRenderer* renderer);
  void AddOverlayLine(double x0, double y0, double x1, double y1, bool major = true, double opacity = 1.);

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
  /// The axes from the first one placed
  std::array<int, 3> Order{{0, 1, 2}};
  /// The view of another size before this one (e.g. of the screen, while a
  /// picture is made)
  View OtherView{{{0., 0.}}, 0., -1, {}};
  /// Style of the labels
  int FontSize{0};
  double TextColor[3]{1., 1., 1.};
  double TitleColor[3]{1., 1., 1.};
  /// Sizes of the labels in this style (pixels)
  std::map<std::string, std::array<double, 2> > LabelSizes;
  vtkNew<vtkTextActor> MeasureActor;
  /// The camera moves (see vtkAxisTextActor)
  bool Moving{false};
  /// Boxes of the texts placed in this render (minimum x, y, maximum x, y) and
  /// their axes
  std::vector<PlacedText> Placed;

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
    for (vtkSmartPointer<vtkAxisTextActor>* actor : {&axis.TitleActor, &axis.LetterActors[0],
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
  axis.Ticks = TickSet();
  axis.ShownEdge = -1;
  axis.Choice = axis.ShownChoice = 0;
  axis.Title.clear();
  if (coordinate < 2)
    {
    axis.Title = coordinate == 0 ? displayNode->GetLongitudeName() : displayNode->GetLatitudeName();
    // the types of the FITS header for the other frames (GLON, GLAT...), as
    // for the third axis: a symbol alone cannot be read turned along an axis
    // (the "l" of the Galactic longitude looks like a dash)
    struct wcsprm* displayWCS = displayNode->GetDisplayWCSStruct();
    struct wcsprm* wcs = displayWCS ? displayWCS : displayNode->GetWCSStruct();
    const int wcsAxis = wcs ? (coordinate == 0 ? wcs->lng : wcs->lat) : -1;
    if (wcsAxis >= 0 && wcsAxis < wcs->naxis && axis.Title != "RA" && axis.Title != "Dec")
      {
      const std::string type = std::string(wcs->ctype[wcsAxis]).substr(0, 4);
      axis.Title = type.substr(0, type.find('-'));
      }
    }
  else
    {
    // the real type (VOPT, VRAD, FREQ, WAVE...): "velocity" alone does not
    // tell which one. The quantity only if the WCS has no spectral axis
    axis.Title = displayNode->GetDisplaySpectralType();
    if (axis.Title.empty())
      {
      axis.Title = displayNode->GetDisplaySpectralQuantity();
      }
    if (!axis.Title.empty())
      {
      axis.Title[0] = static_cast<char>(toupper(static_cast<unsigned char>(axis.Title[0])));
      }
    }
  const double length = axis.Maximum - axis.Minimum;
  // the smallest step with no more ticks than the maximum
  double sides[3] = {0., 0., 0.};
  for (int side = 0; side < 3; side++)
    {
    const double column[3] = {this->PointToRASMatrix->GetElement(0, side), this->PointToRASMatrix->GetElement(1, side),
                              this->PointToRASMatrix->GetElement(2, side)};
    sides[side] = vtkMath::Norm(column);
    }
  const double longest = std::max({sides[0], sides[1], sides[2]});
  const int maximum = std::max(MAXIMUM_NUMBER_OF_TICKS_SHORT,
    longest > 0. ? static_cast<int>(std::round(MAXIMUM_NUMBER_OF_TICKS * sides[axisIndex] / longest)) : 0);
  // the largest steps have the fewest ticks
  const auto getTicks = [&](int requested)
    {
    TickSet ticks;
    ticks.Step = TickStep(displayNode, coordinate, length, requested);
    if (ticks.Step > 0. && length / ticks.Step <= 100.)
      {
      const double first = FirstTick(displayNode, coordinate, axis.Minimum, axis.Maximum, ticks.Step);
      for (int tick = 0; first + ticks.Step * tick <= axis.Maximum; tick++)
        {
        const double value = first + ticks.Step * tick;
        if (value >= axis.Minimum)
          {
          ticks.Values.push_back(value);
          }
        }
      }
    return ticks;
    };
  // (the next step may have many fewer: rather a few more ticks than too few)
  for (std::size_t minimum = MINIMUM_NUMBER_OF_TICKS;
       length > 0. && axis.Ticks.Values.empty() && minimum >= MINIMUM_NUMBER_OF_LABELS; minimum--)
    {
    bool found = false;
    for (int requested = 4 * maximum; requested > 0 && !found; requested--)
      {
      const TickSet ticks = getTicks(requested);
      if (ticks.Values.size() >= minimum)
        {
        found = ticks.Values.size() <= static_cast<std::size_t>(maximum);
        axis.Ticks = ticks;
        }
      }
    }
  if (coordinate == 2 && !axis.Ticks.Values.empty())
    {
    // the unit once, in the title
    double fields[3] = {0., -1., 0.};
    std::vector<std::string> labels(
      1, Trimmed(displayNode->GetTickLabel(coordinate, axis.Ticks.Values[0], axis.Ticks.Step, fields)));
    const std::string unit = SeparateUnit(labels);
    axis.Title += unit.empty() ? "" : " (" + unit + ")";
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
        for (double value : axis.Ticks.Values)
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
  double scores[4] = {0., 0., 0., 0.}, size = 0.;
  for (int edge = 0; edge < 4; edge++)
    {
    double a[2] = {0., 0.}, b[2] = {0., 0.};
    const double length = this->GetEdgeLength(axisIndex, edge, a, b);
    if (this->Faces[u][edge % 2].Visible == this->Faces[v][edge / 2].Visible ||
        !this->IsLongEnough(length, edge == axis.PreferredEdge))
      {
      continue;
      }
    candidate[edge] = true;
    const double middle[2] = {(a[0] + b[0]) / 2., (a[1] + b[1]) / 2.};
    const double slope = fabs(b[1] - a[1]) / length;
    scores[edge] = (1. - slope) * (center[1] - middle[1]) + slope * (center[0] - middle[0]);
    size = std::max(size, std::hypot(middle[0] - center[0], middle[1] - center[1]));
    }
  // no jumps for a small motion of the camera (in proportion to the cube on
  // the screen: a zoom changes nothing)
  const double hold = 0.3 * size;
  int chosen = -1;
  for (int edge = 0; edge < 4; edge++)
    {
    scores[edge] += edge == axis.PreferredEdge ? hold : 0.;
    if (candidate[edge] && (chosen < 0 || scores[edge] > scores[chosen]))
      {
      chosen = edge;
      }
    }
  axis.Inner = false;
  axis.PreferredEdge = chosen;
  axis.EdgeU = chosen < 0 ? -1 : chosen % 2;
  axis.EdgeV = chosen < 0 ? -1 : chosen / 2;
}

//---------------------------------------------------------------------------
double vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::GetEdgeLength(
  int axisIndex, int edge, double from[2], double to[2]) const
{
  int u = 0, v = 0;
  FaceAxes(axisIndex, u, v);
  double t[3] = {0., 0., 0.};
  t[u] = edge % 2;
  t[v] = edge / 2;
  const bool startVisible = this->PointToDisplay(t, from);
  t[axisIndex] = 1.;
  const bool endVisible = this->PointToDisplay(t, to);
  return startVisible && endVisible ? std::hypot(to[0] - from[0], to[1] - from[1]) : 0.;
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::IsLongEnough(double length, bool inUse) const
{
  return length >= (inUse ? HOLD_LENGTH : 1.) * MINIMUM_AXIS_LENGTH * this->PixelScale;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::ChooseInnerEdge(int axisIndex, int previousEdge)
{
  Axis& axis = this->Axes[axisIndex];
  int sides[2] = {0, 0};
  FaceAxes(axisIndex, sides[0], sides[1]);
  const bool inside = std::all_of(this->Faces, this->Faces + 3, [](const Face (&faces)[2])
    { return faces[0].Visible && faces[1].Visible; });
  if (axis.EdgeU >= 0 || inside)
    {
    return;
    }
  // Where the other two axes are, of the two sides of the front face along each
  // direction
  int used[2] = {-1, -1};
  for (int side = 0; side < 2; side++)
    {
    const Axis& other = this->Axes[sides[1 - side]];
    int u = 0, v = 0;
    FaceAxes(sides[1 - side], u, v);
    used[side] = u == sides[side] ? other.EdgeU : other.EdgeV;
    }
  // From the corner without the ends, and the numbers, of these axes: its edge
  // is on the outline too after a small turn towards it. Where it is almost a
  // point: from a corner with one of them, then with both; the longest edge.
  int chosen = -1, fewest = 0;
  double longest = 0.;
  for (int edge = 0; edge < 4; edge++)
    {
    double from[2] = {0., 0.}, to[2] = {0., 0.};
    const int ends[2] = {edge % 2, edge / 2};
    double length = this->GetEdgeLength(axisIndex, edge, from, to);
    if (!this->Faces[sides[0]][ends[0]].Visible || !this->Faces[sides[1]][ends[1]].Visible ||
        !this->IsLongEnough(length, edge == previousEdge))
      {
      continue;
      }
    const int others = (ends[0] == used[0]) + (ends[1] == used[1]);
    // (no changes back and forth between two similar ones)
    length *= edge == previousEdge ? 1.3 : 1.;
    if (chosen < 0 || others < fewest || (others == fewest && length > longest))
      {
      chosen = edge;
      fewest = others;
      longest = length;
      }
    }
  axis.PreferredEdge = chosen;
  axis.EdgeU = chosen < 0 ? -1 : chosen % 2;
  axis.EdgeV = chosen < 0 ? -1 : chosen / 2;
  axis.Inner = chosen >= 0;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::AddOverlayLine(
  double x0, double y0, double x1, double y1, bool major, double lineOpacity)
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
  this->Overlay.AddRibbon(points, this->AxisColor, (major ? 1. : 0.9) * lineOpacity * opacity);
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::Overlap(
  const std::array<double, 4>& box, const std::array<double, 4>& other, double spacingX, double spacingY)
{
  return box[0] < other[2] + spacingX && box[2] > other[0] - spacingX &&
    box[1] < other[3] + spacingY && box[3] > other[1] - spacingY;
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::IsFreeOfOthers(
  const std::array<double, 4>& box, int axis, double spacingX, double spacingY, bool overLetters) const
{
  return std::none_of(this->Placed.begin(), this->Placed.end(), [&](const PlacedText& other)
    {
    return other.Axis != axis && !(overLetters && other.Letter) &&
      vtkInternal::Overlap(box, other.Box, spacingX, spacingY);
    });
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::RemoveLetters(
  const std::function<bool(const PlacedText&)>& condition)
{
  this->Placed.erase(std::remove_if(this->Placed.begin(), this->Placed.end(), [&](const PlacedText& text)
    {
    const bool removed = text.Letter && condition(text);
    if (removed)
      {
      text.Letter->VisibilityOff();
      }
    return removed;
    }), this->Placed.end());
}

//---------------------------------------------------------------------------
std::vector<std::array<double, 4> > vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::GetSquares(
  const double center[2], double angle, const std::array<double, 2>& size)
{
  std::vector<std::array<double, 4> > squares;
  const double half = size[1] / 2.;
  const int numberOfSquares = std::max(1, static_cast<int>(std::ceil(size[0] / std::max(size[1], 1.))));
  for (int square = 0; square < numberOfSquares; square++)
    {
    const double along = numberOfSquares > 1 ?
      (static_cast<double>(square) / (numberOfSquares - 1) - 0.5) * (size[0] - size[1]) : 0.;
    const double x = center[0] + along * cos(angle), y = center[1] + along * sin(angle);
    squares.push_back({{x - half, y - half, x + half, y + half}});
    }
  return squares;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::PlaceLabel(
  const Axis& axis, const std::array<double, 2>& tick, const std::array<double, 2>& size,
  std::array<double, 2>& center, std::vector<std::array<double, 4> >& boxes) const
{
  const double beyondTick = (TICK_LENGTH + LABEL_GAP) * this->PixelScale;
  if (axis.Inclined)
    {
    // its beginning, or its end, at the tick
    const double direction[2] = {cos(axis.Angle), sin(axis.Angle)};
    const double sign = axis.InclinedToRight ? 1. : -1.;
    const double away = beyondTick + fabs(direction[0] * axis.Normal[1] - direction[1] * axis.Normal[0]) * size[1] / 2.;
    for (int side = 0; side < 2; side++)
      {
      center[side] = tick[side] + axis.Normal[side] * away + sign * direction[side] * size[0] / 2.;
      }
    boxes = vtkInternal::GetSquares(center.data(), axis.Angle, size);
    return;
    }
  const double away = beyondTick + fabs(axis.Normal[0]) * size[0] / 2. + fabs(axis.Normal[1]) * size[1] / 2.;
  center = {{tick[0] + axis.Normal[0] * away, tick[1] + axis.Normal[1] * away}};
  boxes = {{{center[0] - size[0] / 2., center[1] - size[1] / 2., center[0] + size[0] / 2., center[1] + size[1] / 2.}}};
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::ClipToView(Axis& axis) const
{
  double start = 0., end = 1.;
  const double from[2] = {axis.Edge[0][0], axis.Edge[0][1]};
  const double direction[2] = {axis.Edge[1][0] - from[0], axis.Edge[1][1] - from[1]};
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
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::PlaceEdge(int axisIndex, const double center[2])
{
  Axis& axis = this->Axes[axisIndex];
  for (vtkTextActor* actor : axis.LabelActors)
    {
    actor->VisibilityOff();
    }
  axis.TitleActor->VisibilityOff();
  axis.LetterActors[0]->VisibilityOff();
  axis.LetterActors[1]->VisibilityOff();
  axis.Choice = 0;
  axis.OnScreen = false;
  axis.Labels.clear();
  axis.Values.clear();
  axis.Centers.clear();
  axis.Boxes.clear();
  axis.Length = 0.;
  if (axis.EdgeU < 0)
    {
    return;
    }
  double *a = axis.Edge[0], *b = axis.Edge[1], *normal = axis.Normal;
  axis.Length = this->GetEdgeLength(axisIndex, axis.EdgeU + 2 * axis.EdgeV, a, b);
  axis.OnScreen = true;
  // away from the cube, perpendicular to the edge
  normal[0] = (a[1] - b[1]) / axis.Length;
  normal[1] = (b[0] - a[0]) / axis.Length;
  // (an edge inside the outline points at about the centre: it keeps its side
  // near it, at first the right one, where the numbers have more room)
  const double away = normal[0] * (a[0] - center[0]) + normal[1] * (a[1] - center[1]);
  bool opposite = away < 0.;
  if (axis.Inner)
    {
    const double sign = normal[0] < 0. ? -1. : 1.;
    const double limit = 0.5 * axis.Length;
    axis.InnerToRight = fabs(away) > limit ? sign * away > 0. : axis.InnerToRight;
    opposite = (sign > 0.) != axis.InnerToRight;
    }
  if (opposite)
    {
    normal[0] = -normal[0];
    normal[1] = -normal[1];
    }
  this->ClipToView(axis);
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::ChooseLabels(vtkRenderer* renderer, int axisIndex)
{
  Axis& axis = this->Axes[axisIndex];
  const int edge = axis.EdgeU + 2 * axis.EdgeV;
  if (axis.ShownEdge != edge)
    {
    axis.ShownChoice = 0;
    axis.ShownValues.clear();
    }
  std::vector<double> ticks;
  std::vector<std::array<double, 2> > positions;
  for (double value : axis.Ticks.Values)
    {
    std::array<double, 2> onEdge = {{0., 0.}};
    if (axis.OnScreen && axis.InView && this->FindTick(axisIndex, value, onEdge.data()))
      {
      ticks.push_back(value);
      positions.push_back(onEdge);
      }
    }
  const double step = axis.Ticks.Step;
  const bool wasInclined = axis.Inclined;
  const auto wasShown = [&](double value)
    {
    return axis.Inclined == wasInclined && std::any_of(axis.ShownValues.begin(), axis.ShownValues.end(), [&](double shown)
      { return fabs(shown - value) < 0.25 * step; });
    };
  // The labels of some ticks, without the ones over a text of the other axes
  // (near a corner): false if they overlap, or if they are not enough
  bool overLetters = false, overAll = false;
  const auto choose = [&](std::vector<std::size_t> chosen, double spacing, bool withoutSecond)
    {
    spacing *= LABEL_SPACING * this->PixelScale;
    for (bool changed = true; changed;)
      {
      changed = false;
      if (chosen.size() < MINIMUM_NUMBER_OF_LABELS)
        {
        return false;
        }
      axis.Values.clear();
      axis.Centers.resize(chosen.size());
      axis.Boxes.resize(chosen.size());
      for (std::size_t tick : chosen)
        {
        axis.Values.push_back(ticks[tick]);
        }
      axis.Labels = this->GetLabels(axisIndex, axis.Values, step);
      for (std::size_t label = 0; label < chosen.size() && !changed; label++)
        {
        const double room = (wasShown(axis.Values[label]) ? HOLD_ROOM : 1.) * LABEL_SPACING * this->PixelScale;
        this->PlaceLabel(axis, positions[chosen[label]], this->GetLabelSize(renderer, axis.Labels[label]),
                         axis.Centers[label], axis.Boxes[label]);
        if (!overAll && !std::all_of(axis.Boxes[label].begin(), axis.Boxes[label].end(),
              [&](const std::array<double, 4>& box)
              { return this->IsFreeOfOthers(box, axisIndex, room, room / 3., overLetters); }))
          {
          // again without it: the next one may be longer
          chosen.erase(chosen.begin() + label);
          changed = true;
          }
        }
      if (!changed && withoutSecond)
        {
        chosen.erase(chosen.begin() + 1);
        withoutSecond = false;
        changed = true;
        }
      }
    for (std::size_t label = 1; label < chosen.size() && !overAll; label++)
      {
      if (axis.Inclined)
        {
        // the distance of two parallel lines of text
        const std::array<double, 2>&from = positions[chosen[label - 1]], &to = positions[chosen[label]];
        if (fabs((to[0] - from[0]) * sin(axis.Angle) - (to[1] - from[1]) * cos(axis.Angle)) <
            0.9 * this->GetLabelSize(renderer, axis.Labels[label])[1] + 0.2 * spacing)
          {
          return false;
          }
        }
      else if (vtkInternal::Overlap(axis.Boxes[label][0], axis.Boxes[label - 1][0], spacing, 0.8 * spacing))
        {
        return false;
        }
      }
    return true;
    };
  // Labels at all the ticks; at all but the one beside the first label, the
  // longest one; at one in two, in four...: the first ones that do not overlap. Always
  // the same ones, at the rounder values. More labels than now need more room,
  // the ones shown less: no changes back and forth for a small motion of the
  // camera
  const int numberOfTicks = static_cast<int>(ticks.size());
  axis.NumberOfTicksOnEdge = numberOfTicks;
  std::vector<std::vector<std::size_t> > choices;
  const auto addChoice = [&](const std::function<bool(std::size_t)>& condition)
    {
    choices.emplace_back();
    for (std::size_t tick = 0; tick < ticks.size(); tick++)
      {
      if (condition(tick))
        {
        choices.back().push_back(tick);
        }
      }
    };
  addChoice([](std::size_t) { return true; });
  const int withoutSecondLabel = numberOfTicks > 3 ? 2 : -1;
  if (withoutSecondLabel > 0)
    {
    // (without the second label shown)
    addChoice([](std::size_t) { return true; });
    }
  for (int stride = 2; stride < numberOfTicks; stride *= 2)
    {
    addChoice([&, stride](std::size_t tick) { return std::llround(ticks[tick] / step) % stride == 0; });
    }
  const int pairOfTicks = 1 << 8;
  // inclined, away from the axis, they need along it only their height
  axis.InclinedToRight = axis.Normal[0] > (axis.InclinedToRight ? -0.15 : 0.15);
  const double sign = axis.InclinedToRight ? 1. : -1.;
  const double maximum = vtkMath::RadiansFromDegrees(MAXIMUM_INCLINATION);
  const double inclination =
    std::max(-maximum, std::min(maximum, atan2(sign * axis.Normal[1], sign * axis.Normal[0])));
  // First level, then inclined, then without a letter at a corner that takes
  // their room; at last two of them in any case
  for (int attempt = 0; attempt < 4 && !axis.Choice && numberOfTicks > 1; attempt++)
    {
    axis.Inclined = attempt > 0;
    axis.Angle = axis.Inclined ? inclination : 0.;
    overLetters = attempt > 1;
    overAll = attempt > 2;
    if (overAll)
      {
      choose({0, ticks.size() - 1}, 0., false);
      axis.Choice = pairOfTicks;
      break;
      }
    const int shown = axis.Inclined || !wasInclined ? axis.ShownChoice : pairOfTicks;
    for (int choice = 1; choice <= static_cast<int>(choices.size()) && !axis.Choice; choice++)
      {
      if (choose(choices[choice - 1],
                 choice == shown ? SPACING_SHOWN : (choice < shown ? SPACING_MORE : SPACING_NEW),
                 choice == withoutSecondLabel))
        {
        axis.Choice = choice;
        }
      }
    // else two ticks: the ones shown, or the farthest from each other
    for (int hold = 1; hold >= 0 && !axis.Choice; hold--)
      {
      for (int distance = numberOfTicks - 1; distance > 0 && !axis.Choice; distance--)
        {
        for (int first = 0; first + distance < numberOfTicks && !axis.Choice; first++)
          {
          const std::size_t second = first + distance;
          if ((!hold || (axis.ShownChoice && wasShown(ticks[first]) && wasShown(ticks[second]))) &&
              choose({static_cast<std::size_t>(first), second}, hold ? SPACING_SHOWN : (wasInclined && !axis.Inclined ? SPACING_MORE : SPACING_NEW), false))
            {
            axis.Choice = pairOfTicks;
            }
          }
        }
      }
    }
  if (axis.Choice && overLetters)
    {
    this->RemoveLetters([&](const PlacedText& letter)
      {
      return letter.Axis != axisIndex && std::any_of(axis.Boxes.begin(), axis.Boxes.end(),
        [&](const std::vector<std::array<double, 4> >& boxes)
        {
        return std::any_of(boxes.begin(), boxes.end(), [&](const std::array<double, 4>& box)
          { return vtkInternal::Overlap(box, letter.Box, LABEL_SPACING * this->PixelScale / 2., 0.); });
        });
      });
    }
  if (!axis.Choice)
    {
    axis.Labels.clear();
    axis.Values.clear();
    axis.Centers.clear();
    axis.Boxes.clear();
    }
  axis.ShownEdge = edge;
  axis.ShownChoice = axis.Choice;
  axis.ShownValues = axis.Values;
}

//---------------------------------------------------------------------------
bool vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::FindTick(int axisIndex, double value,
                                                                     double display[2]) const
{
  // the coordinate along the edge: a side of one of its two faces
  const Axis& axis = this->Axes[axisIndex];
  int u = 0, v = 0, faceU = 0, faceV = 0;
  FaceAxes(axisIndex, u, v);
  FaceAxes(u, faceU, faceV);
  const Face& face = this->Faces[u][axis.EdgeU];
  const int stride = axisIndex == faceU ? 1 : SAMPLES;
  const int offset = axis.EdgeV * (SAMPLES - 1) * (axisIndex == faceU ? SAMPLES : 1);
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
      double t[3] = {0., 0., 0.};
      t[u] = axis.EdgeU;
      t[v] = axis.EdgeV;
      t[axisIndex] = (sample + (from == to ? 0. : (value - from) / (to - from))) / (SAMPLES - 1);
      return this->PointToDisplay(t, display);
      }
    }
  return false;
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::PlaceLetters(int axisIndex)
{
  Axis& axis = this->Axes[axisIndex];
  if (!axis.OnScreen || !axis.InView)
    {
    return;
    }
  const double visible = std::hypot(axis.Ends[1][0] - axis.Ends[0][0], axis.Ends[1][1] - axis.Ends[0][1]);
  for (int end = 0; end < 2 && visible > 0.; end++)
    {
    // (north and east, as the compass of the slice views)
    if (axis.Clipped[end] || (axis.Letters[end] != "N" && axis.Letters[end] != "E"))
      {
      continue;
      }
    // at the corner of the cube, away from it: between the labels of the axis
    // and the ones of the axis that begins there
    const double *from = axis.Ends[end], *other = axis.Ends[1 - end];
    const std::array<double, 2>& size = axis.LetterSizes[end];
    // (two letters at one corner: each beyond the end of its own axis)
    const bool shared = std::any_of(this->Axes, this->Axes + 3, [&](const Axis& second)
      {
      const auto isHere = [&](int secondEnd)
        {
        return (second.Letters[secondEnd] == "N" || second.Letters[secondEnd] == "E") &&
          std::hypot(second.Ends[secondEnd][0] - from[0], second.Ends[secondEnd][1] - from[1]) < 0.01;
        };
      return &second != &axis && second.OnScreen && second.InView && (isHere(0) || isHere(1));
      });
    double direction[2] = {0., 0.}, middle[2] = {0., 0.};
    for (int side = 0; side < 2; side++)
      {
      const double along = (from[side] - other[side]) / visible;
      direction[side] = shared ? along : (along + axis.Normal[side]) / sqrt(2.);
      }
    const double away = LABEL_GAP * this->PixelScale +
      fabs(direction[0]) * size[0] / 2. + fabs(direction[1]) * size[1] / 2.;
    for (int side = 0; side < 2; side++)
      {
      middle[side] = from[side] + direction[side] * away;
      }
    const std::array<double, 4> box = {{middle[0] - size[0] / 2., middle[1] - size[1] / 2.,
                                        middle[0] + size[0] / 2., middle[1] + size[1] / 2.}};
    if (!this->IsFreeOfOthers(box, axisIndex, 0., 0.))
      {
      continue;
      }
    this->Placed.push_back({box, axisIndex, axis.LetterActors[end]});
    axis.LetterActors[end]->PlaceAt(middle, 0., this->Moving);
    axis.LetterActors[end]->VisibilityOn();
    }
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::PlaceLabels(vtkRenderer* renderer, int axisIndex)
{
  Axis& axis = this->Axes[axisIndex];
  this->ChooseLabels(renderer, axisIndex);
  if (axis.Labels.empty())
    {
    this->RemoveLetters([axisIndex](const PlacedText& letter) { return letter.Axis == axisIndex; });
    return;
    }
  this->DrawTicks(axisIndex);
  while (axis.LabelActors.size() < axis.Labels.size())
    {
    vtkNew<vtkAxisTextActor> actor;
    actor->PickableOff();
    actor->DragableOff();
    renderer->AddViewProp(actor);
    axis.LabelActors.push_back(actor);
    }
  for (std::size_t label = 0; label < axis.Labels.size(); label++)
    {
    vtkAxisTextActor* actor = axis.LabelActors[label];
    std::array<double, 2> size;
    this->SetText(nullptr, actor, axis.Labels[label], false, size);
    actor->PlaceAt(axis.Centers[label].data(), vtkMath::DegreesFromRadians(axis.Angle), this->Moving);
    actor->VisibilityOn();
    for (const std::array<double, 4>& box : axis.Boxes[label])
      {
      this->Placed.push_back({box, axisIndex, nullptr});
      }
    }
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::PlaceTitle(int axisIndex)
{
  Axis& axis = this->Axes[axisIndex];
  double direction[2] = {(axis.Ends[1][0] - axis.Ends[0][0]), (axis.Ends[1][1] - axis.Ends[0][1])};
  const double visible = std::hypot(direction[0], direction[1]);
  if (axis.Labels.empty() || !(visible > 0.))
    {
    return;
    }
  // read from left to right; almost vertical: from the bottom to the top
  const bool vertical = fabs(direction[0]) < (axis.TitleVertical ? 0.35 : 0.25) * visible;
  const double sign = (vertical ? direction[1] : direction[0]) < 0. ? -1. : 1.;
  direction[0] *= sign / visible;
  direction[1] *= sign / visible;

  // At the middle of the part of the axis in the view, beyond its labels and
  // the texts of the other axes that would be under it. The first label, with
  // all the fields, is much longer than the others: as the texts of the other
  // axes, it counts the less the farther it is along the axis (gradually: no
  // jumps)
  const std::array<double, 2>& size = axis.TitleSize;
  const double gap = LABEL_GAP * this->PixelScale;
  const double middle[2] = {(axis.Ends[0][0] + axis.Ends[1][0]) / 2., (axis.Ends[0][1] + axis.Ends[1][1]) / 2.};
  const double ticksEnd = TICK_LENGTH * this->PixelScale;
  double depth = ticksEnd;
  const auto moveBeyond = [&](const std::array<double, 4>& box, bool always)
    {
    const double half[2] = {(box[2] - box[0]) / 2., (box[3] - box[1]) / 2.};
    const double from[2] = {(box[0] + box[2]) / 2. - middle[0], (box[1] + box[3]) / 2. - middle[1]};
    const double away = from[0] * axis.Normal[0] + from[1] * axis.Normal[1];
    const double extent = fabs(axis.Normal[0]) * half[0] + fabs(axis.Normal[1]) * half[1];
    const double room = fabs(from[0] * direction[0] + from[1] * direction[1]) - size[0] / 2. -
      fabs(direction[0]) * half[0] - fabs(direction[1]) * half[1];
    const double weight = always ? 1. :
      std::min(1., std::max(0., 1. - room / (TITLE_REACH * this->PixelScale)));
    if (away + extent > depth && away - extent < depth + 2. * gap + size[1])
      {
      depth = std::max(depth, ticksEnd + weight * (away + extent - ticksEnd));
      }
    };
  for (std::size_t label = axis.Boxes.size(); label > 0; label--)
    {
    for (const std::array<double, 4>& box : axis.Boxes[label - 1])
      {
      moveBeyond(box, label > 1);
      }
    }
  for (const PlacedText& other : this->Placed)
    {
    if (other.Axis != axisIndex)
      {
      moveBeyond(other.Box, false);
      }
    }
  const double half = size[1] / 2.;
  const double center[2] = {middle[0] + axis.Normal[0] * (depth + gap + half),
                            middle[1] + axis.Normal[1] * (depth + gap + half)};
  const double angle = atan2(direction[1], direction[0]);
  for (const std::array<double, 4>& box : vtkInternal::GetSquares(center, angle, size))
    {
    this->Placed.push_back({box, axisIndex, nullptr});
    }
  axis.TitleVertical = vertical;
  axis.TitleActor->PlaceAt(center, vtkMath::DegreesFromRadians(angle), this->Moving);
  axis.TitleActor->VisibilityOn();
}

//---------------------------------------------------------------------------
void vtkMRMLAstroThreeDAxesDisplayableManager::vtkInternal::DrawTicks(int axisIndex)
{
  const Axis& axis = this->Axes[axisIndex];
  const std::vector<double>& ticks = axis.Ticks.Values;
  this->AddOverlayLine(axis.Edge[0][0], axis.Edge[0][1], axis.Edge[1][0], axis.Edge[1][1]);
  const auto draw = [&](double value, bool major, double opacity)
    {
    const double length = (major ? TICK_LENGTH : MINOR_TICK_LENGTH) * this->PixelScale;
    double onEdge[2] = {0., 0.};
    if (this->FindTick(axisIndex, value, onEdge))
      {
      this->AddOverlayLine(onEdge[0], onEdge[1], onEdge[0] + axis.Normal[0] * length,
                           onEdge[1] + axis.Normal[1] * length, major, opacity);
      }
    };
  for (double value : ticks)
    {
    draw(value, true, 1.);
    }
  // the minor ones fade where the axis is short on the screen
  const int divisions = MINOR_TICKS + 1;
  const double minorStep = axis.Ticks.Step / divisions;
  const double spacing = minorStep / (axis.Maximum - axis.Minimum) * axis.Length / this->PixelScale;
  const double opacity =
    std::min(1., (spacing - MINOR_TICK_SPACING[0]) / (MINOR_TICK_SPACING[1] - MINOR_TICK_SPACING[0]));
  const int before = static_cast<int>(std::ceil((ticks.front() - axis.Minimum) / minorStep));
  const int after = static_cast<int>(std::ceil((axis.Maximum - ticks.front()) / minorStep));
  for (int minor = -before; opacity > 0. && minor <= after; minor++)
    {
    if (minor % divisions)
      {
      draw(ticks.front() + minor * minorStep, false, opacity);
      }
    }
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
          (!this->Axes[axis].Labels.empty() && this->Axes[axis].EdgeU == endU && this->Axes[axis].EdgeV == endV))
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
  const View lastView = {{{this->ViewSize[0], this->ViewSize[1]}}, this->PixelScale, this->NumberOfBuilds,
                         {this->Axes[0], this->Axes[1], this->Axes[2]}};
  this->ViewSize[0] = size[0];
  this->ViewSize[1] = size[1];
  vtkRenderWindow* renderWindow = renderer->GetRenderWindow();
  this->PixelScale = renderWindow && renderWindow->GetDPI() > 0 ? std::max(0.25, renderWindow->GetDPI() / 72.) : 1.;
  // a picture of the view, with another size, does not change the labels on
  // the screen
  if (!sameSize || this->PixelScale != lastView.Scale)
    {
    if (this->OtherView.Size[0] == size[0] && this->OtherView.Size[1] == size[1] &&
        this->OtherView.Scale == this->PixelScale && this->OtherView.Build == this->NumberOfBuilds)
      {
      for (int axis = 0; axis < 3; axis++)
        {
        static_cast<AxisMemory&>(this->Axes[axis]) = this->OtherView.Axes[axis];
        }
      }
    this->OtherView = lastView;
    }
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
  int previousEdges[3] = {-1, -1, -1};
  for (int axis = 0; axis < 3; axis++)
    {
    previousEdges[axis] = this->Axes[axis].PreferredEdge;
    this->ChooseEdge(axis, center);
    }
  for (int axis = 0; axis < 3; axis++)
    {
    this->ChooseInnerEdge(axis, previousEdges[axis]);
    this->PlaceEdge(axis, center);
    }
  for (int axis = 0; axis < 3; axis++)
    {
    this->PlaceLetters(axis);
    }
  for (int pass = 0; pass < 2; pass++)
    {
    for (int first = 0; first < 2; first++)
      {
      if (this->Axes[this->Order[first + 1]].Length < HOLD_ORDER * this->Axes[this->Order[first]].Length)
        {
        std::swap(this->Order[first], this->Order[first + 1]);
        }
      }
    }
  for (int axis : this->Order)
    {
    this->PlaceLabels(renderer, axis);
    }
  for (int axis = 0; axis < 3; axis++)
    {
    this->PlaceTitle(axis);
    }
  if (this->GridBuild != this->NumberOfBuilds)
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
int vtkMRMLAstroThreeDAxesDisplayableManager::GetNumberOfTicks(int axisIndex)
{
  return axisIndex < 0 || axisIndex > 2 ? 0 : static_cast<int>(this->Internal->Axes[axisIndex].Ticks.Values.size());
}

//---------------------------------------------------------------------------
int vtkMRMLAstroThreeDAxesDisplayableManager::GetNumberOfTicksOnEdge(int axisIndex)
{
  return axisIndex < 0 || axisIndex > 2 ? 0 : this->Internal->Axes[axisIndex].NumberOfTicksOnEdge;
}

//---------------------------------------------------------------------------
std::string vtkMRMLAstroThreeDAxesDisplayableManager::GetTitle(int axisIndex)
{
  if (axisIndex < 0 || axisIndex > 2)
    {
    return std::string();
    }
  const auto& axis = this->Internal->Axes[axisIndex];
  return axis.Labels.empty() ? std::string() : axis.Title;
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
