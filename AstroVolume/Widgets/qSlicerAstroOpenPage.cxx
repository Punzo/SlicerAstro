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
#include <QCheckBox>
#include <QFrame>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFileIconProvider>
#include <QFileSystemModel>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSharedPointer>
#include <QSortFilterProxyModel>
#include <QStandardPaths>
#include <QTreeView>
#include <QVBoxLayout>

// VTK includes
#include <vtkCollection.h>
#include <vtkNew.h>

// MRML includes
#include <vtkMRMLNode.h>
#include <vtkMRMLScene.h>
#include <vtkMRMLSelectionNode.h>

// Slicer includes
#include <qSlicerApplication.h>
#include <qSlicerCoreIOManager.h>
#include <qSlicerIO.h>
#include <vtkSlicerApplicationLogic.h>
#ifdef Slicer_USE_PYTHONQT
#include <qSlicerPythonManager.h>
#endif

// SlicerAstro includes
#include "qSlicerAstroMessageWidget.h"
#include "qSlicerAstroFileLoader.h"
#include "qSlicerAstroOpenPage.h"
#include "qSlicerAstroPackagePage.h"
#include "qSlicerAstroSubCubeWidget.h"
#include "qSlicerAstroSwitch.h"
#include "qSlicerAstroTheme.h"

namespace
{
const char* DirectoryKey = "SlicerAstro/OpenDirectory";
const char* RecentKey = "SlicerAstro/OpenRecentFolders";
const int PathRole = Qt::UserRole + 40;

//-----------------------------------------------------------------------------
bool KeepChoices()
{
  qSlicerApplication* app = qSlicerApplication::application();
  return !app || !app->testAttribute(qSlicerCoreApplication::AA_EnableTesting);
}

//-----------------------------------------------------------------------------
QString KindText(const QString& kind)
{
  if (kind == "data")
    {
    return qSlicerAstroOpenPage::tr("Data (FITS)");
    }
  if (kind == "mask")
    {
    return qSlicerAstroOpenPage::tr("Mask (FITS)");
    }
  if (kind == "catalogue")
    {
    return qSlicerAstroOpenPage::tr("SoFiA catalogue");
    }
  if (kind == "package")
    {
    return qSlicerAstroOpenPage::tr("Package (tar, zip)");
    }
  if (kind == "compressed")
    {
    return qSlicerAstroOpenPage::tr("Compressed (bz2)");
    }
  if (kind == "picture")
    {
    return qSlicerAstroOpenPage::tr("Picture");
    }
  if (kind == "scene")
    {
    return qSlicerAstroOpenPage::tr("Scene");
    }
  return QString();
}

//-----------------------------------------------------------------------------
/// Unpack a tar package or a .bz2 file with Python (tarfile, bz2): the files
/// next to it (<name>_files) or in the temporary folder when it is read-only
QStringList Unpack(const QString& path)
{
#ifdef Slicer_USE_PYTHONQT
  qSlicerApplication* app = qSlicerApplication::application();
  if (!app || !app->pythonManager())
    {
    return QStringList() << path;
    }
  static bool defined = false;
  if (!defined)
    {
    app->pythonManager()->executeString(QString::fromUtf8(R"PYTHON(
def _slicerastro_unpack(path, temporary):
    import bz2, os, tarfile, zipfile
    def folderFor(name):
        folder = os.path.dirname(path)
        if not os.access(folder, os.W_OK):
            folder = temporary
        return os.path.join(folder, name)
    def decompress(p):
        if not p.lower().endswith(".bz2"):
            return p
        target = p[:-4]
        if not os.access(os.path.dirname(p), os.W_OK):
            target = os.path.join(temporary, os.path.basename(target))
        if os.path.exists(target):
            if os.path.getmtime(target) >= os.path.getmtime(p):
                # decompressed before
                return target
            # another file of the user: kept
            target = os.path.join(temporary, os.path.basename(target))
        part = target + ".part"
        with bz2.open(p, "rb") as source, open(part, "wb") as output:
            while True:
                chunk = source.read(1 << 22)
                if not chunk:
                    break
                output.write(chunk)
        os.replace(part, target)
        return target
    files = []
    if tarfile.is_tarfile(path):
        name = os.path.basename(path)
        for suffix in (".tar.gz", ".tgz", ".tar.bz2", ".tar.xz", ".txz", ".tar"):
            if name.lower().endswith(suffix):
                name = name[:-len(suffix)]
                break
        folder = folderFor(name + "_files")
        os.makedirs(folder, exist_ok=True)
        root = os.path.realpath(folder)
        with tarfile.open(path) as archive:
            for member in archive.getmembers():
                if not member.isfile():
                    continue
                target = os.path.realpath(os.path.join(folder, member.name))
                if not target.startswith(root + os.sep):
                    continue
                os.makedirs(os.path.dirname(target), exist_ok=True)
                with archive.extractfile(member) as source, open(target, "wb") as output:
                    while True:
                        chunk = source.read(1 << 22)
                        if not chunk:
                            break
                        output.write(chunk)
                files.append(target)
    elif zipfile.is_zipfile(path):
        name = os.path.basename(path)
        if name.lower().endswith(".zip"):
            name = name[:-4]
        folder = folderFor(name + "_files")
        os.makedirs(folder, exist_ok=True)
        root = os.path.realpath(folder)
        with zipfile.ZipFile(path) as archive:
            for member in archive.infolist():
                if member.is_dir():
                    continue
                target = os.path.realpath(os.path.join(folder, member.filename))
                if not target.startswith(root + os.sep):
                    continue
                os.makedirs(os.path.dirname(target), exist_ok=True)
                with archive.open(member) as source, open(target, "wb") as output:
                    while True:
                        chunk = source.read(1 << 22)
                        if not chunk:
                            break
                        output.write(chunk)
                files.append(target)
    else:
        files.append(path)
    return [decompress(file) for file in files]
)PYTHON"), ctkAbstractPythonManager::FileInput);
    defined = true;
    }
  const QString arguments = QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(
    QStringList() << path << app->temporaryPath())).toJson(QJsonDocument::Compact));
  const QVariant result = app->pythonManager()->executeString(
    QString("_slicerastro_unpack(*%1)").arg(arguments), ctkAbstractPythonManager::EvalInput);
  return result.toStringList();
#else
  return QStringList() << path;
#endif
}

