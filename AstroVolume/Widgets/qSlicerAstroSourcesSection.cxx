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

// STD includes
#include <array>
#include <cmath>
#include <functional>

// Qt includes
#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHelpEvent>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSortFilterProxyModel>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>

// STD includes
#include <algorithm>
#include <vector>

// VTK includes
#include <vtkCollection.h>
#include <vtkIntArray.h>
#include <vtkNew.h>
#include <vtkTable.h>
#include <vtkWeakPointer.h>

// MRML includes
#include <qMRMLTableModel.h>
#include <qMRMLTableView.h>
#include <vtkMRMLInteractionEventData.h>
#include <vtkMRMLInteractionNode.h>
#include <vtkMRMLAstroVolumeNode.h>
#include <vtkMRMLMarkupsDisplayNode.h>
#include <vtkMRMLMarkupsFiducialNode.h>
#include <vtkMRMLMessageCollection.h>
#include <vtkMRMLScene.h>
#include <vtkMRMLSegmentEditorNode.h>
#include <vtkMRMLSegmentationNode.h>
#include <vtkMRMLSelectionNode.h>
#include <vtkMRMLTableNode.h>

// Logic includes
#include <vtkSlicerAstroVolumeLogic.h>

// SlicerQt includes
#include <qSlicerAbstractCoreModule.h>
#include <qSlicerApplication.h>
#include <qSlicerCoreIOManager.h>
#include <qSlicerModuleManager.h>

#include "qSlicerAstroColorPicker.h"
#include "qSlicerAstroSourcesSection.h"
#include "qSlicerAstroValueField.h"
#include "qSlicerAstroTheme.h"

namespace
{
//----------------------------------------------------------------------------
vtkSlicerAstroVolumeLogic* AstroVolumeLogic()
{
  qSlicerApplication* app = qSlicerApplication::application();
  qSlicerAbstractCoreModule* module = app && app->moduleManager() ? app->moduleManager()->module("AstroVolume") : nullptr;
  return module ? vtkSlicerAstroVolumeLogic::SafeDownCast(module->logic()) : nullptr;
}

//----------------------------------------------------------------------------
QToolButton* OptionButton(const QString& text, const QString& toolTip, const QString& objectName, QWidget* parent)
{
  QToolButton* button = new QToolButton(parent);
  button->setProperty("astroRole", "actionChip");
  button->setText(text);
  button->setCheckable(true);
  button->setToolTip(toolTip);
  button->setObjectName(objectName);
  button->setCursor(Qt::PointingHandCursor);
  button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  button->setIconSize(QSize(14, 14));
  return button;
}

//----------------------------------------------------------------------------
/// The icon of an option chip: muted when off, in the colour of the text
/// when on or under the mouse (as its text)
void SetOptionIcon(QToolButton* button, const QString& name)
{
  qSlicerAstroTheme* theme = qSlicerAstroTheme::instance();
  const QIcon muted = theme->icon(name, "muted");
  const QIcon text = theme->icon(name, "text");
  QIcon icon;
  for (const QSize& size : {QSize(14, 14), QSize(28, 28)})
    {
    icon.addPixmap(muted.pixmap(size), QIcon::Normal, QIcon::Off);
    icon.addPixmap(text.pixmap(size), QIcon::Normal, QIcon::On);
    icon.addPixmap(text.pixmap(size), QIcon::Active, QIcon::Off);
    icon.addPixmap(text.pixmap(size), QIcon::Active, QIcon::On);
    icon.addPixmap(muted.pixmap(size), QIcon::Disabled, QIcon::Off);
    icon.addPixmap(muted.pixmap(size), QIcon::Disabled, QIcon::On);
    }
  button->setIcon(icon);
}
//----------------------------------------------------------------------------
/// The cells of the catalogue changed since it was loaded (amber, a corner
/// mark, the value before in the tooltip) and the sources added (blue)
class SourceCellDelegate : public QStyledItemDelegate
{
public:
  /// 0: unchanged, 1: changed (original: the value before), 2: added source
  std::function<int(const QModelIndex&, QString*)> State;

  explicit SourceCellDelegate(QObject* parent)
    : QStyledItemDelegate(parent)
    {
    }

  void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
    const int state = this->State ? this->State(index, nullptr) : 0;
    if (state != 0)
      {
      qSlicerAstroTheme* theme = qSlicerAstroTheme::instance();
      const QColor mark = theme->color(state == 2 ? "data" : "accent");
      painter->save();
      painter->fillRect(option.rect, theme->color(state == 2 ? "data-soft" : "accent-soft"));
      const QRect rect = option.rect;
      const int size = 7;
      QPolygon corner;
      corner << QPoint(rect.right() - size, rect.top()) << QPoint(rect.right() + 1, rect.top())
             << QPoint(rect.right() + 1, rect.top() + size + 1);
      painter->setPen(Qt::NoPen);
      painter->setBrush(mark);
      painter->drawPolygon(corner);
      painter->restore();
      }
    QStyledItemDelegate::paint(painter, option, index);
    }

  bool helpEvent(QHelpEvent* event, QAbstractItemView* view, const QStyleOptionViewItem& option,
                 const QModelIndex& index) override
    {
    QString original;
    const int state = this->State ? this->State(index, &original) : 0;
    if (event && state == 1)
      {
      QToolTip::showText(event->globalPos(), qSlicerAstroSourcesSection::tr("Changed (was %1)")
        .arg(original.isEmpty() ? qSlicerAstroSourcesSection::tr("empty") : original), view);
      return true;
      }
    if (event && state == 2)
      {
      QToolTip::showText(event->globalPos(), qSlicerAstroSourcesSection::tr("Source added"), view);
      return true;
      }
    return QStyledItemDelegate::helpEvent(event, view, option, index);
    }
};

//----------------------------------------------------------------------------
QLabel* Overline(const QString& text, QWidget* parent)
{
  QLabel* label = new QLabel(text.toUpper(), parent);
  label->setProperty("astroRole", "overline");
  return label;
}

//----------------------------------------------------------------------------
QString CellText(vtkTable* data, int row, int column)
{
  return data ? QString::fromStdString(data->GetValue(row, column).ToString()) : QString();
}
} // end of anonymous namespace

//-----------------------------------------------------------------------------
class qSlicerAstroSourcesSectionPrivate
{
public:
  vtkMRMLTableNode* catalogue() const;
  vtkMRMLMarkupsDisplayNode* pointsDisplay() const;

  vtkWeakPointer<vtkMRMLAstroVolumeNode> Volume;
  vtkWeakPointer<vtkMRMLScene> Scene;
  QComboBox* Catalogue{nullptr};
  QPushButton* LoadButton{nullptr};
  QToolButton* RemoveButton{nullptr};
  qMRMLTableView* Table{nullptr};
  QLabel* Empty{nullptr};
  QToolButton* PointsButton{nullptr};
  QToolButton* LabelsButton{nullptr};
  QToolButton* SlicesButton{nullptr};
  QToolButton* MoveButton{nullptr};
  QToolButton* ColorButton{nullptr};
  QToolButton* SelectedColorButton{nullptr};
  qSlicerAstroValueField* SizeField{nullptr};
  QPushButton* DeleteButton{nullptr};
  QWidget* PointsRow{nullptr};
  /// the colour of the points or of the selected points, inline under the
  /// row (no dialog): "points", "selected" or empty (hidden)
  qSlicerAstroColorPicker* ColorPicker{nullptr};
  QString ColorTarget;
  QLabel* Status{nullptr};
  QTimer* UpdateTimer{nullptr};
  QString SelectedSegmentID;

