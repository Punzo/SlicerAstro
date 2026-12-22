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
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QMimeData>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

// Slicer includes
#include <qSlicerApplication.h>

// SlicerAstro includes
#include "qSlicerAstroFileLoader.h"
#include "qSlicerAstroOpenPage.h"
#include "qSlicerAstroPage.h"
#include "qSlicerAstroSettingsPage.h"
#include "qSlicerAstroTheme.h"

//-----------------------------------------------------------------------------
qSlicerAstroPageHost::qSlicerAstroPageHost(QObject* parent)
  : QObject(parent)
{
}

//-----------------------------------------------------------------------------
qSlicerAstroPageHost* qSlicerAstroPageHost::instance()
{
  static QPointer<qSlicerAstroPageHost> host;
  if (host.isNull())
    {
    host = new qSlicerAstroPageHost(qApp);
    host->setObjectName("SlicerAstroPageHost");
    if (qApp)
      {
      qApp->setProperty("SlicerAstroPageHost", QVariant::fromValue(static_cast<QObject*>(host.data())));
      }
    }
  return host;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroPageHost::isActive() const
{
  return this->Active;
}

//-----------------------------------------------------------------------------
void qSlicerAstroPageHost::setActive(bool active)
{
  this->Active = active;
  qSlicerApplication* app = qSlicerApplication::application();
  QWidget* window = app ? app->mainWindow() : nullptr;
  if (!this->DropTarget.isNull())
    {
    this->DropTarget->removeEventFilter(this);
    this->DropTarget = nullptr;
    }
  if (active && window)
    {
    this->DropTarget = window;
    window->installEventFilter(this);
    }
}

//-----------------------------------------------------------------------------
bool qSlicerAstroPageHost::eventFilter(QObject* watched, QEvent* event)
{
  if (watched != this->DropTarget || (event->type() != QEvent::DragEnter && event->type() != QEvent::Drop))
    {
    return QObject::eventFilter(watched, event);
    }
  QDropEvent* drop = static_cast<QDropEvent*>(event);
  QStringList paths;
  const QList<QUrl> urls = drop->mimeData() ? drop->mimeData()->urls() : QList<QUrl>();
  for (const QUrl& url : urls)
    {
    if (url.isLocalFile())
      {
      paths << url.toLocalFile();
      }
    }
  if (paths.isEmpty())
    {
    return QObject::eventFilter(watched, event);
    }
  drop->acceptProposedAction();
  if (event->type() == QEvent::Drop)
    {
    // a folder: its files that SlicerAstro opens
    QStringList files;
    for (const QString& path : paths)
      {
      if (!QFileInfo(path).isDir())
        {
        files << path;
        continue;
        }
      const QFileInfoList entries = QDir(path).entryInfoList(QDir::Files, QDir::Name | QDir::IgnoreCase);
      for (const QFileInfo& entry : entries)
        {
        if (!qSlicerAstroOpenPage::fileKind(entry.absoluteFilePath()).isEmpty())
          {
          files << entry.absoluteFilePath();
          }
        }
      }
    this->openFiles(files);
    }
  return true;
}

//-----------------------------------------------------------------------------
qSlicerAstroPage* qSlicerAstroPageHost::showOpen(QWidget* widget)
{
  return qSlicerAstroOpenPage::showOpen(widget);
}

//-----------------------------------------------------------------------------
void qSlicerAstroPageHost::showProblems(const QStringList& messages)
{
  qSlicerAstroOpenPage* page = qSlicerAstroOpenPage::showOpen();
  if (page)
    {
    page->showProblems(messages, false);
    }
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroPageHost::openFiles(const QStringList& paths)
{
  QStringList messages;
  QStringList packages;
  QStringList packageFiles;
  QStringList ids;
  int loading = 0;
  if (qSlicerAstroFileLoader::instance()->isEnabled())
    {
    loading = qSlicerAstroOpenPage::loadFilesInBackground(paths, &messages, &packages, &packageFiles);
    }
  else
    {
    ids = qSlicerAstroOpenPage::loadFiles(paths, &messages, &packages, &packageFiles);
    }
  // the files of the packages: chosen by the user (on a page, with what failed)
  if (qSlicerAstroOpenPage::askPackageFiles(packages, packageFiles, messages))
    {
    return ids;
    }
  if (!messages.isEmpty())
    {
    qSlicerAstroOpenPage* page = qSlicerAstroOpenPage::showOpen();
    if (page)
      {
      if (!paths.isEmpty())
        {
        page->setDirectory(QFileInfo(paths.first()).absolutePath());
        }
      page->showProblems(messages, !ids.isEmpty() || loading > 0);
      }
    }
  return ids;
}

//-----------------------------------------------------------------------------
qSlicerAstroPage* qSlicerAstroPageHost::currentPage() const
{
  return this->Current;
}

//-----------------------------------------------------------------------------
qSlicerAstroPage* qSlicerAstroPageHost::showSettings(QWidget* widget)
{
  return qSlicerAstroSettingsPage::showSettings(widget);
}

//-----------------------------------------------------------------------------
class qSlicerAstroPagePrivate
{
public:
  QPointer<QWidget> OverlayTarget;
  QLabel* Title{nullptr};
  QLabel* Subtitle{nullptr};
  QPushButton* Back{nullptr};
  QWidget* Content{nullptr};
  QVBoxLayout* ContentLayout{nullptr};
  QHash<QWidget*, QVBoxLayout*> CardLayouts;
  void updateBackground(QWidget* page);
};

//-----------------------------------------------------------------------------
void qSlicerAstroPagePrivate::updateBackground(QWidget* page)
{
  // opaque, in the background colour of the theme
  page->setAutoFillBackground(true);
  QPalette palette = page->palette();
  palette.setColor(QPalette::Window, qSlicerAstroTheme::instance()->color("bg"));
  page->setPalette(palette);
}

//-----------------------------------------------------------------------------
qSlicerAstroPage::qSlicerAstroPage(QWidget* parent)
  : QWidget(parent)
  , d_ptr(new qSlicerAstroPagePrivate)
{
  Q_D(qSlicerAstroPage);
  qSlicerAstroTheme* theme = qSlicerAstroTheme::instance();
  QVBoxLayout* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);

  // header: Back, title and subtitle (centred with the column)
  QWidget* header = new QWidget(this);
  header->setObjectName("AstroPageHeader");
  QHBoxLayout* headerRow = new QHBoxLayout(header);
  headerRow->setContentsMargins(24, 18, 24, 10);
  headerRow->addStretch(1);
  QWidget* headerColumn = new QWidget(header);
  headerColumn->setMaximumWidth(820);
  headerColumn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  QHBoxLayout* headerLayout = new QHBoxLayout(headerColumn);
  headerLayout->setContentsMargins(0, 0, 0, 0);
  headerLayout->setSpacing(14);
  d->Back = new QPushButton(theme->icon("chevronLeft", "text"), tr("Back"), headerColumn);
  d->Back->setObjectName("AstroPageBack");
  d->Back->setProperty("astroRole", "ghost");
  d->Back->setToolTip(tr("Close this page"));
  headerLayout->addWidget(d->Back, 0, Qt::AlignTop);
  QVBoxLayout* titles = new QVBoxLayout();
  titles->setSpacing(2);
  d->Title = new QLabel(headerColumn);
  d->Title->setObjectName("AstroPageTitle");
  qSlicerAstroTheme::setLabelRole(d->Title, "title");
  titles->addWidget(d->Title);
  d->Subtitle = new QLabel(headerColumn);
  d->Subtitle->setObjectName("AstroPageSubtitle");
  d->Subtitle->setProperty("astroRole", "label");
  d->Subtitle->setWordWrap(true);
  titles->addWidget(d->Subtitle);
  headerLayout->addLayout(titles, 1);
  headerRow->addWidget(headerColumn, 100);
  headerRow->addStretch(1);
  layout->addWidget(header);

  // the column of the content, centred, in a scroll area
  QScrollArea* scroll = new QScrollArea(this);
  scroll->setObjectName("AstroPageScroll");
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);
  scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  scroll->setStyleSheet("QScrollArea, QScrollArea > QWidget > QWidget#AstroPageViewport { background: transparent; }");
  QWidget* viewport = new QWidget(scroll);
  viewport->setObjectName("AstroPageViewport");
  QHBoxLayout* viewportLayout = new QHBoxLayout(viewport);
  viewportLayout->setContentsMargins(24, 6, 24, 24);
  viewportLayout->addStretch(1);
  d->Content = new QWidget(viewport);
  d->Content->setObjectName("AstroPageContent");
  d->Content->setMaximumWidth(820);
  d->Content->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  d->ContentLayout = new QVBoxLayout(d->Content);
  d->ContentLayout->setContentsMargins(0, 0, 0, 0);
  d->ContentLayout->setSpacing(14);
  viewportLayout->addWidget(d->Content, 100);
  viewportLayout->addStretch(1);
  scroll->setWidget(viewport);
  layout->addWidget(scroll, 1);

  QObject::connect(d->Back, &QPushButton::clicked, this, &qSlicerAstroPage::closePage);
  QObject::connect(theme, &qSlicerAstroTheme::themeChanged, this, [this]()
    {
    Q_D(qSlicerAstroPage);
    d->updateBackground(this);
    });
  d->updateBackground(this);
  this->setVisible(false);
}

