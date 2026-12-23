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

#ifndef __qSlicerAstroAxes3DButton_h
#define __qSlicerAstroAxes3DButton_h

// Qt includes
#include <QToolButton>

// CTK includes
#include <ctkVTKObject.h>

// VTK includes
#include <vtkWeakPointer.h>

// STD includes
#include <vector>

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class vtkMRMLAbstractViewNode;
class vtkMRMLDisplayableNode;
class vtkMRMLNode;
class vtkMRMLScene;

/// \brief Toggle of the coordinate axes (WCS) of a 3D view: grid, ticks and
/// labels around the cube shown in the view
/// (vtkMRMLAstroThreeDAxesDisplayableManager).
///
/// The one implementation of this control: SlicerAstro adds it to the bar of
/// the 3D view controllers of Slicer, and the AstroWorkbench to its 3D view
/// bars. As in the slice views the axes are the ruler of the view: the button
/// sets the ruler type of the view node (none or thin; a thick ruler is shown
/// as on). It is disabled, the tooltip saying why, when no cube with a WCS is
/// shown in the view; it follows the scene (cubes added or removed, volume
/// rendering shown or hidden).
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroAxes3DButton
  : public QToolButton
{
  Q_OBJECT
  QVTK_OBJECT
  /// Theme colour token of the icon (default "muted"; the AstroWorkbench
  /// bars use "view-subtle"), kept when the theme changes
  Q_PROPERTY(QString iconColorToken READ iconColorToken WRITE setIconColorToken)

public:
  explicit qSlicerAstroAxes3DButton(QWidget* parent = nullptr);
  ~qSlicerAstroAxes3DButton() override;

  Q_INVOKABLE vtkMRMLAbstractViewNode* mrmlViewNode() const;

  QString iconColorToken() const;
  void setIconColorToken(const QString& token);

public slots:
  /// The 3D view node whose axes the button shows or hides
  void setMRMLViewNode(vtkMRMLNode* viewNode);

  /// Checked and enabled states and tooltip from the view node and the cubes
  /// rendered in the view
  void updateFromMRML();

protected slots:
  /// The cubes of the scene observed again (a node added or removed)
  void onSceneChanged();
  void onToggled(bool checked);
  void updateIcon();

protected:
  /// The tooltip is updated when it is shown (the cubes rendered in the view
  /// change without the view node)
  bool event(QEvent* event) override;

private:
  /// Observe the scene of the view node, its cubes and masks
  void updateObservations();

  vtkWeakPointer<vtkMRMLAbstractViewNode> ViewNode;
  vtkWeakPointer<vtkMRMLScene> ObservedScene;
  std::vector<vtkWeakPointer<vtkMRMLDisplayableNode>> ObservedNodes;
  QString IconColorToken{"muted"};
};

#endif
