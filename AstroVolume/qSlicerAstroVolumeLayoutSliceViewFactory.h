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

#ifndef __qSlicerAstroVolumeLayoutSliceViewFactory_h
#define __qSlicerAstroVolumeLayoutSliceViewFactory_h

// SlicerQt includes
#include "qMRMLLayoutManager.h"
#include "qMRMLLayoutManager_p.h"

// VTK includes
#include <vtkWeakPointer.h>

#include "qSlicerAstroVolumeModuleExport.h"

class qMRMLSliceView;
class qSlicerAstroVolumeLayoutSliceViewFactoryPrivate;

/// \ingroup SlicerAstro_QtModules_AstroVolume
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_EXPORT qSlicerAstroVolumeLayoutSliceViewFactory
 : public qMRMLLayoutSliceViewFactory
{
  Q_OBJECT
public:
  typedef qMRMLLayoutSliceViewFactory Superclass;
  qSlicerAstroVolumeLayoutSliceViewFactory(QObject* parent);
  virtual ~qSlicerAstroVolumeLayoutSliceViewFactory();

  /// Return the class name
  virtual QString viewClassName()const;

  /// The WCS axes of SlicerAstro (vtkMRMLAstroTwoDAxesDisplayableManager)
  /// replace the ruler of Slicer in the slice views and are controlled by the
  /// same ruler settings of the view. Unregister the Slicer ruler displayable
  /// manager (every new slice view registers it again) and remove the marker
  /// renderers that its instances leave in the slice views of \a layoutManager.
  static void removeSlicerRulers(qMRMLLayoutManager* layoutManager);

  /// Remove the marker renderers left by the Slicer ruler displayable manager.
  static void removeSlicerRulerRenderers(qMRMLSliceView* sliceView);

protected:

  /// Create and return the widget associated with the MRML view node
  virtual QWidget* createViewFromNode(vtkMRMLAbstractViewNode* viewNode);

  /// Delete the MRML view node
  virtual void deleteView(vtkMRMLAbstractViewNode* viewNode);

private:
  Q_DECLARE_PRIVATE(qSlicerAstroVolumeLayoutSliceViewFactory);
  Q_DISABLE_COPY(qSlicerAstroVolumeLayoutSliceViewFactory);
};

#endif