//-----------------------------------------------------------------------------
qSlicerAstroPage::~qSlicerAstroPage()
{
  Q_D(qSlicerAstroPage);
  if (d->OverlayTarget)
    {
    d->OverlayTarget->removeEventFilter(this);
    }
}

//-----------------------------------------------------------------------------
QString qSlicerAstroPage::title() const
{
  Q_D(const qSlicerAstroPage);
  return d->Title->text();
}

//-----------------------------------------------------------------------------
void qSlicerAstroPage::setTitle(const QString& title)
{
  Q_D(qSlicerAstroPage);
  d->Title->setText(title);
}

//-----------------------------------------------------------------------------
QString qSlicerAstroPage::subtitle() const
{
  Q_D(const qSlicerAstroPage);
  return d->Subtitle->text();
}

//-----------------------------------------------------------------------------
void qSlicerAstroPage::setSubtitle(const QString& subtitle)
{
  Q_D(qSlicerAstroPage);
  d->Subtitle->setText(subtitle);
  d->Subtitle->setVisible(!subtitle.isEmpty());
}

//-----------------------------------------------------------------------------
void qSlicerAstroPage::setBackText(const QString& text)
{
  Q_D(qSlicerAstroPage);
  d->Back->setText(text);
}

//-----------------------------------------------------------------------------
QWidget* qSlicerAstroPage::content() const
{
  Q_D(const qSlicerAstroPage);
  return d->Content;
}

