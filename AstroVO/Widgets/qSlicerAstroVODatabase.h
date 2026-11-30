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

#ifndef __qSlicerAstroVODatabase_h
#define __qSlicerAstroVODatabase_h

// Qt includes
#include <QObject>
#include <QScopedPointer>
#include <QSqlDatabase>
#include <QStringList>
#include <QVariant>

#include "qSlicerAstroVOModuleWidgetsExport.h"

class qSlicerAstroVODatabasePrivate;

/// \ingroup SlicerAstro_QtModules_AstroVO_Widgets
/// The database of the Virtual Observatory searches and retrievals: the
/// SQLite file VO.sqlite of the VO folder (setting SlicerAstro/VODirectory),
/// with the retrieved data in its "data" folder and the pictures of the
/// results in its "thumbnails" folder.
///
/// It is the only contract between the sky browser and the worker processes
/// (AstroVOLib/worker.py): the workers write the results of the searches and
/// the products of the results, the browser the rest. Its schema
/// (AstroVOLib/schema.sql) is created and migrated here; the version is
/// PRAGMA user_version. The TAP services of services.json are added to it
/// (and updated, the user's choice of the enabled services aside).
///
/// The rows are returned as maps of column name -> value (also from Python).
/// Nothing of the searches is kept in memory: the models of the browser page
/// through the tables.
class Q_SLICERASTRO_QTMODULES_ASTROVO_WIDGETS_EXPORT qSlicerAstroVODatabase : public QObject
{
  Q_OBJECT
public:
  typedef QObject Superclass;
  explicit qSlicerAstroVODatabase(QObject* parent = nullptr);
  ~qSlicerAstroVODatabase() override;

  /// Version of the schema of this SlicerAstro
  Q_INVOKABLE static int schemaVersion();

  /// Open the database of a VO folder (created if needed). False on error
  /// (lastError()).
  Q_INVOKABLE bool open(const QString& directory);
  Q_INVOKABLE void close();
  Q_INVOKABLE bool isOpen() const;
  Q_INVOKABLE QString lastError() const;
  /// The VO folder, its database file, its data and thumbnails folders
  Q_INVOKABLE QString directory() const;
  Q_INVOKABLE QString databasePath() const;
  Q_INVOKABLE QString dataDirectory() const;
  Q_INVOKABLE QString thumbnailsDirectory() const;
  /// The read-only connection of the model of the results (its query stays
  /// open while it pages through them; one model on it: an open query keeps
  /// the snapshot of the connection)
  QSqlDatabase database() const;

  /// Services (rows of the services table, by name)
  Q_INVOKABLE QVariantList services() const;
  Q_INVOKABLE QVariantMap service(int id) const;
  Q_INVOKABLE QList<int> enabledServices() const;
  Q_INVOKABLE void setServiceEnabled(int id, bool enabled);
  /// Add a TAP service with an ObsCore table (mode: sync or async queries;
  /// hips: a MocServer of survey cubes); its id (or of the service with the
  /// same URL), -1 on error
  Q_INVOKABLE int addService(const QString& name, const QString& url, const QString& title = QString(),
                             const QString& mode = QString("sync"));
  /// The account the data of a service need (keys: kind, title, login,
  /// signup; empty: none). Set for services added by the user.
  Q_INVOKABLE QVariantMap serviceAccount(int id) const;
  Q_INVOKABLE void setServiceAccount(int id, const QVariantMap& account);
  /// The products of a result read again (e.g. after a sign in)
  Q_INVOKABLE void resetProducts(int result);
  /// Remove a service: an added one is forgotten, one of the list of
  /// SlicerAstro is not added again (restoreServices brings it back)
  Q_INVOKABLE bool removeService(int id);
  /// The services of SlicerAstro back: the removed ones added again, the
  /// changed ones back to their description (the added services stay)
  Q_INVOKABLE bool restoreServices();
  /// Change a service (keys: name, title, url, mode, geometry, note,
  /// enabled); false with lastError() if a value is not valid. The changes
  /// are kept in the settings of the application (applied to every VO
  /// folder): of a service of SlicerAstro what differs from its defaults, a
  /// service added as a whole.
  Q_INVOKABLE bool updateService(int id, const QVariantMap& fields);
  /// The description of a service of SlicerAstro (services.json); empty for
  /// a service added
  Q_INVOKABLE QVariantMap serviceDefaults(int id) const;
  /// A service of SlicerAstro changed by the user
  Q_INVOKABLE bool isServiceChanged(int id) const;
  /// A service of SlicerAstro back to its description (its changes removed
  /// from the settings)
  Q_INVOKABLE bool resetService(int id);
  /// The settings of the services in an INI file (tests); empty: the
  /// settings of the application, not used in testing mode
  Q_INVOKABLE void setSettingsFile(const QString& path);
  Q_INVOKABLE QString settingsFile() const;

