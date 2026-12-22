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
#include <QDateTime>
#include <QEventLoop>
#include <QFileInfo>
#include <QHash>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QPair>
#include <QPointer>
#include <QPushButton>
#include <QSettings>
#include <QSharedPointer>
#include <QThread>
#include <QVBoxLayout>

// VTK includes
#include <vtkCollection.h>
#include <vtkIntArray.h>
#include <vtkNew.h>
#include <vtkStringArray.h>
#include <vtksys/SystemInformation.hxx>

// Logic includes
#include <vtkSlicerAstroVolumeLogic.h>
#include <vtkFITSReader.h>

// Slicer includes
#include <qSlicerApplication.h>
#include <qSlicerCoreApplication.h>
#include <qSlicerCoreIOManager.h>
#include <qSlicerIO.h>
#include <vtkMRMLNode.h>
#include <vtkMRMLSelectionNode.h>
#include <vtkSlicerApplicationLogic.h>

#include <atomic>
#include <functional>
#include <string>

#include "qSlicerAstroSubCubePage.h"
#include "qSlicerAstroSubCubeWidget.h"
#include "qSlicerAstroTheme.h"

//-----------------------------------------------------------------------------
class qSlicerAstroSubCubePagePrivate
{
public:
  QString FileName;
  QLabel* Title{nullptr};
  qSlicerAstroSubCubeWidget* Part{nullptr};
  int Choice{qSlicerAstroSubCubePage::Cancelled};
  bool Decided{false};
};

//-----------------------------------------------------------------------------
qSlicerAstroSubCubePage::qSlicerAstroSubCubePage(QWidget* parent)
  : qSlicerAstroPage(parent)
  , d_ptr(new qSlicerAstroSubCubePagePrivate)
{
  Q_D(qSlicerAstroSubCubePage);
  this->setObjectName("AstroSubCubePage");
  this->setTitle(tr("Load a part of the data"));
  this->setBackText(tr("Cancel"));
  this->setContentWidth(680);

  // the file, its extension and the part: pixels on the sky and channels
  QWidget* card = this->addCard(tr("A part"), "crop", tr("Only these pixels and channels are read from the file."));
  QVBoxLayout* cardLayout = this->cardLayout(card);
  d->Title = new QLabel(card);
  d->Title->setWordWrap(true);
  d->Title->setObjectName("SubCubeTitle");
  cardLayout->addWidget(d->Title);
  d->Part = new qSlicerAstroSubCubeWidget(card);
  cardLayout->addWidget(d->Part);

  // the choice
  QHBoxLayout* buttons = new QHBoxLayout();
  buttons->setSpacing(8);
  buttons->addStretch(1);
  QPushButton* whole = new QPushButton(tr("Load the whole data"), this);
  whole->setObjectName("SubCubeLoadWhole");
  whole->setIcon(qSlicerAstroTheme::instance()->icon("cube3d", "text"));
  whole->setToolTip(tr("Load all the data of the file"));
  QPushButton* load = new QPushButton(tr("Load the part"), this);
  load->setObjectName("SubCubeLoadPart");
  load->setProperty("astroRole", "primary");
  load->setIcon(qSlicerAstroTheme::instance()->icon("crop", "on-accent"));
  load->setToolTip(tr("Load only the chosen part (only these voxels are read from the file)"));
  QObject::connect(whole, SIGNAL(clicked()), this, SLOT(onWholeClicked()));
  QObject::connect(load, SIGNAL(clicked()), this, SLOT(onPartClicked()));
  buttons->addWidget(whole);
  buttons->addWidget(load);
  this->contentLayout()->addLayout(buttons);
  this->contentLayout()->addStretch(1);
  // closed without a choice (Cancel): cancelled
  QObject::connect(this, &qSlicerAstroPage::closed, this, [this]()
    {
    Q_D(qSlicerAstroSubCubePage);
    if (!d->Decided)
      {
      d->Choice = Cancelled;
      d->Decided = true;
      emit this->chosen(Cancelled);
      }
    });
}

//-----------------------------------------------------------------------------
qSlicerAstroSubCubePage::~qSlicerAstroSubCubePage() = default;