  QToolButton* ExportButton{nullptr};
  QFrame* RemoveConfirm{nullptr};
  QLabel* RemoveText{nullptr};
  QLabel* Summary{nullptr};
  QPushButton* AddButton{nullptr};
  QLabel* AddHint{nullptr};
  QWidget* ActionsRow{nullptr};
  QWidget* ShowBox{nullptr};
  SourceCellDelegate* Delegate{nullptr};
  /// the points and the table observed (moves, placements, edits)
  vtkWeakPointer<vtkMRMLMarkupsFiducialNode> Points;
  vtkWeakPointer<vtkMRMLMarkupsDisplayNode> PointsDisplay;
  vtkWeakPointer<vtkMRMLTableNode> ObservedTable;
  vtkWeakPointer<vtkMRMLInteractionNode> Interaction;
  /// positions of the points and texts of the cells at the last sync: what
  /// changed since is a move or an edit
  QVector<std::array<double, 3> > PointSnapshot;
  QVector<QStringList> CellSnapshot;
  QTimer* PointsTimer{nullptr};
  QTimer* TableTimer{nullptr};
  bool Syncing{false};

  void takeSnapshots();
  /// state of a cell of the view (SourceCellDelegate)
  int cellState(const qMRMLTableView* view, const QModelIndex& index, QString* original) const;
};

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSectionPrivate::takeSnapshots()
{
  this->PointSnapshot.clear();
  this->CellSnapshot.clear();
  vtkMRMLTableNode* table = this->catalogue();
  vtkTable* data = table ? table->GetTable() : nullptr;
  vtkMRMLMarkupsFiducialNode* points = vtkSlicerAstroVolumeLogic::GetSourceCataloguePoints(table);
  for (int i = 0; points && i < points->GetNumberOfControlPoints(); i++)
    {
    std::array<double, 3> position = {0., 0., 0.};
    points->GetNthControlPointPosition(i, position.data());
    this->PointSnapshot << position;
    }
  for (vtkIdType row = 0; data && row < data->GetNumberOfRows(); row++)
    {
    QStringList cells;
    for (vtkIdType column = 0; column < data->GetNumberOfColumns(); column++)
      {
      cells << CellText(data, row, column);
      }
    this->CellSnapshot << cells;
    }
}

//-----------------------------------------------------------------------------
int qSlicerAstroSourcesSectionPrivate::cellState(const qMRMLTableView* view, const QModelIndex& index,
                                                 QString* original) const
{
  vtkMRMLTableNode* table = this->catalogue();
  vtkTable* data = table ? table->GetTable() : nullptr;
  qMRMLTableModel* model = view ? view->tableModel() : nullptr;
  QSortFilterProxyModel* proxy = view ? view->sortFilterProxyModel() : nullptr;
  if (!data || !model || !index.isValid())
    {
    return 0;
    }
  const QModelIndex source = (proxy && index.model() == proxy) ? proxy->mapToSource(index) : index;
  const int row = model->mrmlTableRowIndex(source);
  const int column = model->mrmlTableColumnIndex(source);
  if (row < 0 || column < 0 || column >= data->GetNumberOfColumns())
    {
    return 0;
    }
  if (vtkSlicerAstroVolumeLogic::IsSourceRowAdded(table, row))
    {
    return 2;
    }
  const char* name = data->GetColumnName(column);
  if (name && vtkSlicerAstroVolumeLogic::IsSourceCellModified(table, row, name))
    {
    if (original)
      {
      *original = QString::fromStdString(vtkSlicerAstroVolumeLogic::GetSourceCellOriginal(table, row, name));
      }
    return 1;
    }
  return 0;
}

//-----------------------------------------------------------------------------
vtkMRMLTableNode* qSlicerAstroSourcesSectionPrivate::catalogue() const
{
  const QString nodeID = this->Catalogue->currentData().toString();
  return (this->Scene && !nodeID.isEmpty()) ?
    vtkMRMLTableNode::SafeDownCast(this->Scene->GetNodeByID(nodeID.toUtf8().constData())) : nullptr;
}

//-----------------------------------------------------------------------------
vtkMRMLMarkupsDisplayNode* qSlicerAstroSourcesSectionPrivate::pointsDisplay() const
{
  vtkMRMLMarkupsFiducialNode* points = vtkSlicerAstroVolumeLogic::GetSourceCataloguePoints(this->catalogue());
  return points ? vtkMRMLMarkupsDisplayNode::SafeDownCast(points->GetDisplayNode()) : nullptr;
}