//-----------------------------------------------------------------------------
/// The files of a folder that SlicerAstro opens (and the folders), with
/// their kind in the second column
class OpenFilesModel : public QSortFilterProxyModel
{
public:
  explicit OpenFilesModel(QObject* parent)
    : QSortFilterProxyModel(parent)
  {
  }
  bool ShowAll{false};

  bool filterAcceptsRow(int row, const QModelIndex& parent) const override
  {
    QFileSystemModel* model = static_cast<QFileSystemModel*>(this->sourceModel());
    const QModelIndex index = model->index(row, 0, parent);
    if (model->isDir(index) || this->ShowAll)
      {
      return !model->fileName(index).startsWith('.');
      }
    return !qSlicerAstroOpenPage::fileKind(model->filePath(index)).isEmpty();
  }

  bool lessThan(const QModelIndex& left, const QModelIndex& right) const override
  {
    // the folders first
    QFileSystemModel* model = static_cast<QFileSystemModel*>(this->sourceModel());
    const bool leftDir = model->isDir(left);
    const bool rightDir = model->isDir(right);
    if (leftDir != rightDir)
      {
      return leftDir;
      }
    return QSortFilterProxyModel::lessThan(left, right);
  }

  QVariant data(const QModelIndex& index, int role) const override
  {
    if (index.column() == 2 && role == Qt::DisplayRole)
      {
      QFileSystemModel* model = static_cast<QFileSystemModel*>(this->sourceModel());
      const QModelIndex source = this->mapToSource(index);
      if (model->isDir(source))
        {
        return qSlicerAstroOpenPage::tr("Folder");
        }
      return KindText(qSlicerAstroOpenPage::fileKind(model->filePath(source)));
      }
    if (index.column() == 0 && role == PathRole)
      {
      QFileSystemModel* model = static_cast<QFileSystemModel*>(this->sourceModel());
      return model->filePath(this->mapToSource(index));
      }
    return QSortFilterProxyModel::data(index, role);
  }

  QVariant headerData(int section, Qt::Orientation orientation, int role) const override
  {
    if (orientation == Qt::Horizontal && role == Qt::DisplayRole && section == 2)
      {
      return qSlicerAstroOpenPage::tr("Kind");
      }
    return QSortFilterProxyModel::headerData(section, orientation, role);
  }
};
} // end of anonymous namespace

//-----------------------------------------------------------------------------
class qSlicerAstroOpenPagePrivate
{
public:
  QFileSystemModel* FileSystem{nullptr};
  OpenFilesModel* Files{nullptr};
  QTreeView* View{nullptr};
  QLineEdit* PathEdit{nullptr};
  QWidget* Places{nullptr};
  QLabel* Summary{nullptr};
  QPushButton* OpenButton{nullptr};
  QFrame* PartCard{nullptr};
  QLabel* PartFile{nullptr};
  qSlicerAstroSubCubeWidget* Part{nullptr};
  QPushButton* WholeButton{nullptr};
  qSlicerAstroMessageWidget* Message{nullptr};
  QString LastMessage;
  void updatePlaces(qSlicerAstroOpenPage* page);
  void updatePart(const QStringList& files);
  /// The part differs from the whole data of the first extension
  bool partChosen() const;
  void rememberFolder(const QString& folder);
  void updateSummary();
  void updateStyle();
};

//-----------------------------------------------------------------------------
void qSlicerAstroOpenPagePrivate::updateStyle()
{
  qSlicerAstroTheme* theme = qSlicerAstroTheme::instance();
  this->View->setStyleSheet(QString("QTreeView { border: 1px solid %1; border-radius: 12px; background: %2; "
                                 "padding: 4px; } QTreeView::item { padding: 5px 4px; } QTreeView::item:hover { background: %3; } "
                                 "QTreeView::item:selected { background: %4; color: %5; }")
                           .arg(theme->color("line").name(), theme->color("panel").name(),
                                theme->color("hover").name(QColor::HexArgb),
                                theme->color("accent-soft-strong").name(QColor::HexArgb),
                                theme->color("text").name()));
}

