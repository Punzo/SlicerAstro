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
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSettings>
#include <QSslSocket>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>

#include "qSlicerAstroVODatabase.h"
#include "qSlicerAstroVOJobManager.h"

namespace
{
const char* WorkersKey = "SlicerAstro/VOWorkers";
const int MaximumDownloads = 3;
const int MaximumListedJobs = 400;
const int MaximumLogLines = 200;

QString SizeText(qint64 bytes)
{
  const double value = static_cast<double>(bytes);
  if (value >= 1024. * 1024. * 1024.)
    {
    return QString("%1 GB").arg(value / (1024. * 1024. * 1024.), 0, 'f', 2);
    }
  if (value >= 1024. * 1024.)
    {
    return QString("%1 MB").arg(value / (1024. * 1024.), 0, 'f', 1);
    }
  return QString("%1 kB").arg(qMax(1., value / 1024.), 0, 'f', 0);
}

QString HttpErrorText(int status)
{
  if (status == 401 || status == 403)
    {
    return qSlicerAstroVOJobManager::tr("The archive needs an account for this (HTTP %1).").arg(status);
    }
  if (status == 404)
    {
    return qSlicerAstroVOJobManager::tr("The archive does not have it (HTTP 404).");
    }
  if (status >= 500)
    {
    return qSlicerAstroVOJobManager::tr("The archive has a problem (HTTP %1); try again later.").arg(status);
    }
  return qSlicerAstroVOJobManager::tr("The archive answered HTTP %1.").arg(status);
}

/// The parameters of a job without the secrets (e.g. the password of an
/// account): for the jobs table and the scripts
QVariantMap Public(const QVariantMap& parameters)
{
  QVariantMap copy = parameters;
  copy.remove("password");
  return copy;
}

QString HttpErrorKind(int status)
{
  if (status == 401 || status == 403)
    {
    return "account";
    }
  return status == 404 ? "not-found" : "service";
}
} // end of anonymous namespace

//-----------------------------------------------------------------------------
class qSlicerAstroVOJobManagerPrivate
{
  Q_DECLARE_PUBLIC(qSlicerAstroVOJobManager);

protected:
  qSlicerAstroVOJobManager* const q_ptr;

public:
  struct Job
  {
    int Id{0};
    QString Kind;
    QString Title;
    QVariantMap Parameters;
    bool Background{false};
    bool Listed{true};
    QString State{"queued"};
    int Progress{0};
    QString Message;
    QString ErrorKind;
    QVariantMap Result;
    qSlicerAstroVOJobManager::DoneCallback Done;
    qSlicerAstroVOJobManager::ErrorCallback Error;
    int DatabaseId{-1};
    int Attempts{0};
    // downloads
    QUrl Url;
    QString Path;
    QPointer<QNetworkReply> Reply;
    QFile* File{nullptr};
    qint64 Offset{0};
    /// time since the request, until the first data (connecting)
    QElapsedTimer Started;
    bool Receiving{false};
    qint64 Received{0};
    QString Host;
  };
  struct Worker
  {
    QProcess* Process{nullptr};
    bool Ready{false};
    int JobId{0};
    QByteArray Buffer;
  };

  qSlicerAstroVOJobManagerPrivate(qSlicerAstroVOJobManager& object);
  ~qSlicerAstroVOJobManagerPrivate();

  Job* job(int id) const { return this->Jobs.value(id, nullptr); }
  bool isWorkerJob(const Job* job) const { return job->Kind != "download"; }
  bool isActive(const Job* job) const { return job->State == "queued" || job->State == "running"; }
  int row(int id) const { return this->Rows.indexOf(id); }
  void changed(Job* job);
  int add(Job* job);
  void requestSchedule();
  void startWorker();
  void stopWorker(Worker* worker);
  void readOutput(Worker* worker);
  void handleEvent(Worker* worker, const QJsonObject& event);
  void workerFinished(Worker* worker);
  void finish(Job* job, const QString& state, const QVariantMap& result, const QString& message,
              const QString& kind = QString());
  void failQueuedWorkerJobs(const QString& message, const QString& kind);
  void startDownload(Job* job);
  void writeDownload(Job* job);
  void finishDownload(Job* job);
  void appendLog(const QString& text);
  void trimList();

  qSlicerAstroVODatabase* Database{nullptr};
  QHash<int, Job*> Jobs;
  QPointer<QTimer> ConnectingTimer;
  QList<int> Rows;
  QList<int> Queue;
  QList<Worker*> Workers;
  QNetworkAccessManager* Network{nullptr};
  int NextId{1};
  int MaximumWorkers{3};
  int StartFailures{0};
  bool ScheduleRequested{false};
  QString PythonExecutable;
  QString PythonPath;
  QStringList MissingPackages;
  QStringList Log;
};

//-----------------------------------------------------------------------------
qSlicerAstroVOJobManagerPrivate::qSlicerAstroVOJobManagerPrivate(qSlicerAstroVOJobManager& object)
  : q_ptr(&object)
{
}

