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

#ifndef __qSlicerAstroContoursSection_h
#define __qSlicerAstroContoursSection_h

// Qt includes
#include <QScopedPointer>
#include <QWidget>

// CTK includes
#include <ctkVTKObject.h>

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class qSlicerAstroContoursSectionPrivate;
class vtkDoubleArray;
class vtkMRMLNode;
class vtkObject;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// Contour levels drawn over an astronomical volume, a reusable section
/// (AstroVolume panel, Workbench): the data of the contours (the volume, or
/// other data reprojected on its sky grid), levels in units of the noise, of
/// HI column density or of the data, colour family, draw, show, smooth,
/// delete, and the contours of each source with their visibility.
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroContoursSection : public QWidget
{
  Q_OBJECT
  QVTK_OBJECT

public:
  explicit qSlicerAstroContoursSection(QWidget* parent = nullptr);
  ~qSlicerAstroContoursSection() override;

  enum LevelUnit { Sigma = 0, ColumnDensity, DataUnit };
  Q_ENUM(LevelUnit);

  /// Text of the last result (levels drawn, or why not)
  Q_INVOKABLE QString status() const;
  /// Channel map (contours of a cube over a 2D image): the channel of the
  /// cube shown over the image (-1: not a channel map)
  Q_INVOKABLE int channel() const;

public slots:
  /// The volume the contours are drawn over (nullptr: none)
  void setVolumeNode(vtkMRMLNode* node);
  /// Data of the contours (nullptr: the volume itself)
  void setSourceNode(vtkMRMLNode* node);
  /// Levels separated by commas, in unit (LevelUnit)
  void setLevels(const QString& levels, int unit);
  /// Draws the levels and returns the number of levels drawn (synchronous,
  /// for scripts and tests)
  int drawContours();
  /// Draws the levels in the background (the Draw button): the user
  /// interface is not blocked, the progress and Cancel are in the Draw
  /// button, the result in status() at the end. False if not started.
  bool startDrawContours();
  void setContoursVisible(bool visible);
  void setContoursSmooth(bool smooth);
  void deleteContours();
  /// Updates the list of the sources and the buttons
  void updateSources();
  /// Channel map: the image is placed at this channel of the cube
  void setChannel(double channel);

protected slots:
  void onSourceChanged(int index);
  void onUnitChanged(int index);
  void onSourceVisibilityToggled(bool visible);
  void onSceneNodeAddedOrRemoved();

protected:
  /// Levels (data units) and colours of the fields; false (status set) if
  /// they are not valid
  bool prepareContours(vtkDoubleArray* levels, vtkDoubleArray* colours);
  /// Status after the contours were drawn
  void showContoursResult(int created);
  QScopedPointer<qSlicerAstroContoursSectionPrivate> d_ptr;

private:
  Q_DECLARE_PRIVATE(qSlicerAstroContoursSection);
  Q_DISABLE_COPY(qSlicerAstroContoursSection);
};

#endif