//-----------------------------------------------------------------------------
qSlicerAstroSourcesSection::qSlicerAstroSourcesSection(QWidget* parent)
  : QWidget(parent)
  , d_ptr(new qSlicerAstroSourcesSectionPrivate)
{
  Q_D(qSlicerAstroSourcesSection);
  this->setObjectName("SourcesSection");
  this->setToolTip(tr("Catalogues of sources placed on the data (e.g. SoFiA)."));
  QVBoxLayout* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(6);

  qSlicerAstroTheme* theme = qSlicerAstroTheme::instance();
  // the catalogue: its list, import, export and removal
  QHBoxLayout* row = new QHBoxLayout();
  row->setSpacing(4);
  d->Catalogue = new QComboBox(this);
  d->Catalogue->setObjectName("SourcesCatalogue");
  d->Catalogue->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  d->Catalogue->setMinimumContentsLength(8);
  d->Catalogue->setToolTip(tr("Catalogue shown in the table."));
  QObject::connect(d->Catalogue, SIGNAL(currentIndexChanged(int)), this, SLOT(onCatalogueChanged(int)));
  d->LoadButton = new QPushButton(tr("Import"), this);
  d->LoadButton->setObjectName("SourcesLoad");
  d->LoadButton->setIcon(theme->icon("folder", "text"));
  d->LoadButton->setToolTip(tr("Import a catalogue (SoFiA text or VOTable, CSV or text with RA, Dec and velocity "
                               "or frequency) and place its sources on the data."));
  QObject::connect(d->LoadButton, &QPushButton::clicked, this, [this]() { this->loadCatalogue(); });
  d->ExportButton = new QToolButton(this);
  d->ExportButton->setObjectName("SourcesExport");
  d->ExportButton->setAutoRaise(true);
  d->ExportButton->setIconSize(QSize(16, 16));
  d->ExportButton->setToolTip(tr("Export the catalogue with its changes (CSV, or VOTable with .xml or .vot)."));
  QObject::connect(d->ExportButton, &QToolButton::clicked, this, [this]() { this->exportCatalogue(); });
  d->RemoveButton = new QToolButton(this);
  d->RemoveButton->setObjectName("SourcesRemoveCatalogue");
  d->RemoveButton->setAutoRaise(true);
  d->RemoveButton->setIconSize(QSize(16, 16));
  d->RemoveButton->setToolTip(tr("Remove the catalogue from the scene (its table and the points of its sources)."));
  QObject::connect(d->RemoveButton, &QToolButton::clicked, this, [this]() { this->removeCatalogue(true); });
  row->addWidget(d->Catalogue, 1);
  row->addWidget(d->LoadButton);
  row->addWidget(d->ExportButton);
  row->addWidget(d->RemoveButton);
  layout->addLayout(row);

  // the removal confirmed in place
  d->RemoveConfirm = new QFrame(this);
  d->RemoveConfirm->setObjectName("SourcesRemoveConfirm");
  d->RemoveConfirm->setProperty("astroRole", "message");
  d->RemoveConfirm->setProperty("kind", "error");
  QHBoxLayout* confirmLayout = new QHBoxLayout(d->RemoveConfirm);
  confirmLayout->setContentsMargins(10, 6, 6, 6);
  confirmLayout->setSpacing(6);
  d->RemoveText = new QLabel(d->RemoveConfirm);
  d->RemoveText->setObjectName("SourcesRemoveText");
  d->RemoveText->setWordWrap(true);
  confirmLayout->addWidget(d->RemoveText, 1);
  QPushButton* cancelRemove = new QPushButton(tr("Cancel"), d->RemoveConfirm);
  cancelRemove->setObjectName("SourcesRemoveCancel");
  cancelRemove->setProperty("astroRole", "ghost");
  QPushButton* acceptRemove = new QPushButton(tr("Remove"), d->RemoveConfirm);
  acceptRemove->setObjectName("SourcesRemoveAccept");
  acceptRemove->setProperty("astroRole", "danger");
  for (QPushButton* button : {cancelRemove, acceptRemove})
    {
    button->setCursor(Qt::PointingHandCursor);
    button->setFixedHeight(24);
    button->setStyleSheet("QPushButton { padding: 0px 8px; min-height: 0px; }");
    confirmLayout->addWidget(button, 0, Qt::AlignVCenter);
    }
  QObject::connect(cancelRemove, &QPushButton::clicked, d->RemoveConfirm, &QWidget::hide);
  QObject::connect(acceptRemove, &QPushButton::clicked, this, [this]() { this->removeCatalogue(false); });
  d->RemoveConfirm->hide();
  layout->addWidget(d->RemoveConfirm);

  // the sources: count and changes, the table (editable: the changed cells
  // marked), add and delete
  d->Summary = new QLabel(this);
  d->Summary->setObjectName("SourcesSummary");
  d->Summary->setProperty("astroRole", "label");
  d->Summary->setToolTip(tr("Sources of the catalogue; changed: sources moved in the views, edited in the table "
                            "or added since the import (marked in the table)."));
  layout->addWidget(d->Summary);
  d->Table = new qMRMLTableView(this);
  d->Table->setObjectName("SourcesTable");
  d->Table->setMinimumHeight(150);
  d->Table->setMaximumHeight(260);
  d->Table->setMinimumWidth(80);
  d->Table->setSelectionBehavior(QAbstractItemView::SelectRows);
  d->Table->setSelectionMode(QAbstractItemView::ExtendedSelection);
  d->Table->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed |
                            QAbstractItemView::AnyKeyPressed);
  d->Table->setToolTip(tr("Sources of the catalogue: click a source to centre the views on it (Ctrl/Shift: "
                          "several sources, drawn with the selected colour). Double-click a cell to edit it: "
                          "a position moves the point of the source. Changed cells are marked."));
  d->Delegate = new SourceCellDelegate(d->Table);
  d->Delegate->State = [d](const QModelIndex& index, QString* original)
    {
    return d->cellState(d->Table, index, original);
    };
  d->Table->setItemDelegate(d->Delegate);
  layout->addWidget(d->Table);
  if (d->Table->selectionModel())
    {
    QObject::connect(d->Table->selectionModel(), &QItemSelectionModel::currentRowChanged,
                     this, &qSlicerAstroSourcesSection::onCurrentRowChanged);
    QObject::connect(d->Table->selectionModel(), &QItemSelectionModel::selectionChanged,
                     this, &qSlicerAstroSourcesSection::onSelectionChanged);
    }
  d->Empty = new QLabel(tr("No catalogue. Import one (e.g. the SoFiA output of these data)."), this);
  d->Empty->setObjectName("SourcesEmpty");
  d->Empty->setProperty("astroRole", "label");
  d->Empty->setWordWrap(true);
  d->Empty->setToolTip(tr("Import a catalogue of sources (e.g. the SoFiA output of these data)."));
  layout->addWidget(d->Empty);

  d->ActionsRow = new QWidget(this);
  QHBoxLayout* actions = new QHBoxLayout(d->ActionsRow);
  actions->setContentsMargins(0, 0, 0, 0);
  actions->setSpacing(4);
  d->AddButton = new QPushButton(theme->icon("plus", "text"), tr("Add source"), d->ActionsRow);
  d->AddButton->setObjectName("SourcesAdd");
  d->AddButton->setCheckable(true);
  d->AddButton->setToolTip(tr("Place a new source with a click in a view: a row is added to the catalogue with "
                              "its position (right-click or Esc: cancel)."));
  QObject::connect(d->AddButton, &QPushButton::toggled, this, &qSlicerAstroSourcesSection::setAddingSource);
  d->DeleteButton = new QPushButton(theme->icon("trash", "text"), tr("Delete"), d->ActionsRow);
  d->DeleteButton->setObjectName("SourcesDeleteSelected");
  d->DeleteButton->setToolTip(tr("Delete the selected sources from the catalogue (rows of the table and points)."));
  QObject::connect(d->DeleteButton, SIGNAL(clicked()), this, SLOT(deleteSelectedSources()));
  actions->addWidget(d->AddButton, 1);
  actions->addWidget(d->DeleteButton, 1);
  layout->addWidget(d->ActionsRow);
  d->AddHint = new QLabel(tr("Click in a view to place the source (right-click or Esc: cancel)."), this);
  d->AddHint->setObjectName("SourcesAddHint");
  d->AddHint->setProperty("astroRole", "note");
  d->AddHint->setWordWrap(true);
  d->AddHint->hide();
  layout->addWidget(d->AddHint);

  // how the sources are shown
  d->ShowBox = new QWidget(this);
  QVBoxLayout* showLayout = new QVBoxLayout(d->ShowBox);
  showLayout->setContentsMargins(0, 6, 0, 0);
  showLayout->setSpacing(6);
  showLayout->addWidget(Overline(tr("Show"), d->ShowBox));
  QHBoxLayout* toggles = new QHBoxLayout();
  toggles->setSpacing(4);
  d->PointsButton = OptionButton(tr("3D"), tr("Show the positions of the sources in the 3D views."),
                                 "SourcesPoints", d->ShowBox);
  d->LabelsButton = OptionButton(tr("Labels"), tr("Show the names of the sources next to their points."),
                                 "SourcesLabels", d->ShowBox);
  d->SlicesButton = OptionButton(tr("2D"), tr("Show the sources in the 2D views (only where a slice passes through "
                                              "them)."), "SourcesSlices", d->ShowBox);
  QObject::connect(d->PointsButton, SIGNAL(toggled(bool)), this, SLOT(setPointsVisible(bool)));
  QObject::connect(d->LabelsButton, SIGNAL(toggled(bool)), this, SLOT(setLabelsVisible(bool)));
  d->MoveButton = OptionButton(tr("Move"), tr("Move the points of the sources with the mouse (the points are "
                                             "locked otherwise; the catalogue follows). With the points shown "
                                             "in 3D or 2D."),
                               "SourcesMove", d->ShowBox);
  QObject::connect(d->SlicesButton, SIGNAL(toggled(bool)), this, SLOT(setSlicesVisible(bool)));
  QObject::connect(d->MoveButton, SIGNAL(toggled(bool)), this, SLOT(setPointsMovable(bool)));
  // the points are moved in the views showing them: Move with 3D or 2D
  // (the points hidden in all the views: Move off, the points locked)
  auto updateMove = [d]()
    {
    const bool shown = d->PointsButton->isChecked() || d->SlicesButton->isChecked();
    if (!shown && d->MoveButton->isChecked())
      {
      d->MoveButton->setChecked(false);
      }
    d->MoveButton->setEnabled(d->pointsDisplay() != nullptr && shown);
    };
  QObject::connect(d->PointsButton, &QToolButton::toggled, this, updateMove);
  QObject::connect(d->SlicesButton, &QToolButton::toggled, this, updateMove);
  auto updateIcons = [d]()
    {
    qSlicerAstroTheme* theme = qSlicerAstroTheme::instance();
    SetOptionIcon(d->PointsButton, "sources3D");
    SetOptionIcon(d->LabelsButton, "sourcesLabels");
    SetOptionIcon(d->SlicesButton, "sources2D");
    SetOptionIcon(d->MoveButton, "move");
    d->ExportButton->setIcon(theme->icon("download", "muted"));
    d->RemoveButton->setIcon(theme->icon("trash", "muted"));
    d->AddButton->setIcon(theme->icon("plus", "text"));
    d->DeleteButton->setIcon(theme->icon("trash", "text"));
    };
  updateIcons();
  QObject::connect(theme, &qSlicerAstroTheme::themeChanged, this, updateIcons);
  for (QToolButton* button : {d->PointsButton, d->SlicesButton, d->LabelsButton, d->MoveButton})
    {
    toggles->addWidget(button);
    }
  toggles->addStretch(1);
  showLayout->addLayout(toggles);

  // colours and size of the points
  d->PointsRow = new QWidget(d->ShowBox);
  QHBoxLayout* pointsRow = new QHBoxLayout(d->PointsRow);
  pointsRow->setContentsMargins(0, 0, 0, 0);
  pointsRow->setSpacing(4);
  d->ColorButton = new QToolButton(d->PointsRow);
  d->ColorButton->setObjectName("SourcesColor");
  d->ColorButton->setProperty("astroRole", "iconButton");
  d->ColorButton->setToolTip(tr("Colour of the points of the sources."));
  d->SelectedColorButton = new QToolButton(d->PointsRow);
  d->SelectedColorButton->setObjectName("SourcesSelectedColor");
  d->SelectedColorButton->setProperty("astroRole", "iconButton");
  d->SelectedColorButton->setToolTip(tr("Colour of the points of the sources selected (in the table or with a "
                                        "click on their points)."));
  // the colours: the picker opens under the row (the same button closes it)
  std::function<void(const QString&)> togglePicker = [this, d](const QString& target)
    {
    vtkMRMLMarkupsDisplayNode* display = d->pointsDisplay();
    if (!display || (d->ColorPicker->isVisible() && d->ColorTarget == target))
      {
      d->ColorPicker->setVisible(false);
      d->ColorTarget.clear();
      return;
      }
    d->ColorTarget = target;
    const double* rgb = target == "selected" ? display->GetSelectedColor() : display->GetColor();
    d->ColorPicker->setColor(QColor::fromRgbF(rgb[0], rgb[1], rgb[2]));
    d->ColorPicker->setToolTip(target == "selected" ? tr("Colour of the selected sources") :
                                                      tr("Colour of the sources"));
    d->ColorPicker->setVisible(true);
    };
  QObject::connect(d->ColorButton, &QToolButton::clicked, this, [togglePicker]() { togglePicker("points"); });
  QObject::connect(d->SelectedColorButton, &QToolButton::clicked, this,
                   [togglePicker]() { togglePicker("selected"); });
  d->SizeField = new qSlicerAstroValueField(d->PointsRow);
  d->SizeField->setObjectName("SourcesSize");
  d->SizeField->setLeadingText(tr("Size"));
  d->SizeField->setDecimals(1);
  d->SizeField->setRange(0.1, 20.);
  d->SizeField->setSingleStep(0.5);
  d->SizeField->setToolTip(tr("Size of the points (relative to the views)."));
  QObject::connect(d->SizeField, SIGNAL(valueChanged(double)), this, SLOT(setPointSize(double)));
  QLabel* colorsLabel = new QLabel(tr("Colours"), d->PointsRow);
  colorsLabel->setProperty("astroRole", "label");
  pointsRow->addWidget(colorsLabel);
  pointsRow->addWidget(d->ColorButton);
  pointsRow->addWidget(d->SelectedColorButton);
  pointsRow->addSpacing(6);
  pointsRow->addWidget(d->SizeField, 1);
  showLayout->addWidget(d->PointsRow);
  d->ColorPicker = new qSlicerAstroColorPicker(d->ShowBox);
  d->ColorPicker->setObjectName("SourcesColorPicker");
  d->ColorPicker->setVisible(false);
  QObject::connect(d->ColorPicker, &qSlicerAstroColorPicker::colorChanged, this, [this, d](const QColor& color)
    {
    if (d->ColorTarget == "selected")
      {
      this->setSelectedPointColor(color);
      }
    else if (d->ColorTarget == "points")
      {
      this->setPointColor(color);
      }
    });
  showLayout->addWidget(d->ColorPicker);
  layout->addWidget(d->ShowBox);
  d->Status = new QLabel(this);
  d->Status->setObjectName("SourcesStatus");
  d->Status->setProperty("astroRole", "monoLabel");
  d->Status->setWordWrap(true);
  d->Status->setToolTip(tr("The selected source, or the result of the last action."));
  layout->addWidget(d->Status);

  // the catalogue follows the points (moved, placed) and the points the
  // catalogue (cells edited)
  d->PointsTimer = new QTimer(this);
  d->PointsTimer->setSingleShot(true);
  d->PointsTimer->setInterval(80);
  QObject::connect(d->PointsTimer, &QTimer::timeout, this, &qSlicerAstroSourcesSection::syncFromPoints);
  d->TableTimer = new QTimer(this);
  d->TableTimer->setSingleShot(true);
  d->TableTimer->setInterval(0);
  QObject::connect(d->TableTimer, &QTimer::timeout, this, &qSlicerAstroSourcesSection::syncFromTable);

  d->UpdateTimer = new QTimer(this);
  d->UpdateTimer->setSingleShot(true);
  d->UpdateTimer->setInterval(0);
  QObject::connect(d->UpdateTimer, SIGNAL(timeout()), this, SLOT(updateFromScene()));
  this->setEnabled(false);
}

