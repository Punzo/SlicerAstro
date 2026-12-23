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
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

// STD includes
#include <functional>

// SlicerAstro includes
#include <qSlicerAstroMessageWidget.h>
#include <qSlicerAstroSwitch.h>
#include <qSlicerAstroTheme.h>

#include "qSlicerAstroVODatabase.h"
#include "qSlicerAstroVOJobManager.h"
#include "qSlicerAstroVOServicesPage.h"

namespace
{

QString Tr(const char* text)
{
  return qSlicerAstroVOServicesPage::tr(text);
}

QColor Token(const char* name)
{
  return qSlicerAstroTheme::instance()->color(name);
}

QFont ThemeFont(const char* role, int pixelSize, QFont::Weight weight = QFont::Normal)
{
  QFont font = qSlicerAstroTheme::instance()->font(role);
  font.setPixelSize(pixelSize);
  if (weight != QFont::Normal)
    {
    font.setWeight(weight);
    }
  return font;
}

const int IdRole = Qt::UserRole + 1;

/// The kinds of services (mode of the services table)
const char* const Modes[][2] = {
  {"sync", QT_TRANSLATE_NOOP("qSlicerAstroVOServicesPage", "TAP, ObsCore (synchronous queries)")},
  {"async", QT_TRANSLATE_NOOP("qSlicerAstroVOServicesPage", "TAP, ObsCore (asynchronous queries, UWS)")},
  {"hips", QT_TRANSLATE_NOOP("qSlicerAstroVOServicesPage", "Surveys (MocServer of the CDS: cubes HiPS3D, images HiPS)")}};
/// The queries on the sky (geometry of the services table)
const char* const Geometries[][2] = {
  {"", QT_TRANSLATE_NOOP("qSlicerAstroVOServicesPage", "Automatic (INTERSECTS, else CONTAINS)")},
  {"intersects", QT_TRANSLATE_NOOP("qSlicerAstroVOServicesPage", "INTERSECTS (the field of the data, s_region)")},
  {"contains", QT_TRANSLATE_NOOP("qSlicerAstroVOServicesPage", "CONTAINS (the centre of the data, s_ra s_dec)")}};

//-----------------------------------------------------------------------------
/// The services: a rounded row each, with the state of its last answer, its
/// name and title, and chips (off, added, changed)
class ServiceDelegate : public QStyledItemDelegate
{
public:
  explicit ServiceDelegate(QObject* parent)
    : QStyledItemDelegate(parent)
  {
  }
  /// the switch of a row clicked: search the archive or not
  std::function<void(int id, bool enabled)> Toggle;
  static QRectF switchRect(const QRectF& row)
  {
    return QRectF(row.right() - 46., row.top() + 8., 34., 18.);
  }
  bool editorEvent(QEvent* event, QAbstractItemModel* model, const QStyleOptionViewItem& option,
                   const QModelIndex& index) override
  {
    const int id = index.data(IdRole).toInt();
    if (id > 0 && (event->type() == QEvent::MouseButtonRelease || event->type() == QEvent::MouseButtonDblClick))
      {
      QMouseEvent* mouse = static_cast<QMouseEvent*>(event);
      const QRectF row = QRectF(option.rect).adjusted(1., 2., -1., -2.);
      if (mouse->button() == Qt::LeftButton && switchRect(row).adjusted(-4., -4., 4., 4.).contains(QPointF(mouse->pos())))
        {
        if (event->type() == QEvent::MouseButtonRelease && this->Toggle)
          {
          this->Toggle(id, index.data(Qt::UserRole + 2).toMap().value("enabled").toInt() == 0);
          }
        return true;
        }
      }
    return QStyledItemDelegate::editorEvent(event, model, option, index);
  }
  QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex&) const override
  {
    return QSize(option.rect.width(), 56);
  }
  void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
  {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    const QRectF row = QRectF(option.rect).adjusted(1., 2., -1., -2.);
    QPainterPath path;
    path.addRoundedRect(row, 11., 11.);
    if (option.state & QStyle::State_Selected)
      {
      painter->fillPath(path, Token("raised"));
      painter->setPen(QPen(Token("accent"), 1.6));
      }
    else if (option.state & QStyle::State_MouseOver)
      {
      painter->fillPath(path, Token("hover"));
      painter->setPen(QPen(Token("line-strong"), 1.));
      }
    else
      {
      painter->fillPath(path, Token("panel"));
      painter->setPen(QPen(Token("line"), 1.));
      }
    painter->drawPath(path);
    const QVariantMap service = index.data(Qt::UserRole + 2).toMap();
    const bool isNew = index.data(IdRole).toInt() == 0;
    const bool enabled = isNew || service.value("enabled").toInt() != 0;
    // the state of the last answer
    const QString status = service.value("status").toString();
    const QColor dot = status == "ok" ? Token("ok") : status == "error" ? Token("err") : Token("subtle");
    const QRectF dotRect(row.left() + 12., row.top() + 13., 9., 9.);
    painter->setPen(Qt::NoPen);
    painter->setBrush(dot);
    painter->drawEllipse(dotRect);
    // the switch (searched or not), then the chips on the right
    double right = row.right() - 10.;
    if (!isNew)
      {
      const QRectF toggle = switchRect(row);
      qSlicerAstroSwitch::paintSwitch(painter, toggle, enabled ? 1. : 0., true);
      right = toggle.left() - 8.;
      }
    const QFont chip = ThemeFont("label", 10, QFont::DemiBold);
    QStringList chips;
    if (isNew)
      {
      chips << Tr("new");
      }
    else
      {
      if (service.value("builtin").toInt() == 0)
        {
        chips << Tr("added");
        }
      else if (index.data(Qt::UserRole + 3).toBool())
        {
        chips << Tr("changed");
        }
      }
    for (const QString& text : chips)
      {
      const QFontMetricsF metrics(chip);
      const double width = metrics.horizontalAdvance(text) + 14.;
      const QRectF rect(right - width, row.top() + 9., width, metrics.height() + 4.);
      QPainterPath chipPath;
      chipPath.addRoundedRect(rect, rect.height() / 2., rect.height() / 2.);
      QColor tint = Token(text == Tr("off") ? "subtle" : "data");
      tint.setAlpha(36);
      painter->fillPath(chipPath, tint);
      painter->setFont(chip);
      painter->setPen(Token(text == Tr("off") ? "muted" : "data"));
      painter->drawText(rect, Qt::AlignCenter, text);
      right = rect.left() - 6.;
      }
    // name and title
    const double left = dotRect.right() + 10.;
    const QFont name = ThemeFont("body", 13, QFont::DemiBold);
    const QFont title = ThemeFont("label", 11);
    painter->setFont(name);
    painter->setPen(enabled ? Token("text") : Token("muted"));
    const QString nameText = isNew ? Tr("New service") : service.value("name").toString();
    painter->drawText(QRectF(left, row.top() + 7., std::max(10., right - left), 19.), Qt::AlignLeft | Qt::AlignVCenter,
                      QFontMetricsF(name).elidedText(nameText, Qt::ElideRight, std::max(10., right - left)));
    painter->setFont(title);
    painter->setPen(Token("muted"));
    const QString titleText = isNew ? Tr("A TAP service with an ObsCore table") :
                                      service.value("title").toString();
    const double width = row.right() - 10. - left;
    painter->drawText(QRectF(left, row.top() + 28., width, 17.), Qt::AlignLeft | Qt::AlignVCenter,
                      QFontMetricsF(title).elidedText(titleText, Qt::ElideRight, width));
    painter->restore();
  }
};

