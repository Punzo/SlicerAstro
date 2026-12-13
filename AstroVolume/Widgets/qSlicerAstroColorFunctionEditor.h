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

#ifndef __qSlicerAstroColorFunctionEditor_h
#define __qSlicerAstroColorFunctionEditor_h

// Qt includes
#include <QColor>
#include <QScopedPointer>
#include <QString>
#include <QWidget>

// CTK includes
#include <ctkVTKObject.h>

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class ctkVTKScalarsToColorsView;
class qSlicerAstroColorFunctionEditorPrivate;
class vtkMRMLNode;
class vtkObject;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// Editor of the 3D color function of a cube (the copy of its preset in
/// its volume property): the opacity curve over the data values, filled with
/// the colours, and the colour strip, both with points to drag, add (click)
/// and remove (Delete); the values in units of the noise σ on the axis; the
/// selected point with its value, opacity or colour (an inline picker, no
/// dialog). The visible range follows the points. edited() when the user
/// changed the function here (the volume is then marked as edited by hand,
/// vtkSlicerAstroVolumeLogic::SetColorFunctionEdited).
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroColorFunctionEditor : public QWidget
{
  Q_OBJECT
  QVTK_OBJECT

public:
  explicit qSlicerAstroColorFunctionEditor(QWidget* parent = nullptr);
  ~qSlicerAstroColorFunctionEditor() override;

  /// The charts (opacity curve, colour strip)
  Q_INVOKABLE ctkVTKScalarsToColorsView* opacityView() const;
  Q_INVOKABLE ctkVTKScalarsToColorsView* colorView() const;

  /// The selected point: its function ("opacity", "color" or empty) and
  /// index
  Q_INVOKABLE QString currentFunction() const;
  Q_INVOKABLE int currentPoint() const;
  /// Number of points of a function ("opacity" or "color")
  Q_INVOKABLE int pointCount(const QString& function) const;
  /// Visible data range of the charts (minimum, maximum)
  Q_INVOKABLE QList<double> visibleRange() const;
  /// Labels of the ticks of the value axis (e.g. "3σ")
  Q_INVOKABLE QStringList tickLabels() const;
  /// Text of the readout of the selected point
  Q_INVOKABLE QString pointText() const;

public slots:
  /// The cube (nullptr: the editor is empty)
  void setVolumeNode(vtkMRMLNode* node);
  /// Select a point of a function ("opacity" or "color"; -1: none)
  void selectPoint(const QString& function, int index);
  /// Value, opacity and colour of the selected point (an edit by hand)
  void setCurrentPointValue(double value);
  void setCurrentPointOpacity(double opacity);
  void setCurrentPointColor(const QColor& color);
  /// Remove the selected point (not the first and last ones)
  void removeCurrentPoint();
  /// The visible range fitted to the points of the functions
  void fitRange();
  /// Update from the volume property (functions, range, readouts)
  void updateFromProperty();

signals:
  /// The user changed the color function here
  void edited();

protected slots:
  void onPropertyModified();
  void onCurrentPointChanged(vtkObject* caller);
  void onPointsEdited(vtkObject* caller);
  void applyTheme();
  void updateTickLabels();

protected:
  bool eventFilter(QObject* object, QEvent* event) override;

  QScopedPointer<qSlicerAstroColorFunctionEditorPrivate> d_ptr;

private:
  Q_DECLARE_PRIVATE(qSlicerAstroColorFunctionEditor);
  Q_DISABLE_COPY(qSlicerAstroColorFunctionEditor);
};

#endif
