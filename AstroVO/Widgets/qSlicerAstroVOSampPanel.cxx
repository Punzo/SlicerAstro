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
#include <QBoxLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QLabel>
#include <QLayout>
#include <QListWidget>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QStyledItemDelegate>
#include <QSignalBlocker>
#include <QStyle>

// STD includes
#include <algorithm>
#include <functional>

// Slicer includes
#include <qSlicerCoreApplication.h>

// MRML includes
#include <vtkMRMLNode.h>
#include <vtkMRMLScene.h>

// AstroVolume includes
#include <qSlicerAstroMessageWidget.h>
#include <qSlicerAstroSwitch.h>
#include <qSlicerAstroTheme.h>

#include "qSlicerAstroVOSamp.h"
#include "qSlicerAstroVOSampPanel.h"

namespace
{
QString Tr(const char* text)
{
  return QCoreApplication::translate("qSlicerAstroVOSampPanel", text);
}

QLabel* Overline(const QString& text, QWidget* parent)
{
  QLabel* label = new QLabel(text, parent);
  qSlicerAstroTheme::setLabelRole(label, "overline");
  return label;
}

QLabel* Note(const QString& text, QWidget* parent)
{
  QLabel* label = new QLabel(text, parent);
  label->setProperty("astroRole", "label");
  label->setWordWrap(true);
  return label;
}

//-----------------------------------------------------------------------------
/// A message with SAMP: a rounded row with its direction (received: arrow in,
/// data colour; sent: arrow out, accent; error: red; joined, left: a dot),
/// its text on up to two lines and its time
class ActivityDelegate : public QStyledItemDelegate
{
public:
  enum Roles
  {
    TimeRole = Qt::UserRole + 1,
    KindRole
  };
  explicit ActivityDelegate(QObject* parent)
    : QStyledItemDelegate(parent)
  {
  }
  static QFont textFont()
  {
    QFont font = qSlicerAstroTheme::instance()->font("body");
    font.setPixelSize(12);
    return font;
  }
  static QFont timeFont()
  {
    QFont font = qSlicerAstroTheme::instance()->font("mono");
    font.setPixelSize(11);
    return font;
  }
  static QRectF textRect(const QRectF& row)
  {
    // (the time on the right: its width, the gaps around it)
    const double timeWidth = QFontMetricsF(timeFont()).horizontalAdvance("00:00:00") + 34.;
    return QRectF(row.left() + 44., row.top() + 8., std::max(40., row.width() - 44. - timeWidth), row.height() - 16.);
  }
  QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
  {
    const QRectF text = textRect(QRectF(0., 0., std::max(200, option.rect.width()), 100.));
    const QFontMetricsF metrics(textFont());
    const QRectF bounds = metrics.boundingRect(QRectF(0., 0., text.width(), 1000.), Qt::TextWordWrap,
                                               index.data(Qt::DisplayRole).toString());
    const double height = std::min(bounds.height(), 2. * metrics.lineSpacing());
    return QSize(option.rect.width(), static_cast<int>(std::max(40., height + 20.)));
  }
  void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
  {
    qSlicerAstroTheme* theme = qSlicerAstroTheme::instance();
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    const QRectF row = QRectF(option.rect).adjusted(1., 2., -1., -2.);
    QPainterPath path;
    path.addRoundedRect(row, 10., 10.);
    painter->fillPath(path, theme->color("panel"));
    painter->setPen(QPen(theme->color("line"), 1.));
    painter->drawPath(path);
    // the direction: a round badge
    const QString kind = index.data(KindRole).toString();
    QColor color = theme->color("subtle");
    QString glyph = QString(QChar(0x2022));
    if (kind == "received")
      {
      color = theme->color("data");
      glyph = QString(QChar(0x2193));
      }
    else if (kind == "sent")
      {
      color = theme->color("accent-ink");
      glyph = QString(QChar(0x2191));
      }
    else if (kind == "error")
      {
      color = theme->color("err");
      glyph = "!";
      }
    const QRectF badge(row.left() + 10., row.center().y() - 12., 24., 24.);
    QColor tint = color;
    tint.setAlpha(40);
    painter->setPen(Qt::NoPen);
    painter->setBrush(tint);
    painter->drawEllipse(badge);
    QFont glyphFont = textFont();
    glyphFont.setBold(true);
    glyphFont.setPixelSize(13);
    painter->setFont(glyphFont);
    painter->setPen(color);
    painter->drawText(badge, Qt::AlignCenter, glyph);
    // the text (two lines at most) and the time
    const QRectF text = textRect(row);
    painter->setFont(textFont());
    painter->setPen(kind == "error" ? theme->color("err") : theme->color("text"));
    const QFontMetricsF metrics(textFont());
    QString message = index.data(Qt::DisplayRole).toString();
    const QRectF bounds = metrics.boundingRect(QRectF(0., 0., text.width(), 1000.), Qt::TextWordWrap, message);
    if (bounds.height() > 2. * metrics.lineSpacing() + 1.)
      {
      // (the whole text in the tooltip)
      while (message.size() > 8 &&
             metrics.boundingRect(QRectF(0., 0., text.width(), 1000.), Qt::TextWordWrap,
                                  message + QString(QChar(0x2026))).height() > 2. * metrics.lineSpacing() + 1.)
        {
        message.chop(4);
        }
      message += QString(QChar(0x2026));
      }
    painter->drawText(text, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, message);
    painter->setFont(timeFont());
    painter->setPen(theme->color("subtle"));
    painter->drawText(QRectF(text.right() + 6., row.top(), row.right() - text.right() - 16., row.height()),
                      Qt::AlignRight | Qt::AlignVCenter,
                      index.data(TimeRole).toDateTime().toString("HH:mm:ss"));
    painter->restore();
  }
};

//-----------------------------------------------------------------------------
/// The nodes of the scene, listed again when the list opens (no observer of
/// the scene: the browser that shows the panel lives until the end)
class NodeComboBox : public QComboBox
{
public:
  explicit NodeComboBox(QWidget* parent)
    : QComboBox(parent)
  {
  }
  void showPopup() override
  {
    if (this->Refresh)
      {
      this->Refresh();
      }
    QComboBox::showPopup();
  }
  std::function<void()> Refresh;
};

//-----------------------------------------------------------------------------
/// The chips of the applications, wrapped on several rows
class FlowLayout : public QLayout
{
public:
  explicit FlowLayout(QWidget* parent)
    : QLayout(parent)
  {
    this->setContentsMargins(0, 0, 0, 0);
  }
  ~FlowLayout() override
  {
    while (QLayoutItem* item = this->takeAt(0))
      {
      delete item;
      }
  }
  void addItem(QLayoutItem* item) override { this->Items.append(item); }
  int count() const override { return this->Items.size(); }
  QLayoutItem* itemAt(int index) const override { return this->Items.value(index); }
  QLayoutItem* takeAt(int index) override
  {
    return (index >= 0 && index < this->Items.size()) ? this->Items.takeAt(index) : nullptr;
  }
  Qt::Orientations expandingDirections() const override { return Qt::Orientations(); }
  bool hasHeightForWidth() const override { return true; }
  int heightForWidth(int width) const override { return this->arrange(QRect(0, 0, width, 0), false); }
  void setGeometry(const QRect& rect) override
  {
    QLayout::setGeometry(rect);
    this->arrange(rect, true);
  }
  QSize sizeHint() const override { return this->minimumSize(); }
  QSize minimumSize() const override
  {
    QSize size;
    for (QLayoutItem* item : this->Items)
      {
      size = size.expandedTo(item->minimumSize());
      }
    return size;
  }

private:
  int arrange(const QRect& rect, bool apply) const
  {
    const int spacing = 6;
    int x = rect.x();
    int y = rect.y();
    int rowHeight = 0;
    for (QLayoutItem* item : this->Items)
      {
      const QSize hint = item->sizeHint();
      if (x + hint.width() > rect.right() + 1 && rowHeight > 0)
        {
        x = rect.x();
        y += rowHeight + spacing;
        rowHeight = 0;
        }
      if (apply)
        {
        item->setGeometry(QRect(QPoint(x, y), hint));
        }
      x += hint.width() + spacing;
      rowHeight = std::max(rowHeight, hint.height());
      }
    return y + rowHeight - rect.y();
  }