QLabel* FieldLabel(const QString& text, QWidget* parent)
{
  QLabel* label = new QLabel(text, parent);
  label->setProperty("astroRole", "label");
  return label;
}

} // end of anonymous namespace

//-----------------------------------------------------------------------------
class qSlicerAstroVOServicesPagePrivate
{
  Q_DECLARE_PUBLIC(qSlicerAstroVOServicesPage);

protected:
  qSlicerAstroVOServicesPage* const q_ptr;

public:
  qSlicerAstroVOServicesPagePrivate(qSlicerAstroVOServicesPage& object)
    : q_ptr(&object)
  {
  }

  void init();
  /// The values of the editor
  /// Searched or not: saved at once, the switch of the editor and the list follow
  void setServiceEnabled(int id, bool enabled);
  QVariantMap editorValues() const;
  /// The editor shows a service (or a new one: id 0)
  void showService(int id);
  void updateButtons();
  void updateSummary();
  void updateStatus(const QVariantMap& service);
  /// Ask inline before an action (no dialog): the message with two buttons
  void confirm(const QString& kind, const QString& text, const QString& action, const QString& actionText,
               const QString& keepText);

  QPointer<qSlicerAstroVODatabase> Database;
  QPointer<qSlicerAstroVOJobManager> Jobs;
  int Current{-1};
  /// the service to show after the user chose to keep or drop the changes
  int Pending{-1};
  /// the confirmation shown: remove, reset, switch
  QString Confirm;
  bool Updating{false};

  QLabel* Summary{nullptr};
  QListWidget* List{nullptr};
  QFrame* Editor{nullptr};
  QLabel* Title{nullptr};
  QLabel* Subtitle{nullptr};
  QCheckBox* EnabledCheckBox{nullptr};
  QLineEdit* NameEdit{nullptr};
  QLineEdit* TitleEdit{nullptr};
  QLineEdit* UrlEdit{nullptr};
  QComboBox* ModeCombo{nullptr};
  QComboBox* GeometryCombo{nullptr};
  QPlainTextEdit* NoteEdit{nullptr};
  QLabel* AccountLabel{nullptr};
  QLabel* StatusLabel{nullptr};
  qSlicerAstroMessageWidget* Message{nullptr};
  QPushButton* TestButton{nullptr};
  QPushButton* SaveButton{nullptr};
  QPushButton* DiscardButton{nullptr};
  QPushButton* ResetButton{nullptr};
  QPushButton* RemoveButton{nullptr};

  // the IVOA registry, in place of the editor
  void fillRegistry();
  QFrame* RegistryCard{nullptr};
  QLineEdit* RegistryKeywords{nullptr};
  QComboBox* RegistryWaveband{nullptr};
  QPushButton* RegistrySearchButton{nullptr};
  qSlicerAstroMessageWidget* RegistryMessage{nullptr};
  QListWidget* RegistryList{nullptr};
  QPushButton* RegistryAddButton{nullptr};
  QVariantList RegistryResults;
};

