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

#ifndef __qSlicerAstroSegmentsTableStyler_h
#define __qSlicerAstroSegmentsTableStyler_h

// Qt includes
#include <QObject>
#include <QPointer>

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class qMRMLSegmentsTableView;
class qSlicerAstroSegmentEditor;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// The look of a segment list of SlicerAstro (Masks section, module panels
/// with a mask input) on Slicer's qMRMLSegmentsTableView: a plain list
/// (visibility, colour, name: no header, opacity or status columns), the
/// eye icons of the theme, and the colour swatch opening the segment dialog
/// of SlicerAstro (name, type, colour). Owned by the table.
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroSegmentsTableStyler : public QObject
{
  Q_OBJECT

public:
  explicit qSlicerAstroSegmentsTableStyler(qMRMLSegmentsTableView* table);
  ~qSlicerAstroSegmentsTableStyler() override;

  /// Styles a table (once): returns its styler
  Q_INVOKABLE static qSlicerAstroSegmentsTableStyler* styleTable(qMRMLSegmentsTableView* table);

signals:
  /// A segment was changed with the segment dialog
  void segmentEdited(const QString& segmentID);
  /// The rows have the look of SlicerAstro (after updateRows())
  void rowsUpdated();

public slots:
  /// The icons of the rows after the table set Slicer's ones: scheduleUpdate()
  /// makes one update for all the changes signalled until then
  void scheduleUpdate();
  void updateRows();
  /// The name, type and colour of a segment edited inline, under the list
  /// (segmentEdited() when applied); false if the segment is not found
  bool editSegment(const QString& segmentID);

  /// The inline editor of the segments (under the list; created at the first
  /// edit)
  Q_INVOKABLE qSlicerAstroSegmentEditor* segmentEditor() const;

protected:
  qMRMLSegmentsTableView* Table{nullptr};
  QPointer<qSlicerAstroSegmentEditor> Editor;
  bool UpdateScheduled{false};
};

#endif
