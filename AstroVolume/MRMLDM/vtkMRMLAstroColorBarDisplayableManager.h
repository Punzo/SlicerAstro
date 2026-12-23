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

#ifndef __vtkMRMLAstroColorBarDisplayableManager_h
#define __vtkMRMLAstroColorBarDisplayableManager_h

// MRMLDisplayableManager includes
#include "vtkMRMLAbstractDisplayableManager.h"
#include <vtkSlicerAstroVolumeModuleMRMLDisplayableManagerExport.h>

// STD includes
#include <string>

/// \brief Displayable manager of the 2D and 3D views: the colour bar.
///
/// The colours of the data shown with their values, at the right side of the
/// view. In a slice view: the colour table of the volume over its window (the
/// foreground volume if its opacity is larger than 0.5, otherwise the
/// background one). In a 3D view: the colour function of the volume rendering
/// (of the active volume if there are several), from the first value that is
/// not transparent to the last change of the colours. The values beyond the ends
/// have the colours of the ends.
///
/// The values are round numbers with at least three digits, in the unit of the
/// data (BUNIT) with the prefix that suits them (0.0004 Jy/beam: 0.400
/// mJy/beam). The bar and its texts have a size in points: as large in a
/// figure or on a screen of high resolution; the length of the bar follows the
/// height of the view.
///
/// Shown when the attribute GetVisibleAttributeName() of the view node is "on".
class VTK_MRMLDISPLAYABLEMANAGER_ASTRO_EXPORT vtkMRMLAstroColorBarDisplayableManager
  : public vtkMRMLAbstractDisplayableManager
{
  friend class vtkAstroColorBarRendererObserver;

public:
  static vtkMRMLAstroColorBarDisplayableManager* New();
  vtkTypeMacro(vtkMRMLAstroColorBarDisplayableManager, vtkMRMLAbstractDisplayableManager);
  void PrintSelf(ostream& os, vtkIndent indent) override;

  /// Attribute of a view node: "on" to show the colour bar
  static const char* GetVisibleAttributeName() { return "SlicerAstro.ColorBar"; }

  /// The unit and the factor of the values for a range of values in a unit of
  /// the data, e.g. "mJy/beam" and 1000 for a maximum of 0.02 JY/BEAM
  static std::string GetDisplayUnit(const std::string& unit, double minimum, double maximum, double& factor);

  /// \name State of the last render
  //@{
  bool IsShown();
  /// The unit as shown (empty: not shown, or data without a unit)
  std::string GetTitle();
  /// The values as shown, from the lowest one, separated by "|"
  std::string GetLabels();
  /// Number of the ticks between the values, without a number
  int GetNumberOfMinorTicks();
  /// Left, right, bottom and top side of the bar with its texts, in pixels of
  /// the view
  void GetBounds(double bounds[4]);
  //@}

protected:
  vtkMRMLAstroColorBarDisplayableManager();
  ~vtkMRMLAstroColorBarDisplayableManager() override;

  void Create() override;
  void OnMRMLDisplayableNodeModifiedEvent(vtkObject* caller) override;

  /// Before each render of the view
  void UpdateFromRenderer();

private:
  vtkMRMLAstroColorBarDisplayableManager(const vtkMRMLAstroColorBarDisplayableManager&) = delete;
  void operator=(const vtkMRMLAstroColorBarDisplayableManager&) = delete;

  class vtkInternal;
  vtkInternal* Internal;
};

#endif
