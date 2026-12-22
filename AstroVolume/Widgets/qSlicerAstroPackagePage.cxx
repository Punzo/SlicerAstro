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
#include <QDesktopServices>
#include <QDir>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QRegularExpression>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

// SlicerAstro includes
#include "qSlicerAstroMessageWidget.h"
#include "qSlicerAstroFileLoader.h"
#include "qSlicerAstroOpenPage.h"
#include "qSlicerAstroPackagePage.h"
#include "qSlicerAstroTheme.h"

namespace
{
const int PathRole = Qt::UserRole + 41;

//-----------------------------------------------------------------------------
QString KindName(const QString& kind)
{
  return kind == "data"      ? qSlicerAstroPackagePage::tr("Data (FITS)") :
         kind == "mask"      ? qSlicerAstroPackagePage::tr("Mask (FITS)") :
         kind == "catalogue" ? qSlicerAstroPackagePage::tr("SoFiA catalogue") :
         kind == "scene"     ? qSlicerAstroPackagePage::tr("Scene") :
         kind == "picture"   ? qSlicerAstroPackagePage::tr("Picture") : kind;
}

//-----------------------------------------------------------------------------
/// The folder that holds all the files (their paths are shown from it)
QString CommonFolder(const QStringList& files)
{
  if (files.isEmpty())
    {
    return QString();
    }
  QStringList common = QFileInfo(files.first()).absolutePath().split('/');
  for (const QString& file : files)
    {
    const QStringList parts = QFileInfo(file).absolutePath().split('/');
    int size = 0;
    while (size < common.size() && size < parts.size() && common.at(size) == parts.at(size))
      {
      size++;
      }
    common = common.mid(0, size);
    }
  return common.join('/');
}
} // end of anonymous namespace

//-----------------------------------------------------------------------------
class qSlicerAstroPackagePagePrivate
{
public:
  QTreeWidget* View{nullptr};
  QLabel* Others{nullptr};
  QLabel* Summary{nullptr};
  QPushButton* ImportButton{nullptr};
  QPushButton* FolderButton{nullptr};
  qSlicerAstroMessageWidget* Message{nullptr};
  QString Folder;
  QString LastMessage;
  bool LoadsFiles{true};
  void updateSummary();
  void updateStyle();
};

//-----------------------------------------------------------------------------
void qSlicerAstroPackagePagePrivate::updateStyle()
{
  qSlicerAstroTheme* theme = qSlicerAstroTheme::instance();
  this->View->setStyleSheet(QString("QTreeWidget { border: 1px solid %1; border-radius: 12px; background: %2; "
                                    "padding: 4px; } QTreeWidget::item { padding: 5px 4px; } "
                                    "QTreeWidget::item:hover { background: %3; } "
                                    "QTreeWidget::item:selected { background: %4; color: %5; }")
                              .arg(theme->color("line").name(), theme->color("panel").name(),
                                   theme->color("hover").name(QColor::HexArgb),
                                   theme->color("accent-soft-strong").name(QColor::HexArgb),
                                   theme->color("text").name()));
}

//-----------------------------------------------------------------------------
void qSlicerAstroPackagePagePrivate::updateSummary()
{
  int count = 0;
  qint64 bytes = 0;
  for (int row = 0; row < this->View->topLevelItemCount(); ++row)
    {
    const QTreeWidgetItem* item = this->View->topLevelItem(row);
    if (item->checkState(0) == Qt::Checked)
      {
      count++;
      bytes += QFileInfo(item->data(0, PathRole).toString()).size();
      }
    }
  this->Summary->setText(count == 0 ? qSlicerAstroPackagePage::tr("Tick the files to import into the scene.") :
                                      qSlicerAstroPackagePage::tr("%1 of %2 files chosen (%3)")
                                        .arg(count).arg(this->View->topLevelItemCount())
                                        .arg(QLocale().formattedDataSize(bytes)));
  this->ImportButton->setEnabled(count > 0);
  this->ImportButton->setText(count > 1 ? qSlicerAstroPackagePage::tr("Import %1 files").arg(count) :
                                          qSlicerAstroPackagePage::tr("Import"));
}