  /// A new search (keys: target, ra, dec, radius, product_type, em_min,
  /// em_max, spectral); its id, -1 on error
  Q_INVOKABLE int createSearch(const QVariantMap& search);
  Q_INVOKABLE QVariantMap search(int id) const;
  Q_INVOKABLE void setSearchPosition(int id, double ra, double dec);
  Q_INVOKABLE void setSearchStatus(int id, const QString& status);
  /// Outcome of a search on each service (search_services joined with the
  /// name of the service)
  Q_INVOKABLE QVariantList searchServices(int id) const;
  Q_INVOKABLE void setSearchServiceStatus(int search, int service, const QString& status,
                                          const QString& message = QString());
  /// Remove a search with its results, their products and pictures (the
  /// retrieved files stay)
  Q_INVOKABLE bool removeSearch(int id);
  /// The searches, newest first, with their numbers of results ("results")
  Q_INVOKABLE QVariantList searches() const;
  /// Number of searches, of results of a search
  Q_INVOKABLE int searchCount() const;
  Q_INVOKABLE int resultCount(int search) const;

  /// A result (keys: the columns of the results table and "service": the
  /// name of its service)
  Q_INVOKABLE QVariantMap result(int id) const;
  /// Absolute path of the picture of a result (empty if none yet)
  Q_INVOKABLE QString thumbnailPath(int result) const;
  /// Products of a result (DataLink rows), by id
  Q_INVOKABLE QVariantList products(int result) const;
  Q_INVOKABLE QVariantMap product(int id) const;

  /// A retrieved file (keys: result_id, product_id, path relative to the VO
  /// folder or absolute in it, url, size, cutout, did, service, collection);
  /// its id, -1 on error. A file with the same path is replaced.
  Q_INVOKABLE int addFile(const QVariantMap& file);
  Q_INVOKABLE QVariantMap file(int id) const;
  /// Retrieved files of a result, newest first
  Q_INVOKABLE QVariantList files(int result) const;
  Q_INVOKABLE QString absolutePath(const QString& path) const;
  Q_INVOKABLE QString relativePath(const QString& path) const;
  /// The file was imported into the scene now (cleanup keeps the files used
  /// last)
  Q_INVOKABLE void setFileUsed(int id);
  Q_INVOKABLE bool removeFile(int id);
  /// Total size of the retrieved files (bytes)
  Q_INVOKABLE qint64 filesSize() const;
  /// Remove the retrieved files used least recently until their total size
  /// is at most maximumBytes; the files in kept (absolute paths, e.g. the
  /// data of the scene) are never removed. Returns the number removed.
  Q_INVOKABLE int trimFiles(qint64 maximumBytes, const QStringList& kept = QStringList());

  /// A row of the jobs table (history of the jobs); its id
  int addJob(const QString& kind, const QString& title, const QVariantMap& parameters);
  void updateJob(int id, const QString& state, const QString& message, int progress);

  /// Signals of changes made by the worker processes (the job manager calls
  /// them when a job is done)
  Q_INVOKABLE void notifyResultsChanged(int search);
  Q_INVOKABLE void notifyProductsChanged(int result);
  Q_INVOKABLE void notifyThumbnailChanged(int result);

signals:
  void opened();
  /// Before the connection is closed: the models on it must let it go
  void aboutToClose();
  void closed();
  void servicesChanged();
  void searchesChanged();
  void resultsChanged(int search);
  void productsChanged(int result);
  void thumbnailChanged(int result);
  void filesChanged();

protected:
  QScopedPointer<qSlicerAstroVODatabasePrivate> d_ptr;

private:
  Q_DECLARE_PRIVATE(qSlicerAstroVODatabase);
  Q_DISABLE_COPY(qSlicerAstroVODatabase);
};

#endif
