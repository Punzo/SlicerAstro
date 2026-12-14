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

#ifndef __qSlicerAstroDatasetCard_h
#define __qSlicerAstroDatasetCard_h

// Qt includes
#include <QFrame>
#include <QPixmap>
#include <QStringList>

// CTK includes
#include <ctkVTKObject.h>

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class QLabel;
class QToolButton;
class QVBoxLayout;
class qSlicerAstroDatasetCardHeader;
class vtkMRMLVolumeNode;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// Card of a dataset in the Datasets drawer of the Workbench: preview
/// computed from the data (moment-0 map of a cube), name, dimensions and
/// unit, integrated spectrum, chips (beam, channel width, line) and, for the
/// active dataset, its derived products (lineage). The kind of the dataset
/// (cube, image, mask, catalogue...) selects how it is drawn.
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroDatasetCard
  : public QFrame
{
  Q_OBJECT
  QVTK_OBJECT
  Q_PROPERTY(bool active READ isActive WRITE setActive)
  Q_PROPERTY(QString kind READ kind WRITE setKind)
  Q_PROPERTY(QStringList chips READ chips WRITE setChips)
  Q_PROPERTY(bool productsExpanded READ productsExpanded WRITE setProductsExpanded)

public:
  explicit qSlicerAstroDatasetCard(QWidget* parent = nullptr);
  ~qSlicerAstroDatasetCard() override;

  Q_INVOKABLE vtkMRMLVolumeNode* volume() const;
  Q_INVOKABLE QString volumeID() const;

  bool isActive() const;
  /// "cube", "image", "mask", "catalogue" (later: "particles", "grid")
  QString kind() const;
  void setKind(const QString& kind);
  QStringList chips() const;
  void setChips(const QStringList& chips);

  /// Derived products listed under the active card (lineage)
  Q_INVOKABLE void clearProducts();
  /// The products listed below the card: by default on the active card
  /// only; the arrow of the card shows or hides them (also on a card that
  /// is not active), and then they stay so (productsToggled)
  bool productsExpanded() const;
  Q_INVOKABLE void setProductsExpanded(bool expanded);
  /// Back to the default (the products of the active card only)
  Q_INVOKABLE void resetProductsExpanded();
  /// True if the arrow chose (setProductsExpanded), false if by default
  Q_INVOKABLE bool isProductsExpandedChosen() const;
  Q_INVOKABLE QToolButton* productsButton() const;
  /// The products shown or hidden (the arrow, the badge of their number)
  Q_INVOKABLE void toggleProducts();
  Q_INVOKABLE void addProduct(const QString& id, const QString& name, const QString& detail,
                              const QString& iconName);
  /// A product of a product (depth > 0, made from parentName): indented
  /// under its parent, named without the name of the parent
  Q_INVOKABLE void addProduct(const QString& id, const QString& name, const QString& detail,
                              const QString& iconName, const QString& parentName, int depth);
  Q_INVOKABLE int productCount() const;
  /// Where the dataset or a product is shown: a dot at the end of its row,
  /// amber in the active view, green in another view
  enum ShownState
  {
    ShownNowhere = 0,
    ShownInAView = 1,
    ShownInActiveView = 2
  };
  Q_ENUM(ShownState)
  Q_INVOKABLE void setShown(int state);
  Q_INVOKABLE int shownState() const;
  Q_INVOKABLE void setProductShown(const QString& id, int state);
  Q_INVOKABLE int productShownState(const QString& id) const;
  Q_INVOKABLE bool isProductShown(const QString& id) const;
  /// The image of the dataset or of a product dragged to a view: the
  /// preview of data, the icon of their row on a tile for a mask, a
  /// catalogue, contours, a profile
  Q_INVOKABLE QPixmap dragPixmap(const QString& nodeID) const;
  /// Right-click on a product: Rename (inline, in its row: Enter renames,
  /// Escape cancels; productRenameRequested) and Delete (confirmed inline
  /// below its row; productDeleteRequested)
  Q_INVOKABLE void startProductRename(const QString& id);
  Q_INVOKABLE void requestProductDelete(const QString& id);
  /// The rename field or the delete confirmation closed (nothing done)
  Q_INVOKABLE void cancelProductEdits();
  /// Delete button of the card (emits deleteRequested)
  Q_INVOKABLE QToolButton* deleteButton() const;

  /// Toggle chips of the card (e.g. "HI contours · NGC2403"), below the
  /// chips: actionChipToggled(id, checked) when clicked
  Q_INVOKABLE void clearActionChips();
  Q_INVOKABLE void addActionChip(const QString& id, const QString& text, bool checked,
                                 const QString& iconName = QString(), const QString& toolTip = QString());
  Q_INVOKABLE void setActionChipChecked(const QString& id, bool checked);
  Q_INVOKABLE int actionChipCount() const;

public slots:
  void setVolume(vtkMRMLVolumeNode* volume);
  void setActive(bool active);

signals:
  void clicked();
  void productClicked(const QString& id);
  void productRenameRequested(const QString& id, const QString& name);
  void productDeleteRequested(const QString& id);
  /// The arrow of the card clicked: the products shown or hidden
  void productsToggled(bool expanded);
  void actionChipToggled(const QString& id, bool checked);
  /// The delete button was clicked (the owner removes the dataset)
  void deleteRequested();

protected slots:
  void onVolumeModified();

protected:
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  bool eventFilter(QObject* watched, QEvent* event) override;
  /// Drag of the dataset or of a product to a view
  void startDrag(const QString& nodeID);
  /// The menu of a product (right-click)
  void showProductMenu(const QString& id, const QPoint& globalPosition);
  QToolButton* productButton(const QString& id) const;
  /// The dot shown, amber or green (ShownState)
  static void setDotState(QLabel* dot, int state);
  static int dotState(const QLabel* dot);
  /// The image dragged for a mask, a catalogue, contours, a profile: the
  /// icon of its row on a tile
  static QPixmap productDragPixmap(const QString& iconName, double devicePixelRatio);
  /// Product name elided to the width of its button (detail kept)
  static void elideProductText(QToolButton* button);
  /// The products shown or hidden (productsExpanded), the arrow
  void updateProducts();

  qSlicerAstroDatasetCardHeader* Header;
  QWidget* ChipsRow;
  QWidget* ActionChipsRow;
  QWidget* Products;
  QVBoxLayout* ProductsLayout;
  QToolButton* DeleteButton{nullptr};
  QLabel* ShownDot{nullptr};
  QToolButton* ProductsButton{nullptr};
  /// -1: by default (the active card); 0 or 1: chosen with the arrow
  int ProductsExpanded{-1};
  vtkMRMLVolumeNode* Volume{nullptr};
  QString Kind;
  QStringList Chips;
  QPoint PressPosition;
  bool Pressed{false};
  bool Dragged{false};
};

#endif