//-----------------------------------------------------------------------------
qSlicerAstroPackagePage::qSlicerAstroPackagePage(QWidget* parent)
  : qSlicerAstroPage(parent)
  , d_ptr(new qSlicerAstroPackagePagePrivate)
{
  Q_D(qSlicerAstroPackagePage);
  qSlicerAstroTheme* theme = qSlicerAstroTheme::instance();
  this->setObjectName("AstroPackagePage");
  this->setTitle(tr("Import from a package"));
  this->setContentWidth(900);

  // all, none
  QHBoxLayout* choice = new QHBoxLayout();
  choice->setSpacing(4);
  QPushButton* all = new QPushButton(tr("All"), this);
  all->setObjectName("AstroPackageAll");
  all->setProperty("astroRole", "ghost");
  QPushButton* none = new QPushButton(tr("None"), this);
  none->setObjectName("AstroPackageNone");
  none->setProperty("astroRole", "ghost");
  choice->addWidget(all);
  choice->addWidget(none);
  choice->addStretch(1);
  this->contentLayout()->addLayout(choice);

  d->View = new QTreeWidget(this);
  d->View->setObjectName("AstroPackageFiles");
  d->View->setColumnCount(3);
  d->View->setHeaderLabels(QStringList() << tr("File") << tr("Kind") << tr("Size"));
  d->View->setRootIsDecorated(false);
  d->View->setUniformRowHeights(true);
  d->View->setSelectionMode(QAbstractItemView::NoSelection);
  d->View->setIconSize(QSize(18, 18));
  d->View->setMinimumHeight(320);
  d->View->header()->setStretchLastSection(false);
  d->View->header()->setSectionResizeMode(0, QHeaderView::Stretch);
  d->View->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  d->View->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
  d->updateStyle();
  QObject::connect(theme, &qSlicerAstroTheme::themeChanged, this, [d]() { d->updateStyle(); });
  this->contentLayout()->addWidget(d->View, 1);
  d->Others = new QLabel(this);
  d->Others->setObjectName("AstroPackageOthers");
  d->Others->setProperty("astroRole", "label");
  d->Others->setWordWrap(true);
  this->contentLayout()->addWidget(d->Others);

  d->Message = new qSlicerAstroMessageWidget(this);
  d->Message->setObjectName("AstroPackageMessage");
  this->contentLayout()->addWidget(d->Message);

  QHBoxLayout* actions = new QHBoxLayout();
  actions->setSpacing(8);
  d->Summary = new QLabel(this);
  d->Summary->setObjectName("AstroPackageSummary");
  d->Summary->setProperty("astroRole", "label");
  actions->addWidget(d->Summary, 1);
  d->FolderButton = new QPushButton(theme->icon("folder", "text"), tr("Show the folder"), this);
  d->FolderButton->setObjectName("AstroPackageFolder");
  d->FolderButton->setToolTip(tr("The folder of the unpacked files, in the file manager"));
  QPushButton* skip = new QPushButton(tr("Not now"), this);
  skip->setObjectName("AstroPackageSkip");
  skip->setToolTip(tr("Import nothing: the files stay in the folder of the package"));
  d->ImportButton = new QPushButton(theme->icon("fileData", "on-accent"), tr("Import"), this);
  d->ImportButton->setObjectName("AstroPackageImport");
  d->ImportButton->setProperty("astroRole", "primary");
  actions->addWidget(d->FolderButton);
  actions->addWidget(skip);
  actions->addWidget(d->ImportButton);
  this->contentLayout()->addLayout(actions);

  QObject::connect(all, &QPushButton::clicked, this, [this]() { this->setChosenFiles(this->files()); });
  QObject::connect(none, &QPushButton::clicked, this, [this]() { this->setChosenFiles(QStringList()); });
  QObject::connect(d->View, &QTreeWidget::itemChanged, this, [d]() { d->updateSummary(); });
  QObject::connect(d->View, &QTreeWidget::itemClicked, this, [](QTreeWidgetItem* item, int column)
    {
    // a click on the row (not only on its box) ticks it
    if (column != 0)
      {
      item->setCheckState(0, item->checkState(0) == Qt::Checked ? Qt::Unchecked : Qt::Checked);
      }
    });
  QObject::connect(d->FolderButton, &QPushButton::clicked, this, [d]()
    {
    QDesktopServices::openUrl(QUrl::fromLocalFile(d->Folder));
    });
  QObject::connect(skip, &QPushButton::clicked, this, &qSlicerAstroPage::closePage);
  QObject::connect(d->ImportButton, &QPushButton::clicked, this, &qSlicerAstroPackagePage::importChosen);
}

