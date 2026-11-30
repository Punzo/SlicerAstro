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

#ifndef __qSlicerAstroRowMenuButton_h
#define __qSlicerAstroRowMenuButton_h

// Qt includes
#include <QPersistentModelIndex>
#include <QPointer>
#include <QToolButton>

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class QAbstractItemView;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// The "⋯" button of a list that has a right-click menu: shown on the row
/// under the mouse (on its right), it opens the menu of that row, the same
/// as a right-click (the row is selected first, if it is not).
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroRowMenuButton : public QToolButton
{
  Q_OBJECT

public:
  /// The button of a list (one per list)
  static qSlicerAstroRowMenuButton* attach(QAbstractItemView* view);

  /// The row the button is shown on (invalid: hidden)
  Q_INVOKABLE QModelIndex row() const;
  /// Show the button on a row (as when the mouse is over it)
  Q_INVOKABLE void showOnRow(const QModelIndex& index);
  /// Open the menu of the row (the click)
  Q_INVOKABLE void openMenu();

protected:
  explicit qSlicerAstroRowMenuButton(QAbstractItemView* view);
  bool eventFilter(QObject* watched, QEvent* event) override;
  void hideButton();

  QPointer<QAbstractItemView> View;
  QPersistentModelIndex Row;
};

#endif
