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

  This file was originally developed by Davide Punzo, punzodavide@hotmail.it,
  Kapteyn Astronomical Institute, and was supported through the European
  Research Council grant nr. 291531.
  
==============================================================================*/

// Qt includes
#include <QApplication>
#include <QDebug>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QList>
#include <QMainWindow>
#include <QPointer>
#include <QSettings>
#include <QSharedPointer>
#include <QStatusBar>
#include <QThread>
#include <QTimer>

// Slicer includes
#include <qSlicerApplication.h>
#include <qSlicerCoreIOManager.h>

// SlicerAstro includes
#include "qSlicerAstroBackgroundRunner.h"
#include "qSlicerAstroFileLoader.h"
#include "qSlicerAstroFileLoaderBar.h"
#include "qSlicerAstroOpenPage.h"
#include "qSlicerAstroSubCubePage.h"
#include <vtkFITSReader.h>
#include <vtkMRMLAstroFileRead.h>
#include <vtkMRMLAstroFileWrite.h>
#include <vtkMRMLAstroSegmentationStorageNode.h>
#include <vtkMRMLAstroVolumeStorageNode.h>

// MRML includes
#include <vtkMRMLMessageCollection.h>
#include <vtkMRMLNode.h>
#include <vtkMRMLScene.h>
#include <vtkMRMLStorableNode.h>

// VTK includes
#include <vtkCollection.h>
#include <vtkNew.h>
#include <vtkSmartPointer.h>
#include <vtkWeakPointer.h>

namespace
{
//---------------------------------------------------------------------------
struct LoadJob
{
  int Id{0};
  QString Type;
  QVariantMap Properties;
  QString Name;
  QString State{"waiting"};
  double Progress{0.};
  QString Error;
  std::function<void(const QStringList&)> Loaded;
  /// What is read in the worker thread (nullptr: a file that is loaded in
  /// the GUI thread)
  vtkSmartPointer<vtkMRMLAstroFileRead> Read;
  /// What is written in the worker thread, for a file to save, and its node
  /// (if it is still there at the end)
  vtkSmartPointer<vtkMRMLAstroFileWrite> Write;
  vtkWeakPointer<vtkMRMLStorableNode> Node;
  bool Save{false};
  QThread* Thread{nullptr};

  void cancel()
  {
    if (this->Read)
      {
      this->Read->Cancel();
      }
    if (this->Write)
      {
      this->Write->Cancel();
      }
  }
  double progress() const
  {
    return this->Write ? this->Write->GetProgress() : (this->Read ? this->Read->GetProgress() : 0.);
  }
};
}

//---------------------------------------------------------------------------
class qSlicerAstroFileLoaderPrivate
{
public:
  /// The scene can be changed now: not while it is loaded, saved or closed,
  /// nor during a dialog (e.g. the list of the data to save) or a
  /// computation that blocks the user interface
  bool canChangeScene() const;
  /// The reading of a FITS file, nullptr for the other files
  static vtkSmartPointer<vtkMRMLAstroFileRead> createRead(const LoadJob& job);
  /// The nodes of the file of a job, in the GUI thread
  bool addToScene(LoadJob& job, QStringList& nodeIDs);
  void stopThread(LoadJob& job);
  void addJob(qSlicerAstroFileLoader* loader, const QSharedPointer<LoadJob>& job);
  /// The file of a job is written: its node, if it still exists, is saved
  static void finishSave(LoadJob& job, QStringList& nodeIDs);

  QList<QSharedPointer<LoadJob>> Jobs;
  /// The job being read or added to the scene
  QSharedPointer<LoadJob> Current;
  /// Current is being added to the scene (the events may be processed
  /// meanwhile, e.g. by a question of its reader)
  bool Adding{false};
  QTimer* Timer{nullptr};
  QPointer<qSlicerAstroFileLoaderBar> StatusBarWidget;
  int LastId{0};
  int Enabled{-1};
  QString SaveError;
};

//---------------------------------------------------------------------------
bool qSlicerAstroFileLoaderPrivate::canChangeScene() const
{
  qSlicerApplication* app = qSlicerApplication::application();
  vtkMRMLScene* scene = app ? app->mrmlScene() : nullptr;
  return scene && !scene->IsBatchProcessing() && !scene->IsImporting() && !scene->IsClosing() &&
         !QApplication::activeModalWidget() && !qSlicerAstroBackgroundRunner::isBlocking();
}

