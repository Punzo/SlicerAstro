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

#ifndef __qMRMLSliceAstroWidget_p_h
#define __qMRMLSliceAstroWidget_p_h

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
#include "qMRMLSliceAstroWidget.h"
#include "qMRMLSliceWidget_p.h"
#include "qMRMLSliceAstroControllerWidget.h"

// VTK include
#include <vtkSmartPointer.h>

//-----------------------------------------------------------------------------
class qMRMLSliceAstroWidgetPrivate
  : public qMRMLSliceWidgetPrivate
{
  Q_OBJECT
  QVTK_OBJECT
  Q_DECLARE_PUBLIC(qMRMLSliceAstroWidget);

public:
  typedef qMRMLSliceWidgetPrivate Superclass;
  qMRMLSliceAstroWidgetPrivate(qMRMLSliceAstroWidget& object);
  virtual ~qMRMLSliceAstroWidgetPrivate();

  void init();

public slots:
  /// New size of the slice view. Slicer keeps the height of the field of view
  /// and sets its width for square pixels; the view of a dataset expanded to
  /// the view (FitSlices, e.g. a PV diagram), whose pixels are not square,
  /// keeps its field of view instead: it stays expanded, and zoomed as it was.
  void setSliceViewSize(const QSize& size);
  void resetSliceViewSize();
};

#endif
