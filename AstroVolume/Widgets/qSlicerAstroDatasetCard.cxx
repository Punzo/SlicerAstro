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

// Qt includes
#include <QApplication>
#include <QDrag>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QMimeData>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStyle>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

// VTK includes
#include <vtkCommand.h>
#include <vtkImageData.h>

// MRML includes
#include <vtkMRMLScene.h>
#include <vtkMRMLVolumeNode.h>

#include <algorithm>
#include <cmath>

#include "qSlicerAstroDatasetCard.h"
#include "qSlicerAstroTheme.h"
#include "qSlicerAstroThumbnails.h"
#include "qSlicerAstroViewFrame.h"

//-----------------------------------------------------------------------------
/// Preview, name, dimensions and the integrated spectrum
class qSlicerAstroDatasetCardHeader : public QWidget
{
public:
  explicit qSlicerAstroDatasetCardHeader(QWidget* parent)
    : QWidget(parent)
    {
    this->setAttribute(Qt::WA_TransparentForMouseEvents);
    this->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

  QSize sizeHint() const override
    {
    return QSize(260, 58);
    }

  vtkMRMLVolumeNode* Volume{nullptr};
  bool Active{false};

protected:
  void paintEvent(QPaintEvent* event) override
    {
    Q_UNUSED(event);
    qSlicerAstroTheme* theme = qSlicerAstroTheme::instance();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const int thumbWidth = 76;
    const int thumbHeight = 58;
    if (this->Volume)
      {
      painter.drawPixmap(0, 0, qSlicerAstroThumbnails::instance()->roundedPixmap(
        this->Volume, thumbWidth, thumbHeight, 7., this->devicePixelRatioF()));
      }
    const int x = thumbWidth + 10;
    const int width = this->width() - x;
    QFont titleFont = theme->font("body");
    titleFont.setWeight(QFont::Bold);
    const QFontMetrics titleMetrics(titleFont);
    painter.setFont(titleFont);
    painter.setPen(theme->color("text"));
    // the name on the whole width
    QString name = this->Volume ? QString::fromUtf8(this->Volume->GetName()) : QString();
    name = titleMetrics.elidedText(name, Qt::ElideMiddle, width);
    painter.drawText(QRect(x, 0, width, titleMetrics.height()), Qt::AlignLeft | Qt::AlignVCenter, name);
    // dimensions and unit
    const QFont metaFont = theme->font("monoSmall");
    const QFontMetrics metaMetrics(metaFont);
    painter.setFont(metaFont);
    painter.setPen(theme->color("muted"));
    QString meta;
    vtkImageData* imageData = this->Volume ? this->Volume->GetImageData() : nullptr;
    int dims[3] = {0, 0, 0};
    if (imageData)
      {
      imageData->GetDimensions(dims);
      meta = dims[2] > 1 ? QString::fromUtf8("%1×%2×%3").arg(dims[0]).arg(dims[1]).arg(dims[2]) :
                           QString::fromUtf8("%1×%2").arg(dims[0]).arg(dims[1]);
      const QString unit = qSlicerAstroTheme::displayUnit(
        QString::fromUtf8(this->Volume->GetAttribute("SlicerAstro.BUNIT")));
      if (!unit.isEmpty())
        {
        meta += QString::fromUtf8(" · %1").arg(unit);
        }
      }
    const int metaY = titleMetrics.height() + 2;
    // the active dataset: its card highlighted (no chip: the dot says where
    // it is shown)
    const int metaWidth = width;
    painter.drawText(QRect(x, metaY, metaWidth, metaMetrics.height()), Qt::AlignLeft | Qt::AlignVCenter,
                     metaMetrics.elidedText(meta, Qt::ElideRight, metaWidth));
    // integrated spectrum (cubes)
    const QVector<double> spectrum = this->Volume ?
      qSlicerAstroThumbnails::instance()->integratedSpectrum(this->Volume) : QVector<double>();
    const int sparkTop = metaY + metaMetrics.height() + 3;
    const int sparkHeight = this->height() - sparkTop - 1;
    if (spectrum.size() > 1 && sparkHeight > 4)
      {
      double minimum = 0., maximum = 0.;
      bool first = true;
      for (double value : spectrum)
        {
        if (std::isfinite(value))
          {
          minimum = first ? value : std::min(minimum, value);
          maximum = first ? value : std::max(maximum, value);
          first = false;
          }
        }
      if (maximum > minimum)
        {
        QPainterPath line;
        bool drawing = false;
        for (int k = 0; k < spectrum.size(); k++)
          {
          if (!std::isfinite(spectrum[k]))
            {
            drawing = false;
            continue;
            }
          const QPointF point(x + width * k / double(spectrum.size() - 1),
                              sparkTop + sparkHeight * (1. - (spectrum[k] - minimum) / (maximum - minimum)));
          if (drawing)
            {
            line.lineTo(point);
            }
          else
            {
            line.moveTo(point);
            drawing = true;
            }
          }
        painter.setPen(QPen(theme->color("data"), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(line);
        }
      }
    }
};

//-----------------------------------------------------------------------------
qSlicerAstroDatasetCard::qSlicerAstroDatasetCard(QWidget* parent)
  : QFrame(parent)
  , Header(new qSlicerAstroDatasetCardHeader(this))
  , ChipsRow(new QWidget(this))
  , ActionChipsRow(new QWidget(this))
  , Products(new QWidget(this))
  , ProductsLayout(new QVBoxLayout(this->Products))
  , Kind("cube")
{
  this->setProperty("astroRole", "datasetCard");
  this->setProperty("activeCard", false);
  this->setCursor(Qt::PointingHandCursor);
  this->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  // hover highlight (style sheet :hover)
  this->setAttribute(Qt::WA_Hover, true);
  this->setToolTip(tr("Click: open in the views (the active dataset: its products shown in its place go back "
                      "to it). Drag: show in one view."));
  QVBoxLayout* layout = new QVBoxLayout(this);
  layout->setContentsMargins(10, 10, 10, 10);
  layout->setSpacing(9);
  QHBoxLayout* headerRow = new QHBoxLayout();
  headerRow->setContentsMargins(0, 0, 0, 0);
  headerRow->setSpacing(4);
  headerRow->addWidget(this->Header, 1);
  this->DeleteButton = new QToolButton(this);
  this->DeleteButton->setObjectName("DatasetDelete");
  this->DeleteButton->setProperty("astroRole", "toolbar");
  this->DeleteButton->setAutoRaise(true);
  this->DeleteButton->setIconSize(QSize(15, 15));
  this->DeleteButton->setFixedSize(22, 22);
  this->DeleteButton->setIcon(qSlicerAstroTheme::instance()->icon("trash", "muted"));
  this->DeleteButton->setToolTip(tr("Delete this dataset (and, if chosen, its products) from the scene."));
  this->DeleteButton->setCursor(Qt::ArrowCursor);
  QObject::connect(this->DeleteButton, &QToolButton::clicked, this, &qSlicerAstroDatasetCard::deleteRequested);
  // the delete button and, below it, the dot of the dataset shown in a view
  // (setShown), in the column of the dots of the products
  QVBoxLayout* headerEnd = new QVBoxLayout();
  headerEnd->setContentsMargins(0, 0, 0, 0);
  headerEnd->setSpacing(6);
  headerEnd->addWidget(this->DeleteButton, 0, Qt::AlignHCenter);
  this->ShownDot = new QLabel(this);
  this->ShownDot->setObjectName("DatasetShownDot");
  this->ShownDot->setProperty("astroRole", "shownDot");
  this->ShownDot->setFixedSize(8, 8);
  // its place kept while hidden: the card keeps its height
  QSizePolicy dotPolicy = this->ShownDot->sizePolicy();
  dotPolicy.setRetainSizeWhenHidden(true);
  this->ShownDot->setSizePolicy(dotPolicy);
  this->ShownDot->hide();
  headerEnd->addWidget(this->ShownDot, 0, Qt::AlignHCenter);
  headerEnd->addStretch(1);
  headerRow->addLayout(headerEnd);
  layout->addLayout(headerRow);
  QHBoxLayout* chipsLayout = new QHBoxLayout(this->ChipsRow);
  chipsLayout->setContentsMargins(0, 0, 0, 0);
  chipsLayout->setSpacing(5);
  chipsLayout->addStretch(1);
  // at the end of the chips: the number of products and the arrow, which
  // shows or hides them (the dataset not made active)
  this->ProductsButton = new QToolButton(this->ChipsRow);
  this->ProductsButton->setObjectName("DatasetProducts");
  this->ProductsButton->setProperty("astroRole", "productsToggle");
  this->ProductsButton->setAutoRaise(true);
  this->ProductsButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  // (the arrow after the number)
  this->ProductsButton->setLayoutDirection(Qt::RightToLeft);
  this->ProductsButton->setIconSize(QSize(14, 14));
  this->ProductsButton->setCursor(Qt::ArrowCursor);
  this->ProductsButton->hide();
  QObject::connect(this->ProductsButton, &QToolButton::clicked, this, &qSlicerAstroDatasetCard::toggleProducts);
  chipsLayout->addWidget(this->ProductsButton);
  this->ChipsRow->hide();
  layout->addWidget(this->ChipsRow);
  QHBoxLayout* actionChipsLayout = new QHBoxLayout(this->ActionChipsRow);
  actionChipsLayout->setContentsMargins(0, 0, 0, 0);
  actionChipsLayout->setSpacing(5);
  actionChipsLayout->addStretch(1);
  this->ActionChipsRow->hide();
  layout->addWidget(this->ActionChipsRow);
  this->Products->setProperty("astroRole", "lineage");
  this->Products->setAttribute(Qt::WA_StyledBackground, true);
  this->ProductsLayout->setContentsMargins(8, 0, 0, 0);
  this->ProductsLayout->setSpacing(2);
  this->Products->hide();
  layout->addWidget(this->Products);
  // (a card taller than its contents for a moment: the room at the bottom)
  layout->addStretch(1);
  QObject::connect(qSlicerAstroTheme::instance(), SIGNAL(themeChanged()), this->Header, SLOT(update()));
}

//-----------------------------------------------------------------------------
qSlicerAstroDatasetCard::~qSlicerAstroDatasetCard() = default;

//-----------------------------------------------------------------------------
vtkMRMLVolumeNode* qSlicerAstroDatasetCard::volume() const
{
  return this->Volume;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroDatasetCard::volumeID() const
{
  return (this->Volume && this->Volume->GetID()) ? QString::fromUtf8(this->Volume->GetID()) : QString();
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::setVolume(vtkMRMLVolumeNode* volume)
{
  this->qvtkReconnect(this->Volume, volume, vtkCommand::ModifiedEvent, this, SLOT(onVolumeModified()));
  this->Volume = volume;
  this->Header->Volume = volume;
  this->Header->update();
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::onVolumeModified()
{
  this->Header->update();
}

//-----------------------------------------------------------------------------
bool qSlicerAstroDatasetCard::isActive() const
{
  return this->Header->Active;
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::setActive(bool active)
{
  this->Header->Active = active;
  this->setProperty("activeCard", active);
  this->style()->unpolish(this);
  this->style()->polish(this);
  this->updateProducts();
  this->Header->update();
}

//-----------------------------------------------------------------------------
bool qSlicerAstroDatasetCard::productsExpanded() const
{
  return this->ProductsExpanded >= 0 ? this->ProductsExpanded == 1 : this->isActive();
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::setProductsExpanded(bool expanded)
{
  this->ProductsExpanded = expanded ? 1 : 0;
  this->updateProducts();
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::resetProductsExpanded()
{
  this->ProductsExpanded = -1;
  this->updateProducts();
}

//-----------------------------------------------------------------------------
bool qSlicerAstroDatasetCard::isProductsExpandedChosen() const
{
  return this->ProductsExpanded >= 0;
}

//-----------------------------------------------------------------------------
QToolButton* qSlicerAstroDatasetCard::productsButton() const
{
  return this->ProductsButton;
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::toggleProducts()
{
  // the list of the cards painted once its layout is done (no flashing
  // while the products are laid out and their names elided; not the whole
  // window: its 3D views would be painted again)
  QWidget* list = this->parentWidget() ? this->parentWidget() : this;
  const bool updates = list->updatesEnabled();
  list->setUpdatesEnabled(false);
  this->setProductsExpanded(!this->productsExpanded());
  // the cards below moved now (not when the list is laid out later)
  if (list != this && list->layout())
    {
    list->layout()->invalidate();
    list->layout()->activate();
    }
  emit this->productsToggled(this->productsExpanded());
  if (updates)
    {
    QTimer::singleShot(0, list, [list]() { list->setUpdatesEnabled(true); });
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::updateProducts()
{
  const int count = this->productCount();
  const bool expanded = this->productsExpanded();
  if (expanded && count > 0 && this->Products->isHidden())
    {
    // the names elided to the width of the card before they are shown
    const int width = this->contentsRect().width() - this->ProductsLayout->contentsMargins().left();
    for (QToolButton* button : this->Products->findChildren<QToolButton*>(QString(), Qt::FindDirectChildrenOnly))
      {
      if (button->property("productName").isValid() && width > 0)
        {
        button->resize(width, button->height());
        qSlicerAstroDatasetCard::elideProductText(button);
        }
      }
    }
  const bool show = expanded && count > 0;
  if (show == this->Products->isHidden())
    {
    // the card at its new height when the products are shown or hidden: Qt
    // lays the card out at once, and at its old height its header would be
    // squeezed or moved until the list of the cards resizes it (a flash)
    const int spacing = this->layout() ? std::max(0, this->layout()->spacing()) : 0;
    if (show)
      {
      this->resize(this->width(), this->height() + this->Products->sizeHint().height() + spacing);
      }
    this->Products->setVisible(show);
    if (!show)
      {
      this->resize(this->width(), this->sizeHint().height());
      }
    this->updateGeometry();
    }
  this->ProductsButton->setVisible(count > 0);
  this->ProductsButton->setText(QString::number(count));
  if (this->ProductsButton->property("expanded").toBool() != expanded ||
      !this->ProductsButton->property("expanded").isValid())
    {
    this->ProductsButton->setProperty("expanded", expanded);
    this->ProductsButton->style()->unpolish(this->ProductsButton);
    this->ProductsButton->style()->polish(this->ProductsButton);
    }
  this->ChipsRow->setVisible(!this->Chips.isEmpty() || count > 0);
  this->ProductsButton->setIcon(qSlicerAstroTheme::instance()->icon(expanded ? "chevronDown" : "chevronRight",
                                                                    expanded ? "muted" : "accent"));
  this->ProductsButton->setToolTip(expanded ?
    tr("Hide the products of this dataset (%n product(s)).", nullptr, count) :
    tr("Show the products of this dataset (%n product(s)), without opening it.", nullptr, count));
}

//-----------------------------------------------------------------------------
QString qSlicerAstroDatasetCard::kind() const
{
  return this->Kind;
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::setKind(const QString& kind)
{
  this->Kind = kind;
  this->Header->update();
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroDatasetCard::chips() const
{
  return this->Chips;
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::setChips(const QStringList& chips)
{
  this->Chips = chips;
  QHBoxLayout* layout = qobject_cast<QHBoxLayout*>(this->ChipsRow->layout());
  while (layout->count() > 1)
    {
    QLayoutItem* item = layout->takeAt(0);
    if (item->widget())
      {
      item->widget()->deleteLater();
      }
    delete item;
    }
  for (const QString& text : chips)
    {
    QLabel* chip = new QLabel(text, this->ChipsRow);
    chip->setProperty("astroRole", "chip");
    chip->setAttribute(Qt::WA_TransparentForMouseEvents);
    // narrower than its text if the card is narrow (elided): the chips never
    // widen the card
    chip->setProperty("chipText", text);
    chip->setToolTip(text);
    chip->setMinimumWidth(28);
    chip->installEventFilter(this);
    layout->insertWidget(layout->count() - 1, chip);
    }
  this->ChipsRow->setVisible(!chips.isEmpty() || !this->ProductsButton->isHidden());
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::clearActionChips()
{
  QHBoxLayout* layout = qobject_cast<QHBoxLayout*>(this->ActionChipsRow->layout());
  while (layout->count() > 1)
    {
    QLayoutItem* item = layout->takeAt(0);
    if (item->widget())
      {
      item->widget()->deleteLater();
      }
    delete item;
    }
  this->ActionChipsRow->hide();
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::addActionChip(const QString& id, const QString& text, bool checked,
                                           const QString& iconName, const QString& toolTip)
{
  QHBoxLayout* layout = qobject_cast<QHBoxLayout*>(this->ActionChipsRow->layout());
  QToolButton* chip = new QToolButton(this->ActionChipsRow);
  chip->setObjectName(QString("ActionChip_%1").arg(id));
  chip->setProperty("astroRole", "actionChip");
  chip->setProperty("chipID", id);
  chip->setCheckable(true);
  chip->setChecked(checked);
  chip->setText(text);
  chip->setToolTip(toolTip);
  chip->setCursor(Qt::PointingHandCursor);
  chip->setToolButtonStyle(iconName.isEmpty() ? Qt::ToolButtonTextOnly : Qt::ToolButtonTextBesideIcon);
  if (!iconName.isEmpty())
    {
    chip->setIcon(qSlicerAstroTheme::instance()->icon(iconName, "muted"));
    chip->setIconSize(QSize(13, 13));
    }
  QObject::connect(chip, &QToolButton::toggled, this, [this, id](bool on) { emit this->actionChipToggled(id, on); });
  layout->insertWidget(layout->count() - 1, chip);
  this->ActionChipsRow->show();
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::setActionChipChecked(const QString& id, bool checked)
{
  QToolButton* chip = this->ActionChipsRow->findChild<QToolButton*>(QString("ActionChip_%1").arg(id));
  if (chip)
    {
    const QSignalBlocker blocker(chip);
    chip->setChecked(checked);
    }
}

//-----------------------------------------------------------------------------
int qSlicerAstroDatasetCard::actionChipCount() const
{
  return qobject_cast<QHBoxLayout*>(this->ActionChipsRow->layout())->count() - 1;
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::clearProducts()
{
  while (QLayoutItem* item = this->ProductsLayout->takeAt(0))
    {
    if (item->widget())
      {
      item->widget()->deleteLater();
      }
    delete item;
    }
  this->Products->hide();
  this->ProductsButton->hide();
  this->ChipsRow->setVisible(!this->Chips.isEmpty());
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::addProduct(const QString& id, const QString& name, const QString& detail,
                                        const QString& iconName)
{
  this->addProduct(id, name, detail, iconName, QString(), 0);
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::addProduct(const QString& id, const QString& name, const QString& detail,
                                        const QString& iconName, const QString& parentName, int depth)
{
  QToolButton* button = new QToolButton(this->Products);
  button->setProperty("astroRole", "product");
  button->setObjectName(QString("Product_%1").arg(id));
  button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  button->setIcon(qSlicerAstroTheme::instance()->icon(iconName, "subtle"));
  button->setIconSize(QSize(14, 14));
  // long names are elided (middle) to the width of the card; the tooltip
  // has the full name
  button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
  button->setMinimumWidth(40);
  // a product of a product: indented under its parent, its name without
  // the name of the parent (e.g. "ZeroMomentMap" under "Gaussian_1")
  QString label = name;
  if (depth > 0)
    {
    button->setStyleSheet(QString("QToolButton { padding-left: %1px; }").arg(6 + 16 * depth));
    button->setProperty("productIndent", 16 * depth);
    if (!parentName.isEmpty() && name.startsWith(parentName + "_") && name.size() > parentName.size() + 1)
      {
      label = name.mid(parentName.size() + 1);
      }
    }
  button->setProperty("productName", label);
  button->setProperty("productFullName", name);
  button->setProperty("productDepth", depth);
  button->setProperty("productDetail", detail);
  button->setText(detail.isEmpty() ? label : QString("%1   %2").arg(label, detail));
  QString title = detail.isEmpty() ? name : QString("%1 (%2)").arg(name, detail);
  if (depth > 0 && !parentName.isEmpty())
    {
    title += "\n" + tr("Made from %1").arg(parentName);
    }
  vtkMRMLVolumeNode* datasetVolume = this->volume();
  const QString dataset = datasetVolume && datasetVolume->GetName() ? QString::fromUtf8(datasetVolume->GetName())
                                                                   : tr("the dataset");
  QString usage;
  if (iconName == "lasso")
    {
    usage = tr("Click: show or hide the mask in the views. Drag onto a view showing its cube: show it there "
               "too.");
    }
  else if (iconName == "table")
    {
    usage = tr("Click: show or hide its sources in the views, with their names. Drag onto a view: show them "
               "there too.");
    }
  else if (iconName == "contour")
    {
    usage = tr("Click: show or hide these contours in the views showing %1. Drag onto a view showing %1: show "
               "them there too.").arg(dataset);
    }
  else if (iconName == "module-profiles")
    {
    usage = tr("Click: shown in the plot of the views (the views with the plot), or hidden from it.");
    }
  else
    {
    usage = tr("Click: shown in place of %1 in the views showing it (a cube: the channel maps, position-velocity "
               "and 3D views; a map: one channel-map view). Zoom, channel and 3D camera are kept and %1 stays "
               "the active dataset. Click again, or click %1: %1 back.\n"
               "Drag onto a view: shown in that view only.\n"
               "The Show buttons of the panels do the same.").arg(dataset);
    }
  // contours: named after the data they are made of (deleted, not renamed)
  const bool renamable = iconName != "contour";
  button->setProperty("productRenamable", renamable);
  button->setProperty("productIcon", iconName);
  usage += renamable ? tr("\nRight-click: rename or delete.") : tr("\nRight-click: delete.");
  button->setToolTip(QString("%1\n%2").arg(title, usage));
  button->setContextMenuPolicy(Qt::CustomContextMenu);
  QObject::connect(button, &QWidget::customContextMenuRequested, this, [this, id, button](const QPoint& position)
    {
    this->showProductMenu(id, button->mapToGlobal(position));
    });
  button->setProperty("nodeID", id);
  // the dot of a product shown in a view (setProductShown)
  QHBoxLayout* dotLayout = new QHBoxLayout(button);
  dotLayout->setContentsMargins(0, 0, 8, 0);
  dotLayout->addStretch(1);
  QLabel* dot = new QLabel(button);
  dot->setObjectName("ProductShownDot");
  dot->setProperty("astroRole", "shownDot");
  dot->setFixedSize(8, 8);
  dot->setAttribute(Qt::WA_TransparentForMouseEvents);
  dot->hide();
  dotLayout->addWidget(dot, 0, Qt::AlignVCenter);
  button->installEventFilter(this);
  QObject::connect(button, &QToolButton::clicked, this, [this, id]() { emit this->productClicked(id); });
  this->ProductsLayout->addWidget(button);
  this->updateProducts();
}

//-----------------------------------------------------------------------------
int qSlicerAstroDatasetCard::productCount() const
{
  int count = 0;
  for (int i = 0; i < this->ProductsLayout->count(); i++)
    {
    QWidget* widget = this->ProductsLayout->itemAt(i)->widget();
    count += (widget && widget->property("productDepth").isValid()) ? 1 : 0;
    }
  return count;
}

//-----------------------------------------------------------------------------
QToolButton* qSlicerAstroDatasetCard::productButton(const QString& id) const
{
  return this->findChild<QToolButton*>(QString("Product_%1").arg(id));
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::showProductMenu(const QString& id, const QPoint& globalPosition)
{
  QMenu menu(this);
  qSlicerAstroTheme::instance()->applyTo(&menu);
  QToolButton* button = this->productButton(id);
  QAction* rename = nullptr;
  if (!button || button->property("productRenamable").toBool())
    {
    rename = menu.addAction(qSlicerAstroTheme::instance()->icon("rename", "muted"), tr("Rename"));
    }
  QAction* remove = menu.addAction(qSlicerAstroTheme::instance()->icon("trash", "muted"), tr("Delete"));
  QAction* chosen = menu.exec(globalPosition);
  if (chosen && chosen == rename)
    {
    this->startProductRename(id);
    }
  else if (chosen == remove)
    {
    this->requestProductDelete(id);
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::cancelProductEdits()
{
  for (QWidget* widget : this->Products->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly))
    {
    if (widget->objectName() == "ProductRenameEdit" || widget->objectName() == "ProductDeleteConfirm")
      {
      this->ProductsLayout->removeWidget(widget);
      widget->hide();
      widget->deleteLater();
      }
    else if (widget->property("productDepth").isValid() && !widget->isVisibleTo(this->Products))
      {
      // the row renamed
      widget->show();
      }
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::startProductRename(const QString& id)
{
  this->cancelProductEdits();
  QToolButton* button = this->productButton(id);
  if (!button)
    {
    return;
    }
  // the field in place of the row
  QLineEdit* edit = new QLineEdit(this->Products);
  edit->setObjectName("ProductRenameEdit");
  edit->setProperty("astroRole", "inlineEdit");
  edit->setProperty("nodeID", id);
  edit->setText(button->property("productFullName").toString());
  edit->setToolTip(tr("Enter: rename. Escape: cancel."));
  this->ProductsLayout->insertWidget(this->ProductsLayout->indexOf(button), edit);
  button->hide();
  edit->installEventFilter(this);
  QObject::connect(edit, &QLineEdit::returnPressed, this, [this, edit, id]()
    {
    const QString name = edit->text().trimmed();
    QToolButton* button = this->productButton(id);
    const bool changed = !name.isEmpty() && button && name != button->property("productFullName").toString();
    this->cancelProductEdits();
    if (changed)
      {
      emit this->productRenameRequested(id, name);
      }
    });
  edit->setFocus(Qt::OtherFocusReason);
  edit->selectAll();
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::requestProductDelete(const QString& id)
{
  this->cancelProductEdits();
  QToolButton* button = this->productButton(id);
  if (!button)
    {
    return;
    }
  // the products made from it: the rows below it, indented more
  const int index = this->ProductsLayout->indexOf(button);
  const int depth = button->property("productDepth").toInt();
  int made = 0;
  for (int i = index + 1; i < this->ProductsLayout->count(); i++)
    {
    QWidget* widget = this->ProductsLayout->itemAt(i)->widget();
    if (!widget || !widget->property("productDepth").isValid())
      {
      continue;
      }
    if (widget->property("productDepth").toInt() <= depth)
      {
      break;
      }
    made++;
    }
  const QString name = button->property("productFullName").toString();
  // a red message under the row: the name (short, elided) on one line, the
  // products made from it below, the buttons at the right
  QFrame* confirm = new QFrame(this->Products);
  confirm->setObjectName("ProductDeleteConfirm");
  confirm->setProperty("astroRole", "message");
  confirm->setProperty("kind", "error");
  confirm->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
  confirm->setToolTip(name);
  QHBoxLayout* layout = new QHBoxLayout(confirm);
  layout->setContentsMargins(10, 6, 6, 6);
  layout->setSpacing(6);
  QVBoxLayout* texts = new QVBoxLayout();
  texts->setContentsMargins(0, 0, 0, 0);
  texts->setSpacing(1);
  QLabel* text = new QLabel(confirm);
  text->setObjectName("ProductDeleteText");
  text->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  text->setMinimumWidth(0);
  const QString label = button->property("productName").toString();
  const int room = std::max(40, this->Products->width() - 150);
  text->setText(tr("Delete %1?").arg(text->fontMetrics().elidedText(label, Qt::ElideMiddle, room)));
  texts->addWidget(text);
  if (made > 0)
    {
    QLabel* more = new QLabel(made == 1 ? tr("and the product made from it") :
                                          tr("and the %1 products made from it").arg(made), confirm);
    more->setObjectName("ProductDeleteMore");
    more->setProperty("astroRole", "label");
    more->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    more->setMinimumWidth(0);
    texts->addWidget(more);
    }
  layout->addLayout(texts, 1);
  QPushButton* cancel = new QPushButton(tr("Cancel"), confirm);
  cancel->setObjectName("ProductDeleteCancel");
  cancel->setProperty("astroRole", "ghost");
  QPushButton* remove = new QPushButton(tr("Delete"), confirm);
  remove->setObjectName("ProductDeleteAccept");
  remove->setProperty("astroRole", "danger");
  remove->setToolTip(made > 0 ? tr("Delete %1 and what is made from it.").arg(name) : tr("Delete %1.").arg(name));
  for (QPushButton* action : {cancel, remove})
    {
    action->setCursor(Qt::PointingHandCursor);
    action->setFixedHeight(24);
    action->setStyleSheet("QPushButton { padding: 0px 8px; min-height: 0px; }");
    layout->addWidget(action, 0, Qt::AlignVCenter);
    }
  this->ProductsLayout->insertWidget(index + 1, confirm);
  QObject::connect(cancel, &QPushButton::clicked, this, &qSlicerAstroDatasetCard::cancelProductEdits);
  QObject::connect(remove, &QPushButton::clicked, this, [this, id]()
    {
    this->cancelProductEdits();
    emit this->productDeleteRequested(id);
    });
  remove->setFocus(Qt::OtherFocusReason);
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::setDotState(QLabel* dot, int state)
{
  if (!dot || dotState(dot) == state)
    {
    return;
    }
  const bool active = state == ShownInActiveView;
  dot->setProperty("shownIn", active ? "activeView" : "view");
  dot->setToolTip(active ? tr("Shown in the active view") : tr("Shown in a view"));
  dot->style()->unpolish(dot);
  dot->style()->polish(dot);
  dot->setVisible(state != ShownNowhere);
}

//-----------------------------------------------------------------------------
int qSlicerAstroDatasetCard::dotState(const QLabel* dot)
{
  if (!dot || !dot->isVisibleTo(dot->parentWidget()))
    {
    return ShownNowhere;
    }
  return dot->property("shownIn").toString() == "activeView" ? ShownInActiveView : ShownInAView;
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::setShown(int state)
{
  setDotState(this->ShownDot, state);
}

//-----------------------------------------------------------------------------
int qSlicerAstroDatasetCard::shownState() const
{
  return dotState(this->ShownDot);
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::setProductShown(const QString& id, int state)
{
  QToolButton* button = this->findChild<QToolButton*>(QString("Product_%1").arg(id));
  setDotState(button ? button->findChild<QLabel*>("ProductShownDot") : nullptr, state);
}

//-----------------------------------------------------------------------------
int qSlicerAstroDatasetCard::productShownState(const QString& id) const
{
  QToolButton* button = this->findChild<QToolButton*>(QString("Product_%1").arg(id));
  return dotState(button ? button->findChild<QLabel*>("ProductShownDot") : nullptr);
}

//-----------------------------------------------------------------------------
bool qSlicerAstroDatasetCard::isProductShown(const QString& id) const
{
  return this->productShownState(id) != ShownNowhere;
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::mousePressEvent(QMouseEvent* event)
{
  if (event->button() == Qt::LeftButton)
    {
    this->PressPosition = event->pos();
    this->Pressed = true;
    this->Dragged = false;
    }
  QFrame::mousePressEvent(event);
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::mouseMoveEvent(QMouseEvent* event)
{
  if (this->Pressed && !this->Dragged && (event->buttons() & Qt::LeftButton) &&
      (event->pos() - this->PressPosition).manhattanLength() >= QApplication::startDragDistance())
    {
    this->Dragged = true;
    this->startDrag(this->volumeID());
    }
  QFrame::mouseMoveEvent(event);
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::mouseReleaseEvent(QMouseEvent* event)
{
  const bool click = this->Pressed && !this->Dragged;
  this->Pressed = false;
  if (click && event->button() == Qt::LeftButton && this->rect().contains(event->pos()))
    {
    emit this->clicked();
    }
  QFrame::mouseReleaseEvent(event);
}

//-----------------------------------------------------------------------------
bool qSlicerAstroDatasetCard::eventFilter(QObject* watched, QEvent* event)
{
  // the rename field: Escape cancels, leaving it too
  if (watched->objectName() == "ProductRenameEdit")
    {
    if ((event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) ||
        event->type() == QEvent::FocusOut)
      {
      QMetaObject::invokeMethod(this, "cancelProductEdits", Qt::QueuedConnection);
      return event->type() == QEvent::KeyPress;
      }
    return QFrame::eventFilter(watched, event);
    }
  // chips: their text elided to their width
  QLabel* chip = qobject_cast<QLabel*>(watched);
  if (chip && event->type() == QEvent::Resize && chip->property("chipText").isValid())
    {
    const QString text = chip->property("chipText").toString();
    const int room = chip->contentsRect().width();
    const QString elided = chip->fontMetrics().elidedText(text, Qt::ElideRight, std::max(8, room));
    if (chip->text() != elided)
      {
      chip->setText(elided);
      }
    }
  // products: dragged to a view
  QToolButton* button = qobject_cast<QToolButton*>(watched);
  if (button && event->type() == QEvent::Resize && button->property("productName").isValid())
    {
    qSlicerAstroDatasetCard::elideProductText(button);
    }
  if (button && event->type() == QEvent::MouseButtonPress)
    {
    button->setProperty("pressPosition", static_cast<QMouseEvent*>(event)->pos());
    }
  else if (button && event->type() == QEvent::MouseMove &&
           (static_cast<QMouseEvent*>(event)->buttons() & Qt::LeftButton))
    {
    const QPoint start = button->property("pressPosition").toPoint();
    if ((static_cast<QMouseEvent*>(event)->pos() - start).manhattanLength() >= QApplication::startDragDistance())
      {
      button->setDown(false);
      this->startDrag(button->property("nodeID").toString());
      return true;
      }
    }
  return QFrame::eventFilter(watched, event);
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::startDrag(const QString& nodeID)
{
  if (nodeID.isEmpty())
    {
    return;
    }
  QMimeData* mimeData = new QMimeData;
  mimeData->setData(qSlicerAstroViewFrame::mimeType(), nodeID.toUtf8());
  mimeData->setText(nodeID);
  QDrag* drag = new QDrag(this);
  drag->setMimeData(mimeData);
  const QPixmap pixmap = this->dragPixmap(nodeID);
  if (!pixmap.isNull())
    {
    drag->setPixmap(pixmap);
    drag->setHotSpot(QPoint(qRound(pixmap.width() / (2. * pixmap.devicePixelRatio())),
                            qRound(pixmap.height() / (2. * pixmap.devicePixelRatio()))));
    }
  drag->exec(Qt::CopyAction);
}

//-----------------------------------------------------------------------------
QPixmap qSlicerAstroDatasetCard::dragPixmap(const QString& nodeID) const
{
  vtkMRMLVolumeNode* node = nullptr;
  if (this->Volume && this->Volume->GetScene() && !nodeID.isEmpty())
    {
    node = vtkMRMLVolumeNode::SafeDownCast(this->Volume->GetScene()->GetNodeByID(nodeID.toUtf8().constData()));
    }
  // data: their preview (a profile: a spectrum, the icon of its row)
  const char* dataModel = node ? node->GetAttribute("SlicerAstro.DATAMODEL") : nullptr;
  if (node && !(dataModel && QString(dataModel) == "PROFILE"))
    {
    QPixmap preview = qSlicerAstroThumbnails::instance()->roundedPixmap(node, 76, 58, 7., this->devicePixelRatioF());
    if (!preview.isNull())
      {
      return preview;
      }
    }
  // a mask, a catalogue, contours, a profile: the icon of their row
  QToolButton* product = this->productButton(nodeID);
  const QString iconName = product ? product->property("productIcon").toString() : QString();
  return iconName.isEmpty() ? QPixmap()
                            : qSlicerAstroDatasetCard::productDragPixmap(iconName, this->devicePixelRatioF());
}

//-----------------------------------------------------------------------------
QPixmap qSlicerAstroDatasetCard::productDragPixmap(const QString& iconName, double devicePixelRatio)
{
  qSlicerAstroTheme* theme = qSlicerAstroTheme::instance();
  const int size = 58;
  QPixmap pixmap(qRound(size * devicePixelRatio), qRound(size * devicePixelRatio));
  pixmap.setDevicePixelRatio(devicePixelRatio);
  pixmap.fill(Qt::transparent);
  QPainter painter(&pixmap);
  painter.setRenderHint(QPainter::Antialiasing);
  QPainterPath tile;
  tile.addRoundedRect(QRectF(0.5, 0.5, size - 1., size - 1.), 7., 7.);
  painter.fillPath(tile, theme->color("raised"));
  painter.setPen(QPen(theme->color("line-strong"), 1.));
  painter.drawPath(tile);
  const int iconSize = 30;
  const QRect iconRect((size - iconSize) / 2, (size - iconSize) / 2, iconSize, iconSize);
  theme->icon(iconName, "text").paint(&painter, iconRect);
  painter.end();
  return pixmap;
}

//-----------------------------------------------------------------------------
void qSlicerAstroDatasetCard::elideProductText(QToolButton* button)
{
  const QString name = button->property("productName").toString();
  const QString detail = button->property("productDetail").toString();
  const QFontMetrics metrics(button->font());
  const QString separator("   ");
  // text room: width minus the icon and the padding of the style
  // (and the room of the dot of a product shown in a view)
  const int room = button->width() - button->iconSize().width() - 22 - 14 - button->property("productIndent").toInt();
  const int detailWidth = detail.isEmpty() ? 0 : metrics.horizontalAdvance(separator + detail);
  QString elidedName = metrics.elidedText(name, Qt::ElideMiddle, std::max(24, room - detailWidth));
  const QString text = detail.isEmpty() ? elidedName : elidedName + separator + detail;
  if (button->text() != text)
    {
    button->setText(text);
    }
}

//-----------------------------------------------------------------------------
QToolButton* qSlicerAstroDatasetCard::deleteButton() const
{
  return this->DeleteButton;
}