//---------------------------------------------------------------------------
vtkSmartPointer<vtkMRMLAstroFileRead> qSlicerAstroFileLoaderPrivate::createRead(const LoadJob& job)
{
  const QString fileName = QFileInfo(job.Properties.value("fileName").toString()).absoluteFilePath();
  const bool mask = job.Type == "SegmentationFile";
  if ((!mask && job.Type != "AstroVolumeFile") || qSlicerAstroOpenPage::fileKind(fileName) == "picture" ||
      (mask && !vtkFITSReader::IsMaskFile(fileName.toUtf8().constData())))
    {
    return nullptr;
    }
  vtkSmartPointer<vtkMRMLAstroFileRead> read = vtkSmartPointer<vtkMRMLAstroFileRead>::New();
  read->SetFileName(fileName.toUtf8().constData());
  read->SetContent(mask ? vtkMRMLAstroFileRead::Mask : vtkMRMLAstroFileRead::DataCube);
  if (!mask)
    {
    read->SetHDUNumber(job.Properties.value("hdu", 0).toInt());
    const QVariantList extent = job.Properties.value("subExtent").toList();
    if (extent.size() == 6)
      {
      int subExtent[6] = {0, -1, 0, -1, 0, -1};
      for (int index = 0; index < 6; index++)
        {
        subExtent[index] = extent[index].toInt();
        }
      read->SetSubExtent(subExtent);
      read->SetUseSubExtent(true);
      }
    }
  return read;
}

//---------------------------------------------------------------------------
bool qSlicerAstroFileLoaderPrivate::addToScene(LoadJob& job, QStringList& nodeIDs)
{
  qSlicerCoreApplication* app = qSlicerCoreApplication::application();
  if (!app || !app->coreIOManager())
    {
    return false;
    }
  const QString file = QFileInfo(job.Properties.value("fileName").toString()).fileName();
  vtkNew<vtkCollection> loaded;
  vtkNew<vtkMRMLMessageCollection> messages;
  QVariantMap properties = job.Properties;
  if (!properties.contains("show"))
    {
    // (not in the place of the data the user works on)
    properties["show"] = false;
    }
  // the storage node of the file takes its voxels
  vtkMRMLAstroFileRead::AddPending(job.Read);
  const bool success = app->coreIOManager()->loadNodes(job.Type, properties, loaded, messages);
  vtkMRMLAstroFileRead::RemovePending(job.Read);
  job.Read = nullptr;
  if (!success)
    {
    job.Error = QString::fromStdString(messages->GetAllMessagesAsString()).trimmed();
    if (job.Error.isEmpty())
      {
      job.Error = qSlicerAstroFileLoader::tr("%1 could not be loaded (see the error log).").arg(file);
      }
    return false;
    }
  for (int index = 0; index < loaded->GetNumberOfItems(); ++index)
    {
    vtkMRMLNode* node = vtkMRMLNode::SafeDownCast(loaded->GetItemAsObject(index));
    if (node && node->GetID())
      {
      nodeIDs << QString::fromUtf8(node->GetID());
      }
    }
  return true;
}

//---------------------------------------------------------------------------
void qSlicerAstroFileLoaderPrivate::stopThread(LoadJob& job)
{
  if (job.Thread)
    {
    job.Thread->wait();
    delete job.Thread;
    job.Thread = nullptr;
    }
}

//---------------------------------------------------------------------------
void qSlicerAstroFileLoaderPrivate::addJob(qSlicerAstroFileLoader* loader, const QSharedPointer<LoadJob>& job)
{
  // the main window exists now
  qSlicerApplication* app = qSlicerApplication::application();
  if (this->StatusBarWidget.isNull() && app && app->mainWindow() && app->mainWindow()->statusBar())
    {
    this->StatusBarWidget = new qSlicerAstroFileLoaderBar(loader, app->mainWindow()->statusBar());
    app->mainWindow()->statusBar()->addPermanentWidget(this->StatusBarWidget);
    }
  this->Jobs << job;
  this->Timer->start();
  emit loader->jobsChanged();
}

//---------------------------------------------------------------------------
void qSlicerAstroFileLoaderPrivate::finishSave(LoadJob& job, QStringList& nodeIDs)
{
  vtkMRMLStorableNode* node = job.Node;
  if (!node || !node->GetScene() || !node->GetID())
    {
    return;
    }
  vtkMRMLStorageNode* storageNode = node->GetStorageNode();
  if (vtkMRMLAstroSegmentationStorageNode* mask = vtkMRMLAstroSegmentationStorageNode::SafeDownCast(storageNode))
    {
    mask->FinishWrite(node, job.Write);
    }
  else if (vtkMRMLAstroVolumeStorageNode* cube = vtkMRMLAstroVolumeStorageNode::SafeDownCast(storageNode))
    {
    cube->FinishWrite(node, job.Write);
    }
  nodeIDs << QString::fromUtf8(node->GetID());
}

