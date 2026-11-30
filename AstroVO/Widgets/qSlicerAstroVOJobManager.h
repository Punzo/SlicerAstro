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

#ifndef __qSlicerAstroVOJobManager_h
#define __qSlicerAstroVOJobManager_h

// Qt includes
#include <QAbstractTableModel>
#include <QScopedPointer>
#include <QStringList>
#include <QUrl>
#include <QVariant>

// STD includes
#include <functional>

#include "qSlicerAstroVOModuleWidgetsExport.h"

class qSlicerAstroVODatabase;
class qSlicerAstroVOJobManagerPrivate;

/// \ingroup SlicerAstro_QtModules_AstroVO_Widgets
/// The jobs of the sky browser, without threads in Slicer:
/// - the protocol work (resolve, query, datalink, thumbnail, cutout) runs in
///   a pool of worker processes (PythonSlicer -m AstroVOLib.worker, setting
///   SlicerAstro/VOWorkers, 3 by default): one job at a time each, started
///   when needed and kept for the next jobs; a job is cancelled by killing
///   its process. The workers write their results to the database;
/// - the downloads run in Slicer with QNetworkAccessManager (progress,
///   cancel, resumed from the part already on disk).
/// Background jobs (pictures of the results) leave a worker free for the
/// searches. Each job has a row in the model (the jobs panel) and in the
/// jobs table of the database (history).
class Q_SLICERASTRO_QTMODULES_ASTROVO_WIDGETS_EXPORT qSlicerAstroVOJobManager : public QAbstractTableModel
{
  Q_OBJECT
public:
  typedef QAbstractTableModel Superclass;
  explicit qSlicerAstroVOJobManager(QObject* parent = nullptr);
  ~qSlicerAstroVOJobManager() override;

  /// The database of the VO folder (the workers work on it)
  Q_INVOKABLE void setDatabase(qSlicerAstroVODatabase* database);
  Q_INVOKABLE qSlicerAstroVODatabase* database() const;

  enum Columns
  {
    TitleColumn = 0,
    StateColumn,
    MessageColumn,
    ColumnCount
  };
  enum Roles
  {
    IdRole = Qt::UserRole + 1,
    KindRole,
    StateRole,
    ProgressRole,
    /// the progress in short (percent; the amount received when the server
    /// does not give the size; connecting; running)
    AmountRole
  };

  typedef std::function<void(const QVariantMap& result)> DoneCallback;
  /// message for the user, kind: service, timeout, network, account,
  /// not-found, input, packages, cancelled, internal
  typedef std::function<void(const QString& message, const QString& kind)> ErrorCallback;

  /// A job of the workers (action of AstroVOLib.worker); its id
  int submit(const QString& action, const QString& title, const QVariantMap& parameters,
             DoneCallback done = DoneCallback(), ErrorCallback error = ErrorCallback(), bool background = false);
  /// The same for scripts: the result comes with jobFinished
  Q_INVOKABLE int submitJob(const QString& action, const QString& title, const QVariantMap& parameters,
                            bool background = false);
  /// Download a URL to a file (written as <path>.part until complete; a part
  /// left by a previous attempt is resumed if the server can). The result
  /// has "path", "size" and "filename" (of the Content-Disposition header).
  int download(const QUrl& url, const QString& path, const QString& title, DoneCallback done = DoneCallback(),
               ErrorCallback error = ErrorCallback());
  Q_INVOKABLE int downloadFile(const QString& url, const QString& path, const QString& title);

  Q_INVOKABLE void cancel(int id);
  Q_INVOKABLE void cancelAll();
  /// Run a failed or cancelled job again (same parameters and callbacks);
  /// the id of the new job
  Q_INVOKABLE int retry(int id);
  /// Remove the finished jobs from the list
  Q_INVOKABLE void clearFinished();

  /// Jobs queued or running
  Q_INVOKABLE int activeJobs() const;
  Q_INVOKABLE int activeForegroundJobs() const;
  /// A job: id, kind, title, state (queued, running, done, failed,
  /// cancelled), progress, message, result
  Q_INVOKABLE QVariantMap job(int id) const;
  /// Process the events until no job is active (true) or timeoutMs (false);
  /// for scripts and tests
  Q_INVOKABLE bool waitForIdle(int timeoutMs = 60000);
  Q_INVOKABLE bool waitForJob(int id, int timeoutMs = 60000);

  /// Worker processes at most (default: setting SlicerAstro/VOWorkers)
  Q_INVOKABLE void setMaximumWorkers(int count);
  Q_INVOKABLE int maximumWorkers() const;
  Q_INVOKABLE int workerCount() const;
  /// The Python executable of the workers (default: PythonSlicer) and the
  /// folder of the AstroVOLib package
  Q_INVOKABLE void setPythonExecutable(const QString& path);
  Q_INVOKABLE QString pythonExecutable() const;
  /// PythonSlicer of the application (also for the SAMP client)
  Q_INVOKABLE static QString defaultPythonExecutable();
  Q_INVOKABLE void setPythonPath(const QString& folder);
  Q_INVOKABLE QString pythonPath() const;
  /// Python packages the workers miss (pyvo, astropy: the extension
  /// installs them on request)
  Q_INVOKABLE QStringList missingPackages() const;
  /// Stop the workers (they start again for the next jobs), e.g. after the
  /// packages are installed or the VO folder changed
  Q_INVOKABLE void restartWorkers();
  /// Last lines of the error output of the workers (diagnostics)
  Q_INVOKABLE QString workerLog() const;
  /// Downloads over HTTPS are possible (a TLS backend of Qt)
  Q_INVOKABLE static bool supportsHttps();

  // QAbstractItemModel
  int rowCount(const QModelIndex& parent = QModelIndex()) const override;
  int columnCount(const QModelIndex& parent = QModelIndex()) const override;
  QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
  QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

signals:
  void jobStarted(int id);
  void jobProgress(int id, int progress, const QString& message);
  void jobFinished(int id, const QString& state, const QVariantMap& result, const QString& message);
  /// The number of active jobs changed
  void activityChanged();
  void packagesMissing(const QStringList& packages);

protected slots:
  void schedule();

protected:
  QScopedPointer<qSlicerAstroVOJobManagerPrivate> d_ptr;

private:
  Q_DECLARE_PRIVATE(qSlicerAstroVOJobManager);
  Q_DISABLE_COPY(qSlicerAstroVOJobManager);
};

#endif