//-----------------------------------------------------------------------------
void qSlicerAstroOpenPagePrivate::updatePlaces(qSlicerAstroOpenPage* page)
{
  QLayout* layout = this->Places->layout();
  while (QLayoutItem* item = layout->takeAt(0))
    {
    delete item->widget();
    delete item;
    }
  // the places of the user, then the recent folders
  QList<QPair<QString, QString>> places;
  places << qMakePair(qSlicerAstroOpenPage::tr("Home"), QDir::homePath());
  for (QStandardPaths::StandardLocation location : {QStandardPaths::DesktopLocation,
                                                    QStandardPaths::DownloadLocation})
    {
    const QString path = QStandardPaths::writableLocation(location);
    if (!path.isEmpty() && QDir(path).exists() && path != QDir::homePath())
      {
      places << qMakePair(QDir(path).dirName(), path);
      }
    }
  const QStringList recent = QSettings().value(RecentKey).toStringList();
  for (const QString& path : recent)
    {
    if (QDir(path).exists())
      {
      places << qMakePair(QDir(path).dirName(), path);
      }
    }
  QStringList seen;
  for (const QPair<QString, QString>& place : places)
    {
    if (seen.contains(place.second))
      {
      continue;
      }
    seen << place.second;
    QPushButton* button = new QPushButton(qSlicerAstroTheme::instance()->icon("folder", "muted"), place.first,
                                          this->Places);
    button->setProperty("astroRole", "ghost");
    button->setToolTip(QDir::toNativeSeparators(place.second));
    const QString path = place.second;
    QObject::connect(button, &QPushButton::clicked, page, [page, path]() { page->setDirectory(path); });
    layout->addWidget(button);
    }
  static_cast<QHBoxLayout*>(layout)->addStretch(1);
}

//-----------------------------------------------------------------------------
void qSlicerAstroOpenPagePrivate::updateSummary()
{
  // e.g. "3 files: data, mask, catalogue"
  QStringList kinds;
  int count = 0;
  const QModelIndexList rows = this->View->selectionModel()->selectedRows(0);
  for (const QModelIndex& index : rows)
    {
    const QString kind = qSlicerAstroOpenPage::fileKind(index.data(PathRole).toString());
    if (kind.isEmpty())
      {
      continue;
      }
    count++;
    const QString text = kind == "data"       ? qSlicerAstroOpenPage::tr("data") :
                         kind == "mask"       ? qSlicerAstroOpenPage::tr("mask") :
                         kind == "catalogue"  ? qSlicerAstroOpenPage::tr("catalogue") :
                         kind == "package"    ? qSlicerAstroOpenPage::tr("package") :
                         kind == "compressed" ? qSlicerAstroOpenPage::tr("compressed") :
                         kind == "scene"      ? qSlicerAstroOpenPage::tr("scene") :
                                                qSlicerAstroOpenPage::tr("picture");
    if (!kinds.contains(text))
      {
      kinds << text;
      }
    }
  this->Summary->setText(count == 0 ? qSlicerAstroOpenPage::tr("Choose files (Ctrl or Shift for several), or import "
                                                               "the whole folder.") :
                                      (count == 1 ? qSlicerAstroOpenPage::tr("1 file: %1").arg(kinds.join(", ")) :
                                                     qSlicerAstroOpenPage::tr("%1 files: %2").arg(count).arg(kinds.join(", "))));
  this->OpenButton->setEnabled(count > 0);
  this->OpenButton->setText(count > 1 ? qSlicerAstroOpenPage::tr("Open %1 files").arg(count) :
                            this->partChosen() ? qSlicerAstroOpenPage::tr("Open the part") :
                                                 qSlicerAstroOpenPage::tr("Open"));
  this->WholeButton->setEnabled(this->Part->fileName().isEmpty() ? false : !this->Part->isWhole());
}

//-----------------------------------------------------------------------------
void qSlicerAstroOpenPagePrivate::updatePart(const QStringList& files)
{
  // one FITS data file, not compressed as a whole (gzip, bzip2: their
  // headers are read by decompressing them); tile-compressed files are
  static const QRegularExpression partFile("\\.(fits|fit|fts)(\\.fz)?$|\\.fz$",
                                           QRegularExpression::CaseInsensitiveOption);
  const QString path = files.size() == 1 ? files.first() : QString();
  const bool can = !path.isEmpty() && qSlicerAstroOpenPage::fileKind(path) == "data" &&
                   partFile.match(QFileInfo(path).fileName()).hasMatch();
  if (!can)
    {
    this->PartCard->hide();
    return;
    }
  if (path != this->Part->fileName() || this->PartCard->isHidden())
    {
    const bool ok = this->Part->setFile(path, 0);
    this->PartFile->setText(QFileInfo(path).fileName());
    this->PartCard->setVisible(ok);
    }
}

//-----------------------------------------------------------------------------
bool qSlicerAstroOpenPagePrivate::partChosen() const
{
  return !this->PartCard->isHidden() && !this->Part->fileName().isEmpty() &&
         (!this->Part->isWhole() || this->Part->hduNumber() != this->Part->defaultHDUNumber());
}

//-----------------------------------------------------------------------------
void qSlicerAstroOpenPagePrivate::rememberFolder(const QString& folder)
{
  if (!KeepChoices())
    {
    return;
    }
  // the folder among the recent ones
  QStringList recent = QSettings().value(RecentKey).toStringList();
  recent.removeAll(folder);
  recent.prepend(folder);
  QSettings().setValue(RecentKey, QStringList(recent.mid(0, 4)));
}

