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

#ifndef __vtkMRMLAstroThreeDAxesDisplayableManager_h
#define __vtkMRMLAstroThreeDAxesDisplayableManager_h

// MRMLDisplayableManager includes
#include "vtkMRMLAbstractDisplayableManager.h"
#include <vtkSlicerAstroVolumeModuleMRMLDisplayableManagerExport.h>

// STD includes
#include <array>
#include <string>

class vtkMRMLAbstractViewNode;
class vtkMRMLAstroVolumeNode;

/// \brief Displayable manager of the 3D views: WCS axes of the cube shown.
///
/// The faces of the cube behind the data have a grid of the coordinates
/// (right ascension, declination and velocity, in the display options of the
/// coordinates, also curved), and three edges of the outline have the ticks,
/// their values and the name of the coordinate. The edges are chosen for each
/// orientation of the camera, so that the labels are outside the data. The
/// texts are attached to their edge: they do not move to fit in the view.
///
/// Shown when the ruler of the view node is on (as the axes of the slice
/// views; Slicer has no ruler in the 3D views of SlicerAstro). The size of the
/// labels follows the type of the ruler (thin, thick), the names of the
/// coordinates its colour (yellow: the annotations colour of SlicerAstro);
/// the rest follows the background of the view. The letters of the directions
/// of the view (N, E, S, W) are at the ends of the axes meanwhile.
///
/// Cost: the coordinates, the grid and the texts are computed when the cube,
/// the display options or the density of the ticks change. For each render
/// only the labels are placed. The lines are opaque: translucent ones would
/// need more passes of the volume rendering (depth peeling).
class VTK_MRMLDISPLAYABLEMANAGER_ASTRO_EXPORT vtkMRMLAstroThreeDAxesDisplayableManager
  : public vtkMRMLAbstractDisplayableManager
{
  friend class vtkAstroThreeDAxesRendererUpdateObserver;
  friend class vtkAstroThreeDAxesDisplayObserver;

public:
  static vtkMRMLAstroThreeDAxesDisplayableManager* New();
  vtkTypeMacro(vtkMRMLAstroThreeDAxesDisplayableManager, vtkMRMLAbstractDisplayableManager);
  void PrintSelf(ostream& os, vtkIndent indent) override;

  /// The directions of the sky (N, S, E, W) of a volume along the axes of the
  /// view, from its WCS (any hemisphere, also with flipped or swapped axes),
  /// in the order of the labels of the view node (-x, +x, -y, +y, -z, +z);
  /// the third axis has the quantity shown (display options): -v and +v for
  /// the velocity, f for the frequency, w for the wavelength. The usual ones
  /// (north up, east at the left) without WCS or volume.
  static std::array<std::string, 6> GetSkyLabels(vtkMRMLAstroVolumeNode* volumeNode);
  /// Set them as labels of the axes of a view (it is modified if they change)
  static void SetSkyLabels(vtkMRMLAbstractViewNode* viewNode, const std::array<std::string, 6>& labels);
  /// Attribute of a view node, "on" while a movie of the view is recorded: the
  /// texts are drawn as while the camera moves (each frame may be drawn more
  /// than once)
  static const char* GetRecordingAttributeName() { return "SlicerAstro.Recording"; }

  /// \name State of the last render
  //@{
  /// Labels of an axis of the cube (0, 1, 2) as shown, from its first tick to
  /// the last one, separated by "|" (empty: the axis has no labels)
  std::string GetTickLabels(int axis);
  /// Number of the major ticks of an axis in the whole cube, the same for all
  /// the cameras
  int GetNumberOfTicks(int axis);
  /// Number of them on the edge of the cube with the labels, in the view (the
  /// sky is curved: an edge may not reach the first or the last one)
  int GetNumberOfTicksOnEdge(int axis);
  /// Name of the coordinate of an axis, e.g. "Velocity (km/s)" (empty: the axis
  /// is not shown). An axis shown has always its name and two labels or more
  std::string GetTitle(int axis);
  /// Number of the faces shown with their grid (0: axes not shown)
  int GetNumberOfVisibleFaces();
  /// Number of the lines of the grid on all the faces
  int GetNumberOfGridLines();
  //@}
  /// Times the coordinates were computed (they are not for each render)
  int GetNumberOfBuilds();

protected:
  vtkMRMLAstroThreeDAxesDisplayableManager();
  ~vtkMRMLAstroThreeDAxesDisplayableManager() override;

  void Create() override;

  /// The view node is changed: rendered again (the axes are updated before
  /// the render)
  void OnMRMLDisplayableNodeModifiedEvent(vtkObject* caller) override;

  /// Before each render of the view
  void UpdateFromRenderer();
  /// The display node of the cube is changed
  void UpdateFromDisplayNode();

private:
  vtkMRMLAstroThreeDAxesDisplayableManager(const vtkMRMLAstroThreeDAxesDisplayableManager&) = delete;
  void operator=(const vtkMRMLAstroThreeDAxesDisplayableManager&) = delete;

  class vtkInternal;
  vtkInternal* Internal;
};

#endif
