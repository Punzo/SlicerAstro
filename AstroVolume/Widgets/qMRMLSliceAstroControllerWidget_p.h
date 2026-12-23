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

#ifndef __qMRMLSliceAstroControllerWidget_p_h
#define __qMRMLSliceAstroControllerWidget_p_h

//
//  W A R N I N G
//  -------------
//
// This file is not part of the Slicer API.  It exists purely as an
// implementation detail.  This header file may change from version to
// version without notice, or even be removed.
//
// We mean it.
//

// CTK includes
#include <ctkPimpl.h>
#include <ctkVTKObject.h>

// qMRML includes
#include "qMRMLSliceAstroControllerWidget.h"
#include "qMRMLSliceControllerWidget_p.h"

// Qt includes
#include <QLabel>
#include <QToolButton>

// vtk includes
#include <vtkCollection.h>
#include <vtkSmartPointer.h>

#include <vtkWeakPointer.h>

class qSlicerAstroColorBarButton;
class qSlicerApplication;
class vtkMRMLVolumeNode;

//-----------------------------------------------------------------------------
class qMRMLSliceAstroControllerWidgetPrivate
  : public qMRMLSliceControllerWidgetPrivate
{
  Q_OBJECT
  QVTK_OBJECT
  Q_DECLARE_PUBLIC(qMRMLSliceAstroControllerWidget);

public slots:
  /// Update widget state using the associated MRML slice node
  void updateAstroWidgetFromMRMLSliceNode();

  /// Beam button shown in the views of the sky plane (XY), enabled when the
  /// data shown have a beam (vtkMRMLAstroVolumeNode::GetBeamUnavailableReason,
  /// the reason in the tooltip otherwise). Updated when the layers of the
  /// view change and when a volume shown changes (e.g. a beam entered in the
  /// Info section).
  void updateBeamButton();

protected slots:
  void onBeamToggled(bool toggled);
  /// Themed icon of the beam button (follows the dark or light theme)
  void updateBeamIcon();

protected:
  void onMRMLSelectionNodeModified(vtkObject* sender);

public:
  typedef qMRMLSliceControllerWidgetPrivate Superclass;
  qMRMLSliceAstroControllerWidgetPrivate(qMRMLSliceAstroControllerWidget& object);
  virtual ~qMRMLSliceAstroControllerWidgetPrivate();

  virtual void init();

  QLabel*      WCSDisplay;
  QToolButton* BeamButton;
  qSlicerAstroColorBarButton* ColorBarButton{nullptr};
  vtkWeakPointer<vtkMRMLSliceLogic> BeamObservedSliceLogic;
  /// Background and foreground volumes of the view (their beam keywords)
  vtkWeakPointer<vtkMRMLVolumeNode> BeamObservedVolumes[2];

  qSlicerApplication* app;
  vtkSmartPointer<vtkCollection> col;
  vtkSmartPointer<vtkMRMLSliceLogic> sliceLogic;
};

#endif

