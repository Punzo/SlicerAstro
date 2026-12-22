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

#ifndef __qSlicerAstroFileLoaderBar_h
#define __qSlicerAstroFileLoaderBar_h

// Qt includes
#include <QScopedPointer>
#include <QWidget>

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class qSlicerAstroFileLoader;
class qSlicerAstroFileLoaderBarPrivate;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// The files loaded and saved in the background (qSlicerAstroFileLoader) in the
/// status bar of 3D Slicer: the current one with its progress and Cancel, and
/// the last one that failed with the reason, until it is closed. Hidden when
/// there is nothing to show. (The Workbench has cards in its list of the
/// datasets, and hides this status bar.)
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroFileLoaderBar : public QWidget
{
  Q_OBJECT
public:
  typedef QWidget Superclass;
  explicit qSlicerAstroFileLoaderBar(qSlicerAstroFileLoader* loader, QWidget* parent = nullptr);
  ~qSlicerAstroFileLoaderBar() override;

protected slots:
  void updateJobs();
  void updateProgress(int id, double progress);

protected:
  QScopedPointer<qSlicerAstroFileLoaderBarPrivate> d_ptr;

private:
  Q_DECLARE_PRIVATE(qSlicerAstroFileLoaderBar);
  Q_DISABLE_COPY(qSlicerAstroFileLoaderBar);
};

#endif