//-----------------------------------------------------------------------------
qSlicerAstroVOJobManagerPrivate::~qSlicerAstroVOJobManagerPrivate()
{
  qDeleteAll(this->Jobs);
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOJobManagerPrivate::changed(Job* job)
{
  Q_Q(qSlicerAstroVOJobManager);
  const int row = this->row(job->Id);
  if (row >= 0)
    {
    emit q->dataChanged(q->index(row, 0), q->index(row, qSlicerAstroVOJobManager::ColumnCount - 1));
    }
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOJobManagerPrivate::add(Job* job)
{
  Q_Q(qSlicerAstroVOJobManager);
  job->Id = this->NextId++;
  this->Jobs.insert(job->Id, job);
  if (job->Listed)
    {
    this->trimList();
    q->beginInsertRows(QModelIndex(), this->Rows.size(), this->Rows.size());
    this->Rows.append(job->Id);
    q->endInsertRows();
    if (this->Database && this->Database->isOpen())
      {
      job->DatabaseId = this->Database->addJob(job->Kind, job->Title, Public(job->Parameters));
      }
    }
  this->Queue.append(job->Id);
  emit q->activityChanged();
  this->requestSchedule();
  return job->Id;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOJobManagerPrivate::trimList()
{
  Q_Q(qSlicerAstroVOJobManager);
  while (this->Rows.size() >= MaximumListedJobs)
    {
    int row = -1;
    for (int index = 0; index < this->Rows.size(); ++index)
      {
      Job* job = this->job(this->Rows.at(index));
      if (job && !this->isActive(job))
        {
        row = index;
        break;
        }
      }
    if (row < 0)
      {
      return;
      }
    const int id = this->Rows.at(row);
    q->beginRemoveRows(QModelIndex(), row, row);
    this->Rows.removeAt(row);
    q->endRemoveRows();
    delete this->Jobs.take(id);
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOJobManagerPrivate::requestSchedule()
{
  Q_Q(qSlicerAstroVOJobManager);
  if (this->ScheduleRequested)
    {
    return;
    }
  this->ScheduleRequested = true;
  QTimer::singleShot(0, q, SLOT(schedule()));
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOJobManagerPrivate::appendLog(const QString& text)
{
  const QStringList lines = text.split('\n', Qt::SkipEmptyParts);
  this->Log.append(lines);
  while (this->Log.size() > MaximumLogLines)
    {
    this->Log.removeFirst();
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOJobManagerPrivate::startWorker()
{
  Q_Q(qSlicerAstroVOJobManager);
  Worker* worker = new Worker;
  worker->Process = new QProcess(q);
  QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
  if (!this->PythonPath.isEmpty())
    {
    const QString existing = environment.value("PYTHONPATH");
    environment.insert("PYTHONPATH", QDir::toNativeSeparators(this->PythonPath) +
                                       (existing.isEmpty() ? QString() : QString(QDir::listSeparator()) + existing));
    }
  environment.insert("PYTHONIOENCODING", "utf-8");
  environment.insert("PYTHONUNBUFFERED", "1");
  worker->Process->setProcessEnvironment(environment);
  QObject::connect(worker->Process, &QProcess::readyReadStandardOutput, q, [this, worker]() { this->readOutput(worker); });
  QObject::connect(worker->Process, &QProcess::readyReadStandardError, q, [this, worker]()
    {
    this->appendLog(QString::fromUtf8(worker->Process->readAllStandardError()));
    });
  QObject::connect(worker->Process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), q,
                   [this, worker](int, QProcess::ExitStatus) { this->workerFinished(worker); });
  QObject::connect(worker->Process, &QProcess::errorOccurred, q, [this, worker](QProcess::ProcessError error)
    {
    if (error == QProcess::FailedToStart)
      {
      this->appendLog(QString("The worker process did not start: %1").arg(worker->Process->errorString()));
      this->workerFinished(worker);
      }
    });
  this->Workers.append(worker);
  worker->Process->start(q->pythonExecutable(),
                         QStringList() << "-m" << "AstroVOLib.worker" << "--database" << this->Database->databasePath()
                                       << "--directory" << this->Database->directory());
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOJobManagerPrivate::stopWorker(Worker* worker)
{
  if (worker->Process->state() != QProcess::NotRunning)
    {
    worker->Process->kill();
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOJobManagerPrivate::workerFinished(Worker* worker)
{
  const int index = this->Workers.indexOf(worker);
  if (index < 0)
    {
    return;
    }
  this->Workers.removeAt(index);
  if (!worker->Ready)
    {
    this->StartFailures++;
    }
  Job* job = this->job(worker->JobId);
  if (job && job->State == "running")
    {
    // the process stopped during the job (not cancelled): once again, then failed
    if (job->Attempts < 2)
      {
      job->State = "queued";
      job->Progress = 0;
      this->Queue.prepend(job->Id);
      this->changed(job);
      }
    else
      {
      this->finish(job, "failed", QVariantMap(),
                   qSlicerAstroVOJobManager::tr("The worker process stopped during the job."), "internal");
      }
    }
  worker->Process->deleteLater();
  delete worker;
  if (this->StartFailures >= 3)
    {
    this->failQueuedWorkerJobs(
      qSlicerAstroVOJobManager::tr("The worker processes of the sky search do not start (%1).")
        .arg(this->Log.isEmpty() ? QString("PythonSlicer") : this->Log.last()),
      "internal");
    this->StartFailures = 0;
    }
  this->requestSchedule();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOJobManagerPrivate::readOutput(Worker* worker)
{
  worker->Buffer.append(worker->Process->readAllStandardOutput());
  int end = worker->Buffer.indexOf('\n');
  while (end >= 0)
    {
    const QByteArray line = worker->Buffer.left(end).trimmed();
    worker->Buffer.remove(0, end + 1);
    if (!line.isEmpty())
      {
      QJsonParseError error;
      const QJsonDocument document = QJsonDocument::fromJson(line, &error);
      if (error.error == QJsonParseError::NoError && document.isObject())
        {
        this->handleEvent(worker, document.object());
        }
      else
        {
        this->appendLog(QString::fromUtf8(line));
        }
      }
    if (!this->Workers.contains(worker))
      {
      return;
      }
    end = worker->Buffer.indexOf('\n');
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOJobManagerPrivate::handleEvent(Worker* worker, const QJsonObject& event)
{
  Q_Q(qSlicerAstroVOJobManager);
  const QString name = event.value("event").toString();
  if (name == "ready")
    {
    worker->Ready = true;
    this->StartFailures = 0;
    const QStringList missing = event.value("missing").toVariant().toStringList();
    if (!missing.isEmpty())
      {
      const bool known = this->MissingPackages == missing;
      this->MissingPackages = missing;
      if (!known)
        {
        emit q->packagesMissing(missing);
        }
      this->failQueuedWorkerJobs(qSlicerAstroVOJobManager::tr("The sky search needs the Python packages %1.")
                                   .arg(missing.join(", ")), "packages");
      for (Worker* other : this->Workers)
        {
        this->stopWorker(other);
        }
      return;
      }
    this->requestSchedule();
    return;
    }
  Job* job = this->job(worker->JobId);
  if (!job || event.value("id").toInt() != job->Id)
    {
    return;
    }
  if (name == "progress")
    {
    job->Progress = event.value("progress").toInt();
    job->Message = event.value("message").toString();
    this->changed(job);
    emit q->jobProgress(job->Id, job->Progress, job->Message);
    }
  else if (name == "done")
    {
    worker->JobId = 0;
    this->finish(job, "done", event.value("result").toObject().toVariantMap(), QString());
    this->requestSchedule();
    }
  else if (name == "error")
    {
    worker->JobId = 0;
    const QString details = event.value("details").toString();
    if (!details.isEmpty())
      {
      this->appendLog(details);
      }
    this->finish(job, "failed", QVariantMap(), event.value("message").toString(), event.value("kind").toString());
    this->requestSchedule();
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOJobManagerPrivate::finish(Job* job, const QString& state, const QVariantMap& result,
                                             const QString& message, const QString& kind)
{
  Q_Q(qSlicerAstroVOJobManager);
  job->State = state;
  job->Result = result;
  job->Message = message;
  job->ErrorKind = kind;
  if (state == "done")
    {
    job->Progress = 100;
    }
  this->Queue.removeAll(job->Id);
  if (this->Database && this->Database->isOpen())
    {
    this->Database->updateJob(job->DatabaseId, state, message, job->Progress);
    }
  this->changed(job);
  const int id = job->Id;
  const qSlicerAstroVOJobManager::DoneCallback done = job->Done;
  const qSlicerAstroVOJobManager::ErrorCallback error = job->Error;
  if (!job->Listed)
    {
    // background jobs are not kept
    this->Jobs.remove(id);
    delete job;
    job = nullptr;
    }
  emit q->jobFinished(id, state, result, message);
  emit q->activityChanged();
  if (state == "done")
    {
    if (done)
      {
      done(result);
      }
    }
  else if (error)
    {
    error(message, state == "cancelled" ? QString("cancelled") : kind);
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOJobManagerPrivate::failQueuedWorkerJobs(const QString& message, const QString& kind)
{
  const QList<int> queue = this->Queue;
  for (int id : queue)
    {
    Job* job = this->job(id);
    if (job && job->State == "queued" && this->isWorkerJob(job))
      {
      this->finish(job, "failed", QVariantMap(), message, kind);
      }
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOJobManagerPrivate::startDownload(Job* job)
{
  Q_Q(qSlicerAstroVOJobManager);
  if (!this->Network)
    {
    this->Network = new QNetworkAccessManager(q);
    }
  QNetworkRequest request(job->Url);
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
  request.setHeader(QNetworkRequest::UserAgentHeader, "SlicerAstro-VO");
  QDir().mkpath(QFileInfo(job->Path).absolutePath());
  const QString part = job->Path + ".part";
  job->Offset = QFileInfo::exists(part) ? QFileInfo(part).size() : 0;
  if (job->Offset > 0)
    {
    request.setRawHeader("Range", "bytes=" + QByteArray::number(job->Offset) + "-");
    }
  // a server that sends nothing for a minute: the download fails (it can be
  // tried again, it goes on from where it stopped)
  request.setTransferTimeout(60000);
  job->State = "running";
  job->Attempts++;
  job->Host = job->Url.host();
  job->Receiving = false;
  job->Received = 0;
  job->Started.start();
  job->Message = qSlicerAstroVOJobManager::tr("Connecting to %1").arg(job->Host);
  this->changed(job);
  if (!this->ConnectingTimer)
    {
    // "Connecting to <host> · 12 s" while a server has not answered yet
    this->ConnectingTimer = new QTimer(q);
    this->ConnectingTimer->setInterval(1000);
    QObject::connect(this->ConnectingTimer, &QTimer::timeout, q, [this]()
      {
      bool waiting = false;
      for (Job* other : this->Jobs)
        {
        if (other && other->Kind == "download" && other->State == "running" && !other->Receiving &&
            other->Started.isValid())
          {
          waiting = true;
          other->Message = qSlicerAstroVOJobManager::tr("Connecting to %1 · %2 s")
                             .arg(other->Host).arg(other->Started.elapsed() / 1000);
          this->changed(other);
          }
        }
      if (!waiting)
        {
        this->ConnectingTimer->stop();
        }
      });
    }
  this->ConnectingTimer->start();
  emit q->jobStarted(job->Id);
  job->File = new QFile(part);
  QNetworkReply* reply = this->Network->get(request);
  job->Reply = reply;
  const int id = job->Id;
  QObject::connect(reply, &QNetworkReply::readyRead, q, [this, id]()
    {
    Job* job = this->job(id);
    if (job && job->State == "running")
      {
      this->writeDownload(job);
      }
    });
  QObject::connect(reply, &QNetworkReply::downloadProgress, q, [this, id](qint64 received, qint64 total)
    {
    Job* job = this->job(id);
    if (!job || job->State != "running")
      {
      return;
      }
    const qint64 done = job->Offset + received;
    if (received > 0)
      {
      job->Receiving = true;
      job->Received = done;
      }
    else
      {
      return;
      }
    if (total > 0)
      {
      job->Progress = static_cast<int>(100. * static_cast<double>(done) / static_cast<double>(job->Offset + total));
      job->Message = QString("%1 / %2").arg(SizeText(done), SizeText(job->Offset + total));
      }
    else
      {
      job->Message = qSlicerAstroVOJobManager::tr("%1 received (the archive does not give the size of the file)")
                       .arg(SizeText(done));
      }
    this->changed(job);
    });
  QObject::connect(reply, &QNetworkReply::finished, q, [this, id, reply]()
    {
    Job* job = this->job(id);
    if (job && job->Reply == reply)
      {
      this->finishDownload(job);
      }
    reply->deleteLater();
    });
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOJobManagerPrivate::writeDownload(Job* job)
{
  QNetworkReply* reply = job->Reply;
  if (!reply || !job->File)
    {
    return;
    }
  const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  if (status >= 300 && status < 400)
    {
    // redirected: the data come with the next answer
    const QUrl target = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
    if (target.isValid() && !target.host().isEmpty())
      {
      job->Host = target.host();
      }
    return;
    }
  if (status >= 400)
    {
    reply->readAll();
    return;
    }
  if (!job->File->isOpen())
    {
    // a part of an earlier attempt goes on (206) or the file starts again
    const bool resume = status == 206 && job->Offset > 0;
    if (!resume)
      {
      job->Offset = 0;
      }
    if (!job->File->open(QIODevice::WriteOnly | (resume ? QIODevice::Append : QIODevice::Truncate)))
      {
      reply->abort(); // finishDownload reports the error of the file
      return;
      }
    }
  const QByteArray data = reply->readAll();
  if (job->File->write(data) != data.size())
    {
    reply->abort(); // finishDownload reports the error of the file (e.g. disk full)
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOJobManagerPrivate::finishDownload(Job* job)
{
  QNetworkReply* reply = job->Reply;
  const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  const QNetworkReply::NetworkError error = reply->error();
  if (job->State == "running" && error == QNetworkReply::NoError && status < 400)
    {
    this->writeDownload(job);
    }
  // the error of the file, also when it could not be opened
  const QString writeError = job->File && job->File->error() != QFileDevice::NoError ?
                               job->File->errorString() : QString();
  const QString part = job->Path + ".part";
  if (job->File)
    {
    job->File->close();
    delete job->File;
    job->File = nullptr;
    }
  job->Reply = nullptr;
  if (job->State != "running")
    {
    return; // cancelled: the part stays for a later attempt
    }
  if (status == 416)
    {
    QFile::remove(part);
    this->finish(job, "failed", QVariantMap(), qSlicerAstroVOJobManager::tr("The download must start again: retry."),
                 "service");
    return;
    }
  if (status >= 400)
    {
    QFile::remove(part);
    this->finish(job, "failed", QVariantMap(), HttpErrorText(status), HttpErrorKind(status));
    return;
    }
  if (!writeError.isEmpty())
    {
    this->finish(job, "failed", QVariantMap(), qSlicerAstroVOJobManager::tr("The file %1 cannot be written: %2.")
                   .arg(QDir::toNativeSeparators(part), writeError), "internal");
    return;
    }
  if (error != QNetworkReply::NoError)
    {
    const QString message = reply->errorString();
    const bool network = error == QNetworkReply::TimeoutError || error == QNetworkReply::ConnectionRefusedError ||
                         error == QNetworkReply::HostNotFoundError || error == QNetworkReply::RemoteHostClosedError ||
                         error == QNetworkReply::TemporaryNetworkFailureError;
    this->finish(job, "failed", QVariantMap(),
                 qSlicerAstroVOJobManager::tr("The download stopped: %1 (retry resumes it).").arg(message),
                 network ? "network" : "service");
    return;
    }
  if (!QFileInfo::exists(part))
    {
    // nothing received: an empty file
    QFile empty(part);
    if (!empty.open(QIODevice::WriteOnly))
      {
      this->finish(job, "failed", QVariantMap(), qSlicerAstroVOJobManager::tr("The file %1 cannot be written.")
                     .arg(QDir::toNativeSeparators(part)), "internal");
      return;
      }
    empty.close();
    }
  QFile::remove(job->Path);
  if (!QFile::rename(part, job->Path))
    {
    this->finish(job, "failed", QVariantMap(), qSlicerAstroVOJobManager::tr("The file %1 cannot be written.")
                   .arg(QDir::toNativeSeparators(job->Path)), "internal");
    return;
    }
  QString filename;
  const QString disposition = QString::fromUtf8(reply->rawHeader("Content-Disposition"));
  const QRegularExpressionMatch match = QRegularExpression("filename\\*?=\"?(?:UTF-8'')?([^\";]+)\"?").match(disposition);
  if (match.hasMatch())
    {
    filename = QFileInfo(QUrl::fromPercentEncoding(match.captured(1).toUtf8())).fileName();
    }
  QVariantMap result;
  result.insert("path", job->Path);
  result.insert("size", QFileInfo(job->Path).size());
  result.insert("filename", filename);
  result.insert("url", job->Url.toString());
  result.insert("contentType", reply->header(QNetworkRequest::ContentTypeHeader).toString());
  job->Message = SizeText(QFileInfo(job->Path).size());
  this->finish(job, "done", result, job->Message);
  this->requestSchedule();
}

//-----------------------------------------------------------------------------
qSlicerAstroVOJobManager::qSlicerAstroVOJobManager(QObject* parent)
  : Superclass(parent)
  , d_ptr(new qSlicerAstroVOJobManagerPrivate(*this))
{
  Q_D(qSlicerAstroVOJobManager);
  d->MaximumWorkers = qBound(1, QSettings().value(WorkersKey, 3).toInt(), 8);
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOJobManager::setDatabase(qSlicerAstroVODatabase* database)
{
  Q_D(qSlicerAstroVOJobManager);
  if (d->Database == database)
    {
    return;
    }
  if (d->Database)
    {
    QObject::disconnect(d->Database, nullptr, this, nullptr);
    }
  this->cancelAll();
  d->Database = database;
  if (database)
    {
    // another VO folder: the workers work on the database of the folder
    QObject::connect(database, &qSlicerAstroVODatabase::opened, this, &qSlicerAstroVOJobManager::restartWorkers);
    QObject::connect(database, &qSlicerAstroVODatabase::closed, this, &qSlicerAstroVOJobManager::cancelAll);
    }
  this->restartWorkers();
}

//-----------------------------------------------------------------------------
qSlicerAstroVODatabase* qSlicerAstroVOJobManager::database() const
{
  Q_D(const qSlicerAstroVOJobManager);
  return d->Database;
}

//-----------------------------------------------------------------------------
qSlicerAstroVOJobManager::~qSlicerAstroVOJobManager()
{
  Q_D(qSlicerAstroVOJobManager);
  for (qSlicerAstroVOJobManagerPrivate::Worker* worker : d->Workers)
    {
    QObject::disconnect(worker->Process, nullptr, this, nullptr);
    worker->Process->kill();
    worker->Process->waitForFinished(2000);
    delete worker;
    }
  d->Workers.clear();
  for (qSlicerAstroVOJobManagerPrivate::Job* job : d->Jobs)
    {
    if (job->Reply)
      {
      QObject::disconnect(job->Reply, nullptr, this, nullptr);
      job->Reply->abort();
      }
    delete job->File;
    job->File = nullptr;
    }
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOJobManager::submit(const QString& action, const QString& title, const QVariantMap& parameters,
                                     DoneCallback done, ErrorCallback error, bool background)
{
  Q_D(qSlicerAstroVOJobManager);
  qSlicerAstroVOJobManagerPrivate::Job* job = new qSlicerAstroVOJobManagerPrivate::Job;
  job->Kind = action;
  job->Title = title;
  job->Parameters = parameters;
  job->Background = background;
  job->Listed = !background;
  job->Done = done;
  job->Error = error;
  return d->add(job);
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOJobManager::submitJob(const QString& action, const QString& title, const QVariantMap& parameters,
                                        bool background)
{
  return this->submit(action, title, parameters, DoneCallback(), ErrorCallback(), background);
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOJobManager::download(const QUrl& url, const QString& path, const QString& title, DoneCallback done,
                                       ErrorCallback error)
{
  Q_D(qSlicerAstroVOJobManager);
  qSlicerAstroVOJobManagerPrivate::Job* job = new qSlicerAstroVOJobManagerPrivate::Job;
  job->Kind = "download";
  job->Title = title;
  job->Url = url;
  job->Path = path;
  job->Parameters.insert("url", url.toString());
  job->Parameters.insert("path", path);
  job->Done = done;
  job->Error = error;
  return d->add(job);
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOJobManager::downloadFile(const QString& url, const QString& path, const QString& title)
{
  return this->download(QUrl(url), path, title);
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOJobManager::schedule()
{
  Q_D(qSlicerAstroVOJobManager);
  d->ScheduleRequested = false;
  // downloads
  int downloads = 0;
  for (qSlicerAstroVOJobManagerPrivate::Job* job : d->Jobs)
    {
    if (job->Kind == "download" && job->State == "running")
      {
      downloads++;
      }
    }
  const QList<int> queue = d->Queue;
  for (int id : queue)
    {
    qSlicerAstroVOJobManagerPrivate::Job* job = d->job(id);
    if (job && job->Kind == "download" && job->State == "queued" && downloads < MaximumDownloads)
      {
      d->Queue.removeAll(id);
      d->startDownload(job);
      downloads++;
      }
    }

  // worker jobs
  if (!d->Database || !d->Database->isOpen())
    {
    d->failQueuedWorkerJobs(tr("The VO folder is not open (see the settings of SlicerAstro)."), "internal");
    return;
    }
  if (!d->MissingPackages.isEmpty())
    {
    d->failQueuedWorkerJobs(tr("The sky search needs the Python packages %1.").arg(d->MissingPackages.join(", ")),
                            "packages");
    return;
    }
  int backgroundRunning = 0;
  for (qSlicerAstroVOJobManagerPrivate::Worker* worker : d->Workers)
    {
    qSlicerAstroVOJobManagerPrivate::Job* job = d->job(worker->JobId);
    if (job && job->Background)
      {
      backgroundRunning++;
      }
    }
  const int backgroundLimit = qMax(1, d->MaximumWorkers - 1);
  for (qSlicerAstroVOJobManagerPrivate::Worker* worker : d->Workers)
    {
    if (!worker->Ready || worker->JobId != 0)
      {
      continue;
      }
    qSlicerAstroVOJobManagerPrivate::Job* next = nullptr;
    for (int id : d->Queue)
      {
      qSlicerAstroVOJobManagerPrivate::Job* job = d->job(id);
      if (job && job->State == "queued" && d->isWorkerJob(job) && !job->Background)
        {
        next = job;
        break;
        }
      }
    if (!next && backgroundRunning < backgroundLimit)
      {
      for (int id : d->Queue)
        {
        qSlicerAstroVOJobManagerPrivate::Job* job = d->job(id);
        if (job && job->State == "queued" && d->isWorkerJob(job))
          {
          next = job;
          break;
          }
        }
      }
    if (!next)
      {
      break;
      }
    d->Queue.removeAll(next->Id);
    if (next->Background)
      {
      backgroundRunning++;
      }
    worker->JobId = next->Id;
    next->State = "running";
    next->Attempts++;
    d->changed(next);
    QJsonObject request;
    request.insert("id", next->Id);
    request.insert("action", next->Kind);
    request.insert("parameters", QJsonObject::fromVariantMap(next->Parameters));
    worker->Process->write(QJsonDocument(request).toJson(QJsonDocument::Compact) + "\n");
    if (d->Database->isOpen())
      {
      d->Database->updateJob(next->DatabaseId, "running", QString(), 0);
      }
    emit this->jobStarted(next->Id);
    }

  // more workers for the jobs waiting
  int waiting = 0;
  for (int id : d->Queue)
    {
    qSlicerAstroVOJobManagerPrivate::Job* job = d->job(id);
    if (job && job->State == "queued" && d->isWorkerJob(job) && (!job->Background || backgroundRunning < backgroundLimit))
      {
      waiting++;
      }
    }
  int available = 0;
  for (qSlicerAstroVOJobManagerPrivate::Worker* worker : d->Workers)
    {
    if (worker->JobId == 0)
      {
      available++;
      }
    }
  while (waiting > available && d->Workers.size() < d->MaximumWorkers)
    {
    d->startWorker();
    available++;
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOJobManager::cancel(int id)
{
  Q_D(qSlicerAstroVOJobManager);
  qSlicerAstroVOJobManagerPrivate::Job* job = d->job(id);
  if (!job || !d->isActive(job))
    {
    return;
    }
  const bool running = job->State == "running";
  QNetworkReply* reply = job->Reply;
  qSlicerAstroVOJobManagerPrivate::Worker* worker = nullptr;
  for (qSlicerAstroVOJobManagerPrivate::Worker* candidate : d->Workers)
    {
    if (candidate->JobId == id)
      {
      worker = candidate;
      }
    }
  d->finish(job, "cancelled", QVariantMap(), tr("Cancelled"), "cancelled");
  if (running && worker)
    {
    worker->JobId = 0;
    d->stopWorker(worker);
    }
  if (running && reply)
    {
    reply->abort();
    }
  d->requestSchedule();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOJobManager::cancelAll()
{
  Q_D(qSlicerAstroVOJobManager);
  const QList<int> ids = d->Jobs.keys();
  for (int id : ids)
    {
    this->cancel(id);
    }
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOJobManager::retry(int id)
{
  Q_D(qSlicerAstroVOJobManager);
  qSlicerAstroVOJobManagerPrivate::Job* job = d->job(id);
  if (!job || d->isActive(job))
    {
    return -1;
    }
  if (job->Kind == "download")
    {
    return this->download(job->Url, job->Path, job->Title, job->Done, job->Error);
    }
  return this->submit(job->Kind, job->Title, job->Parameters, job->Done, job->Error, job->Background);
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOJobManager::clearFinished()
{
  Q_D(qSlicerAstroVOJobManager);
  this->beginResetModel();
  QList<int> rows;
  for (int id : d->Rows)
    {
    qSlicerAstroVOJobManagerPrivate::Job* job = d->job(id);
    if (job && d->isActive(job))
      {
      rows.append(id);
      }
    else
      {
      delete d->Jobs.take(id);
      }
    }
  d->Rows = rows;
  this->endResetModel();
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOJobManager::activeJobs() const
{
  Q_D(const qSlicerAstroVOJobManager);
  int count = 0;
  for (const qSlicerAstroVOJobManagerPrivate::Job* job : d->Jobs)
    {
    if (d->isActive(job))
      {
      count++;
      }
    }
  return count;
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOJobManager::activeForegroundJobs() const
{
  Q_D(const qSlicerAstroVOJobManager);
  int count = 0;
  for (const qSlicerAstroVOJobManagerPrivate::Job* job : d->Jobs)
    {
    if (d->isActive(job) && !job->Background)
      {
      count++;
      }
    }
  return count;
}

//-----------------------------------------------------------------------------
QVariantMap qSlicerAstroVOJobManager::job(int id) const
{
  Q_D(const qSlicerAstroVOJobManager);
  const qSlicerAstroVOJobManagerPrivate::Job* job = d->job(id);
  QVariantMap map;
  if (!job)
    {
    return map;
    }
  map.insert("id", job->Id);
  map.insert("kind", job->Kind);
  map.insert("title", job->Title);
  map.insert("state", job->State);
  map.insert("progress", job->Progress);
  map.insert("message", job->Message);
  map.insert("errorKind", job->ErrorKind);
  map.insert("result", job->Result);
  map.insert("parameters", Public(job->Parameters));
  return map;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVOJobManager::waitForIdle(int timeoutMs)
{
  QElapsedTimer timer;
  timer.start();
  while (this->activeJobs() > 0)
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

//-----------------------------------------------------------------------------
bool qSlicerAstroVOJobManager::waitForJob(int id, int timeoutMs)
{
  Q_D(qSlicerAstroVOJobManager);
  QElapsedTimer timer;
  timer.start();
  while (true)
    {
    qSlicerAstroVOJobManagerPrivate::Job* job = d->job(id);
    if (!job || !d->isActive(job))
      {
      QCoreApplication::processEvents();
      return true;
      }
    if (timer.elapsed() > timeoutMs)
      {
      return false;
      }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    QThread::msleep(5);
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOJobManager::setMaximumWorkers(int count)
{
  Q_D(qSlicerAstroVOJobManager);
  d->MaximumWorkers = qBound(1, count, 8);
  d->requestSchedule();
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOJobManager::maximumWorkers() const
{
  Q_D(const qSlicerAstroVOJobManager);
  return d->MaximumWorkers;
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOJobManager::workerCount() const
{
  Q_D(const qSlicerAstroVOJobManager);
  return d->Workers.size();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOJobManager::setPythonExecutable(const QString& path)
{
  Q_D(qSlicerAstroVOJobManager);
  d->PythonExecutable = path;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVOJobManager::pythonExecutable() const
{
  Q_D(const qSlicerAstroVOJobManager);
  if (!d->PythonExecutable.isEmpty())
    {
    return d->PythonExecutable;
    }
  return qSlicerAstroVOJobManager::defaultPythonExecutable();
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVOJobManager::defaultPythonExecutable()
{
  // on the PATH of the application (as sys.executable of Slicer)
  QString executable = QStandardPaths::findExecutable("PythonSlicer");
  if (executable.isEmpty())
    {
    const QDir folder(QCoreApplication::applicationDirPath());
    const QStringList candidates = {"PythonSlicer", "PythonSlicer.exe", "../bin/PythonSlicer", "../bin/PythonSlicer.exe"};
    for (const QString& candidate : candidates)
      {
      if (QFileInfo(folder.absoluteFilePath(candidate)).isExecutable())
        {
        executable = folder.absoluteFilePath(candidate);
        break;
        }
      }
    }
  return executable.isEmpty() ? QString("PythonSlicer") : executable;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOJobManager::setPythonPath(const QString& folder)
{
  Q_D(qSlicerAstroVOJobManager);
  d->PythonPath = folder;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVOJobManager::pythonPath() const
{
  Q_D(const qSlicerAstroVOJobManager);
  return d->PythonPath;
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroVOJobManager::missingPackages() const
{
  Q_D(const qSlicerAstroVOJobManager);
  return d->MissingPackages;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOJobManager::restartWorkers()
{
  Q_D(qSlicerAstroVOJobManager);
  d->MissingPackages.clear();
  d->StartFailures = 0;
  // the jobs running go back to the queue
  for (qSlicerAstroVOJobManagerPrivate::Worker* worker : d->Workers)
    {
    qSlicerAstroVOJobManagerPrivate::Job* job = d->job(worker->JobId);
    if (job && job->State == "running")
      {
      job->State = "queued";
      job->Attempts = qMax(0, job->Attempts - 1);
      d->Queue.prepend(job->Id);
      d->changed(job);
      }
    worker->JobId = 0;
    d->stopWorker(worker);
    }
  d->requestSchedule();
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVOJobManager::workerLog() const
{
  Q_D(const qSlicerAstroVOJobManager);
  return d->Log.join('\n');
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVOJobManager::supportsHttps()
{
  return QSslSocket::supportsSsl();
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOJobManager::rowCount(const QModelIndex& parent) const
{
  Q_D(const qSlicerAstroVOJobManager);
  return parent.isValid() ? 0 : d->Rows.size();
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOJobManager::columnCount(const QModelIndex& parent) const
{
  return parent.isValid() ? 0 : ColumnCount;
}

//-----------------------------------------------------------------------------
QVariant qSlicerAstroVOJobManager::data(const QModelIndex& index, int role) const
{
  Q_D(const qSlicerAstroVOJobManager);
  if (!index.isValid() || index.row() >= d->Rows.size())
    {
    return QVariant();
    }
  const qSlicerAstroVOJobManagerPrivate::Job* job = d->job(d->Rows.at(index.row()));
  if (!job)
    {
    return QVariant();
    }
  switch (role)
    {
    case IdRole:
      return job->Id;
    case KindRole:
      return job->Kind;
    case StateRole:
      return job->State;
    case ProgressRole:
      return job->Progress;
    case AmountRole:
      if (job->State != "running")
        {
        return QString();
        }
      if (job->Progress > 0)
        {
        return QString("%1 %").arg(job->Progress);
        }
      if (job->Kind == "download")
        {
        return job->Receiving ? SizeText(job->Received) : tr("connecting");
        }
      return tr("running");
    case Qt::ToolTipRole:
      return job->Message.isEmpty() ? job->Title : job->Title + "\n" + job->Message;
    case Qt::DisplayRole:
      if (index.column() == TitleColumn)
        {
        return job->Title;
        }
      if (index.column() == StateColumn)
        {
        if (job->State == "running")
          {
          return job->Progress > 0 ? tr("Running %1%").arg(job->Progress) : tr("Running");
          }
        if (job->State == "queued")
          {
          return tr("Waiting");
          }
        if (job->State == "done")
          {
          return tr("Done");
          }
        return job->State == "failed" ? tr("Failed") : tr("Cancelled");
        }
      return job->Message;
    default:
      return QVariant();
    }
}

//-----------------------------------------------------------------------------
QVariant qSlicerAstroVOJobManager::headerData(int section, Qt::Orientation orientation, int role) const
{
  if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
    {
    return QVariant();
    }
  switch (section)
    {
    case TitleColumn:
      return tr("Job");
    case StateColumn:
      return tr("State");
    case MessageColumn:
      return tr("Details");
    default:
      return QVariant();
    }
}