  QList<QLayoutItem*> Items;
};
} // namespace

//-----------------------------------------------------------------------------
class qSlicerAstroVOSampPanelPrivate
{
  Q_DECLARE_PUBLIC(qSlicerAstroVOSampPanel);

protected:
  qSlicerAstroVOSampPanel* const q_ptr;

public:
  qSlicerAstroVOSampPanelPrivate(qSlicerAstroVOSampPanel& object);
  void init();
  void updateDot();
  void insertActivity(const QDateTime& time, const QString& text, const QString& kind);
  vtkMRMLNode* currentNode() const;

  qSlicerAstroVOSamp* Samp{nullptr};
  QBoxLayout* Columns{nullptr};
  QLabel* Dot{nullptr};
  QLabel* StatusLabel{nullptr};
  QPushButton* ConnectButton{nullptr};
  QLabel* StatusNote{nullptr};
  QWidget* Apps{nullptr};
  FlowLayout* AppsLayout{nullptr};
  QLabel* AppsNote{nullptr};
  QWidget* SendColumn{nullptr};
  NodeComboBox* NodeCombo{nullptr};
  QComboBox* RecipientCombo{nullptr};
  QPushButton* SendButton{nullptr};
  QCheckBox* CrosshairCheck{nullptr};
  QCheckBox* AutoConnectCheck{nullptr};
  QListWidget* ActivityList{nullptr};
  QLabel* ActivityEmpty{nullptr};
  qSlicerAstroMessageWidget* Message{nullptr};
  Qt::Orientation Orientation{Qt::Vertical};
};