//-----------------------------------------------------------------------------
qSlicerAstroOpenPage::qSlicerAstroOpenPage(QWidget* parent)
  : qSlicerAstroPage(parent)
  , d_ptr(new qSlicerAstroOpenPagePrivate)
{
  Q_D(qSlicerAstroOpenPage);
  qSlicerAstroTheme* theme = qSlicerAstroTheme::instance();
  this->setObjectName("AstroOpenPage");
  this->setTitle(tr("Open data"));
  this->setSubtitle(tr("FITS data cubes and images, masks and SoFiA catalogues: chosen together, they are loaded in "
                       "the right order (the data first, the catalogues last)."));
  this->setContentWidth(900);

  // the folder: up, its path, the places
  QWidget* location = new QWidget(this);
  QHBoxLayout* locationLayout = new QHBoxLayout(location);
  locationLayout->setContentsMargins(0, 0, 0, 0);
  locationLayout->setSpacing(6);
  QPushButton* up = new QPushButton(theme->icon("arrowUp", "text"), QString(), location);
  up->setObjectName("AstroOpenUp");
  up->setToolTip(tr("The folder above"));
  d->PathEdit = new QLineEdit(location);
  d->PathEdit->setObjectName("AstroOpenPath");
  d->PathEdit->setToolTip(tr("The folder (type a path and press Enter)"));
  locationLayout->addWidget(up);
  locationLayout->addWidget(d->PathEdit, 1);
  this->contentLayout()->addWidget(location);
  d->Places = new QWidget(this);
  QHBoxLayout* placesLayout = new QHBoxLayout(d->Places);
  placesLayout->setContentsMargins(0, 0, 0, 0);
  placesLayout->setSpacing(4);
  this->contentLayout()->addWidget(d->Places);

  // the files
  d->FileSystem = new QFileSystemModel(this);
  d->FileSystem->setIconProvider(theme->fileIconProvider());
  d->FileSystem->setFilter(QDir::AllDirs | QDir::Files | QDir::NoDotAndDotDot);
  d->FileSystem->setReadOnly(true);
  d->Files = new OpenFilesModel(this);
  d->Files->setSourceModel(d->FileSystem);
  d->Files->setSortCaseSensitivity(Qt::CaseInsensitive);
  d->View = new QTreeView(this);
  d->View->setObjectName("AstroOpenFiles");
  d->View->setToolTip(tr("The files of the folder that SlicerAstro opens: click to choose (Ctrl or Shift for "
                         "several), double-click a folder to enter it, double-click a file to open it."));
  d->View->setModel(d->Files);
  d->View->setRootIsDecorated(false);
  d->View->setItemsExpandable(false);
  d->View->setSortingEnabled(true);
  d->View->sortByColumn(0, Qt::AscendingOrder);
  d->View->setSelectionMode(QAbstractItemView::ExtendedSelection);
  d->View->setSelectionBehavior(QAbstractItemView::SelectRows);
  d->View->setAlternatingRowColors(false);
  d->View->setUniformRowHeights(true);
  d->View->setIconSize(QSize(18, 18));
  d->View->setMinimumHeight(380);
  d->View->header()->setStretchLastSection(false);
  d->View->header()->setSectionResizeMode(0, QHeaderView::Stretch);
  d->View->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  d->View->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
  d->View->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
  d->updateStyle();
  QObject::connect(theme, &qSlicerAstroTheme::themeChanged, this, [d]() { d->updateStyle(); });

  // the part of one FITS data file, next to the files
  d->PartCard = new QFrame(this);
  d->PartCard->setObjectName("AstroOpenPart");
  d->PartCard->setProperty("astroRole", "card");
  d->PartCard->setFixedWidth(310);
  QVBoxLayout* partLayout = new QVBoxLayout(d->PartCard);
  partLayout->setContentsMargins(16, 14, 16, 14);
  partLayout->setSpacing(10);
  QHBoxLayout* partHeader = new QHBoxLayout();
  partHeader->setSpacing(10);
  QLabel* partIcon = new QLabel(d->PartCard);
  partIcon->setPixmap(theme->icon("crop", "accent").pixmap(18, 18));
  partHeader->addWidget(partIcon, 0, Qt::AlignTop);
  QVBoxLayout* partTitles = new QVBoxLayout();
  partTitles->setSpacing(2);
  QLabel* partTitle = new QLabel(tr("A part"), d->PartCard);
  qSlicerAstroTheme::setLabelRole(partTitle, "section");
  partTitles->addWidget(partTitle);
  QLabel* partHelp = new QLabel(tr("Only these pixels and channels are read from the file."), d->PartCard);
  partHelp->setProperty("astroRole", "label");
  partHelp->setWordWrap(true);
  partTitles->addWidget(partHelp);
  partHeader->addLayout(partTitles, 1);
  partLayout->addLayout(partHeader);
  d->PartFile = new QLabel(d->PartCard);
  d->PartFile->setObjectName("AstroOpenPartFile");
  d->PartFile->setWordWrap(true);
  partLayout->addWidget(d->PartFile);
  d->Part = new qSlicerAstroSubCubeWidget(d->PartCard);
  partLayout->addWidget(d->Part);
  d->WholeButton = new QPushButton(theme->icon("cube3d", "text"), tr("The whole data"), d->PartCard);
  d->WholeButton->setObjectName("AstroOpenPartWhole");
  d->WholeButton->setToolTip(tr("Back to all the pixels and channels"));
  partLayout->addWidget(d->WholeButton, 0, Qt::AlignLeft);
  partLayout->addStretch(1);
  d->PartCard->hide();
  QHBoxLayout* filesLayout = new QHBoxLayout();
  filesLayout->setSpacing(10);
  filesLayout->addWidget(d->View, 1);
  filesLayout->addWidget(d->PartCard);
  this->contentLayout()->addLayout(filesLayout, 1);
  QCheckBox* showAll = new qSlicerAstroSwitch(tr("Show all the files"), this);
  showAll->setObjectName("AstroOpenShowAll");
  showAll->setToolTip(tr("Also the files SlicerAstro does not recognise by their name"));
  this->contentLayout()->addWidget(showAll);

  d->Message = new qSlicerAstroMessageWidget(this);
  d->Message->setObjectName("AstroOpenMessage");
  this->contentLayout()->addWidget(d->Message);

  // the choice
  QHBoxLayout* actions = new QHBoxLayout();
  actions->setSpacing(8);
  d->Summary = new QLabel(this);
  d->Summary->setObjectName("AstroOpenSummary");
  d->Summary->setProperty("astroRole", "label");
  actions->addWidget(d->Summary, 1);
  QPushButton* folder = new QPushButton(theme->icon("folder", "text"), tr("Import the folder"), this);
  folder->setObjectName("AstroOpenFolder");
  folder->setToolTip(tr("Load all the files of the folder that SlicerAstro opens (the whole data of each)"));
  d->OpenButton = new QPushButton(theme->icon("fileData", "on-accent"), tr("Open"), this);
  d->OpenButton->setObjectName("AstroOpenButton");
  d->OpenButton->setToolTip(tr("Load the chosen files (one FITS file: the extension and the part chosen next to "
                               "the files)"));
  d->OpenButton->setProperty("astroRole", "primary");
  actions->addWidget(folder);
  actions->addWidget(d->OpenButton);
  this->contentLayout()->addLayout(actions);

  QObject::connect(up, &QPushButton::clicked, this, [this]()
    {
    QDir directory(this->directory());
    if (directory.cdUp())
      {
      this->setDirectory(directory.absolutePath());
      }
    });
  QObject::connect(d->PathEdit, &QLineEdit::returnPressed, this, [this, d]()
    {
    this->setDirectory(QDir::fromNativeSeparators(d->PathEdit->text().trimmed()));
    });
  QObject::connect(d->View, &QTreeView::doubleClicked, this, [this, d](const QModelIndex& index)
    {
    const QString path = d->Files->index(index.row(), 0, index.parent()).data(PathRole).toString();
    if (QFileInfo(path).isDir())
      {
      this->setDirectory(path);
      }
    else if (this->selectedFiles() == QStringList(path))
      {
      // (with the part chosen next to it)
      this->openSelection();
      }
    else
      {
      this->openFiles(QStringList() << path);
      }
    });
  QObject::connect(d->View->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this, d]()
    {
    d->updatePart(this->selectedFiles());
    d->updateSummary();
    });
  QObject::connect(d->Part, &qSlicerAstroSubCubeWidget::changed, this, [d]() { d->updateSummary(); });
  QObject::connect(d->WholeButton, &QPushButton::clicked, this, [d]() { d->Part->resetToWhole(); });
  QObject::connect(showAll, &QCheckBox::toggled, this, [d](bool all)
    {
    d->Files->ShowAll = all;
    d->Files->invalidate();
    });
  QObject::connect(d->OpenButton, &QPushButton::clicked, this, [this]() { this->openSelection(); });
  QObject::connect(folder, &QPushButton::clicked, this, [this]() { this->openFiles(this->listedFiles()); });

  const QString start = QSettings().value(DirectoryKey, QDir::homePath()).toString();
  this->setDirectory(QDir(start).exists() ? start : QDir::homePath());
  d->updatePlaces(this);
  d->updateSummary();
}