//-----------------------------------------------------------------------------
QVBoxLayout* qSlicerAstroPage::contentLayout() const
{
  Q_D(const qSlicerAstroPage);
  return d->ContentLayout;
}

//-----------------------------------------------------------------------------
void qSlicerAstroPage::setContentWidth(int width)
{
  Q_D(qSlicerAstroPage);
  d->Content->setMaximumWidth(width);
  QWidget* headerColumn = d->Title->parentWidget();
  if (headerColumn)
    {
    headerColumn->setMaximumWidth(width);
    }
}

//-----------------------------------------------------------------------------
QWidget* qSlicerAstroPage::addCard(const QString& title, const QString& iconName, const QString& description)
{
  Q_D(qSlicerAstroPage);
  QFrame* card = new QFrame(d->Content);
  card->setProperty("astroRole", "card");
  QVBoxLayout* layout = new QVBoxLayout(card);
  layout->setContentsMargins(18, 14, 18, 16);
  layout->setSpacing(12);
  QHBoxLayout* header = new QHBoxLayout();
  header->setSpacing(10);
  if (!iconName.isEmpty())
    {
    QLabel* icon = new QLabel(card);
    icon->setPixmap(qSlicerAstroTheme::instance()->icon(iconName, "accent").pixmap(18, 18));
    header->addWidget(icon, 0, Qt::AlignTop);
    }
  QVBoxLayout* titles = new QVBoxLayout();
  titles->setSpacing(2);
  QLabel* titleLabel = new QLabel(title, card);
  qSlicerAstroTheme::setLabelRole(titleLabel, "section");
  titles->addWidget(titleLabel);
  if (!description.isEmpty())
    {
    QLabel* text = new QLabel(description, card);
    text->setProperty("astroRole", "label");
    text->setWordWrap(true);
    titles->addWidget(text);
    }
  header->addLayout(titles, 1);
  layout->addLayout(header);
  d->ContentLayout->addWidget(card);
  d->CardLayouts.insert(card, layout);
  return card;
}

//-----------------------------------------------------------------------------
QVBoxLayout* qSlicerAstroPage::cardLayout(QWidget* card) const
{
  Q_D(const qSlicerAstroPage);
  return d->CardLayouts.value(card, nullptr);
}