//-----------------------------------------------------------------------------
qSlicerAstroSourcesSection::~qSlicerAstroSourcesSection() = default;

//-----------------------------------------------------------------------------
int qSlicerAstroSourcesSection::catalogueCount() const
{
  Q_D(const qSlicerAstroSourcesSection);
  return d->Catalogue->count();
}

//-----------------------------------------------------------------------------
int qSlicerAstroSourcesSection::sourceCount() const
{
  Q_D(const qSlicerAstroSourcesSection);
  vtkMRMLTableNode* table = d->catalogue();
  return table && table->GetTable() ? static_cast<int>(table->GetTable()->GetNumberOfRows()) : 0;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroSourcesSection::status() const
{
  Q_D(const qSlicerAstroSourcesSection);
  return d->Status->text();
}

//-----------------------------------------------------------------------------
QString qSlicerAstroSourcesSection::selectedSegmentID() const
{
  Q_D(const qSlicerAstroSourcesSection);
  return d->SelectedSegmentID;
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::setVolumeNode(vtkMRMLNode* node)
{
  Q_D(qSlicerAstroSourcesSection);
  vtkMRMLAstroVolumeNode* volume = vtkMRMLAstroVolumeNode::SafeDownCast(node);
  if (volume && !volume->GetScene())
    {
    // removed from the scene (e.g. while the scene is closed)
    volume = nullptr;
    }
  vtkMRMLScene* scene = volume ? volume->GetScene() : nullptr;
  if (scene != d->Scene.GetPointer())
    {
    this->qvtkReconnect(d->Scene, scene, vtkMRMLScene::NodeAddedEvent, d->UpdateTimer, SLOT(start()));
    this->qvtkReconnect(d->Scene, scene, vtkMRMLScene::NodeRemovedEvent, d->UpdateTimer, SLOT(start()));
    d->Scene = scene;
    d->Table->setMRMLScene(scene);
    vtkMRMLInteractionNode* interaction = scene ? vtkMRMLInteractionNode::SafeDownCast(
      scene->GetNodeByID("vtkMRMLInteractionNodeSingleton")) : nullptr;
    this->qvtkReconnect(d->Interaction, interaction, vtkMRMLInteractionNode::InteractionModeChangedEvent,
                        this, SLOT(onInteractionModeChanged()));
    d->Interaction = interaction;
    }
  if (volume != d->Volume.GetPointer())
    {
    d->Status->clear();
    d->SelectedSegmentID.clear();
    }
  d->Volume = volume;
  this->updateFromScene();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::updateFromScene()
{
  Q_D(qSlicerAstroSourcesSection);
  this->setEnabled(d->Volume != nullptr);
  const QString current = d->Catalogue->currentData().toString();
  vtkNew<vtkCollection> tables;
  vtkSlicerAstroVolumeLogic::GetSourceCatalogues(d->Volume, tables);
    {
    const QSignalBlocker blocker(d->Catalogue);
    d->Catalogue->clear();
    for (int index = 0; index < tables->GetNumberOfItems(); index++)
      {
      vtkMRMLTableNode* table = vtkMRMLTableNode::SafeDownCast(tables->GetItemAsObject(index));
      d->Catalogue->addItem(QString::fromUtf8(table->GetName()), QString::fromUtf8(table->GetID()));
      }
    const int index = d->Catalogue->findData(current);
    d->Catalogue->setCurrentIndex(index >= 0 ? index : 0);
    }
  this->onCatalogueChanged(d->Catalogue->currentIndex());
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::setCatalogueNode(vtkMRMLNode* node)
{
  Q_D(qSlicerAstroSourcesSection);
  const int index = node ? d->Catalogue->findData(QString::fromUtf8(node->GetID())) : -1;
  if (index >= 0)
    {
    d->Catalogue->setCurrentIndex(index);
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::onCatalogueChanged(int index)
{
  Q_UNUSED(index);
  Q_D(qSlicerAstroSourcesSection);
  vtkMRMLTableNode* table = d->catalogue();
  if (d->Table->mrmlTableNode() != table)
    {
    d->Table->setMRMLTableNode(table);
    }
  const bool hasCatalogue = table != nullptr;
  d->Table->setVisible(hasCatalogue);
  d->Catalogue->setVisible(hasCatalogue);
  d->Empty->setVisible(!hasCatalogue);
  d->Summary->setVisible(hasCatalogue);
  d->ActionsRow->setVisible(hasCatalogue);
  d->ShowBox->setVisible(hasCatalogue);
  d->ExportButton->setVisible(hasCatalogue);
  if (!hasCatalogue)
    {
    d->RemoveConfirm->hide();
    }
  if (table && table->GetLocked())
    {
    // the cells are edited (catalogues of older scenes were locked)
    table->SetLocked(false);
    }
  // the points and the table observed: moves, placements and edits
  vtkMRMLMarkupsFiducialNode* points = vtkSlicerAstroVolumeLogic::GetSourceCataloguePoints(table);
  if (points != d->Points.GetPointer())
    {
    for (unsigned long event : {static_cast<unsigned long>(vtkMRMLMarkupsNode::PointModifiedEvent),
                                static_cast<unsigned long>(vtkMRMLMarkupsNode::PointAddedEvent),
                                static_cast<unsigned long>(vtkMRMLMarkupsNode::PointRemovedEvent),
                                static_cast<unsigned long>(vtkMRMLMarkupsNode::PointPositionDefinedEvent)})
      {
      this->qvtkReconnect(d->Points, points, event, d->PointsTimer, SLOT(start()));
      }
    d->Points = points;
    }
  vtkMRMLMarkupsDisplayNode* observedDisplay = d->pointsDisplay();
  if (observedDisplay != d->PointsDisplay.GetPointer())
    {
    this->qvtkReconnect(d->PointsDisplay, observedDisplay, vtkMRMLMarkupsDisplayNode::JumpToPointEvent,
                        this, SLOT(onJumpToPoint(vtkObject*, void*)));
    // shown or hidden elsewhere (e.g. a click on its row of the dataset card)
    this->qvtkReconnect(d->PointsDisplay, observedDisplay, vtkCommand::ModifiedEvent,
                        this, SLOT(updateShowButtons()));
    d->PointsDisplay = observedDisplay;
    }
  if (table != d->ObservedTable.GetPointer())
    {
    this->qvtkReconnect(d->ObservedTable, table, vtkCommand::ModifiedEvent, d->TableTimer, SLOT(start()));
    d->ObservedTable = table;
    if (d->AddButton->isChecked())
      {
      d->AddButton->setChecked(false);
      }
    // another catalogue: the positions and cells compared from now on
    d->PointsTimer->stop();
    d->TableTimer->stop();
    d->takeSnapshots();
    }
  else
    {
    // the same catalogue refreshed: the moves and edits not synced yet
    // first (new snapshots would hide them)
    if (d->PointsTimer->isActive())
      {
      d->PointsTimer->stop();
      this->syncFromPoints();
      }
    if (d->TableTimer->isActive())
      {
      d->TableTimer->stop();
      this->syncFromTable();
      }
    }
  this->updateSummary();
  this->updateShowButtons();
  vtkMRMLMarkupsDisplayNode* displayNode = d->pointsDisplay();
  d->RemoveButton->setVisible(hasCatalogue);
  d->PointsRow->setVisible(displayNode != nullptr);
  d->AddButton->setEnabled(displayNode != nullptr);
  if (!displayNode)
    {
    d->ColorPicker->setVisible(false);
    d->ColorTarget.clear();
    }
  if (displayNode)
    {
    const double* color = displayNode->GetColor();
    const double* selected = displayNode->GetSelectedColor();
    d->ColorButton->setIcon(qSlicerAstroColorPicker::swatchIcon(QColor::fromRgbF(color[0], color[1], color[2])));
    d->SelectedColorButton->setIcon(qSlicerAstroColorPicker::swatchIcon(
      QColor::fromRgbF(selected[0], selected[1], selected[2])));
    const QSignalBlocker blocker(d->SizeField);
    d->SizeField->setValue(displayNode->GetGlyphScale());
    }
  this->onSelectionChanged();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::updateShowButtons()
{
  Q_D(qSlicerAstroSourcesSection);
  vtkMRMLTableNode* table = d->catalogue();
  vtkMRMLMarkupsDisplayNode* displayNode = d->pointsDisplay();
  const bool states[3] = {displayNode && displayNode->GetVisibility() && displayNode->GetVisibility3D(),
                          displayNode && displayNode->GetPointLabelsVisibility(),
                          displayNode && displayNode->GetVisibility2D()};
  QToolButton* buttons[3] = {d->PointsButton, d->LabelsButton, d->SlicesButton};
  for (int i = 0; i < 3; i++)
    {
    const QSignalBlocker blocker(buttons[i]);
    buttons[i]->setChecked(states[i]);
    buttons[i]->setEnabled(displayNode != nullptr);
    }
  {
  const QSignalBlocker blocker(d->MoveButton);
  d->MoveButton->setChecked(displayNode && !vtkSlicerAstroVolumeLogic::GetSourcePointsLocked(table));
  d->MoveButton->setEnabled(displayNode != nullptr && (states[0] || states[2]));
  }
}

//-----------------------------------------------------------------------------
bool qSlicerAstroSourcesSection::loadCatalogue(const QString& fileName)
{
  Q_D(qSlicerAstroSourcesSection);
  qSlicerCoreApplication* app = qSlicerCoreApplication::application();
  if (!d->Volume || !app || !app->coreIOManager())
    {
    return false;
    }
  QString path = fileName;
  if (path.isEmpty())
    {
    path = QFileDialog::getOpenFileName(this, tr("Import a catalogue of sources"), QString(),
                                        tr("Catalogues (*.txt *.cat *.csv *.xml *.vot *.votable);;All files (*)"));
    if (path.isEmpty())
      {
      return false;
      }
    }
  qSlicerIO::IOProperties properties;
  properties["fileName"] = path;
  properties["referenceNodeID"] = QString::fromUtf8(d->Volume->GetID());
  vtkNew<vtkCollection> loaded;
  vtkNew<vtkMRMLMessageCollection> messages;
  QApplication::setOverrideCursor(Qt::WaitCursor);
  const bool success = app->coreIOManager()->loadNodes("SoFiACatalogFile", properties, loaded, messages);
  QApplication::restoreOverrideCursor();
  vtkMRMLTableNode* table = nullptr;
  for (int index = 0; index < loaded->GetNumberOfItems() && !table; index++)
    {
    table = vtkMRMLTableNode::SafeDownCast(loaded->GetItemAsObject(index));
    }
  if (!success || !table)
    {
    const QString error = QString::fromStdString(messages->GetAllMessagesAsString()).trimmed();
    d->Status->setText(error.isEmpty() ? tr("The catalogue could not be imported") : error);
    return false;
    }
  this->updateFromScene();
  this->setCatalogueNode(table);
  const int rows = table->GetTable() ? static_cast<int>(table->GetTable()->GetNumberOfRows()) : 0;
  d->Status->setText(rows == 1 ? tr("1 source imported") : tr("%1 sources imported").arg(rows));
  return true;
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::onCurrentRowChanged(const QModelIndex& current, const QModelIndex& previous)
{
  Q_UNUSED(previous);
  if (current.isValid())
    {
    this->selectSource(current.row());
    // several sources selected: all their points drawn as selected
    this->onSelectionChanged();
    }
}

//-----------------------------------------------------------------------------
QList<int> qSlicerAstroSourcesSection::selectedRows() const
{
  Q_D(const qSlicerAstroSourcesSection);
  QList<int> rows;
  QItemSelectionModel* selection = d->Table->selectionModel();
  if (!selection || !d->catalogue())
    {
    return rows;
    }
  for (const QModelIndex& index : selection->selectedRows())
    {
    if (!rows.contains(index.row()))
      {
      rows << index.row();
      }
    }
  std::sort(rows.begin(), rows.end());
  return rows;
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::onSelectionChanged()
{
  Q_D(qSlicerAstroSourcesSection);
  const QList<int> rows = this->selectedRows();
  d->DeleteButton->setEnabled(!rows.isEmpty());
  vtkMRMLTableNode* table = d->catalogue();
  if (!table || rows.isEmpty())
    {
    return;
    }
  vtkNew<vtkIntArray> selected;
  for (int row : rows)
    {
    selected->InsertNextValue(row);
    }
  vtkSlicerAstroVolumeLogic::SetSelectedSources(table, selected);
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::deleteSelectedSources()
{
  Q_D(qSlicerAstroSourcesSection);
  const QList<int> rows = this->selectedRows();
  vtkMRMLTableNode* table = d->catalogue();
  if (!table || rows.isEmpty())
    {
    return;
    }
  vtkNew<vtkIntArray> deleted;
  for (int row : rows)
    {
    deleted->InsertNextValue(row);
    }
  d->Table->clearSelection();
  vtkSlicerAstroVolumeLogic::DeleteSources(table, deleted);
  d->Status->setText(rows.size() == 1 ? tr("1 source deleted") : tr("%1 sources deleted").arg(rows.size()));
  d->SelectedSegmentID.clear();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::removeCatalogue(bool ask)
{
  Q_D(qSlicerAstroSourcesSection);
  vtkMRMLTableNode* table = d->catalogue();
  if (!table)
    {
    return;
    }
  if (ask)
    {
    // confirmed in place, under the catalogue
    const int changed = vtkSlicerAstroVolumeLogic::GetNumberOfModifiedSources(table);
    QString text = tr("Remove %1 and the points of its sources from the scene?").arg(QString::fromUtf8(table->GetName()));
    if (changed > 0)
      {
      text += QString(" ") + (changed == 1 ? tr("1 source changed is not exported.") :
                                             tr("%1 sources changed are not exported.").arg(changed));
      }
    d->RemoveText->setText(text);
    d->RemoveConfirm->show();
    return;
    }
  d->RemoveConfirm->hide();
  d->Table->setMRMLTableNode(static_cast<vtkMRMLTableNode*>(nullptr));
  vtkSlicerAstroVolumeLogic::RemoveSourceCatalogue(table);
  d->Status->clear();
  d->SelectedSegmentID.clear();
  this->updateFromScene();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::setPointsMovable(bool movable)
{
  Q_D(qSlicerAstroSourcesSection);
  vtkSlicerAstroVolumeLogic::SetSourcePointsLocked(d->catalogue(), !movable);
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::setPointColor(const QColor& color)
{
  Q_D(qSlicerAstroSourcesSection);
  vtkMRMLMarkupsDisplayNode* displayNode = d->pointsDisplay();
  if (displayNode && color.isValid())
    {
    displayNode->SetColor(color.redF(), color.greenF(), color.blueF());
    d->ColorButton->setIcon(qSlicerAstroColorPicker::swatchIcon(color));
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::setSelectedPointColor(const QColor& color)
{
  Q_D(qSlicerAstroSourcesSection);
  vtkMRMLMarkupsDisplayNode* displayNode = d->pointsDisplay();
  if (displayNode && color.isValid())
    {
    displayNode->SetSelectedColor(color.redF(), color.greenF(), color.blueF());
    d->SelectedColorButton->setIcon(qSlicerAstroColorPicker::swatchIcon(color));
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::setPointSize(double size)
{
  Q_D(qSlicerAstroSourcesSection);
  vtkMRMLMarkupsDisplayNode* displayNode = d->pointsDisplay();
  if (displayNode && size > 0.)
    {
    displayNode->SetGlyphScale(size);
    displayNode->SetTextScale(std::max(1., size));
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::selectSource(int row)
{
  Q_D(qSlicerAstroSourcesSection);
  vtkMRMLTableNode* table = d->catalogue();
  vtkMRMLMarkupsFiducialNode* points = vtkSlicerAstroVolumeLogic::GetSourceCataloguePoints(table);
  if (!points || row < 0 || row >= points->GetNumberOfControlPoints())
    {
    return;
    }
  const std::string sourceID = vtkSlicerAstroVolumeLogic::SelectSource(table, row);
  QStringList parts;
  const QString name = QString::fromStdString(points->GetNthControlPointLabel(row));
  const QString description = QString::fromStdString(points->GetNthControlPointDescription(row));
  for (const QString& part : {name, description})
    {
    if (!part.isEmpty())
      {
      parts << part;
      }
    }
  d->Status->setText(parts.join(QString::fromUtf8(" · ")));

  // the segment of the source in the mask of the data (SoFiA id), selected in
  // the editors of that mask (Mask tab, Segment Editor)
  d->SelectedSegmentID.clear();
  vtkSlicerAstroVolumeLogic* logic = AstroVolumeLogic();
  vtkMRMLSegmentationNode* mask = (logic && d->Volume) ? logic->GetMaskSegmentationForVolume(d->Volume, false) : nullptr;
  d->SelectedSegmentID = QString::fromStdString(vtkSlicerAstroVolumeLogic::GetSourceSegmentID(mask, sourceID.c_str()));
  if (!d->SelectedSegmentID.isEmpty() && d->Scene)
    {
    std::vector<vtkMRMLNode*> editorNodes;
    d->Scene->GetNodesByClass("vtkMRMLSegmentEditorNode", editorNodes);
    for (vtkMRMLNode* node : editorNodes)
      {
      vtkMRMLSegmentEditorNode* editorNode = vtkMRMLSegmentEditorNode::SafeDownCast(node);
      if (editorNode && editorNode->GetSegmentationNode() == mask)
        {
        editorNode->SetSelectedSegmentID(d->SelectedSegmentID.toUtf8().constData());
        }
      }
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::setPointsVisible(bool visible)
{
  Q_D(qSlicerAstroSourcesSection);
  vtkMRMLMarkupsDisplayNode* displayNode = d->pointsDisplay();
  if (displayNode)
    {
    displayNode->SetVisibility(visible || displayNode->GetVisibility2D());
    displayNode->SetVisibility3D(visible);
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::setLabelsVisible(bool visible)
{
  Q_D(qSlicerAstroSourcesSection);
  vtkMRMLMarkupsDisplayNode* displayNode = d->pointsDisplay();
  if (displayNode)
    {
    displayNode->SetPointLabelsVisibility(visible);
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::setSlicesVisible(bool visible)
{
  Q_D(qSlicerAstroSourcesSection);
  vtkMRMLMarkupsDisplayNode* displayNode = d->pointsDisplay();
  if (displayNode)
    {
    displayNode->SetVisibility2D(visible);
    if (visible)
      {
      displayNode->SetVisibility(true);
      }
    }
}

//-----------------------------------------------------------------------------
int qSlicerAstroSourcesSection::modifiedSourceCount() const
{
  Q_D(const qSlicerAstroSourcesSection);
  return vtkSlicerAstroVolumeLogic::GetNumberOfModifiedSources(d->catalogue());
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::updateSummary()
{
  Q_D(qSlicerAstroSourcesSection);
  const int sources = this->sourceCount();
  const int changed = this->modifiedSourceCount();
  QString text = sources == 1 ? tr("1 source") : tr("%1 sources").arg(sources);
  if (changed > 0)
    {
    text += QString::fromUtf8(" · ") + (changed == 1 ? tr("1 changed") : tr("%1 changed").arg(changed)) +
            QString::fromUtf8(" (marked; export to keep the changes)");
    }
  d->Summary->setText(text);
  d->Table->viewport()->update();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::syncFromPoints()
{
  Q_D(qSlicerAstroSourcesSection);
  vtkMRMLTableNode* table = d->catalogue();
  vtkTable* data = table ? table->GetTable() : nullptr;
  vtkMRMLMarkupsFiducialNode* points = vtkSlicerAstroVolumeLogic::GetSourceCataloguePoints(table);
  if (d->Syncing || !data || !points)
    {
    return;
    }
  d->Syncing = true;
  const int rows = static_cast<int>(data->GetNumberOfRows());
  const int count = points->GetNumberOfControlPoints();
  // the points moved: their rows
  for (int i = 0; i < std::min(count, rows) && i < d->PointSnapshot.size(); i++)
    {
    double position[3] = {0., 0., 0.};
    points->GetNthControlPointPosition(i, position);
    const std::array<double, 3>& before = d->PointSnapshot[i];
    if (std::abs(position[0] - before[0]) > 1e-6 || std::abs(position[1] - before[1]) > 1e-6 ||
        std::abs(position[2] - before[2]) > 1e-6)
      {
      vtkSlicerAstroVolumeLogic::UpdateSourceRowFromPoint(table, i);
      }
    }
  // a point placed (Add source): its row
  int added = -1;
  if (count == rows + 1 &&
      points->GetNthControlPointPositionStatus(count - 1) == vtkMRMLMarkupsNode::PositionDefined)
    {
    added = vtkSlicerAstroVolumeLogic::AddSourceRowForNewPoint(table);
    }
  d->takeSnapshots();
  d->Syncing = false;
  // (the points locked or unlocked: Move)
  this->updateShowButtons();
  if (added >= 0)
    {
    this->setAddingSource(false);
    this->selectRow(added);
    d->Status->setText(tr("%1 added").arg(QString::fromStdString(points->GetNthControlPointLabel(added))));
    }
  this->updateSummary();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::syncFromTable()
{
  Q_D(qSlicerAstroSourcesSection);
  vtkMRMLTableNode* table = d->catalogue();
  vtkTable* data = table ? table->GetTable() : nullptr;
  if (d->Syncing || !data)
    {
    return;
    }
  const bool sameShape = data->GetNumberOfRows() == d->CellSnapshot.size() &&
    (d->CellSnapshot.isEmpty() || data->GetNumberOfColumns() == d->CellSnapshot[0].size());
  if (!sameShape)
    {
    // rows deleted or added by the logic
    d->takeSnapshots();
    this->updateSummary();
    return;
    }
  d->Syncing = true;
  vtkMRMLMarkupsFiducialNode* points = vtkSlicerAstroVolumeLogic::GetSourceCataloguePoints(table);
  for (int row = 0; row < d->CellSnapshot.size(); row++)
    {
    for (int column = 0; column < d->CellSnapshot[row].size(); column++)
      {
      const QString value = CellText(data, row, column);
      if (value == d->CellSnapshot[row][column])
        {
        continue;
        }
      const char* name = data->GetColumnName(column);
      if (!name)
        {
        continue;
        }
      // edited in the table: marked, the point follows its position (the
      // other position columns of the row follow the point)
      vtkSlicerAstroVolumeLogic::SetSourceCellModified(table, row, name,
                                                       d->CellSnapshot[row][column].toUtf8().constData());
      if (vtkSlicerAstroVolumeLogic::IsSourcePositionColumn(table, name))
        {
        vtkSlicerAstroVolumeLogic::UpdateSourcePointFromRow(table, row, name);
        }
      else if (points && row < points->GetNumberOfControlPoints() && QString::fromUtf8(name).toLower() == "name")
        {
        points->SetNthControlPointLabel(row, value.toStdString());
        }
      }
    }
  d->takeSnapshots();
  d->Syncing = false;
  this->updateSummary();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::setAddingSource(bool adding)
{
  Q_D(qSlicerAstroSourcesSection);
  vtkMRMLMarkupsFiducialNode* points = vtkSlicerAstroVolumeLogic::GetSourceCataloguePoints(d->catalogue());
  vtkMRMLSelectionNode* selection = d->Scene ? vtkMRMLSelectionNode::SafeDownCast(
    d->Scene->GetNodeByID("vtkMRMLSelectionNodeSingleton")) : nullptr;
  if (adding && (!points || !selection || !d->Interaction))
    {
    adding = false;
    }
  if (adding)
    {
    // the points shown somewhere (the new one is seen where it is placed)
    vtkMRMLMarkupsDisplayNode* display = d->pointsDisplay();
    if (display && !(display->GetVisibility() && (display->GetVisibility2D() || display->GetVisibility3D())))
      {
      d->SlicesButton->setChecked(true);
      }
    selection->SetReferenceActivePlaceNodeClassName("vtkMRMLMarkupsFiducialNode");
    selection->SetActivePlaceNodeID(points->GetID());
    d->Interaction->SetPlaceModePersistence(0);
    d->Interaction->SetCurrentInteractionMode(vtkMRMLInteractionNode::Place);
    }
  else if (d->Interaction && d->Interaction->GetCurrentInteractionMode() == vtkMRMLInteractionNode::Place &&
           points && selection && selection->GetActivePlaceNodeID() &&
           !strcmp(selection->GetActivePlaceNodeID(), points->GetID()))
    {
    d->Interaction->SetCurrentInteractionMode(vtkMRMLInteractionNode::ViewTransform);
    }
  {
  const QSignalBlocker blocker(d->AddButton);
  d->AddButton->setChecked(adding);
  }
  d->AddHint->setVisible(adding);
}

//-----------------------------------------------------------------------------
bool qSlicerAstroSourcesSection::isAddingSource() const
{
  Q_D(const qSlicerAstroSourcesSection);
  return d->AddButton->isChecked();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::onInteractionModeChanged()
{
  Q_D(qSlicerAstroSourcesSection);
  if (d->AddButton->isChecked() && d->Interaction &&
      d->Interaction->GetCurrentInteractionMode() != vtkMRMLInteractionNode::Place)
    {
    // placement ended (right-click, Esc, another tool): a preview point
    // left without position is not a source
    this->setAddingSource(false);
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::onJumpToPoint(vtkObject* caller, void* callData)
{
  Q_UNUSED(caller);
  vtkMRMLInteractionEventData* eventData = reinterpret_cast<vtkMRMLInteractionEventData*>(callData);
  if (!eventData || eventData->GetComponentType() != vtkMRMLMarkupsDisplayNode::ComponentControlPoint)
    {
    return;
    }
  // a point clicked in a view: its source selected (its row, its colour)
  this->selectRow(eventData->GetComponentIndex());
}

//-----------------------------------------------------------------------------
void qSlicerAstroSourcesSection::selectRow(int row)
{
  Q_D(qSlicerAstroSourcesSection);
  qMRMLTableModel* model = d->Table->tableModel();
  QSortFilterProxyModel* proxy = d->Table->sortFilterProxyModel();
  QItemSelectionModel* selection = d->Table->selectionModel();
  if (!model || !selection || row < 0 || row >= this->sourceCount())
    {
    return;
    }
  QModelIndex index = model->index(row, 0);
  if (proxy)
    {
    index = proxy->mapFromSource(index);
    }
  selection->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
  d->Table->scrollTo(index);
}

//-----------------------------------------------------------------------------
bool qSlicerAstroSourcesSection::exportCatalogue(const QString& fileName)
{
  Q_D(qSlicerAstroSourcesSection);
  vtkMRMLTableNode* table = d->catalogue();
  if (!table)
    {
    return false;
    }
  QString path = fileName;
  if (path.isEmpty())
    {
    path = QFileDialog::getSaveFileName(this, tr("Export the catalogue"),
                                        QString::fromUtf8(table->GetName()) + ".csv",
                                        tr("CSV (*.csv);;VOTable (*.xml *.vot *.votable);;Text (*.txt)"));
    if (path.isEmpty())
      {
      return false;
      }
    }
  if (!vtkSlicerAstroVolumeLogic::WriteSourceCatalogue(table, path.toUtf8().constData()))
    {
    d->Status->setText(tr("The catalogue could not be written to %1").arg(path));
    return false;
    }
  d->Status->setText(tr("Exported to %1").arg(QFileInfo(path).fileName()));
  return true;
}