//-----------------------------------------------------------------------------
qSlicerAstroOpenPage::~qSlicerAstroOpenPage() = default;

//-----------------------------------------------------------------------------
QString qSlicerAstroOpenPage::fileKind(const QString& path)
{
  const QString name = QFileInfo(path).fileName().toLower();
  if (name.endsWith(".tar") || name.endsWith(".tgz") || name.endsWith(".tar.gz") || name.endsWith(".tar.bz2") ||
      name.endsWith(".tar.xz") || name.endsWith(".txz") || name.endsWith(".zip"))
    {
    return "package";
    }
  // (FITS files compressed with bzip2 are read directly: data or mask)
  static const QRegularExpression fitsBzip2("\\.(fits|fit|fts)\\.bz2$");
  if (name.endsWith(".bz2") && !fitsBzip2.match(name).hasMatch())
    {
    return "compressed";
    }
  if (name.endsWith(".mrb") || name.endsWith(".mrml"))
    {
    return "scene";
    }
  static const QRegularExpression catalogue("_cat\\.(txt|xml|ascii)$");
  if (catalogue.match(name).hasMatch())
    {
    return "catalogue";
    }
  static const QRegularExpression fits("\\.(fits|fit|fts)(\\.(gz|z|fz|bz2))?$|\\.fz$");
  if (fits.match(name).hasMatch())
    {
    return name.contains("_mask") ? QString("mask") : QString("data");
    }
  for (const char* extension : {".png", ".jpg", ".jpeg", ".gif", ".tif", ".tiff", ".bmp"})
    {
    if (name.endsWith(extension))
      {
      return "picture";
      }
    }
  return QString();
}