//-----------------------------------------------------------------------------
QWidget* qSlicerAstroPage::addRow(QWidget* card, const QString& label, const QString& help, QWidget* control)
{
  QVBoxLayout* layout = this->cardLayout(card);
  if (!layout)
    {
    return nullptr;
    }
  QWidget* row = new QWidget(card);
  QHBoxLayout* rowLayout = new QHBoxLayout(row);
  rowLayout->setContentsMargins(0, 0, 0, 0);
  rowLayout->setSpacing(18);
  QVBoxLayout* texts = new QVBoxLayout();
  texts->setSpacing(2);
  QLabel* name = new QLabel(label, row);
  name->setObjectName("AstroPageRowLabel");
  texts->addWidget(name);
  if (!help.isEmpty())
    {
    QLabel* helpLabel = new QLabel(help, row);
    helpLabel->setProperty("astroRole", "label");
    helpLabel->setWordWrap(true);
    texts->addWidget(helpLabel);
    }
  rowLayout->addLayout(texts, 1);
  if (control)
    {
    control->setParent(row);
    control->setToolTip(control->toolTip().isEmpty() ? help : control->toolTip());
    rowLayout->addWidget(control, 0, Qt::AlignVCenter);
    }
  layout->addWidget(row);
  return row;
}

//-----------------------------------------------------------------------------
QWidget* qSlicerAstroPage::targetFor(QWidget* widget)
{
  QWidget* window = widget ? widget->window() : nullptr;
  if (!window)
    {
    qSlicerApplication* app = qSlicerApplication::application();
    window = app ? app->mainWindow() : nullptr;
    }
  QMainWindow* mainWindow = qobject_cast<QMainWindow*>(window);
  if (mainWindow && mainWindow->centralWidget())
    {
    return mainWindow->centralWidget();
    }
  return window;
}

//-----------------------------------------------------------------------------
void qSlicerAstroPage::setOverlayTarget(QWidget* target)
{
  Q_D(qSlicerAstroPage);
  if (d->OverlayTarget == target)
    {
    return;
    }
  if (d->OverlayTarget)
    {
    d->OverlayTarget->removeEventFilter(this);
    }
  d->OverlayTarget = target;
  if (target)
    {
    this->setParent(target, Qt::Widget);
    target->installEventFilter(this);
    this->setGeometry(target->rect());
    }
}

//-----------------------------------------------------------------------------
QWidget* qSlicerAstroPage::overlayTarget() const
{
  Q_D(const qSlicerAstroPage);
  return d->OverlayTarget;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroPage::isInMainWindow() const
{
  Q_D(const qSlicerAstroPage);
  qSlicerApplication* app = qSlicerApplication::application();
  QMainWindow* mainWindow = app ? qobject_cast<QMainWindow*>(app->mainWindow()) : nullptr;
  return mainWindow && d->OverlayTarget && d->OverlayTarget == mainWindow->centralWidget();
}

//-----------------------------------------------------------------------------
void qSlicerAstroPage::showIn(QWidget* widget)
{
  Q_D(qSlicerAstroPage);
  QWidget* target = targetFor(widget);
  if (!target)
    {
    return;
    }
  this->setOverlayTarget(target);
  qSlicerAstroTheme::instance()->applyTo(this);
  d->updateBackground(this);
  this->setGeometry(target->rect());
  this->show();
  this->raise();
  if (this->isInMainWindow())
    {
    qSlicerAstroPageHost* host = qSlicerAstroPageHost::instance();
    if (host->Current && host->Current != this)
      {
      host->Current->closePage();
      }
    host->Current = this;
    emit host->pageShown(this);
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroPage::closePage()
{
  if (!this->isVisible() && qSlicerAstroPageHost::instance()->Current != this)
    {
    return;
    }
  this->hide();
  qSlicerAstroPageHost* host = qSlicerAstroPageHost::instance();
  if (host->Current == this)
    {
    host->Current = nullptr;
    emit host->pageClosed(this);
    }
  emit this->closed();
}

//-----------------------------------------------------------------------------
bool qSlicerAstroPage::eventFilter(QObject* watched, QEvent* event)
{
  Q_D(qSlicerAstroPage);
  if (watched == d->OverlayTarget && event->type() == QEvent::Resize)
    {
    this->setGeometry(d->OverlayTarget->rect());
    }
  return this->QWidget::eventFilter(watched, event);
}
