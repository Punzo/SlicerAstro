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

#ifndef __qSlicerAstroSegmentEditor_h
#define __qSlicerAstroSegmentEditor_h

// Qt includes
#include <QFrame>

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class qSlicerAstroSegmentEditorPrivate;
class vtkMRMLNode;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// A segment of a mask edited inline, under the list of the segments (no
/// dialog): its name, its astronomical type (the types of the SlicerAstro
/// terminology, by category, with their colours) and its colour (the
/// palette, inline). Apply writes them to the segment.
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroSegmentEditor : public QFrame
{
  Q_OBJECT

public:
  explicit qSlicerAstroSegmentEditor(QWidget* parent = nullptr);
  ~qSlicerAstroSegmentEditor() override;

  /// The segment shown (segmentation node and segment ID)
  Q_INVOKABLE bool setSegment(vtkMRMLNode* segmentationNode, const QString& segmentID);
  Q_INVOKABLE QString segmentID() const;
  Q_INVOKABLE QString segmentName() const;
  Q_INVOKABLE QColor color() const;
  /// Terminology entry of the chosen type (empty: none)
  Q_INVOKABLE QString terminology() const;
  /// Index of the chosen type in the colour table of the terminology (-1: none)
  Q_INVOKABLE int typeIndex() const;
  Q_INVOKABLE void setTypeIndex(int index);
  Q_INVOKABLE void setSegmentName(const QString& name);

public slots:
  void setColor(const QColor& color);
  /// Writes the name, the type and the colour to the segment (applied())
  bool apply();
  /// Closes the editor without changes (cancelled())
  void cancel();

signals:
  void applied(const QString& segmentID);
  void cancelled();

protected slots:
  void onTypeChanged();

protected:
  QScopedPointer<qSlicerAstroSegmentEditorPrivate> d_ptr;

private:
  Q_DECLARE_PRIVATE(qSlicerAstroSegmentEditor);
  Q_DISABLE_COPY(qSlicerAstroSegmentEditor);
};

#endif