//-----------------------------------------------------------------------------
qSlicerAstroPackagePage::~qSlicerAstroPackagePage() = default;

//-----------------------------------------------------------------------------
bool qSlicerAstroPackagePage::chosenByDefault(const QString& path)
{
  const QString kind = qSlicerAstroOpenPage::fileKind(path);
  if (kind != "data" && kind != "mask" && kind != "catalogue" && kind != "scene")
    {
    return false;
    }
  // (not the primary beam of radio data, nor the calibrators of ALMA)
  const QString name = QFileInfo(path).fileName().toLower();
  return !name.contains(".pb.") &&
         !QRegularExpression("_(bp|ph|chk|flux|pol|amp|check)[._]").match(name).hasMatch();
}

//-----------------------------------------------------------------------------
void qSlicerAstroPackagePage::setFiles(const QStringList& packages, const QStringList& files,
                                       const QStringList& chosen)
{
  Q_D(qSlicerAstroPackagePage);
  d->Message->clearMessage();
  d->LastMessage.clear();
  QStringList names;
  for (const QString& package : packages)
    {
    names << QFileInfo(package).fileName();
    }
  this->setTitle(names.size() == 1 ? tr("Import from %1").arg(names.first()) :
                                     tr("Import from %1 packages").arg(names.size()));
  d->Folder = CommonFolder(files);
  this->setSubtitle(tr("Unpacked in %1. Tick the files to import into the scene; the others stay in the folder.")
                      .arg(QDir::toNativeSeparators(d->Folder)));
  d->FolderButton->setEnabled(!d->Folder.isEmpty());

  const QSignalBlocker blocker(d->View);
  d->View->clear();
  QFileIconProvider* icons = qSlicerAstroTheme::instance()->fileIconProvider();
  int others = 0;
  for (const QString& file : files)
    {
    const QString kind = qSlicerAstroOpenPage::fileKind(file);
    if (kind.isEmpty() || kind == "package" || kind == "compressed")
      {
      others++;
      continue;
      }
    const QFileInfo info(file);
    QTreeWidgetItem* item = new QTreeWidgetItem(d->View);
    item->setText(0, QDir::toNativeSeparators(QDir(d->Folder).relativeFilePath(info.absoluteFilePath())));
    item->setToolTip(0, QDir::toNativeSeparators(info.absoluteFilePath()));
    item->setText(1, KindName(kind));
    item->setText(2, QLocale().formattedDataSize(info.size()));
    item->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
    if (icons)
      {
      item->setIcon(0, icons->icon(info));
      }
    item->setData(0, PathRole, info.absoluteFilePath());
    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
    item->setCheckState(0, chosen.contains(file) || chosen.contains(info.absoluteFilePath()) ? Qt::Checked :
                                                                                             Qt::Unchecked);
    }
  d->Others->setText(others == 0 ? QString() :
                     others == 1 ? tr("1 other file (notes, logs, scripts, ...) stays in the folder.") :
                                   tr("%1 other files (notes, logs, scripts, ...) stay in the folder.").arg(others));
  d->Others->setVisible(others > 0);
  d->updateSummary();
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroPackagePage::files() const
{
  Q_D(const qSlicerAstroPackagePage);
  QStringList paths;
  for (int row = 0; row < d->View->topLevelItemCount(); ++row)
    {
    paths << d->View->topLevelItem(row)->data(0, PathRole).toString();
    }
  return paths;
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroPackagePage::chosenFiles() const
{
  Q_D(const qSlicerAstroPackagePage);
  QStringList paths;
  for (int row = 0; row < d->View->topLevelItemCount(); ++row)
    {
    const QTreeWidgetItem* item = d->View->topLevelItem(row);
    if (item->checkState(0) == Qt::Checked)
      {
      paths << item->data(0, PathRole).toString();
      }
    }
  return paths;
}

//-----------------------------------------------------------------------------
void qSlicerAstroPackagePage::setChosenFiles(const QStringList& paths)
{
  Q_D(qSlicerAstroPackagePage);
  {
  const QSignalBlocker blocker(d->View);
  for (int row = 0; row < d->View->topLevelItemCount(); ++row)
    {
    QTreeWidgetItem* item = d->View->topLevelItem(row);
    item->setCheckState(0, paths.contains(item->data(0, PathRole).toString()) ? Qt::Checked : Qt::Unchecked);
    }
  }
  d->updateSummary();
}

//-----------------------------------------------------------------------------
void qSlicerAstroPackagePage::importChosen()
{
  Q_D(qSlicerAstroPackagePage);
  const QStringList chosen = this->chosenFiles();
  if (chosen.isEmpty())
    {
    return;
    }
  if (!d->LoadsFiles)
    {
    this->closePage();
    emit this->filesChosen(chosen);
    return;
    }
  QStringList messages;
  QStringList ids;
  int loading = 0;
  if (qSlicerAstroFileLoader::instance()->isEnabled())
    {
    loading = qSlicerAstroOpenPage::loadFilesInBackground(chosen, &messages);
    }
  else
    {
    ids = qSlicerAstroOpenPage::loadFiles(chosen, &messages);
    }
  d->LastMessage = messages.join("\n");
  emit this->filesChosen(chosen);
  emit this->filesImported(ids);
  if (messages.isEmpty())
    {
    this->closePage();
    }
  else
    {
    this->showProblems(messages, !ids.isEmpty() || loading > 0);
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroPackagePage::setLoadsFiles(bool loads)
{
  Q_D(qSlicerAstroPackagePage);
  d->LoadsFiles = loads;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroPackagePage::loadsFiles() const
{
  Q_D(const qSlicerAstroPackagePage);
  return d->LoadsFiles;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroPackagePage::lastMessage() const
{
  Q_D(const qSlicerAstroPackagePage);
  return d->LastMessage;
}

//-----------------------------------------------------------------------------
void qSlicerAstroPackagePage::showProblems(const QStringList& messages, bool some)
{
  Q_D(qSlicerAstroPackagePage);
  d->LastMessage = messages.join("\n");
  d->Message->showMessage(some ? "warning" : "error", d->LastMessage);
}

//-----------------------------------------------------------------------------
qSlicerAstroPackagePage* qSlicerAstroPackagePage::showPackage(const QStringList& packages, const QStringList& files,
                                                              const QStringList& chosen, QWidget* parent)
{
  QWidget* target = qSlicerAstroPage::targetFor(parent);
  if (!target)
    {
    return nullptr;
    }
  qSlicerAstroPackagePage* page =
    target->findChild<qSlicerAstroPackagePage*>("AstroPackagePage", Qt::FindDirectChildrenOnly);
  if (!page)
    {
    page = new qSlicerAstroPackagePage(target);
    }
  page->setLoadsFiles(true);
  QObject::disconnect(page, &qSlicerAstroPackagePage::filesChosen, nullptr, nullptr);
  page->setFiles(packages, files, chosen);
  page->showIn(target);
  return page;
}
