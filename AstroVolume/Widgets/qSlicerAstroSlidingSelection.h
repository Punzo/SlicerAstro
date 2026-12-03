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

#ifndef __qSlicerAstroSlidingSelection_h
#define __qSlicerAstroSlidingSelection_h

// Qt includes
#include <QPointer>
#include <QRectF>
#include <QSet>
#include <QWidget>

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class QAbstractButton;
class QButtonGroup;
class QVariantAnimation;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// The selection of an exclusive group of buttons (segmented controls, tabs,
/// the tools of a toolbar, the rail) drawn under the buttons, as their
/// checked background: it slides from one button to the next, its leading
/// edge first, the trailing one catching up. Styles (the colours of the
/// checked buttons of the theme): "segmented", "toolbar", "rail", "tab".
/// The buttons must have the same parent. Immediate when the animations are
/// off (qSlicerAstroAnimation).
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroSlidingSelection : public QWidget
{
  Q_OBJECT

public:
  /// The selection of the group (made once; nullptr without buttons)
  static qSlicerAstroSlidingSelection* attach(QButtonGroup* group, const QString& style);
  ~qSlicerAstroSlidingSelection() override;

  /// The button the selection is under (nullptr: none checked)
  QAbstractButton* currentButton() const;
  /// Sliding from a button to another
  bool isSliding() const;

protected:
  qSlicerAstroSlidingSelection(QButtonGroup* group, const QString& style, QWidget* parent);
  void paintEvent(QPaintEvent* event) override;
  bool eventFilter(QObject* object, QEvent* event) override;

  /// Buttons added to the group since: marked and observed
  void trackButtons();
  /// Under the checked button (sliding there when animate)
  void follow(bool animate);
  QRectF targetRect() const;
  void setCurrentRect(const QRectF& rect);

  QPointer<QButtonGroup> Group;
  QString Style;
  QSet<QAbstractButton*> Tracked;
  QPointer<QAbstractButton> Current;
  QRectF Start;
  QRectF Rect;
  QVariantAnimation* Animation{nullptr};
};

#endif