//-----------------------------------------------------------------------------
void qSlicerAstroVOServicesPagePrivate::init()
{
  Q_Q(qSlicerAstroVOServicesPage);
  q->setObjectName("AstroVOServicesPage");
  QVBoxLayout* layout = new QVBoxLayout(q);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(10);

  // header: title, summary, back to the results
  QHBoxLayout* header = new QHBoxLayout();
  header->setSpacing(10);
  QLabel* overline = new QLabel(Tr("Archives"), q);
  qSlicerAstroTheme::setLabelRole(overline, "overline");
  header->addWidget(overline);
  this->Summary = new QLabel(q);
  this->Summary->setObjectName("AstroVOServicesSummary");
  this->Summary->setProperty("astroRole", "note");
  header->addWidget(this->Summary, 1);
  QPushButton* restore = new QPushButton(qSlicerAstroTheme::instance()->icon("reset", "text"),
                                         Tr("Restore SlicerAstro's archives"), q);
  restore->setObjectName("AstroVOServicesRestoreButton");
  restore->setToolTip(Tr("The archives of SlicerAstro back as SlicerAstro describes them: the removed ones are "
                         "added again, your changes of them are undone. The archives you added stay."));
  header->addWidget(restore);
  QPushButton* back = new QPushButton(qSlicerAstroTheme::instance()->icon("chevronLeft", "text"),
                                      Tr("Back to the results"), q);
  back->setObjectName("AstroVOServicesBackButton");
  header->addWidget(back);
  layout->addLayout(header);

  QHBoxLayout* body = new QHBoxLayout();
  body->setSpacing(14);
  // the list of the services
  QVBoxLayout* left = new QVBoxLayout();
  left->setSpacing(8);
  this->List = new QListWidget(q);
  this->List->setObjectName("AstroVOServicesList");
  this->List->setFrameShape(QFrame::NoFrame);
  this->List->setMouseTracking(true);
  this->List->viewport()->setAttribute(Qt::WA_Hover, true);
  this->List->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
  this->List->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  this->List->setStyleSheet("QListWidget { background: transparent; border: none; outline: 0; }");
  this->List->viewport()->setAutoFillBackground(false);
  ServiceDelegate* delegate = new ServiceDelegate(this->List);
  delegate->Toggle = [this, q](int id, bool enabled)
    {
    // (after the click: the list is filled again)
    QTimer::singleShot(0, q, [this, id, enabled]() { this->setServiceEnabled(id, enabled); });
    };
  this->List->setItemDelegate(delegate);
  this->List->setFixedWidth(330);
  left->addWidget(this->List, 1);
  QPushButton* add = new QPushButton(qSlicerAstroTheme::instance()->icon("plus", "text"), Tr("Add a service"), q);
  add->setObjectName("AstroVOServicesAddButton");
  add->setToolTip(Tr("Any TAP service with an ObsCore table (ivoa.obscore), or a MocServer"));
  left->addWidget(add);
  QPushButton* registry = new QPushButton(qSlicerAstroTheme::instance()->icon("search", "text"),
                                          Tr("Find in the registry"), q);
  registry->setObjectName("AstroVOServicesRegistryButton");
  registry->setToolTip(Tr("The archives of the Virtual Observatory (IVOA registry): TAP services with an ObsCore "
                          "table, by keywords and waveband"));
  left->addWidget(registry);
  body->addLayout(left);

  // the editor
  this->Editor = new QFrame(q);
  this->Editor->setObjectName("AstroVOServiceEditor");
  this->Editor->setProperty("astroRole", "card");
  QVBoxLayout* editor = new QVBoxLayout(this->Editor);
  editor->setContentsMargins(18, 16, 18, 16);
  editor->setSpacing(10);
  this->Title = new QLabel(this->Editor);
  this->Title->setObjectName("AstroVOServiceTitle");
  qSlicerAstroTheme::setLabelRole(this->Title, "section");
  editor->addWidget(this->Title);
  this->Subtitle = new QLabel(this->Editor);
  this->Subtitle->setProperty("astroRole", "note");
  this->Subtitle->setWordWrap(true);
  editor->addWidget(this->Subtitle);
  this->EnabledCheckBox = new qSlicerAstroSwitch(Tr("Search this archive"), this->Editor);
  this->EnabledCheckBox->setObjectName("AstroVOServiceEnabled");
  editor->addWidget(this->EnabledCheckBox);

  QFormLayout* form = new QFormLayout();
  form->setHorizontalSpacing(14);
  form->setVerticalSpacing(8);
  form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
  form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  this->NameEdit = new QLineEdit(this->Editor);
  this->NameEdit->setObjectName("AstroVOServiceName");
  this->NameEdit->setPlaceholderText(Tr("Short name, e.g. CADC"));
  form->addRow(FieldLabel(Tr("Name"), this->Editor), this->NameEdit);
  this->TitleEdit = new QLineEdit(this->Editor);
  this->TitleEdit->setObjectName("AstroVOServiceTitleEdit");
  this->TitleEdit->setPlaceholderText(Tr("e.g. Canadian Astronomy Data Centre"));
  form->addRow(FieldLabel(Tr("Title"), this->Editor), this->TitleEdit);
  this->UrlEdit = new QLineEdit(this->Editor);
  this->UrlEdit->setObjectName("AstroVOServiceUrl");
  this->UrlEdit->setPlaceholderText(Tr("https://example.org/tap"));
  this->UrlEdit->setFont(qSlicerAstroTheme::instance()->font("mono"));
  form->addRow(FieldLabel(Tr("Address"), this->Editor), this->UrlEdit);
  this->ModeCombo = new QComboBox(this->Editor);
  this->ModeCombo->setObjectName("AstroVOServiceMode");
  for (size_t index = 0; index < sizeof(Modes) / sizeof(Modes[0]); ++index)
    {
    this->ModeCombo->addItem(qSlicerAstroVOServicesPage::tr(Modes[index][1]), QString(Modes[index][0]));
    }
  form->addRow(FieldLabel(Tr("Kind"), this->Editor), this->ModeCombo);
  this->GeometryCombo = new QComboBox(this->Editor);
  this->GeometryCombo->setObjectName("AstroVOServiceGeometry");
  for (size_t index = 0; index < sizeof(Geometries) / sizeof(Geometries[0]); ++index)
    {
    this->GeometryCombo->addItem(qSlicerAstroVOServicesPage::tr(Geometries[index][1]), QString(Geometries[index][0]));
    }
  this->GeometryCombo->setToolTip(Tr("How the circle searched is compared with the data in the ObsCore query: "
                                     "INTERSECTS uses the field of the data, CONTAINS its centre (some services "
                                     "do not support INTERSECTS)."));
  form->addRow(FieldLabel(Tr("Query on the sky"), this->Editor), this->GeometryCombo);
  this->NoteEdit = new QPlainTextEdit(this->Editor);
  this->NoteEdit->setObjectName("AstroVOServiceNote");
  this->NoteEdit->setPlaceholderText(Tr("What it holds, if its data need an account..."));
  this->NoteEdit->setFixedHeight(64);
  form->addRow(FieldLabel(Tr("Note"), this->Editor), this->NoteEdit);
  this->AccountLabel = new QLabel(this->Editor);
  this->AccountLabel->setObjectName("AstroVOServiceAccount");
  this->AccountLabel->setWordWrap(true);
  this->AccountLabel->setTextFormat(Qt::RichText);
  this->AccountLabel->setOpenExternalLinks(true);
  form->addRow(FieldLabel(Tr("Account"), this->Editor), this->AccountLabel);
  this->StatusLabel = new QLabel(this->Editor);
  this->StatusLabel->setObjectName("AstroVOServiceStatus");
  this->StatusLabel->setWordWrap(true);
  this->StatusLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
  form->addRow(FieldLabel(Tr("Last answer"), this->Editor), this->StatusLabel);
  editor->addLayout(form);

  this->Message = new qSlicerAstroMessageWidget(this->Editor);
  this->Message->setObjectName("AstroVOServiceMessage");
  editor->addWidget(this->Message);
  editor->addStretch(1);

  QHBoxLayout* buttons = new QHBoxLayout();
  buttons->setSpacing(8);
  this->TestButton = new QPushButton(qSlicerAstroTheme::instance()->icon("run", "text"), Tr("Test"), this->Editor);
  this->TestButton->setObjectName("AstroVOServiceTestButton");
  this->TestButton->setToolTip(Tr("Ask the service (with the values above, saved or not): an ObsCore query of one "
                                  "row, or the list of a MocServer"));
  this->SaveButton = new QPushButton(qSlicerAstroTheme::instance()->icon("check", "text"), Tr("Save"), this->Editor);
  this->SaveButton->setObjectName("AstroVOServiceSaveButton");
  this->SaveButton->setProperty("astroRole", "primary");
  this->SaveButton->setToolTip(Tr("Keep the changes (in the settings of SlicerAstro: for every VO folder)"));
  this->DiscardButton = new QPushButton(qSlicerAstroTheme::instance()->icon("undo", "text"), Tr("Discard changes"),
                                        this->Editor);
  this->DiscardButton->setObjectName("AstroVOServiceDiscardButton");
  this->ResetButton = new QPushButton(qSlicerAstroTheme::instance()->icon("reset", "text"), Tr("Reset"), this->Editor);
  this->ResetButton->setObjectName("AstroVOServiceResetButton");
  this->ResetButton->setToolTip(Tr("Back to the description of SlicerAstro"));
  this->RemoveButton = new QPushButton(qSlicerAstroTheme::instance()->icon("trash", "text"), Tr("Remove"),
                                       this->Editor);
  this->RemoveButton->setObjectName("AstroVOServiceRemoveButton");
  this->RemoveButton->setProperty("astroRole", "danger");
  buttons->addWidget(this->TestButton);
  buttons->addWidget(this->SaveButton);
  buttons->addWidget(this->DiscardButton);
  buttons->addStretch(1);
  buttons->addWidget(this->ResetButton);
  buttons->addWidget(this->RemoveButton);
  editor->addLayout(buttons);
  body->addWidget(this->Editor, 1);

  // the registry (in place of the editor)
  this->RegistryCard = new QFrame(q);
  this->RegistryCard->setObjectName("AstroVORegistryCard");
  this->RegistryCard->setProperty("astroRole", "card");
  QVBoxLayout* registryLayout = new QVBoxLayout(this->RegistryCard);
  registryLayout->setContentsMargins(18, 16, 18, 16);
  registryLayout->setSpacing(10);
  QLabel* registryTitle = new QLabel(Tr("Archives of the Virtual Observatory"), this->RegistryCard);
  qSlicerAstroTheme::setLabelRole(registryTitle, "section");
  registryLayout->addWidget(registryTitle);
  QLabel* registryNote = new QLabel(Tr("The TAP services with an ObsCore table of the IVOA registry (RegTAP). An "
                                       "archive added is searched with the others; its data may need an account "
                                       "(see its page)."), this->RegistryCard);
  registryNote->setProperty("astroRole", "note");
  registryNote->setWordWrap(true);
  registryLayout->addWidget(registryNote);
  QHBoxLayout* registrySearch = new QHBoxLayout();
  registrySearch->setSpacing(8);
  this->RegistryKeywords = new QLineEdit(this->RegistryCard);
  this->RegistryKeywords->setObjectName("AstroVORegistryKeywords");
  this->RegistryKeywords->setPlaceholderText(Tr("Keywords, e.g. ASKAP, VLBI, LOFAR (empty: all)"));
  this->RegistryKeywords->setClearButtonEnabled(true);
  registrySearch->addWidget(this->RegistryKeywords, 1);
  this->RegistryWaveband = new QComboBox(this->RegistryCard);
  this->RegistryWaveband->setObjectName("AstroVORegistryWaveband");
  const char* wavebands[][2] = {{"", QT_TRANSLATE_NOOP("qSlicerAstroVOServicesPage", "Any waveband")},
                                {"radio", QT_TRANSLATE_NOOP("qSlicerAstroVOServicesPage", "Radio")},
                                {"millimeter", QT_TRANSLATE_NOOP("qSlicerAstroVOServicesPage", "Millimetre")},
                                {"infrared", QT_TRANSLATE_NOOP("qSlicerAstroVOServicesPage", "Infrared")},
                                {"optical", QT_TRANSLATE_NOOP("qSlicerAstroVOServicesPage", "Optical")},
                                {"uv", QT_TRANSLATE_NOOP("qSlicerAstroVOServicesPage", "Ultraviolet")},
                                {"x-ray", QT_TRANSLATE_NOOP("qSlicerAstroVOServicesPage", "X-ray")},
                                {"gamma-ray", QT_TRANSLATE_NOOP("qSlicerAstroVOServicesPage", "Gamma-ray")}};
  for (const auto& waveband : wavebands)
    {
    this->RegistryWaveband->addItem(qSlicerAstroVOServicesPage::tr(waveband[1]), QString(waveband[0]));
    }
  registrySearch->addWidget(this->RegistryWaveband);
  this->RegistrySearchButton = new QPushButton(qSlicerAstroTheme::instance()->icon("search", "on-accent"), Tr("Find"),
                                               this->RegistryCard);
  this->RegistrySearchButton->setObjectName("AstroVORegistrySearchButton");
  this->RegistrySearchButton->setProperty("astroRole", "primary");
  registrySearch->addWidget(this->RegistrySearchButton);
  registryLayout->addLayout(registrySearch);
  this->RegistryMessage = new qSlicerAstroMessageWidget(this->RegistryCard);
  this->RegistryMessage->setObjectName("AstroVORegistryMessage");
  registryLayout->addWidget(this->RegistryMessage);
  this->RegistryList = new QListWidget(this->RegistryCard);
  this->RegistryList->setObjectName("AstroVORegistryList");
  this->RegistryList->setWordWrap(true);
  this->RegistryList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
  this->RegistryList->setSpacing(2);
  registryLayout->addWidget(this->RegistryList, 1);
  QHBoxLayout* registryButtons = new QHBoxLayout();
  registryButtons->setSpacing(8);
  this->RegistryAddButton = new QPushButton(qSlicerAstroTheme::instance()->icon("plus", "on-accent"),
                                            Tr("Add to the archives"), this->RegistryCard);
  this->RegistryAddButton->setObjectName("AstroVORegistryAddButton");
  this->RegistryAddButton->setProperty("astroRole", "primary");
  this->RegistryAddButton->setEnabled(false);
  QPushButton* registryClose = new QPushButton(qSlicerAstroTheme::instance()->icon("close", "text"), Tr("Close"),
                                               this->RegistryCard);
  registryClose->setObjectName("AstroVORegistryCloseButton");
  registryButtons->addWidget(this->RegistryAddButton);
  registryButtons->addStretch(1);
  registryButtons->addWidget(registryClose);
  registryLayout->addLayout(registryButtons);
  this->RegistryCard->setVisible(false);
  body->addWidget(this->RegistryCard, 1);
  layout->addLayout(body, 1);

  QObject::connect(registry, &QPushButton::clicked, q, [q]() { q->showRegistry(true); });
  QObject::connect(registryClose, &QPushButton::clicked, q, [q]() { q->showRegistry(false); });
  QObject::connect(this->RegistrySearchButton, &QPushButton::clicked, q, [this, q]()
    {
    q->findInRegistry(this->RegistryKeywords->text(), this->RegistryWaveband->currentData().toString());
    });
  QObject::connect(this->RegistryKeywords, &QLineEdit::returnPressed, this->RegistrySearchButton, &QPushButton::click);
  QObject::connect(this->RegistryList, &QListWidget::currentRowChanged, q, [this](int row)
    {
    const QVariantMap entry = this->RegistryResults.value(row).toMap();
    this->RegistryAddButton->setEnabled(row >= 0 && !entry.value("known").toBool());
    });
  QObject::connect(this->RegistryAddButton, &QPushButton::clicked, q,
                   [this, q]() { q->addFromRegistry(this->RegistryList->currentRow()); });

  QObject::connect(back, &QPushButton::clicked, q, &qSlicerAstroVOServicesPage::closeRequested);
  QObject::connect(restore, &QPushButton::clicked, q, [this]()
    {
    if (this->Current < 0)
      {
      this->Editor->setVisible(true);
      }
    this->confirm("warning", Tr("Restore the archives of SlicerAstro? The removed ones come back and your changes of "
                                "them are undone; the archives you added stay."),
                  "restore", Tr("Restore"), Tr("Keep them as they are"));
    });
  QObject::connect(add, &QPushButton::clicked, q, &qSlicerAstroVOServicesPage::addService);
  QObject::connect(this->List, &QListWidget::currentItemChanged, q, [this](QListWidgetItem* item)
    {
    if (this->Updating || !item)
      {
      return;
      }
    const int id = item->data(IdRole).toInt();
    if (id == this->Current)
      {
      return;
      }
    Q_Q(qSlicerAstroVOServicesPage);
    if (q->hasChanges())
      {
      // the changes first: save or drop them (asked inline)
      this->Pending = id;
      this->Updating = true;
      for (int row = 0; row < this->List->count(); ++row)
        {
        if (this->List->item(row)->data(IdRole).toInt() == this->Current)
          {
          this->List->setCurrentRow(row);
          }
        }
      this->Updating = false;
      this->confirm("warning", Tr("The changes of %1 are not saved.").arg(this->NameEdit->text()), "switch",
                    Tr("Discard them"), Tr("Keep editing"));
      return;
      }
    this->showService(id);
    });
  const QList<QLineEdit*> fields = {this->NameEdit, this->TitleEdit, this->UrlEdit};
  for (QLineEdit* field : fields)
    {
    QObject::connect(field, &QLineEdit::textChanged, q, [this]() { this->updateButtons(); });
    }
  QObject::connect(this->NoteEdit, &QPlainTextEdit::textChanged, q, [this]() { this->updateButtons(); });
  // searched or not: saved at once (as the switch of its row)
  QObject::connect(this->EnabledCheckBox, &QCheckBox::toggled, q, [this](bool enabled)
    {
    if (this->Current > 0 && !this->Updating)
      {
      this->setServiceEnabled(this->Current, enabled);
      }
    this->updateButtons();
    });
  QObject::connect(this->ModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), q, [this]()
    {
    // a MocServer has no ObsCore query on the sky
    this->GeometryCombo->setEnabled(this->ModeCombo->currentData().toString() != "hips");
    this->updateButtons();
    });
  QObject::connect(this->GeometryCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), q,
                   [this]() { this->updateButtons(); });
  QObject::connect(this->SaveButton, &QPushButton::clicked, q, [q]() { q->save(); });
  QObject::connect(this->TestButton, &QPushButton::clicked, q, [q]() { q->test(); });
  QObject::connect(this->DiscardButton, &QPushButton::clicked, q, [this]()
    {
    this->Message->clearMessage();
    this->showService(this->Current);
    });
  QObject::connect(this->ResetButton, &QPushButton::clicked, q, [this]()
    {
    this->confirm("warning", Tr("Back to the description of SlicerAstro: your changes of %1 are removed.")
                               .arg(this->NameEdit->text()),
                  "reset", Tr("Reset"), Tr("Keep the changes"));
    });
  QObject::connect(this->RemoveButton, &QPushButton::clicked, q, [this]()
    {
    const bool builtin = this->Database &&
                         this->Database->service(this->Current).value("builtin").toInt() != 0;
    this->confirm("warning", builtin ?
                    Tr("Remove %1 from the archives? Restore SlicerAstro's archives brings it back. The results "
                       "of its searches go with it; the retrieved data stay.").arg(this->NameEdit->text()) :
                    Tr("Remove %1 from the archives? The results of its searches go with it; the retrieved data "
                       "stay.").arg(this->NameEdit->text()),
                  "remove", Tr("Remove"), Tr("Keep it"));
    });
  QObject::connect(this->Message, &qSlicerAstroMessageWidget::actionTriggered, q, [this](const QString& name)
    {
    Q_Q(qSlicerAstroVOServicesPage);
    const QString confirmation = this->Confirm;
    this->Confirm.clear();
    this->Message->clearMessage();
    if (name != "yes" || !this->Database)
      {
      return;
      }
    if (confirmation == "remove")
      {
      if (!this->Database->removeService(this->Current))
        {
        this->Message->showMessage("error", this->Database->lastError());
        return;
        }
      this->Current = -1;
      q->refresh();
      }
    else if (confirmation == "reset")
      {
      if (!this->Database->resetService(this->Current))
        {
        this->Message->showMessage("error", this->Database->lastError());
        return;
        }
      q->refresh();
      this->Message->showMessage("success", Tr("%1 is back to the description of SlicerAstro.")
                                              .arg(this->Database->service(this->Current).value("name").toString()));
      }
    else if (confirmation == "restore")
      {
      if (!this->Database->restoreServices())
        {
        this->Message->showMessage("error", this->Database->lastError());
        return;
        }
      q->refresh();
      this->Message->showMessage("success", Tr("The archives of SlicerAstro are restored."));
      }
    else if (confirmation == "switch")
      {
      const int pending = this->Pending;
      this->Pending = -1;
      this->Current = -1;
      q->refresh();
      if (pending == 0)
        {
        // (Add a service with changes not saved: the new one, empty)
        q->addService();
        }
      else
        {
        q->selectService(pending);
        }
      }
    });
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOServicesPagePrivate::confirm(const QString& kind, const QString& text, const QString& action,
                                                const QString& actionText, const QString& keepText)
{
  this->Confirm = action;
  this->Message->showMessage(kind, text);
  this->Message->addAction("yes", actionText, true)->setToolTip(Tr("Do it, as the message says."));
  this->Message->addAction("no", keepText)->setToolTip(Tr("Go back: nothing changes."));
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOServicesPagePrivate::setServiceEnabled(int id, bool enabled)
{
  if (!this->Database || id <= 0)
    {
    return;
    }
  if (id == this->Current && this->EnabledCheckBox->isChecked() != enabled)
    {
    const QSignalBlocker blocker(this->EnabledCheckBox);
    this->EnabledCheckBox->setChecked(enabled);
    }
  // saved (the settings), the list and the editor follow
  this->Database->setServiceEnabled(id, enabled);
  this->updateButtons();
}

//-----------------------------------------------------------------------------
QVariantMap qSlicerAstroVOServicesPagePrivate::editorValues() const
{
  QVariantMap values;
  values.insert("name", this->NameEdit->text().trimmed());
  values.insert("title", this->TitleEdit->text().trimmed());
  values.insert("url", this->UrlEdit->text().trimmed());
  values.insert("mode", this->ModeCombo->currentData().toString());
  values.insert("geometry", this->GeometryCombo->currentData().toString());
  values.insert("note", this->NoteEdit->toPlainText().trimmed());
  values.insert("enabled", this->EnabledCheckBox->isChecked());
  return values;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOServicesPagePrivate::showService(int id)
{
  this->Current = id;
  this->Confirm.clear();
  this->Message->clearMessage();
  const QVariantMap service = (id > 0 && this->Database) ? this->Database->service(id) : QVariantMap();
  this->Editor->setVisible(id >= 0);
  this->RegistryCard->setVisible(false);
  const QSignalBlocker nameBlocker(this->NameEdit);
  const QSignalBlocker titleBlocker(this->TitleEdit);
  const QSignalBlocker urlBlocker(this->UrlEdit);
  const QSignalBlocker noteBlocker(this->NoteEdit);
  const QSignalBlocker enabledBlocker(this->EnabledCheckBox);
  const QSignalBlocker modeBlocker(this->ModeCombo);
  const QSignalBlocker geometryBlocker(this->GeometryCombo);
  if (id == 0)
    {
    this->Title->setText(Tr("New service"));
    this->Subtitle->setText(Tr("A TAP service with an ObsCore table (ivoa.obscore): its address, then Test and "
                               "Save. It is searched with the other archives."));
    }
  else
    {
    this->Title->setText(service.value("name").toString());
    this->Subtitle->setText(service.value("builtin").toInt() != 0 ?
                              Tr("An archive of the list of SlicerAstro: your changes are kept in the settings; "
                                 "Reset brings its description back.") :
                              Tr("An archive you added (kept in the settings of SlicerAstro)."));
    }
  this->NameEdit->setText(service.value("name").toString());
  this->TitleEdit->setText(service.value("title").toString());
  this->UrlEdit->setText(service.value("url").toString());
  this->NoteEdit->setPlainText(service.value("note").toString());
  this->EnabledCheckBox->setChecked(id == 0 || service.value("enabled").toInt() != 0);
  const int mode = this->ModeCombo->findData(service.value("mode").toString().isEmpty() ?
                                               QString("sync") : service.value("mode").toString());
  this->ModeCombo->setCurrentIndex(std::max(0, mode));
  this->GeometryCombo->setCurrentIndex(std::max(0, this->GeometryCombo->findData(service.value("geometry").toString())));
  this->GeometryCombo->setEnabled(this->ModeCombo->currentData().toString() != "hips");
  // the account the data need (from the description of the service)
  const QVariantMap account = id > 0 && this->Database ? this->Database->serviceAccount(id) : QVariantMap();
  if (account.isEmpty())
    {
    this->AccountLabel->setText(Tr("None: the public data without an account"));
    }
  else
    {
    QString text = account.value("title", account.value("kind")).toString().toHtmlEscaped();
    const QString signup = account.value("signup").toString();
    if (QUrl(signup).scheme().startsWith("http"))
      {
      text += QString(" · <a href=\"%1\" style=\"color: %2; text-decoration: none;\">%3</a>")
                .arg(signup.toHtmlEscaped(), Token("accent").name(), Tr("create an account"));
      }
    text += "<br>" + Tr("Sign in from a result of the archive (its details).").toHtmlEscaped();
    this->AccountLabel->setText(text);
    }
  this->updateStatus(service);
  this->updateButtons();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOServicesPagePrivate::updateStatus(const QVariantMap& service)
{
  const QString status = service.value("status").toString();
  const QString checked = service.value("checked").toString();
  QString when;
  if (!checked.isEmpty())
    {
    const QDateTime time = QDateTime::fromString(checked, Qt::ISODate);
    when = time.isValid() ? time.toLocalTime().toString("dd MM yyyy HH:mm") : checked;
    }
  QString text;
  QColor colour = Token("muted");
  if (status == "ok")
    {
    colour = Token("ok");
    text = service.value("status_message").toString();
    text = (text.isEmpty() ? Tr("Answered") : text) + (when.isEmpty() ? QString() : " · " + when);
    }
  else if (status == "error")
    {
    colour = Token("err");
    text = service.value("status_message").toString() + (when.isEmpty() ? QString() : " · " + when);
    }
  else
    {
    text = Tr("Not asked yet: Test asks it now.");
    }
  this->StatusLabel->setText(text);
  QPalette palette = this->StatusLabel->palette();
  palette.setColor(QPalette::WindowText, colour);
  this->StatusLabel->setPalette(palette);
  this->StatusLabel->setStyleSheet(QString("color: %1;").arg(colour.name()));
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOServicesPagePrivate::updateButtons()
{
  Q_Q(qSlicerAstroVOServicesPage);
  const bool changed = q->hasChanges();
  const QVariantMap service = this->Current > 0 && this->Database ? this->Database->service(this->Current) :
                                                                    QVariantMap();
  const bool builtin = service.value("builtin").toInt() != 0;
  this->SaveButton->setEnabled(changed);
  this->DiscardButton->setVisible(this->Current > 0);
  this->DiscardButton->setEnabled(changed);
  this->ResetButton->setVisible(builtin);
  this->ResetButton->setEnabled(builtin && this->Database && this->Database->isServiceChanged(this->Current));
  this->RemoveButton->setVisible(this->Current > 0);
  this->TestButton->setEnabled(!this->UrlEdit->text().trimmed().isEmpty());
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOServicesPagePrivate::updateSummary()
{
  if (!this->Database)
    {
    return;
    }
  const QVariantList services = this->Database->services();
  int searched = 0;
  int failing = 0;
  for (const QVariant& value : services)
    {
    const QVariantMap service = value.toMap();
    searched += service.value("enabled").toInt() != 0 ? 1 : 0;
    failing += service.value("enabled").toInt() != 0 && service.value("status").toString() == "error" ? 1 : 0;
    }
  QString text = Tr("%1 archives · %2 searched").arg(services.size()).arg(searched);
  if (failing > 0)
    {
    text += " · " + Tr("%1 not answering").arg(failing);
    }
  this->Summary->setText(text);
}

//-----------------------------------------------------------------------------
qSlicerAstroVOServicesPage::qSlicerAstroVOServicesPage(QWidget* parent)
  : QWidget(parent)
  , d_ptr(new qSlicerAstroVOServicesPagePrivate(*this))
{
  Q_D(qSlicerAstroVOServicesPage);
  d->init();
}

//-----------------------------------------------------------------------------
qSlicerAstroVOServicesPage::~qSlicerAstroVOServicesPage() = default;

//-----------------------------------------------------------------------------
void qSlicerAstroVOServicesPage::setDatabase(qSlicerAstroVODatabase* database)
{
  Q_D(qSlicerAstroVOServicesPage);
  if (d->Database)
    {
    QObject::disconnect(d->Database, nullptr, this, nullptr);
    }
  d->Database = database;
  if (database)
    {
    QObject::connect(database, &qSlicerAstroVODatabase::servicesChanged, this, &qSlicerAstroVOServicesPage::refresh);
    // another VO folder: its own ids (the editor starts again)
    QObject::connect(database, &qSlicerAstroVODatabase::opened, this, [this]()
      {
      Q_D(qSlicerAstroVOServicesPage);
      d->Current = -1;
      d->Pending = -1;
      d->Confirm.clear();
      d->Message->clearMessage();
      this->refresh();
      });
    }
  this->refresh();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOServicesPage::setJobManager(qSlicerAstroVOJobManager* jobs)
{
  Q_D(qSlicerAstroVOServicesPage);
  d->Jobs = jobs;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOServicesPage::refresh()
{
  Q_D(qSlicerAstroVOServicesPage);
  if (!d->Database)
    {
    return;
    }
  // (the registry, when shown, stays: the list changes beside it)
  const bool registryShown = this->isRegistryShown();
  d->Updating = true;
  d->List->clear();
  const QVariantList services = d->Database->services();
  int current = -1;
  for (const QVariant& value : services)
    {
    const QVariantMap service = value.toMap();
    QListWidgetItem* item = new QListWidgetItem(d->List);
    item->setData(IdRole, service.value("id"));
    item->setData(Qt::UserRole + 2, service);
    item->setData(Qt::UserRole + 3, d->Database->isServiceChanged(service.value("id").toInt()));
    item->setToolTip(service.value("url").toString());
    if (service.value("id").toInt() == d->Current)
      {
      current = d->List->count() - 1;
      }
    }
  if (d->Current == 0)
    {
    QListWidgetItem* item = new QListWidgetItem(d->List);
    item->setData(IdRole, 0);
    current = d->List->count() - 1;
    }
  if (current < 0 && d->List->count() > 0)
    {
    current = 0;
    }
  d->List->setCurrentRow(current);
  d->Updating = false;
  d->updateSummary();
  const int id = current >= 0 ? d->List->item(current)->data(IdRole).toInt() : -1;
  if (id != d->Current || !this->hasChanges())
    {
    // (the editor keeps the changes being made)
    const qSlicerAstroMessageWidget* message = d->Message;
    const QString kind = message->kind();
    const QString text = message->text();
    d->showService(id);
    if (!text.isEmpty() && kind != "warning")
      {
      d->Message->showMessage(kind, text);
      }
    }
  else
    {
    // the changes being made stay; searched or not follows the saved value
    const QVariantMap service = d->Database->service(id);
    const QSignalBlocker enabledBlocker(d->EnabledCheckBox);
    d->EnabledCheckBox->setChecked(service.value("enabled").toInt() != 0);
    d->updateStatus(service);
    d->updateButtons();
    }
  if (registryShown)
    {
    d->Editor->setVisible(false);
    d->RegistryCard->setVisible(true);
    }
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOServicesPage::currentService() const
{
  Q_D(const qSlicerAstroVOServicesPage);
  return d->Current;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOServicesPage::selectService(int id)
{
  Q_D(qSlicerAstroVOServicesPage);
  for (int row = 0; row < d->List->count(); ++row)
    {
    if (d->List->item(row)->data(IdRole).toInt() == id)
      {
      d->List->setCurrentRow(row);
      return;
      }
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOServicesPage::addService()
{
  Q_D(qSlicerAstroVOServicesPage);
  if (this->hasChanges())
    {
    d->Pending = 0;
    d->confirm("warning", tr("The changes of %1 are not saved.").arg(d->NameEdit->text()), "switch",
               tr("Discard them"), tr("Keep editing"));
    return;
    }
  d->Current = 0;
  this->refresh();
  // (refresh keeps an editor with changes: the fields of the archive shown
  // before differ from an empty service) an empty editor
  d->showService(0);
  d->NameEdit->setFocus();
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVOServicesPage::hasChanges() const
{
  Q_D(const qSlicerAstroVOServicesPage);
  if (d->Current < 0 || !d->Database)
    {
    return false;
    }
  const QVariantMap values = d->editorValues();
  if (d->Current == 0)
    {
    return !values.value("url").toString().isEmpty() || !values.value("name").toString().isEmpty();
    }
  const QVariantMap service = d->Database->service(d->Current);
  for (const QString& field : {QString("name"), QString("title"), QString("url"), QString("mode"),
                               QString("geometry"), QString("note")})
    {
    QString saved = service.value(field).toString();
    if (field == "mode" && saved.isEmpty())
      {
      saved = "sync";
      }
    if (values.value(field).toString() != saved)
      {
      return true;
      }
    }
  // (searched or not: saved at once by its switch, not a change to save)
  return false;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVOServicesPage::save()
{
  Q_D(qSlicerAstroVOServicesPage);
  if (!d->Database || d->Current < 0)
    {
    return false;
    }
  QVariantMap values = d->editorValues();
  int id = d->Current;
  if (id == 0)
    {
    if (values.value("name").toString().isEmpty())
      {
      values.insert("name", QUrl(values.value("url").toString()).host());
      }
    id = d->Database->addService(values.value("name").toString(), values.value("url").toString(),
                                 values.value("title").toString(), values.value("mode").toString());
    if (id < 0)
      {
      d->Message->showMessage("error", d->Database->lastError());
      return false;
      }
    }
  if (!d->Database->updateService(id, values))
    {
    d->Message->showMessage("error", d->Database->lastError());
    return false;
    }
  d->Current = id;
  this->refresh();
  d->Message->showMessage("success", tr("%1 saved (in the settings of SlicerAstro).").arg(values.value("name").toString()));
  return true;
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOServicesPage::test()
{
  Q_D(qSlicerAstroVOServicesPage);
  if (!d->Jobs || d->Current < 0)
    {
    return -1;
    }
  const QVariantMap values = d->editorValues();
  QVariantMap parameters;
  if (d->Current > 0)
    {
    parameters.insert("service", d->Current);
    }
  parameters.insert("url", values.value("url"));
  parameters.insert("mode", values.value("mode"));
  parameters.insert("timeout", 30);
  const QString name = values.value("name").toString().isEmpty() ? values.value("url").toString() :
                                                                     values.value("name").toString();
  d->Message->showMessage("info", tr("Asking %1...").arg(name));
  d->TestButton->setEnabled(false);
  QPointer<qSlicerAstroVOServicesPage> self(this);
  const int current = d->Current;
  return d->Jobs->submit(
    "check", tr("Test %1").arg(name), parameters,
    [self, current, name](const QVariantMap& answer)
    {
      if (!self)
        {
        return;
        }
      qSlicerAstroVOServicesPagePrivate* d = self->d_func();
      d->TestButton->setEnabled(true);
      if (d->Current == current)
        {
        d->Message->showMessage("success", tr("%1: %2").arg(name, answer.value("message").toString()));
        }
      self->refresh();
    },
    [self, current, name](const QString& message, const QString& kind)
    {
      if (!self)
        {
        return;
        }
      qSlicerAstroVOServicesPagePrivate* d = self->d_func();
      d->TestButton->setEnabled(true);
      if (d->Current == current && kind != "cancelled")
        {
        d->Message->showMessage("error", tr("%1: %2").arg(name, message));
        }
      self->refresh();
    });
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOServicesPagePrivate::fillRegistry()
{
  this->RegistryList->clear();
  for (const QVariant& value : this->RegistryResults)
    {
    const QVariantMap entry = value.toMap();
    QStringList details;
    if (!entry.value("name").toString().isEmpty())
      {
      details << entry.value("name").toString();
      }
    if (!entry.value("wavebands").toStringList().isEmpty())
      {
      details << entry.value("wavebands").toStringList().join(", ");
      }
    details << entry.value("url").toString();
    if (entry.value("known").toBool())
      {
      details << Tr("in the list");
      }
    QListWidgetItem* item = new QListWidgetItem(
      entry.value("title").toString() + "\n" + details.join(QString::fromUtf8("  ·  ")), this->RegistryList);
    QString tip = entry.value("description").toString();
    if (!entry.value("reference").toString().isEmpty())
      {
      tip += "\n" + entry.value("reference").toString();
      }
    item->setToolTip(tip + "\n" + entry.value("ivoid").toString());
    if (entry.value("known").toBool())
      {
      item->setForeground(qSlicerAstroTheme::instance()->color("muted"));
      }
    }
  this->RegistryAddButton->setEnabled(false);
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOServicesPage::showRegistry(bool show)
{
  Q_D(qSlicerAstroVOServicesPage);
  if (show)
    {
    d->Editor->setVisible(false);
    d->RegistryCard->setVisible(true);
    d->RegistryKeywords->setFocus();
    if (d->RegistryResults.isEmpty() && d->RegistryList->count() == 0)
      {
      // the radio archives first (SlicerAstro is for HI data)
      d->RegistryWaveband->setCurrentIndex(d->RegistryWaveband->findData(QString("radio")));
      this->findInRegistry(QString(), "radio");
      }
    }
  else
    {
    d->RegistryCard->setVisible(false);
    d->showService(d->Current);
    }
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVOServicesPage::isRegistryShown() const
{
  Q_D(const qSlicerAstroVOServicesPage);
  return d->RegistryCard->isVisibleTo(const_cast<qSlicerAstroVOServicesPage*>(this));
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOServicesPage::findInRegistry(const QString& keywords, const QString& waveband)
{
  Q_D(qSlicerAstroVOServicesPage);
  if (!d->Jobs)
    {
    return -1;
    }
  QVariantMap parameters;
  parameters.insert("keywords", keywords);
  parameters.insert("waveband", waveband);
  parameters.insert("timeout", 60);
  d->RegistryMessage->showMessage("info", tr("Asking the registry..."));
  d->RegistrySearchButton->setEnabled(false);
  QPointer<qSlicerAstroVOServicesPage> self(this);
  return d->Jobs->submit(
    "registry", tr("Find archives in the registry"), parameters,
    [self](const QVariantMap& answer)
    {
      if (!self)
        {
        return;
        }
      qSlicerAstroVOServicesPagePrivate* d = self->d_func();
      d->RegistrySearchButton->setEnabled(true);
      d->RegistryResults = answer.value("services").toList();
      d->fillRegistry();
      if (d->RegistryResults.isEmpty())
        {
        d->RegistryMessage->showMessage("info", tr("No archive with an ObsCore table matches."));
        }
      else
        {
        d->RegistryMessage->clearMessage();
        }
    },
    [self](const QString& message, const QString& kind)
    {
      if (!self)
        {
        return;
        }
      qSlicerAstroVOServicesPagePrivate* d = self->d_func();
      d->RegistrySearchButton->setEnabled(true);
      if (kind != "cancelled")
        {
        d->RegistryMessage->showMessage("error", tr("The registry: %1").arg(message));
        }
    });
}

//-----------------------------------------------------------------------------
QVariantList qSlicerAstroVOServicesPage::registryResults() const
{
  Q_D(const qSlicerAstroVOServicesPage);
  return d->RegistryResults;
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOServicesPage::addFromRegistry(int row)
{
  Q_D(qSlicerAstroVOServicesPage);
  if (!d->Database || row < 0 || row >= d->RegistryResults.size())
    {
    return -1;
    }
  QVariantMap entry = d->RegistryResults.at(row).toMap();
  const int id = d->Database->addService(entry.value("name").toString(), entry.value("url").toString(),
                                         entry.value("title").toString());
  if (id <= 0)
    {
    d->RegistryMessage->showMessage("error", d->Database->lastError());
    return -1;
    }
  QVariantMap fields;
  QString note = entry.value("description").toString();
  if (!entry.value("reference").toString().isEmpty())
    {
    note += "\n" + entry.value("reference").toString();
    }
  fields.insert("note", note);
  d->Database->updateService(id, fields);
  entry.insert("known", true);
  d->RegistryResults[row] = entry;
  d->fillRegistry();
  d->RegistryMessage->showMessage("success", tr("%1 added: it is searched with the other archives (Test checks "
                                                "that it answers).").arg(entry.value("title").toString()));
  // (the list shows it; the registry stays for more)
  d->Current = id;
  this->refresh();
  return id;
}