//---------------------------------------------------------------------------
qSlicerAstroFileLoader::qSlicerAstroFileLoader(QObject* parent)
  : Superclass(parent)
  , d_ptr(new qSlicerAstroFileLoaderPrivate)
{
  Q_D(qSlicerAstroFileLoader);
  d->Timer = new QTimer(this);
  d->Timer->setInterval(100);
  QObject::connect(d->Timer, &QTimer::timeout, this, &qSlicerAstroFileLoader::poll);
}

//---------------------------------------------------------------------------
qSlicerAstroFileLoader::~qSlicerAstroFileLoader()
{
  Q_D(qSlicerAstroFileLoader);
  if (d->Current)
    {
    d->Current->cancel();
    d->stopThread(*d->Current);
    }
}

//---------------------------------------------------------------------------
qSlicerAstroFileLoader* qSlicerAstroFileLoader::instance()
{
  static QPointer<qSlicerAstroFileLoader> loader;
  if (loader.isNull())
    {
    loader = new qSlicerAstroFileLoader(qApp);
    loader->setObjectName("SlicerAstroFileLoader");
    if (qApp)
      {
      qApp->setProperty("SlicerAstroFileLoader", QVariant::fromValue(static_cast<QObject*>(loader.data())));
      }
    }
  return loader;
}

//---------------------------------------------------------------------------
bool qSlicerAstroFileLoader::isEnabled() const
{
  Q_D(const qSlicerAstroFileLoader);
  if (d->Enabled >= 0)
    {
    return d->Enabled > 0;
    }
  qSlicerApplication* app = qSlicerApplication::application();
  return app && app->mainWindow() && !app->testAttribute(qSlicerCoreApplication::AA_EnableTesting) &&
         QSettings().value("SlicerAstro/BackgroundLoading", true).toBool();
}

//---------------------------------------------------------------------------
void qSlicerAstroFileLoader::setEnabled(bool enabled)
{
  Q_D(qSlicerAstroFileLoader);
  d->Enabled = enabled ? 1 : 0;
}

//---------------------------------------------------------------------------
int qSlicerAstroFileLoader::load(const QString& fileType, const QVariantMap& properties)
{
  return this->load(fileType, properties, nullptr);
}

//---------------------------------------------------------------------------
int qSlicerAstroFileLoader::load(const QString& fileType, const QVariantMap& properties,
                                 const std::function<void(const QStringList&)>& loaded)
{
  Q_D(qSlicerAstroFileLoader);
  QVariantMap chosen = properties;
  // (asked now, not when the turn of the file comes)
  if (fileType == "AstroVolumeFile" &&
      qSlicerAstroOpenPage::fileKind(chosen.value("fileName").toString()) != "picture" &&
      !qSlicerAstroSubCubePage::askLargeData(chosen))
    {
    return 0;
    }
  QSharedPointer<LoadJob> job(new LoadJob);
  job->Id = ++d->LastId;
  job->Type = fileType;
  job->Properties = chosen;
  job->Name = chosen.value("name", QFileInfo(chosen.value("fileName").toString()).fileName()).toString();
  job->Loaded = loaded;
  d->addJob(this, job);
  return job->Id;
}