//-----------------------------------------------------------------------------
QString qSlicerAstroOpenPage::kindOf(const QString& path) const
{
  return fileKind(path);
}

//-----------------------------------------------------------------------------
void qSlicerAstroOpenPage::setDirectory(const QString& directory)
{
  Q_D(qSlicerAstroOpenPage);
  if (!QFileInfo(directory).isDir())
    {
    d->Message->showMessage("warning", tr("%1 is not a folder.").arg(QDir::toNativeSeparators(directory)));
    return;
    }
  d->Message->clearMessage();
  const QString path = QDir(directory).absolutePath();
  d->FileSystem->setRootPath(path);
  d->View->setRootIndex(d->Files->mapFromSource(d->FileSystem->index(path)));
  d->PathEdit->setText(QDir::toNativeSeparators(path));
  d->PartCard->hide();
  if (KeepChoices())
    {
    QSettings().setValue(DirectoryKey, path);
    }
  d->updateSummary();
}

//-----------------------------------------------------------------------------
QString qSlicerAstroOpenPage::directory() const
{
  Q_D(const qSlicerAstroOpenPage);
  return d->FileSystem->rootPath();
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroOpenPage::listedFiles() const
{
  // (from the folder: the model fills itself in the background)
  QStringList files;
  const QFileInfoList entries = QDir(this->directory()).entryInfoList(QDir::Files, QDir::Name | QDir::IgnoreCase);
  for (const QFileInfo& entry : entries)
    {
    if (!fileKind(entry.absoluteFilePath()).isEmpty())
      {
      files << entry.absoluteFilePath();
      }
    }
  return files;
}

//-----------------------------------------------------------------------------
void qSlicerAstroOpenPage::setSelectedFiles(const QStringList& paths)
{
  Q_D(qSlicerAstroOpenPage);
  QItemSelection selection;
  for (const QString& path : paths)
    {
    const QModelIndex index = d->Files->mapFromSource(d->FileSystem->index(path));
    if (index.isValid())
      {
      selection.select(index, index.sibling(index.row(), d->Files->columnCount(index.parent()) - 1));
      }
    }
  d->View->selectionModel()->select(selection, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
  d->updatePart(this->selectedFiles());
  d->updateSummary();
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroOpenPage::selectedFiles() const
{
  Q_D(const qSlicerAstroOpenPage);
  QStringList files;
  const QModelIndexList rows = d->View->selectionModel()->selectedRows(0);
  for (const QModelIndex& index : rows)
    {
    const QString path = index.data(PathRole).toString();
    if (QFileInfo(path).isFile())
      {
      files << path;
      }
    }
  return files;
}

namespace
{
//-----------------------------------------------------------------------------
/// The files to load with their type, in the order to load them (see
/// qSlicerAstroOpenPage::loadFiles): packages and compressed files unpacked
QList<qSlicerIO::IOProperties> FilesToLoad(const QStringList& paths, QStringList* messages, QStringList* packages,
                                           QStringList* packageFiles)
{
  QList<qSlicerIO::IOProperties> toLoad;
  qSlicerCoreApplication* app = qSlicerCoreApplication::application();
  if (!app || !app->coreIOManager())
    {
    return toLoad;
    }
  // the packages and the compressed files unpacked
  QStringList files;
  for (const QString& path : paths)
    {
    const QString kind = qSlicerAstroOpenPage::fileKind(path);
    if (kind != "package" && kind != "compressed")
      {
      files << path;
      continue;
      }
    const QStringList unpacked = Unpack(path);
    if (unpacked.isEmpty() && messages)
      {
      *messages << qSlicerAstroOpenPage::tr("%1 could not be unpacked (see the error log).").arg(QFileInfo(path).fileName());
      }
    if (kind == "package" && packageFiles && !unpacked.isEmpty())
      {
      // the user chooses the files of the package
      if (packages)
        {
        *packages << path;
        }
      *packageFiles << unpacked;
      continue;
      }
    for (const QString& file : unpacked)
      {
      // (of a package only the files SlicerAstro opens: not its notes, web
      // pages, scripts, ...)
      if (kind == "compressed" || !qSlicerAstroOpenPage::fileKind(file).isEmpty())
        {
        files << file;
        }
      }
    }
  // the order: the data, the masks (other segmentations), the rest, the
  // catalogues last (they are placed on their data)
  QList<QPair<int, QPair<QString, QString>>> ordered;
  for (const QString& file : files)
    {
    // (pictures: AstroVolumes, not the images of Slicer)
    const qSlicerIO::IOFileType type =
      qSlicerAstroOpenPage::fileKind(file) == "picture" ? QString("AstroVolumeFile") : app->coreIOManager()->fileType(file);
    if (type.isEmpty() || type == "NoFile")
      {
      if (messages && !qSlicerAstroOpenPage::fileKind(file).isEmpty())
        {
        *messages << qSlicerAstroOpenPage::tr("%1: SlicerAstro does not read it.").arg(QFileInfo(file).fileName());
        }
      continue;
      }
    const int rank = type == "SceneFile" ? -1 : (type == "AstroVolumeFile" || type == "VolumeFile") ? 0 :
                     type == "SegmentationFile" ? 1 : type == "SoFiACatalogFile" ? 3 : 2;
    ordered << qMakePair(rank, qMakePair(type, file));
    }
  std::stable_sort(ordered.begin(), ordered.end(),
                   [](const QPair<int, QPair<QString, QString>>& left, const QPair<int, QPair<QString, QString>>& right)
                   { return left.first < right.first; });
  for (const QPair<int, QPair<QString, QString>>& entry : ordered)
    {
    qSlicerIO::IOProperties properties;
    properties["fileType"] = entry.second.first;
    properties["fileName"] = entry.second.second;
    if (entry.second.first == "VolumeFile")
      {
      properties["singleFile"] = true;
      }
    toLoad << properties;
    }
  return toLoad;
}

//-----------------------------------------------------------------------------
/// The active volume, empty if there is none
QString ActiveVolumeID()
{
  qSlicerCoreApplication* app = qSlicerCoreApplication::application();
  vtkMRMLSelectionNode* selection = app && app->applicationLogic() ? app->applicationLogic()->GetSelectionNode() : nullptr;
  const char* id = selection ? selection->GetActiveVolumeID() : nullptr;
  return id && app->mrmlScene() && app->mrmlScene()->GetNodeByID(id) ? QString::fromUtf8(id) : QString();
}

//-----------------------------------------------------------------------------
/// Make the first volume of some loaded nodes active and show it in the
/// views; false: no volume
bool ActivateVolume(const QStringList& nodeIDs)
{
  qSlicerCoreApplication* app = qSlicerCoreApplication::application();
  if (!app || !app->mrmlScene() || !app->applicationLogic() || !app->applicationLogic()->GetSelectionNode())
    {
    return false;
    }
  for (const QString& id : nodeIDs)
    {
    vtkMRMLNode* node = app->mrmlScene()->GetNodeByID(id.toUtf8().constData());
    if (node && node->IsA("vtkMRMLVolumeNode"))
      {
      app->applicationLogic()->GetSelectionNode()->SetActiveVolumeID(node->GetID());
      app->applicationLogic()->PropagateVolumeSelection();
      return true;
      }
    }
  return false;
}

//-----------------------------------------------------------------------------
/// What to do with the nodes of files opened together and loaded in the
/// background: their first volume is made active and shown, the others are
/// added to the list only. Nothing if the user chose another volume meanwhile:
/// the views stay with the data the user works on.
std::function<void(const QStringList&)> ShowFirstVolume()
{
  // the last volume shown by this function: not chosen by the user
  static QString lastShown;
  const QString before = ActiveVolumeID();
  QSharedPointer<bool> done(new bool(false));
  return [before, done](const QStringList& nodeIDs)
    {
    if (*done)
      {
      return;
      }
    const QString active = ActiveVolumeID();
    if (!active.isEmpty() && active != before && active != lastShown && !nodeIDs.contains(active))
      {
      *done = true;
      return;
      }
    if (ActivateVolume(nodeIDs))
      {
      *done = true;
      lastShown = ActiveVolumeID();
      }
    };
}
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroOpenPage::loadFiles(const QStringList& paths, QStringList* messages, QStringList* packages,
                                            QStringList* packageFiles)
{
  QStringList ids;
  qSlicerCoreApplication* app = qSlicerCoreApplication::application();
  for (const qSlicerIO::IOProperties& properties : FilesToLoad(paths, messages, packages, packageFiles))
    {
    vtkNew<vtkCollection> loaded;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool ok = app->coreIOManager()->loadNodes(properties["fileType"].toString(), properties, loaded);
    QApplication::restoreOverrideCursor();
    if (!ok)
      {
      if (messages)
        {
        *messages << tr("%1 could not be loaded (see the error log).")
                       .arg(QFileInfo(properties["fileName"].toString()).fileName());
        }
      continue;
      }
    for (int index = 0; index < loaded->GetNumberOfItems(); ++index)
      {
      vtkMRMLNode* node = vtkMRMLNode::SafeDownCast(loaded->GetItemAsObject(index));
      if (node && node->GetID())
        {
        ids << QString::fromUtf8(node->GetID());
        }
      }
    }
  ActivateVolume(ids);
  return ids;
}

//-----------------------------------------------------------------------------
int qSlicerAstroOpenPage::loadFilesInBackground(const QStringList& paths, QStringList* messages,
                                                QStringList* packages, QStringList* packageFiles)
{
  int count = 0;
  const std::function<void(const QStringList&)> show = ShowFirstVolume();
  for (const qSlicerIO::IOProperties& properties : FilesToLoad(paths, messages, packages, packageFiles))
    {
    const int id = qSlicerAstroFileLoader::instance()->load(properties["fileType"].toString(), properties, show);
    count += id > 0 ? 1 : 0;
    }
  return count;
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroOpenPage::openFiles(const QStringList& paths)
{
  Q_D(qSlicerAstroOpenPage);
  if (paths.isEmpty())
    {
    d->Message->showMessage("info", tr("No file of the folder can be opened by SlicerAstro."));
    return QStringList();
    }
  QStringList messages;
  QStringList packages;
  QStringList packageFiles;
  QStringList ids;
  int loading = 0;
  if (qSlicerAstroFileLoader::instance()->isEnabled())
    {
    loading = loadFilesInBackground(paths, &messages, &packages, &packageFiles);
    }
  else
    {
    ids = loadFiles(paths, &messages, &packages, &packageFiles);
    }
  d->LastMessage = messages.join("\n");
  d->rememberFolder(this->directory());
  emit this->filesOpened(ids);
  d->updatePlaces(this);
  if (askPackageFiles(packages, packageFiles, messages))
    {
    // (the page of the package in place of this one, with the messages)
    this->closePage();
    }
  else if (messages.isEmpty())
    {
    this->closePage();
    }
  else
    {
    this->showProblems(messages, !ids.isEmpty() || loading > 0);
    }
  return ids;
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroOpenPage::openSelection()
{
  Q_D(qSlicerAstroOpenPage);
  const QStringList files = this->selectedFiles();
  if (d->PartCard->isHidden() || files.size() != 1 || files.first() != d->Part->fileName())
    {
    return this->openFiles(files);
    }
  // the FITS data file as chosen next to it: its extension, the part or the
  // whole data (its size was shown: not asked again)
  QStringList ids;
  qSlicerCoreApplication* app = qSlicerCoreApplication::application();
  if (!app || !app->coreIOManager())
    {
    return ids;
    }
  const qSlicerIO::IOProperties properties = d->Part->loadProperties();
  if (qSlicerAstroFileLoader::instance()->isEnabled())
    {
    if (qSlicerAstroFileLoader::instance()->load("AstroVolumeFile", properties, ShowFirstVolume()))
      {
      d->LastMessage.clear();
      d->rememberFolder(this->directory());
      emit this->filesOpened(ids);
      d->updatePlaces(this);
      this->closePage();
      }
    return ids;
    }
  vtkNew<vtkCollection> loaded;
  QApplication::setOverrideCursor(Qt::WaitCursor);
  const bool ok = app->coreIOManager()->loadNodes("AstroVolumeFile", properties, loaded);
  QApplication::restoreOverrideCursor();
  vtkMRMLNode* node = ok ? vtkMRMLNode::SafeDownCast(loaded->GetItemAsObject(0)) : nullptr;
  if (!node || !node->GetID())
    {
    this->showProblems(QStringList() << tr("%1 could not be loaded (see the error log).")
                                          .arg(QFileInfo(files.first()).fileName()), false);
    return ids;
    }
  ids << QString::fromUtf8(node->GetID());
  if (app->applicationLogic() && app->applicationLogic()->GetSelectionNode())
    {
    app->applicationLogic()->GetSelectionNode()->SetActiveVolumeID(node->GetID());
    }
  d->LastMessage.clear();
  d->rememberFolder(this->directory());
  emit this->filesOpened(ids);
  d->updatePlaces(this);
  this->closePage();
  return ids;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroOpenPage::isPartShown() const
{
  Q_D(const qSlicerAstroOpenPage);
  return !d->PartCard->isHidden();
}

//-----------------------------------------------------------------------------
qSlicerAstroSubCubeWidget* qSlicerAstroOpenPage::partWidget() const
{
  Q_D(const qSlicerAstroOpenPage);
  return d->Part;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroOpenPage::askPackageFiles(const QStringList& packages, const QStringList& files,
                                           const QStringList& messages)
{
  if (files.isEmpty())
    {
    return false;
    }
  QStringList chosen;
  for (const QString& file : files)
    {
    if (qSlicerAstroPackagePage::chosenByDefault(file))
      {
      chosen << file;
      }
    }
  qSlicerAstroPackagePage* page = qSlicerAstroPackagePage::showPackage(packages, files, chosen);
  if (!page)
    {
    return false;
    }
  if (!messages.isEmpty())
    {
    page->showProblems(messages, true);
    }
  return true;
}

//-----------------------------------------------------------------------------
void qSlicerAstroOpenPage::showProblems(const QStringList& messages, bool some)
{
  Q_D(qSlicerAstroOpenPage);
  d->LastMessage = messages.join("\n");
  d->Message->showMessage(some ? "warning" : "error", d->LastMessage);
}

//-----------------------------------------------------------------------------
QString qSlicerAstroOpenPage::lastMessage() const
{
  Q_D(const qSlicerAstroOpenPage);
  return d->LastMessage;
}

//-----------------------------------------------------------------------------
qSlicerAstroOpenPage* qSlicerAstroOpenPage::showOpen(QWidget* parent)
{
  QWidget* target = qSlicerAstroPage::targetFor(parent);
  if (!target)
    {
    return nullptr;
    }
  qSlicerAstroOpenPage* page = target->findChild<qSlicerAstroOpenPage*>("AstroOpenPage", Qt::FindDirectChildrenOnly);
  if (!page)
    {
    page = new qSlicerAstroOpenPage(target);
    }
  page->showIn(target);
  return page;
}