//-----------------------------------------------------------------------------
qSlicerAstroVOSampPanelPrivate::qSlicerAstroVOSampPanelPrivate(qSlicerAstroVOSampPanel& object)
  : q_ptr(&object)
{
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPanelPrivate::init()
{
  Q_Q(qSlicerAstroVOSampPanel);
  this->Samp = qSlicerAstroVOSamp::instance();
  q->setObjectName("AstroVOSampPanel");

  QVBoxLayout* layout = new QVBoxLayout(q);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(8);
  this->Columns = new QBoxLayout(QBoxLayout::TopToBottom);
  this->Columns->setSpacing(12);
  layout->addLayout(this->Columns);
  this->Message = new qSlicerAstroMessageWidget(q);
  this->Message->setObjectName("AstroVOSampMessage");
  layout->addWidget(this->Message);

  // connection and applications
  QWidget* connection = new QWidget(q);
  QVBoxLayout* connectionLayout = new QVBoxLayout(connection);
  connectionLayout->setContentsMargins(0, 0, 0, 0);
  connectionLayout->setSpacing(6);
  connectionLayout->addWidget(Overline(Tr("SAMP · other applications"), connection));
  QHBoxLayout* status = new QHBoxLayout();
  status->setSpacing(8);
  this->Dot = new QLabel(connection);
  this->Dot->setObjectName("AstroVOSampDot");
  this->Dot->setFixedSize(10, 10);
  status->addWidget(this->Dot);
  this->StatusLabel = new QLabel(connection);
  this->StatusLabel->setObjectName("AstroVOSampStatus");
  this->StatusLabel->setWordWrap(true);
  status->addWidget(this->StatusLabel, 1);
  this->ConnectButton = new QPushButton(connection);
  this->ConnectButton->setObjectName("AstroVOSampConnectButton");
  status->addWidget(this->ConnectButton);
  connectionLayout->addLayout(status);
  this->StatusNote = Note(QString(), connection);
  this->StatusNote->setObjectName("AstroVOSampNote");
  connectionLayout->addWidget(this->StatusNote);
  this->Apps = new QWidget(connection);
  this->Apps->setObjectName("AstroVOSampApps");
  this->AppsLayout = new FlowLayout(this->Apps);
  connectionLayout->addWidget(this->Apps);
  this->AppsNote = Note(Tr("No other application is connected to the hub yet."), connection);
  connectionLayout->addWidget(this->AppsNote);
  this->AutoConnectCheck = new qSlicerAstroSwitch(Tr("Connect when a hub starts"), connection);
  this->AutoConnectCheck->setObjectName("AstroVOSampAutoConnectCheck");
  this->AutoConnectCheck->setToolTip(Tr(
    "While SlicerAstro is not connected, it connects when TOPCAT, Aladin or another application starts a SAMP "
    "hub (also when SlicerAstro starts)."));
  connectionLayout->addWidget(this->AutoConnectCheck);
  connectionLayout->addStretch(1);
  this->Columns->addWidget(connection);

  // send
  this->SendColumn = new QWidget(q);
  QVBoxLayout* sendLayout = new QVBoxLayout(this->SendColumn);
  sendLayout->setContentsMargins(0, 0, 0, 0);
  sendLayout->setSpacing(6);
  sendLayout->addWidget(Overline(Tr("Send to the applications"), this->SendColumn));
  this->NodeCombo = new NodeComboBox(this->SendColumn);
  this->NodeCombo->setObjectName("AstroVOSampNodeCombo");
  this->NodeCombo->Refresh = [q]() { q->updateNodes(); };
  this->NodeCombo->setToolTip(Tr(
    "A data cube or image (as a FITS file), a table (e.g. a catalogue of sources) or a point list (the sky "
    "positions of its points on the active data)."));
  sendLayout->addWidget(this->NodeCombo);
  QHBoxLayout* recipientRow = new QHBoxLayout();
  recipientRow->setSpacing(6);
  this->RecipientCombo = new QComboBox(this->SendColumn);
  this->RecipientCombo->setObjectName("AstroVOSampRecipientCombo");
  this->RecipientCombo->setToolTip(Tr("The application, or all those that take this kind of data."));
  recipientRow->addWidget(this->RecipientCombo, 1);
  this->SendButton = new QPushButton(qSlicerAstroTheme::instance()->icon("share", "on-accent"), Tr("Send"),
                                     this->SendColumn);
  this->SendButton->setObjectName("AstroVOSampSendButton");
  this->SendButton->setProperty("astroRole", "primary");
  recipientRow->addWidget(this->SendButton);
  sendLayout->addLayout(recipientRow);
  this->CrosshairCheck = new qSlicerAstroSwitch(Tr("Share the crosshair position"), this->SendColumn);
  this->CrosshairCheck->setObjectName("AstroVOSampCrosshairCheck");
  this->CrosshairCheck->setToolTip(Tr(
    "When the crosshair moves (Shift + mouse in the views), the other applications point at the same sky "
    "position (coord.pointAt.sky)."));
  sendLayout->addWidget(this->CrosshairCheck);
  sendLayout->addWidget(Note(Tr("Received: cubes and images (FITS) are loaded; tables of sources are placed on the "
                                "active data; positions move the views. Selecting sources here selects their rows "
                                "in the application that sent them, and the other way round."),
                             this->SendColumn));
  sendLayout->addStretch(1);
  this->Columns->addWidget(this->SendColumn);

  // messages
  QWidget* activity = new QWidget(q);
  QVBoxLayout* activityLayout = new QVBoxLayout(activity);
  activityLayout->setContentsMargins(0, 0, 0, 0);
  activityLayout->setSpacing(6);
  activityLayout->addWidget(Overline(Tr("Messages"), activity));
  this->ActivityList = new QListWidget(activity);
  this->ActivityList->setObjectName("AstroVOSampActivityList");
  this->ActivityList->setWordWrap(true);
  this->ActivityList->setSelectionMode(QAbstractItemView::NoSelection);
  this->ActivityList->setFocusPolicy(Qt::NoFocus);
  this->ActivityList->setMinimumHeight(90);
  this->ActivityList->setMaximumHeight(180);
  this->ActivityList->setFrameShape(QFrame::NoFrame);
  this->ActivityList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
  this->ActivityList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  this->ActivityList->setStyleSheet("QListWidget { background: transparent; border: none; outline: 0; }");
  this->ActivityList->viewport()->setAutoFillBackground(false);
  this->ActivityList->setItemDelegate(new ActivityDelegate(this->ActivityList));
  activityLayout->addWidget(this->ActivityList, 1);
  this->ActivityEmpty = Note(Tr("No message yet: what the applications send to SlicerAstro, and what it sends "
                                "them, is listed here (newest first)."), activity);
  this->ActivityEmpty->setObjectName("AstroVOSampActivityEmpty");
  activityLayout->addWidget(this->ActivityEmpty);
  this->ActivityList->setVisible(false);
  this->Columns->addWidget(activity);


  QObject::connect(this->ConnectButton, &QPushButton::clicked, q, [this]()
    {
    if (this->Samp->state() == "disconnected")
      {
      this->Samp->connectToHub(true);
      }
    else
      {
      this->Samp->disconnectFromHub();
      }
    });
  QObject::connect(this->SendButton, &QPushButton::clicked, q, [q]() { q->send(); });
  QObject::connect(this->NodeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), q,
                   [q](int) { q->updateRecipients(); });
  QObject::connect(this->CrosshairCheck, &QCheckBox::toggled, this->Samp, &qSlicerAstroVOSamp::setShareCrosshair);
  QObject::connect(this->AutoConnectCheck, &QCheckBox::toggled, this->Samp, &qSlicerAstroVOSamp::setAutoConnect);
  QObject::connect(this->Samp, &qSlicerAstroVOSamp::stateChanged, q, &qSlicerAstroVOSampPanel::updateState);
  QObject::connect(this->Samp, &qSlicerAstroVOSamp::clientsChanged, q, &qSlicerAstroVOSampPanel::updateClients);
  QObject::connect(this->Samp, &qSlicerAstroVOSamp::activityAdded, q, &qSlicerAstroVOSampPanel::addActivity);
  QObject::connect(qSlicerAstroTheme::instance(), &qSlicerAstroTheme::themeChanged, q, [this]()
    {
    this->updateDot();
    this->ActivityList->viewport()->update();
    });

  for (const QVariant& entry : this->Samp->activity())
    {
    const QVariantMap map = entry.toMap();
    this->insertActivity(map.value("time").toDateTime(), map.value("text").toString(), map.value("kind").toString());
    }
  q->updateState();
  q->updateClients();
}

