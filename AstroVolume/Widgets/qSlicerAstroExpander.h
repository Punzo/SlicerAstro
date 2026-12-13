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

#ifndef __qSlicerAstroExpander_h
#define __qSlicerAstroExpander_h

// Qt includes
#include <QPointer>
#include <QWidget>

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class QVariantAnimation;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// A container that opens and closes over its widget: the widget keeps its
/// full size and is revealed (clipped while it slides), the content below
/// moves with it. Immediate when the animations are off
/// (qSlicerAstroAnimation) or the window is not shown.
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroExpander : public QWidget
{
  Q_OBJECT
  Q_PROPERTY(bool expanded READ isExpanded WRITE setExpanded)

public:
  explicit qSlicerAstroExpander(QWidget* parent = nullptr);
  ~qSlicerAstroExpander() override;

  /// The widget shown (made a child of the container)
  void setWidget(QWidget* widget);
  QWidget* widget() const;

  /// Open (its state changes at once; the slide follows)
  bool isExpanded() const;
  /// Sliding open or closed
  bool isMoving() const;

  QSize sizeHint() const override;
  QSize minimumSizeHint() const override;
  bool hasHeightForWidth() const override;
  int heightForWidth(int width) const override;

public slots:
  void setExpanded(bool expanded);
  void setExpanded(bool expanded, bool animate);

protected:
  void resizeEvent(QResizeEvent* event) override;
  bool eventFilter(QObject* object, QEvent* event) override;
  /// The height of the widget at this width
  int fullHeight(int width) const;
  void setOpening(double opening);
  void placeWidget();
  /// The widgets above (folds, expanders, the page of a scroll area) take
  /// the new height at once, not when their posted layout requests come:
  /// no frame painted with the old sizes, where the layouts squeeze the
  /// sections (the page jumps, a header is clipped)
  void syncAncestors();

  QPointer<QWidget> Widget;
  bool Expanded{false};
  /// 0 (closed) to 1 (open)
  double Opening{0.};
  QVariantAnimation* Animation{nullptr};
};

#endif
