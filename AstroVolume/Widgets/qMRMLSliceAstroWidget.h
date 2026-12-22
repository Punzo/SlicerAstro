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

#ifndef __qMRMLSliceAstroWidget_h
#define __qMRMLSliceAstroWidget_h


// qMRMLWidget includes
#include "qMRMLSliceWidget.h"

// AstroVolume includes
#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class qMRMLSliceAstroWidgetPrivate;
class qMRMLSliceAstroControllerWidget;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// The slice widget of Slicer with the controller of SlicerAstro.
///
/// It is not a Qt class of its own (no macro of the meta-object system) on
/// purpose: its Qt class name stays "qMRMLSliceWidget".
/// The Python effects of the Segment Editor (Draw, Islands, Level tracing,
/// Threshold; also those of other extensions) compare this name with the one
/// of the view, and ignore the mouse in a view with another name.
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qMRMLSliceAstroWidget
    : public qMRMLSliceWidget
{
public:
  /// Superclass typedef
  typedef qMRMLSliceWidget Superclass;

  /// Constructors
  explicit qMRMLSliceAstroWidget(QWidget* parent = 0);
  virtual ~qMRMLSliceAstroWidget();

protected:
  qMRMLSliceAstroWidget(qMRMLSliceAstroWidgetPrivate* pimpl, QWidget* parent = 0);

private:
  Q_DECLARE_PRIVATE(qMRMLSliceAstroWidget);
  Q_DISABLE_COPY(qMRMLSliceAstroWidget);
};

#endif