//-----------------------------------------------------------------------------
bool qSlicerAstroSubCubePage::setFile(const QString& fileName, int hduNumber)
{
  Q_D(qSlicerAstroSubCubePage);
  d->FileName = fileName;
  d->Decided = false;
  d->Choice = Cancelled;
  d->Title->setText(tr("Which part of %1 to load?").arg(QFileInfo(fileName).fileName()));
  this->setSubtitle(QFileInfo(fileName).fileName());
  return d->Part->setFile(fileName, hduNumber);
}

//-----------------------------------------------------------------------------
int qSlicerAstroSubCubePage::hduNumber() const
{
  Q_D(const qSlicerAstroSubCubePage);
  return d->Part->hduNumber();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSubCubePage::setSubExtent(int i0, int i1, int j0, int j1, int k0, int k1)
{
  Q_D(qSlicerAstroSubCubePage);
  d->Part->setSubExtent(i0, i1, j0, j1, k0, k1);
}

//-----------------------------------------------------------------------------
QList<int> qSlicerAstroSubCubePage::subExtent() const
{
  Q_D(const qSlicerAstroSubCubePage);
  return d->Part->subExtent();
}

//-----------------------------------------------------------------------------
double qSlicerAstroSubCubePage::wholeBytes() const
{
  Q_D(const qSlicerAstroSubCubePage);
  return d->Part->wholeBytes();
}

//-----------------------------------------------------------------------------
double qSlicerAstroSubCubePage::subCubeBytes() const
{
  Q_D(const qSlicerAstroSubCubePage);
  return d->Part->subCubeBytes();
}

//-----------------------------------------------------------------------------
int qSlicerAstroSubCubePage::choice() const
{
  Q_D(const qSlicerAstroSubCubePage);
  return d->Choice;
}

//-----------------------------------------------------------------------------
void qSlicerAstroSubCubePage::onWholeClicked()
{
  Q_D(qSlicerAstroSubCubePage);
  d->Choice = WholeData;
  d->Decided = true;
  this->closePage();
  emit this->chosen(WholeData);
}

//-----------------------------------------------------------------------------
void qSlicerAstroSubCubePage::onPartClicked()
{
  Q_D(qSlicerAstroSubCubePage);
  d->Choice = SubCube;
  d->Decided = true;
  this->closePage();
  emit this->chosen(SubCube);
}

//-----------------------------------------------------------------------------
double qSlicerAstroSubCubePage::physicalMemory()
{
  vtksys::SystemInformation information;
  information.RunMemoryCheck();
  // MiB
  return static_cast<double>(information.GetTotalPhysicalMemory()) * 1024. * 1024.;
}

//-----------------------------------------------------------------------------
double qSlicerAstroSubCubePage::dataBytes(const QString& fileName, int hduNumber)
{
  int dimensions[3] = {1, 1, 1};
  int bytesPerVoxel = 4;
  if (!vtkSlicerAstroVolumeLogic::GetFITSDataDescription(fileName.toUtf8().constData(), hduNumber, dimensions,
                                                         &bytesPerVoxel, nullptr, nullptr))
    {
    return 0.;
    }
  return static_cast<double>(dimensions[0]) * dimensions[1] * dimensions[2] * bytesPerVoxel;
}

//-----------------------------------------------------------------------------
int qSlicerAstroSubCubePage::ask(const QString& fileName, int* hduNumber, QWidget* parent, int subExtent[6])
{
  // the page in place of the views (no dialog), waiting for the choice
  QScopedPointer<qSlicerAstroSubCubePage> page(new qSlicerAstroSubCubePage());
  if (!page->setFile(fileName, hduNumber ? *hduNumber : 0))
    {
    return WholeData;
    }
  QEventLoop loop;
  QObject::connect(page.data(), &qSlicerAstroSubCubePage::chosen, &loop, &QEventLoop::quit);
  page->showIn(parent);
  loop.exec();
  const int choice = page->choice();
  if (choice != Cancelled)
    {
    const QList<int> extent = page->subExtent();
    for (int index = 0; index < 6 && subExtent; index++)
      {
      subExtent[index] = extent[index];
      }
    if (hduNumber)
      {
      *hduNumber = page->hduNumber();
      }
    }
  return choice;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroSubCubePage::askLargeData(QVariantMap& properties)
{
  qSlicerApplication* app = qSlicerApplication::application();
  if (properties.value("subExtent").toList().size() == 6 || !properties.value("askLargeData", true).toBool() ||
      !app || !app->mainWindow() || app->testAttribute(qSlicerCoreApplication::AA_EnableTesting))
    {
    return true;
    }
  const QString fileName = properties.value("fileName").toString();
  int hdu = properties.value("hdu", 0).toInt();
  double fraction = QSettings().value("SlicerAstro/LargeDataFraction", 0.25).toDouble();
  fraction = fraction > 0. ? fraction : 0.25;
  const double bytes = qSlicerAstroSubCubePage::dataBytes(fileName, hdu);
  const double memory = qSlicerAstroSubCubePage::physicalMemory();
  properties["askLargeData"] = false;
  if (!(bytes > 0. && memory > 0. && bytes > fraction * memory))
    {
    return true;
    }
  int subExtent[6] = {0, -1, 0, -1, 0, -1};
  const QList<QWidget*> hiddenProgress = qSlicerAstroTheme::suspendProgressDialogs();
  const int choice = qSlicerAstroSubCubePage::ask(fileName, &hdu, app->mainWindow(), subExtent);
  qSlicerAstroTheme::resumeProgressDialogs(hiddenProgress);
  if (choice == Cancelled)
    {
    return false;
    }
  properties["hdu"] = hdu;
  if (choice == SubCube)
    {
    QVariantList extent;
    for (int value : subExtent)
      {
      extent << value;
      }
    properties["subExtent"] = extent;
    }
  return true;
}

//-----------------------------------------------------------------------------
vtkMRMLNode* qSlicerAstroSubCubePage::load()
{
  Q_D(qSlicerAstroSubCubePage);
  qSlicerCoreApplication* app = qSlicerCoreApplication::application();
  if (d->FileName.isEmpty() || d->Choice == Cancelled || !app || !app->coreIOManager())
    {
    return nullptr;
    }
  // (the part even when it covers the whole data: chosen here)
  qSlicerIO::IOProperties properties = d->Part->loadProperties(d->Choice == WholeData);
  if (d->Choice == SubCube && !properties.contains("subExtent"))
    {
    QVariantList extent;
    for (int value : d->Part->subExtent())
      {
      extent << value;
      }
    properties["subExtent"] = extent;
    properties.remove("askLargeData");
    }
  vtkNew<vtkCollection> loaded;
  if (!app->coreIOManager()->loadNodes("AstroVolumeFile", properties, loaded))
    {
    return nullptr;
    }
  vtkMRMLNode* node = vtkMRMLNode::SafeDownCast(loaded->GetItemAsObject(0));
  vtkMRMLSelectionNode* selection = app->applicationLogic() ? app->applicationLogic()->GetSelectionNode() : nullptr;
  if (node && selection)
    {
    selection->SetActiveVolumeID(node->GetID());
    }
  return node;
}

namespace
{
typedef std::function<void(const QList<int>&, const QStringList&)> ExtensionsFound;

//-----------------------------------------------------------------------------
/// The image extensions of a file up to lastHDU (vtkFITSReader::FindImageHDUs),
/// from any thread; complete: of the whole file
bool ReadImageExtensions(const QString& fileName, int lastHDU, const std::function<bool(double)>& progress,
                         QList<int>& numbers, QStringList& texts)
{
  numbers.clear();
  texts.clear();
  vtkNew<vtkIntArray> hdus;
  vtkNew<vtkStringArray> names;
  vtkNew<vtkStringArray> descriptions;
  bool complete = true;
  vtkFITSReader::FindImageHDUs(fileName.toUtf8().constData(), hdus, names, descriptions, lastHDU, progress, &complete);
  for (vtkIdType index = 0; index < hdus->GetNumberOfValues(); index++)
    {
    numbers << hdus->GetValue(index);
    // "134 x 70 x 83 · JY/BEAM" written as the facts: "134×70×83 · Jy/beam"
    QStringList parts = QString::fromStdString(descriptions->GetValue(index)).split(" · ");
    parts[0].replace(" x ", QString::fromUtf8("×"));
    if (parts.size() > 1)
      {
      parts[1] = qSlicerAstroTheme::displayUnit(parts[1]);
      }
    parts.prepend(QString::fromStdString(names->GetValue(index)));
    texts << parts.join(" · ");
    }
  return complete;
}

//-----------------------------------------------------------------------------
/// The image extensions known, until the file changes (GUI thread)
struct KnownExtensions
{
  QDateTime Modified;
  QList<int> Numbers;
  QStringList Texts;
};
QHash<QString, KnownExtensions>& ExtensionsOfFiles()
{
  static QHash<QString, KnownExtensions> files;
  return files;
}

//-----------------------------------------------------------------------------
/// The extensions of a file searched in a worker thread
struct ExtensionSearch
{
  std::atomic<bool> Stopped{false};
  QThread* Thread{nullptr};
  KnownExtensions Found;
  QList<QPair<QPointer<QObject>, ExtensionsFound>> Waiting;

  bool isAwaited() const
  {
    for (const QPair<QPointer<QObject>, ExtensionsFound>& waiting : this->Waiting)
      {
      if (waiting.first)
        {
        return true;
        }
      }
    return false;
  }
};

//-----------------------------------------------------------------------------
QHash<QString, QSharedPointer<ExtensionSearch>>& ExtensionSearches()
{
  static QHash<QString, QSharedPointer<ExtensionSearch>> searches;
  return searches;
}

//-----------------------------------------------------------------------------
void StartExtensionSearch(const QString& fileName, const QSharedPointer<ExtensionSearch>& search)
{
  search->Stopped = false;
  search->Found.Modified = QFileInfo(fileName).lastModified();
  search->Thread = QThread::create([fileName, search]()
    {
    ReadImageExtensions(fileName, -1, [search](double) { return !search->Stopped; }, search->Found.Numbers,
                        search->Found.Texts);
    });
  QObject::connect(search->Thread, &QThread::finished, qApp, [fileName, search]()
    {
    search->Thread->deleteLater();
    search->Thread = nullptr;
    if (search->Stopped && search->isAwaited())
      {
      // (asked again while it was stopping)
      StartExtensionSearch(fileName, search);
      return;
      }
    ExtensionSearches().remove(fileName);
    if (search->Stopped)
      {
      return;
      }
    ExtensionsOfFiles().insert(fileName, search->Found);
    for (const QPair<QPointer<QObject>, ExtensionsFound>& waiting : search->Waiting)
      {
      if (waiting.first)
        {
        waiting.second(search->Found.Numbers, search->Found.Texts);
        }
      }
    });
  search->Thread->start();
}
}

//-----------------------------------------------------------------------------
bool qSlicerAstroSubCubePage::findImageExtensions(const QString& fileName, QList<int>& numbers, QStringList& texts,
                                                  QObject* context, const ExtensionsFound& found)
{
  KnownExtensions known = ExtensionsOfFiles().value(fileName);
  const QDateTime modified = QFileInfo(fileName).lastModified();
  if (ExtensionsOfFiles().contains(fileName) && known.Modified == modified)
    {
    numbers = known.Numbers;
    texts = known.Texts;
    return true;
    }
  if (ReadImageExtensions(fileName, 0, nullptr, numbers, texts))
    {
    known.Modified = modified;
    known.Numbers = numbers;
    known.Texts = texts;
    ExtensionsOfFiles().insert(fileName, known);
    return true;
    }
  QSharedPointer<ExtensionSearch> search = ExtensionSearches().value(fileName);
  const bool start = search.isNull();
  if (start)
    {
    search.reset(new ExtensionSearch);
    ExtensionSearches()[fileName] = search;
    }
  for (QPair<QPointer<QObject>, ExtensionsFound>& waiting : search->Waiting)
    {
    if (waiting.first == context)
      {
      waiting.second = found;
      return false;
      }
    }
  search->Waiting << qMakePair(QPointer<QObject>(context), found);
  QObject::connect(context, &QObject::destroyed, qApp, [search]()
    {
    if (!search->isAwaited())
      {
      search->Stopped = true;
      }
    });
  if (start)
    {
    StartExtensionSearch(fileName, search);
    }
  return false;
}

//-----------------------------------------------------------------------------
void qSlicerAstroSubCubePage::stopFindingExtensions()
{
  const QList<QSharedPointer<ExtensionSearch>> searches = ExtensionSearches().values();
  ExtensionSearches().clear();
  for (const QSharedPointer<ExtensionSearch>& search : searches)
    {
    search->Waiting.clear();
    search->Stopped = true;
    if (search->Thread)
      {
      search->Thread->wait();
      }
    }
}