//---------------------------------------------------------------------------
int qSlicerAstroFileLoader::save(vtkObject* object, const QString& fileName)
{
  Q_D(qSlicerAstroFileLoader);
  d->SaveError.clear();
  vtkMRMLStorableNode* node = vtkMRMLStorableNode::SafeDownCast(object);
  vtkMRMLStorageNode* storageNode = node ? node->GetStorageNode() : nullptr;
  vtkMRMLAstroSegmentationStorageNode* mask = vtkMRMLAstroSegmentationStorageNode::SafeDownCast(storageNode);
  vtkMRMLAstroVolumeStorageNode* cube = vtkMRMLAstroVolumeStorageNode::SafeDownCast(storageNode);
  if ((!mask && !cube) || fileName.isEmpty())
    {
    d->SaveError = tr("Not a data cube or a mask, or no file name.");
    return 0;
    }
  const QString path = QFileInfo(fileName).absoluteFilePath();
  // the node keeps its file name until the new file is complete
  const std::string previous = storageNode->GetFileName() ? storageNode->GetFileName() : "";
  storageNode->GetUserMessages()->ClearMessages();
  storageNode->SetFileName(path.toUtf8().constData());
  QSharedPointer<LoadJob> job(new LoadJob);
  job->Write = mask ? mask->PrepareWrite(node) : cube->PrepareWrite(node);
  storageNode->SetFileName(previous.empty() ? nullptr : previous.c_str());
  if (!job->Write)
    {
    d->SaveError = QString::fromStdString(storageNode->GetUserMessages()->GetAllMessagesAsString()).trimmed();
    return 0;
    }
  job->Id = ++d->LastId;
  job->Save = true;
  job->Node = node;
  job->Name = QFileInfo(path).fileName();
  job->Properties["fileName"] = path;
  d->addJob(this, job);
  return job->Id;
}

//---------------------------------------------------------------------------
QString qSlicerAstroFileLoader::saveError() const
{
  Q_D(const qSlicerAstroFileLoader);
  return d->SaveError;
}

//---------------------------------------------------------------------------
QVariantList qSlicerAstroFileLoader::jobs() const
{
  Q_D(const qSlicerAstroFileLoader);
  QVariantList list;
  for (const QSharedPointer<LoadJob>& job : d->Jobs)
    {
    QVariantMap map;
    map["id"] = job->Id;
    map["name"] = job->Name;
    map["fileName"] = job->Properties.value("fileName");
    map["save"] = job->Save;
    map["state"] = job->State;
    map["progress"] = job->Progress;
    map["error"] = job->Error;
    list << map;
    }
  return list;
}

//---------------------------------------------------------------------------
int qSlicerAstroFileLoader::runningJobs() const
{
  Q_D(const qSlicerAstroFileLoader);
  int count = 0;
  for (const QSharedPointer<LoadJob>& job : d->Jobs)
    {
    count += job->State != "failed" ? 1 : 0;
    }
  return count;
}

//---------------------------------------------------------------------------
void qSlicerAstroFileLoader::cancel(int id)
{
  Q_D(qSlicerAstroFileLoader);
  for (const QSharedPointer<LoadJob>& job : QList<QSharedPointer<LoadJob>>(d->Jobs))
    {
    if (job->Id != id || job->State == "adding")
      {
      continue;
      }
    if (job == d->Current)
      {
      // (removed when the worker thread has stopped, see poll)
      job->cancel();
      job->State = "cancelling";
      emit this->jobsChanged();
      return;
      }
    const bool failed = job->State == "failed";
    d->Jobs.removeAll(job);
    emit this->jobsChanged();
    if (!failed)
      {
      emit this->jobFinished(id, "cancelled", QStringList(), QString());
      }
    return;
    }
}

//---------------------------------------------------------------------------
void qSlicerAstroFileLoader::cancelAll(bool force)
{
  Q_D(qSlicerAstroFileLoader);
  if (d->Jobs.isEmpty() || (d->Adding && !force))
    {
    return;
    }
  QList<QSharedPointer<LoadJob>> loads;
  QList<QSharedPointer<LoadJob>> saves;
  for (const QSharedPointer<LoadJob>& job : d->Jobs)
    {
    (job->Save ? saves : loads) << job;
    }
  d->Jobs = saves;
  if (d->Current && !d->Current->Save && !d->Adding)
    {
    d->Current->cancel();
    if (force)
      {
      d->stopThread(*d->Current);
      d->Current.reset();
      }
    else
      {
      // (it ends when the worker thread has stopped, see poll)
      d->Current->State = "cancelling";
      d->Jobs.prepend(d->Current);
      loads.removeAll(d->Current);
      }
    }
  if (force)
    {
    // what the user asked to save is written before the application quits
    for (const QSharedPointer<LoadJob>& job : saves)
      {
      if (job->Thread)
        {
        d->stopThread(*job);
        }
      else if (job->State == "waiting")
        {
        job->Write->Execute();
        }
      if (job->State != "failed" && !job->Write->GetSuccess() && !job->Write->IsCancelled())
        {
        qCritical().noquote() << tr("%1 could not be saved:").arg(job->Name)
                              << QString::fromStdString(job->Write->GetErrorMessage());
        }
      }
    if (d->Current && d->Current->Save)
      {
      d->Current.reset();
      }
    d->Jobs.clear();
    }
  emit this->jobsChanged();
  for (const QSharedPointer<LoadJob>& job : loads)
    {
    if (job->State != "failed" && job->State != "adding")
      {
      emit this->jobFinished(job->Id, "cancelled", QStringList(), QString());
      }
    }
}

