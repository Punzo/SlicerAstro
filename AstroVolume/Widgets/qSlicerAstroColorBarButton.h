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

#ifndef __qSlicerAstroColorBarButton_h
#define __qSlicerAstroColorBarButton_h

// Qt includes
#include <QToolButton>

// CTK includes
#include <ctkVTKObject.h>

// VTK includes
#include <vtkWeakPointer.h>

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class vtkMRMLAbstractViewNode;
class vtkMRMLNode;

/// \brief Shows or hides the colour bar of a 2D or 3D view
/// (vtkMRMLAstroColorBarDisplayableManager).
///
/// The one implementation of this control: SlicerAstro adds it to the bars of
/// the 2D and 3D view controllers of Slicer, and the AstroWorkbench to its
/// view bars.
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroColorBarButton
  : public QToolButton
{
  Q_OBJECT
  QVTK_OBJECT
  /// Theme colour token of the icon (default "muted"; the AstroWorkbench
  /// bars use "view-subtle"), kept when the theme changes
  Q_PROPERTY(QString iconColorToken READ iconColorToken WRITE setIconColorToken)

public:
  explicit qSlicerAstroColorBarButton(QWidget* parent = nullptr);
  ~qSlicerAstroColorBarButton() override;

  Q_INVOKABLE vtkMRMLAbstractViewNode* mrmlViewNode() const;

  QString iconColorToken() const;
  void setIconColorToken(const QString& token);

public slots:
  /// The slice node or 3D view node whose colour bar the button shows or hides
  void setMRMLViewNode(vtkMRMLNode* viewNode);

protected slots:
  void updateFromMRML();
  void onToggled(bool checked);
  void updateIcon();

private:
  vtkWeakPointer<vtkMRMLAbstractViewNode> ViewNode;
  QString IconColorToken{"muted"};
};

#endif