//-----------------------------------------------------------------------------
vtkMRMLNode* qSlicerAstroVOSampPanelPrivate::currentNode() const
{
  vtkMRMLScene* scene = qSlicerCoreApplication::application() ? qSlicerCoreApplication::application()->mrmlScene()
                                                                : nullptr;
  const QString id = this->NodeCombo->currentData().toString();
  return (scene && !id.isEmpty()) ? scene->GetNodeByID(id.toUtf8().constData()) : nullptr;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPanelPrivate::updateDot()
{
  const QString state = this->Samp->state();
  const QColor color = qSlicerAstroTheme::instance()->color(
    state == "connected" ? "ok" : state == "connecting" ? "accent" : "subtle");
  this->Dot->setStyleSheet(QString("background: %1; border-radius: 5px;").arg(color.name()));
}

//-----------------------------------------------------------------------------
// qSlicerAstroVOSampPanel methods

//-----------------------------------------------------------------------------
qSlicerAstroVOSampPanel::qSlicerAstroVOSampPanel(QWidget* parent)
  : Superclass(parent)
  , d_ptr(new qSlicerAstroVOSampPanelPrivate(*this))
{
  Q_D(qSlicerAstroVOSampPanel);
  d->init();
}

//-----------------------------------------------------------------------------
qSlicerAstroVOSampPanel::~qSlicerAstroVOSampPanel() = default;

//-----------------------------------------------------------------------------
qSlicerAstroVOSamp* qSlicerAstroVOSampPanel::samp() const
{
  Q_D(const qSlicerAstroVOSampPanel);
  return d->Samp;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPanel::setOrientation(Qt::Orientation orientation)
{
  Q_D(qSlicerAstroVOSampPanel);
  d->Orientation = orientation;
  d->Columns->setDirection(orientation == Qt::Horizontal ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
  d->Columns->setSpacing(orientation == Qt::Horizontal ? 24 : 14);
  // (side by side, in the page of SAMP: the messages as tall as the page)
  d->ActivityList->setMaximumHeight(orientation == Qt::Horizontal ? QWIDGETSIZE_MAX : 180);
  // (side by side: as wide as each other; one under the other: their height)
  for (int index = 0; index < d->Columns->count(); ++index)
    {
    d->Columns->setStretch(index, orientation == Qt::Horizontal ? 1 : 0);
    }
}

//-----------------------------------------------------------------------------
Qt::Orientation qSlicerAstroVOSampPanel::orientation() const
{
  Q_D(const qSlicerAstroVOSampPanel);
  return d->Orientation;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPanel::setNodeToSend(const QString& nodeID)
{
  Q_D(qSlicerAstroVOSampPanel);
  this->updateNodes();
  const int index = d->NodeCombo->findData(nodeID);
  if (index >= 0)
    {
    d->NodeCombo->setCurrentIndex(index);
    }
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVOSampPanel::nodeToSend() const
{
  Q_D(const qSlicerAstroVOSampPanel);
  return d->NodeCombo->currentData().toString();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPanel::setRecipient(const QString& clientId)
{
  Q_D(qSlicerAstroVOSampPanel);
  const int index = d->RecipientCombo->findData(clientId);
  if (index >= 0)
    {
    d->RecipientCombo->setCurrentIndex(index);
    }
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOSampPanel::send()
{
  Q_D(qSlicerAstroVOSampPanel);
  vtkMRMLNode* node = d->currentNode();
  const int id = d->Samp->sendNode(node, d->RecipientCombo->currentData().toString());
  if (id < 0)
    {
    d->Message->showMessage("error", d->Samp->lastError());
    }
  else
    {
    d->Message->clearMessage();
    }
  return id;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPanel::updateNodes()
{
  Q_D(qSlicerAstroVOSampPanel);
  vtkMRMLScene* scene = qSlicerCoreApplication::application() ? qSlicerCoreApplication::application()->mrmlScene()
                                                                : nullptr;
  const QString current = d->NodeCombo->currentData().toString();
  const QSignalBlocker blocker(d->NodeCombo);
  d->NodeCombo->clear();
  if (scene)
    {
    for (const char* className : {"vtkMRMLAstroVolumeNode", "vtkMRMLTableNode", "vtkMRMLMarkupsFiducialNode"})
      {
      std::vector<vtkMRMLNode*> nodes;
      scene->GetNodesByClass(className, nodes);
      for (vtkMRMLNode* node : nodes)
        {
        if (node && node->GetID() && !node->GetHideFromEditors())
          {
          d->NodeCombo->addItem(QString::fromUtf8(node->GetName() ? node->GetName() : node->GetID()),
                                QString::fromUtf8(node->GetID()));
          }
        }
      }
    }
  if (d->NodeCombo->count() == 0)
    {
    d->NodeCombo->addItem(Tr("No data, table or point list"), QString());
    }
  const int index = d->NodeCombo->findData(current);
  d->NodeCombo->setCurrentIndex(index >= 0 ? index : 0);
  this->updateRecipients();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPanel::showEvent(QShowEvent* event)
{
  this->Superclass::showEvent(event);
  this->updateNodes();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPanel::updateState()
{
  Q_D(qSlicerAstroVOSampPanel);
  const QString state = d->Samp->state();
  d->updateDot();
  const QSignalBlocker crosshairBlocker(d->CrosshairCheck);
  d->CrosshairCheck->setChecked(d->Samp->shareCrosshair());
  const QSignalBlocker autoBlocker(d->AutoConnectCheck);
  d->AutoConnectCheck->setChecked(d->Samp->autoConnect());
  if (state == "connected")
    {
    const QString label = d->Samp->hubLabel();
    d->StatusLabel->setText(d->Samp->ownsHub() ? Tr("Connected · hub of SlicerAstro") :
                            label.isEmpty()     ? Tr("Connected to the hub") :
                                                  Tr("Connected · %1").arg(label));
    d->StatusLabel->setToolTip(d->Samp->ownsHub() ?
                                 Tr("SlicerAstro started the hub: the other applications lose it when SlicerAstro "
                                    "disconnects or quits.") :
                                 Tr("Hub: %1").arg(d->Samp->hubLockFile()));
    d->ConnectButton->setText(Tr("Disconnect"));
    d->ConnectButton->setProperty("astroRole", QVariant());
    d->StatusNote->setVisible(false);
    }
  else
    {
    d->StatusLabel->setText(state == "connecting" ? Tr("Connecting…") : Tr("Not connected"));
    d->StatusLabel->setToolTip(QString());
    d->ConnectButton->setText(Tr("Connect"));
    d->ConnectButton->setProperty("astroRole", "primary");
    QString note = Tr("SAMP connects SlicerAstro with TOPCAT, Aladin, DS9, CARTA and the other applications of the "
                      "Virtual Observatory. Connect: SlicerAstro starts a hub if none runs.");
    if (!d->Samp->lastError().isEmpty() && state == "disconnected")
      {
      note = d->Samp->lastError() + "\n" + note;
      }
    d->StatusNote->setText(note);
    d->StatusNote->setVisible(true);
    }
  d->ConnectButton->setEnabled(state != "connecting");
  d->ConnectButton->style()->unpolish(d->ConnectButton);
  d->ConnectButton->style()->polish(d->ConnectButton);
  d->SendColumn->setEnabled(state == "connected");
  this->updateClients();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPanel::updateClients()
{
  Q_D(qSlicerAstroVOSampPanel);
  while (QLayoutItem* item = d->AppsLayout->takeAt(0))
    {
    if (item->widget())
      {
      item->widget()->deleteLater();
      }
    delete item;
    }
  const QVariantList clients = d->Samp->clients();
  for (const QVariant& client : clients)
    {
    const QVariantMap map = client.toMap();
    QLabel* chip = new QLabel(map.value("name").toString(), d->Apps);
    chip->setProperty("astroRole", "chip");
    QString tip = map.value("description").toString();
    const QStringList accepts = map.value("accepts").toStringList();
    if (!accepts.isEmpty())
      {
      tip += (tip.isEmpty() ? QString() : QString("\n")) + Tr("Takes: %1").arg(accepts.join(", "));
      }
    chip->setToolTip(tip);
    d->AppsLayout->addWidget(chip);
    }
  const bool connected = d->Samp->isConnected();
  d->Apps->setVisible(connected && !clients.isEmpty());
  d->AppsNote->setVisible(connected && clients.isEmpty());
  d->Apps->updateGeometry();
  this->updateRecipients();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPanel::updateRecipients()
{
  Q_D(qSlicerAstroVOSampPanel);
  const QString current = d->RecipientCombo->currentData().toString();
  const QString mtype = qSlicerAstroVOSamp::messageTypeOfNode(d->currentNode());
  const QVariantList clients = d->Samp->clientsAccepting(mtype);
  const QSignalBlocker blocker(d->RecipientCombo);
  d->RecipientCombo->clear();
  d->RecipientCombo->addItem(clients.isEmpty() ? Tr("No application takes it") : Tr("All the applications"),
                             QString());
  for (const QVariant& client : clients)
    {
    const QVariantMap map = client.toMap();
    d->RecipientCombo->addItem(map.value("name").toString(), map.value("id").toString());
    }
  const int index = d->RecipientCombo->findData(current);
  d->RecipientCombo->setCurrentIndex(index >= 0 ? index : 0);
  d->SendButton->setEnabled(d->Samp->isConnected() && !mtype.isEmpty() && !clients.isEmpty());
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPanel::addActivity(const QString& text, const QString& kind)
{
  Q_D(qSlicerAstroVOSampPanel);
  d->insertActivity(QDateTime::currentDateTime(), text, kind);
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPanelPrivate::insertActivity(const QDateTime& time, const QString& text, const QString& kind)
{
  // newest first
  QListWidgetItem* item = new QListWidgetItem(text);
  item->setData(Qt::UserRole, kind);
  item->setData(ActivityDelegate::TimeRole, time);
  item->setData(ActivityDelegate::KindRole, kind);
  item->setToolTip(QString("%1  %2").arg(time.toString("HH:mm:ss"), text));
  this->ActivityList->insertItem(0, item);
  this->ActivityList->setVisible(true);
  this->ActivityEmpty->setVisible(false);
  while (this->ActivityList->count() > 100)
    {
    delete this->ActivityList->takeItem(this->ActivityList->count() - 1);
    }
}