//---------------------------------------------------------------------------
void qSlicerAstroFileLoader::poll()
{
  Q_D(qSlicerAstroFileLoader);
  if (d->Adding)
    {
    return;
    }
  if (!d->Current)
    {
    // the next file
    for (const QSharedPointer<LoadJob>& job : d->Jobs)
      {
      if (job->State == "waiting")
        {
        d->Current = job;
        break;
        }
      }
    if (!d->Current)
      {
      d->Timer->stop();
      return;
      }
    d->Current->State = d->Current->Save ? "writing" : "reading";
    if (d->Current->Save)
      {
      vtkSmartPointer<vtkMRMLAstroFileWrite> write = d->Current->Write;
      d->Current->Thread = QThread::create([write]() { write->Execute(); });
      d->Current->Thread->start();
      emit this->jobsChanged();
      return;
      }
    d->Current->Read = qSlicerAstroFileLoaderPrivate::createRead(*d->Current);
    if (d->Current->Read)
      {
      // (the thread holds what it reads)
      vtkSmartPointer<vtkMRMLAstroFileRead> read = d->Current->Read;
      d->Current->Thread = QThread::create([read]() { read->Execute(); });
      d->Current->Thread->start();
      }
    emit this->jobsChanged();
    // (a file loaded in the GUI thread: at the next call, its state is shown)
    return;
    }

  const QSharedPointer<LoadJob> job = d->Current;
  if (job->Read || job->Write)
    {
    const double progress = job->progress();
    if (progress != job->Progress)
      {
      job->Progress = progress;
      emit this->progressChanged(job->Id, progress);
      }
    if (d->Current != job || (job->Thread && !job->Thread->isFinished()))
      {
      return;
      }
    d->stopThread(*job);
    }

  // the end of the job
  QStringList nodeIDs;
  // (cancelled too late: the file is written)
  const bool cancelled = job->State == "cancelling" && !(job->Write && job->Write->GetSuccess());
  if (!cancelled && job->Write && !job->Write->GetSuccess())
    {
    job->Error = tr("%1 could not be saved: %2.").arg(job->Name, QString::fromStdString(job->Write->GetErrorSummary()));
    // (the details in the error log)
    qCritical().noquote() << job->Error << QString::fromStdString(job->Write->GetErrorMessage());
    }
  else if (!cancelled && job->Write)
    {
    if (!d->canChangeScene())
      {
      return;
      }
    qSlicerAstroFileLoaderPrivate::finishSave(*job, nodeIDs);
    }
  else if (!cancelled && job->Read && !job->Read->GetSuccess())
    {
    const QString file = QFileInfo(job->Properties.value("fileName").toString()).fileName();
    job->Error = tr("%1 could not be loaded: %2.").arg(file)
      .arg(QString::fromStdString(job->Read->GetErrorSummary()));
    // (the details in the error log)
    qCritical().noquote() << job->Error << QString::fromStdString(job->Read->GetErrorMessage());
    }
  else if (!cancelled)
    {
    if (!d->canChangeScene())
      {
      return;
      }
    d->Adding = true;
    job->State = "adding";
    emit this->jobsChanged();
    d->addToScene(*job, nodeIDs);
    d->Adding = false;
    }
  job->Read = nullptr;
  job->Write = nullptr;
  d->Current.reset();
  if (job->Error.isEmpty())
    {
    d->Jobs.removeAll(job);
    }
  else
    {
    job->State = "failed";
    }
  emit this->jobsChanged();
  if (job->Loaded && !cancelled && job->Error.isEmpty())
    {
    job->Loaded(nodeIDs);
    }
  emit this->jobFinished(job->Id, cancelled ? "cancelled" : (job->Error.isEmpty() ? "done" : "failed"), nodeIDs,
                         job->Error);
}

//---------------------------------------------------------------------------
bool qSlicerAstroFileLoader::waitForLoads(int timeoutMs)
{
  QElapsedTimer timer;
  timer.start();
  while (this->runningJobs() > 0)
    {
    if (timer.elapsed() > timeoutMs)
      {
      return false;
      }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    QThread::msleep(5);
    }
  QCoreApplication::processEvents();
  return true;
}
