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
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSettings>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>

#include "qSlicerAstroVODatabase.h"

// Slicer includes
#include <qSlicerCoreApplication.h>

namespace
{
const int SchemaVersion = 3;

QString Now()
{
  return QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
}

QVariantMap RowOf(const QSqlQuery& query)
{
  QVariantMap row;
  const QSqlRecord record = query.record();
  for (int index = 0; index < record.count(); ++index)
    {
    row.insert(record.fieldName(index), query.value(index));
    }
  return row;
}

QVariant Nullable(const QVariant& value)
{
  return value.isValid() ? value : QVariant();
}
} // end of anonymous namespace

class qSlicerAstroVODatabasePrivate
{
public:
  QSqlDatabase Database;
  /// Connection of the model of the results (paged): its unfinished query
  /// keeps a read snapshot of the database (no other query sees newer data on
  /// this connection), and a connection with an open snapshot cannot write
  /// after a worker wrote (SQLITE_BUSY at once, without the busy timeout).
  /// The writes and the short reads (finished at once) use Database.
  QSqlDatabase ReadDatabase;
  QString ConnectionName;
  QString Directory;
  QString LastError;
  /// the settings of the services (edits of the services of SlicerAstro,
  /// services added): an INI file (tests), or the settings of the
  /// application (not in testing mode)
  QString SettingsFile;

  /// The services of SlicerAstro (services.json) by key (their name)
  static QMap<QString, QJsonObject> builtins();
  /// The fields of a service a user can change
  static QStringList editableFields();
  bool settingsAvailable() const;
  QJsonObject readSettings() const;
  void writeSettings(const QJsonObject& settings) const;
  /// Write a service (its row) to the settings: the fields of a service of
  /// SlicerAstro that differ from its defaults, a service added as a whole
  /// (previousUrl: its address before the change)
  void persistService(int id, const QString& previousUrl = QString());
  void forgetService(const QVariantMap& service);

  bool exec(QSqlQuery& query)
  {
    if (!query.exec())
      {
      this->LastError = query.lastError().text();
      qWarning() << "SlicerAstro VO database:" << this->LastError << query.lastQuery();
      return false;
      }
    return true;
  }
  QVariantList rows(const QString& sql, const QVariantList& values = QVariantList())
  {
    QVariantList list;
    if (!this->Database.isOpen())
      {
      return list;
      }
    QSqlQuery query(this->Database);
    query.prepare(sql);
    for (const QVariant& value : values)
      {
      query.addBindValue(value);
      }
    if (!this->exec(query))
      {
      return list;
      }
    while (query.next())
      {
      list.append(RowOf(query));
      }
    return list;
  }
  QVariantMap row(const QString& sql, const QVariantList& values = QVariantList())
  {
    const QVariantList list = this->rows(sql, values);
    return list.isEmpty() ? QVariantMap() : list.first().toMap();
  }
  QVariant value(const QString& sql, const QVariantList& values = QVariantList())
  {
    if (!this->Database.isOpen())
      {
      return QVariant();
      }
    QSqlQuery query(this->Database);
    query.prepare(sql);
    for (const QVariant& value : values)
      {
      query.addBindValue(value);
      }
    if (!this->exec(query) || !query.next())
      {
      return QVariant();
      }
    return query.value(0);
  }
  /// Run a statement; the id of an inserted row (or 0), -1 on error
  qint64 run(const QString& sql, const QVariantList& values = QVariantList())
  {
    if (!this->Database.isOpen())
      {
      this->LastError = "The database is not open";
      return -1;
      }
    QSqlQuery query(this->Database);
    query.prepare(sql);
    for (const QVariant& value : values)
      {
      query.addBindValue(value);
      }
    if (!this->exec(query))
      {
      return -1;
      }
    const QVariant id = query.lastInsertId();
    return id.isValid() ? id.toLongLong() : 0;
  }
  bool createSchema();
  bool migrate(int version);
  void addServices();
};

//-----------------------------------------------------------------------------
QMap<QString, QJsonObject> qSlicerAstroVODatabasePrivate::builtins()
{
  QMap<QString, QJsonObject> services;
  QFile file(":/AstroVO/services.json");
  if (file.open(QIODevice::ReadOnly))
    {
    const QJsonArray array = QJsonDocument::fromJson(file.readAll()).array();
    for (const QJsonValue& value : array)
      {
      const QJsonObject service = value.toObject();
      if (!service.value("name").toString().isEmpty())
        {
        services.insert(service.value("name").toString(), service);
        }
      }
    }
  return services;
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroVODatabasePrivate::editableFields()
{
  return {"name", "title", "url", "mode", "geometry", "note", "enabled"};
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVODatabasePrivate::settingsAvailable() const
{
  return !this->SettingsFile.isEmpty() ||
         !qSlicerCoreApplication::testAttribute(qSlicerCoreApplication::AA_EnableTesting);
}

//-----------------------------------------------------------------------------
QJsonObject qSlicerAstroVODatabasePrivate::readSettings() const
{
  if (!this->settingsAvailable())
    {
    return QJsonObject();
    }
  QScopedPointer<QSettings> settings(this->SettingsFile.isEmpty() ? new QSettings() :
                                     new QSettings(this->SettingsFile, QSettings::IniFormat));
  return QJsonDocument::fromJson(settings->value("SlicerAstro/VOServices").toString().toUtf8()).object();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVODatabasePrivate::writeSettings(const QJsonObject& values) const
{
  if (!this->settingsAvailable())
    {
    return;
    }
  QScopedPointer<QSettings> settings(this->SettingsFile.isEmpty() ? new QSettings() :
                                     new QSettings(this->SettingsFile, QSettings::IniFormat));
  settings->setValue("SlicerAstro/VOServices", QString::fromUtf8(QJsonDocument(values).toJson(QJsonDocument::Compact)));
  settings->sync();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVODatabasePrivate::persistService(int id, const QString& previousUrl)
{
  const QVariantList found = this->rows("SELECT * FROM services WHERE id = ?", {id});
  if (found.isEmpty())
    {
    return;
    }
  const QVariantMap row = found.first().toMap();
  QJsonObject settings = this->readSettings();
  const QString key = row.value("key").toString();
  if (!key.isEmpty())
    {
    // a service of SlicerAstro: what differs from its defaults
    const QJsonObject defaults = builtins().value(key);
    QJsonObject changes;
    for (const QString& field : editableFields())
      {
      if (field == "enabled")
        {
        const bool enabled = row.value("enabled").toInt() != 0;
        if (enabled != defaults.value("enabled").toBool(true))
          {
          changes.insert(field, enabled);
          }
        continue;
        }
      const QString value = row.value(field).toString();
      const QString fallback = field == "mode" ? QString("sync") : QString();
      if (value != defaults.value(field).toString(fallback))
        {
        changes.insert(field, value);
        }
      }
    QJsonObject edited = settings.value("builtin").toObject();
    if (changes.isEmpty())
      {
      edited.remove(key);
      }
    else
      {
      edited.insert(key, changes);
      }
    settings.insert("builtin", edited);
    }
  else
    {
    // a service added: the whole of it, in place of its previous version
    QJsonArray added = settings.value("added").toArray();
    const QString url = previousUrl.isEmpty() ? row.value("url").toString() : previousUrl;
    QJsonObject service;
    for (const QString& field : editableFields())
      {
      if (field == "enabled")
        {
        service.insert(field, row.value("enabled").toInt() != 0);
        }
      else
        {
        service.insert(field, row.value(field).toString());
        }
      }
    bool replaced = false;
    for (int index = 0; index < added.size(); ++index)
      {
      if (added.at(index).toObject().value("url").toString() == url)
        {
        added.replace(index, service);
        replaced = true;
        break;
        }
      }
    if (!replaced)
      {
      added.append(service);
      }
    settings.insert("added", added);
    }
  this->writeSettings(settings);
}

//-----------------------------------------------------------------------------
void qSlicerAstroVODatabasePrivate::forgetService(const QVariantMap& service)
{
  QJsonObject settings = this->readSettings();
  const QString key = service.value("key").toString();
  if (!key.isEmpty())
    {
    QJsonObject edited = settings.value("builtin").toObject();
    edited.remove(key);
    settings.insert("builtin", edited);
    }
  else
    {
    QJsonArray added = settings.value("added").toArray();
    for (int index = added.size() - 1; index >= 0; --index)
      {
      if (added.at(index).toObject().value("url").toString() == service.value("url").toString())
        {
        added.removeAt(index);
        }
      }
    settings.insert("added", added);
    }
  this->writeSettings(settings);
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVODatabasePrivate::createSchema()
{
  QFile file(":/AstroVO/schema.sql");
  if (!file.open(QIODevice::ReadOnly))
    {
    this->LastError = "The schema of the database is missing";
    return false;
    }
  QString schema = QString::fromUtf8(file.readAll());
  // comments may hold ';': removed before splitting the statements
  schema.remove(QRegularExpression("--[^\n]*"));
  this->Database.transaction();
  const QStringList statements = schema.split(';', Qt::SkipEmptyParts);
  for (const QString& statement : statements)
    {
    if (statement.trimmed().isEmpty())
      {
      continue;
      }
    QSqlQuery query(this->Database);
    if (!query.exec(statement))
      {
      this->LastError = query.lastError().text();
      this->Database.rollback();
      return false;
      }
    }
  QSqlQuery version(this->Database);
  version.exec(QString("PRAGMA user_version = %1").arg(SchemaVersion));
  return this->Database.commit();
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVODatabasePrivate::migrate(int version)
{
  this->Database.transaction();
  QSqlQuery query(this->Database);
  // version 1 -> 2: accounts of the services, authenticated tokens of the products
  if (version < 2 && (!query.exec("ALTER TABLE services ADD COLUMN account TEXT") ||
                      !query.exec("ALTER TABLE products ADD COLUMN token TEXT")))
    {
    this->LastError = query.lastError().text();
    this->Database.rollback();
    return false;
    }
  // version 2 -> 3: the key of the services of SlicerAstro (set by addServices)
  if (version < 3 && !query.exec("ALTER TABLE services ADD COLUMN key TEXT"))
    {
    this->LastError = query.lastError().text();
    this->Database.rollback();
    return false;
    }
  query.exec(QString("PRAGMA user_version = %1").arg(SchemaVersion));
  return this->Database.commit();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVODatabasePrivate::addServices()
{
  // the services of SlicerAstro with the user's changes (settings), then the
  // services the user added (settings)
  const QMap<QString, QJsonObject> services = builtins();
  const QJsonObject settings = this->readSettings();
  const QJsonObject edited = settings.value("builtin").toObject();
  const QJsonArray removedKeys = settings.value("removed").toArray();
  QStringList removed;
  for (const QJsonValue& value : removedKeys)
    {
    removed << value.toString();
    }
  this->Database.transaction();
  for (QMap<QString, QJsonObject>::const_iterator it = services.constBegin(); it != services.constEnd(); ++it)
    {
    const QString key = it.key();
    QJsonObject service = it.value();
    if (removed.contains(key))
      {
      // removed by the user (Restore brings it back)
      this->run("DELETE FROM services WHERE key = ?", {key});
      continue;
      }
    const QString defaultUrl = service.value("url").toString();
    const QJsonObject changes = edited.value(key).toObject();
    for (QJsonObject::const_iterator change = changes.constBegin(); change != changes.constEnd(); ++change)
      {
      service.insert(change.key(), change.value());
      }
    const QString url = service.value("url").toString();
    if (url.isEmpty())
      {
      continue;
      }
    const QString geometryText = service.value("geometry").toString();
    const QVariant geometry = geometryText.isEmpty() ? QVariant() : QVariant(geometryText);
    const QVariant account = service.contains("account") ?
      QVariant(QString::fromUtf8(QJsonDocument(service.value("account").toObject()).toJson(QJsonDocument::Compact))) :
      QVariant();
    // the row: by its key, or by its address (databases before the keys)
    QVariant existing = this->value("SELECT id FROM services WHERE key = ?", {key});
    if (!existing.isValid())
      {
      existing = this->value("SELECT id FROM services WHERE url = ? OR url = ?", {url, defaultUrl});
      }
    if (existing.isValid())
      {
      // the description follows SlicerAstro and the user's changes; enabled
      // is the user's choice (in the settings), else the default of
      // SlicerAstro (e.g. an archive switched off in a new version)
      this->run("UPDATE services SET name = ?, title = ?, url = ?, builtin = 1, geometry = ?, mode = ?, note = ?, "
                "account = ?, key = ? WHERE id = ?",
                {service.value("name").toString(), service.value("title").toString(), url, geometry,
                 service.value("mode").toString("sync"), service.value("note").toString(), account, key, existing});
      if (changes.contains("enabled"))
        {
        this->run("UPDATE services SET enabled = ? WHERE id = ?", {changes.value("enabled").toBool() ? 1 : 0, existing});
        }
      else if (this->settingsAvailable())
        {
        this->run("UPDATE services SET enabled = ? WHERE id = ?", {service.value("enabled").toBool(true) ? 1 : 0,
                                                                     existing});
        }
      }
    else
      {
      this->run("INSERT INTO services (name, title, url, enabled, builtin, geometry, mode, note, account, key) "
                "VALUES (?, ?, ?, ?, 1, ?, ?, ?, ?, ?)",
                {service.value("name").toString(), service.value("title").toString(), url,
                 service.value("enabled").toBool(true) ? 1 : 0, geometry, service.value("mode").toString("sync"),
                 service.value("note").toString(), account, key});
      }
    }
  // services of an older list of SlicerAstro (e.g. an address that changed):
  // removed without results, otherwise kept as services the user can remove
  const QVariantList orphans = this->rows("SELECT id FROM services WHERE builtin = 1 AND (key IS NULL OR key = '')");
  for (const QVariant& orphan : orphans)
    {
    const QVariant id = orphan.toMap().value("id");
    if (this->value("SELECT COUNT(*) FROM results WHERE service_id = ?", {id}).toInt() == 0)
      {
      this->run("DELETE FROM services WHERE id = ?", {id});
      }
    else
      {
      this->run("UPDATE services SET builtin = 0 WHERE id = ?", {id});
      }
    }
  const QJsonArray added = settings.value("added").toArray();
  for (const QJsonValue& value : added)
    {
    const QJsonObject service = value.toObject();
    const QString url = service.value("url").toString();
    if (url.isEmpty())
      {
      continue;
      }
    const QString geometryText = service.value("geometry").toString();
    const QVariant geometry = geometryText.isEmpty() ? QVariant() : QVariant(geometryText);
    const QVariant existing = this->value("SELECT id FROM services WHERE url = ?", {url});
    if (existing.isValid())
      {
      this->run("UPDATE services SET name = ?, title = ?, geometry = ?, mode = ?, note = ?, enabled = ? "
                "WHERE id = ? AND builtin = 0",
                {service.value("name").toString(), service.value("title").toString(), geometry,
                 service.value("mode").toString("sync"), service.value("note").toString(),
                 service.value("enabled").toBool(true) ? 1 : 0, existing});
      }
    else
      {
      this->run("INSERT INTO services (name, title, url, enabled, builtin, geometry, mode, note) "
                "VALUES (?, ?, ?, ?, 0, ?, ?, ?)",
                {service.value("name").toString(), service.value("title").toString(), url,
                 service.value("enabled").toBool(true) ? 1 : 0, geometry, service.value("mode").toString("sync"),
                 service.value("note").toString()});
      }
    }
  this->Database.commit();
}

//-----------------------------------------------------------------------------
qSlicerAstroVODatabase::qSlicerAstroVODatabase(QObject* parent)
  : Superclass(parent)
  , d_ptr(new qSlicerAstroVODatabasePrivate)
{
  Q_D(qSlicerAstroVODatabase);
  d->ConnectionName = QString("SlicerAstroVO-%1").arg(reinterpret_cast<quintptr>(this));
}

//-----------------------------------------------------------------------------
qSlicerAstroVODatabase::~qSlicerAstroVODatabase()
{
  this->close();
}

//-----------------------------------------------------------------------------
int qSlicerAstroVODatabase::schemaVersion()
{
  return SchemaVersion;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVODatabase::open(const QString& directory)
{
  Q_D(qSlicerAstroVODatabase);
  this->close();
  d->LastError.clear();
  QDir folder(directory);
  if (directory.isEmpty() || !folder.mkpath(".") || !folder.mkpath("data") || !folder.mkpath("thumbnails"))
    {
    d->LastError = tr("The VO folder %1 cannot be created").arg(QDir::toNativeSeparators(directory));
    return false;
    }
  d->Directory = folder.absolutePath();
  d->Database = QSqlDatabase::addDatabase("QSQLITE", d->ConnectionName);
  d->Database.setDatabaseName(folder.absoluteFilePath("VO.sqlite"));
  d->Database.setConnectOptions("QSQLITE_BUSY_TIMEOUT=30000");
  if (!d->Database.open())
    {
    d->LastError = d->Database.lastError().text();
    this->close();
    return false;
    }
  QSqlQuery pragma(d->Database);
  pragma.exec("PRAGMA journal_mode = WAL");
  pragma.exec("PRAGMA foreign_keys = ON");
  d->ReadDatabase = QSqlDatabase::addDatabase("QSQLITE", d->ConnectionName + "-read");
  d->ReadDatabase.setDatabaseName(folder.absoluteFilePath("VO.sqlite"));
  d->ReadDatabase.setConnectOptions("QSQLITE_BUSY_TIMEOUT=30000");
  if (!d->ReadDatabase.open())
    {
    d->LastError = d->ReadDatabase.lastError().text();
    this->close();
    return false;
    }
  QSqlQuery readOnly(d->ReadDatabase);
  readOnly.exec("PRAGMA query_only = 1");
  const int version = d->value("PRAGMA user_version").toInt();
  if (version > SchemaVersion)
    {
    d->LastError = tr("The database of the VO folder is of a newer SlicerAstro (version %1)").arg(version);
    this->close();
    return false;
    }
  if (version < SchemaVersion && !(version == 0 ? d->createSchema() : d->migrate(version)))
    {
    const QString error = d->LastError;
    this->close();
    d->LastError = error;
    return false;
    }
  d->addServices();
  // jobs left running by a previous session
  d->run("UPDATE jobs SET state = 'cancelled', message = ? WHERE state IN ('queued', 'running')",
         {tr("Stopped with the application")});
  d->run("UPDATE search_services SET status = 'cancelled' WHERE status IN ('queued', 'running')");
  d->run("UPDATE searches SET status = 'cancelled' WHERE status = 'running'");
  emit this->opened();
  return true;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVODatabase::close()
{
  Q_D(qSlicerAstroVODatabase);
  const bool wasOpen = d->Database.isOpen();
  if (wasOpen)
    {
    emit this->aboutToClose();
    }
  if (d->Database.isValid())
    {
    d->Database.close();
    }
  d->Database = QSqlDatabase();
  if (d->ReadDatabase.isValid())
    {
    d->ReadDatabase.close();
    }
  d->ReadDatabase = QSqlDatabase();
  if (QSqlDatabase::contains(d->ConnectionName))
    {
    QSqlDatabase::removeDatabase(d->ConnectionName);
    }
  if (QSqlDatabase::contains(d->ConnectionName + "-read"))
    {
    QSqlDatabase::removeDatabase(d->ConnectionName + "-read");
    }
  d->Directory.clear();
  if (wasOpen)
    {
    emit this->closed();
    }
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVODatabase::isOpen() const
{
  Q_D(const qSlicerAstroVODatabase);
  return d->Database.isOpen();
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVODatabase::lastError() const
{
  Q_D(const qSlicerAstroVODatabase);
  return d->LastError;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVODatabase::directory() const
{
  Q_D(const qSlicerAstroVODatabase);
  return d->Directory;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVODatabase::databasePath() const
{
  Q_D(const qSlicerAstroVODatabase);
  return d->Directory.isEmpty() ? QString() : QDir(d->Directory).absoluteFilePath("VO.sqlite");
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVODatabase::dataDirectory() const
{
  Q_D(const qSlicerAstroVODatabase);
  return d->Directory.isEmpty() ? QString() : QDir(d->Directory).absoluteFilePath("data");
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVODatabase::thumbnailsDirectory() const
{
  Q_D(const qSlicerAstroVODatabase);
  return d->Directory.isEmpty() ? QString() : QDir(d->Directory).absoluteFilePath("thumbnails");
}

//-----------------------------------------------------------------------------
QSqlDatabase qSlicerAstroVODatabase::database() const
{
  Q_D(const qSlicerAstroVODatabase);
  return d->ReadDatabase;
}

//-----------------------------------------------------------------------------
QVariantList qSlicerAstroVODatabase::services() const
{
  Q_D(const qSlicerAstroVODatabase);
  return const_cast<qSlicerAstroVODatabasePrivate*>(d)->rows(
    // (searched or not, an archive keeps its place in the lists)
    "SELECT * FROM services ORDER BY builtin DESC, name COLLATE NOCASE");
}

//-----------------------------------------------------------------------------
QVariantMap qSlicerAstroVODatabase::service(int id) const
{
  Q_D(const qSlicerAstroVODatabase);
  return const_cast<qSlicerAstroVODatabasePrivate*>(d)->row("SELECT * FROM services WHERE id = ?", {id});
}

//-----------------------------------------------------------------------------
QList<int> qSlicerAstroVODatabase::enabledServices() const
{
  Q_D(const qSlicerAstroVODatabase);
  QList<int> ids;
  const QVariantList rows = const_cast<qSlicerAstroVODatabasePrivate*>(d)->rows(
    "SELECT id FROM services WHERE enabled = 1 ORDER BY name COLLATE NOCASE");
  for (const QVariant& row : rows)
    {
    ids.append(row.toMap().value("id").toInt());
    }
  return ids;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVODatabase::setServiceEnabled(int id, bool enabled)
{
  Q_D(qSlicerAstroVODatabase);
  if (d->run("UPDATE services SET enabled = ? WHERE id = ?", {enabled ? 1 : 0, id}) >= 0)
    {
    d->persistService(id);
    emit this->servicesChanged();
    }
}

//-----------------------------------------------------------------------------
int qSlicerAstroVODatabase::addService(const QString& name, const QString& url, const QString& title,
                                      const QString& mode)
{
  Q_D(qSlicerAstroVODatabase);
  if (mode != "sync" && mode != "async" && mode != "hips")
    {
    d->LastError = tr("Unknown mode of a service: %1").arg(mode);
    return -1;
    }
  QString address = url.trimmed();
  while (address.endsWith('/'))
    {
    address.chop(1);
    }
  if (address.isEmpty() || !(address.startsWith("http://") || address.startsWith("https://")))
    {
    d->LastError = tr("The address of a TAP service starts with http:// or https://");
    return -1;
    }
  const QVariant existing = d->value("SELECT id FROM services WHERE url = ?", {address});
  if (existing.isValid())
    {
    d->run("UPDATE services SET enabled = 1 WHERE id = ?", {existing});
    emit this->servicesChanged();
    return existing.toInt();
    }
  const QString shortName = name.trimmed().isEmpty() ? QUrl(address).host() : name.trimmed();
  const qint64 id = d->run("INSERT INTO services (name, title, url, enabled, builtin, mode) VALUES (?, ?, ?, 1, 0, ?)",
                           {shortName, title.isEmpty() ? QVariant(shortName) : QVariant(title), address, mode});
  if (id > 0)
    {
    d->persistService(static_cast<int>(id));
    emit this->servicesChanged();
    }
  return static_cast<int>(id > 0 ? id : -1);
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVODatabase::updateService(int id, const QVariantMap& fields)
{
  Q_D(qSlicerAstroVODatabase);
  const QVariantMap service = this->service(id);
  if (service.isEmpty())
    {
    d->LastError = tr("The service is not in the database");
    return false;
    }
  QVariantMap values = service;
  for (const QString& field : d->editableFields())
    {
    if (fields.contains(field))
      {
      values.insert(field, fields.value(field));
      }
    }
  QString url = values.value("url").toString().trimmed();
  while (url.endsWith('/'))
    {
    url.chop(1);
    }
  const QString name = values.value("name").toString().trimmed();
  const QString mode = values.value("mode").toString();
  const QString geometry = values.value("geometry").toString();
  if (name.isEmpty())
    {
    d->LastError = tr("A service needs a name");
    return false;
    }
  if (!(url.startsWith("http://") || url.startsWith("https://")) || QUrl(url).host().isEmpty())
    {
    d->LastError = tr("The address of a service starts with http:// or https://");
    return false;
    }
  if (mode != "sync" && mode != "async" && mode != "hips")
    {
    d->LastError = tr("Unknown kind of service: %1").arg(mode);
    return false;
    }
  if (!geometry.isEmpty() && geometry != "intersects" && geometry != "contains")
    {
    d->LastError = tr("Unknown query on the sky: %1").arg(geometry);
    return false;
    }
  const QVariant other = d->value("SELECT id FROM services WHERE url = ? AND id != ?", {url, id});
  if (other.isValid())
    {
    d->LastError = tr("Another service has this address");
    return false;
    }
  const QVariant enabled = values.value("enabled").toBool() || values.value("enabled").toInt() != 0 ? 1 : 0;
  if (d->run("UPDATE services SET name = ?, title = ?, url = ?, mode = ?, geometry = ?, note = ?, enabled = ? "
             "WHERE id = ?",
             {name, values.value("title").toString().trimmed(), url, mode,
              geometry.isEmpty() ? QVariant() : QVariant(geometry), values.value("note").toString().trimmed(),
              enabled, id}) < 0)
    {
    return false;
    }
  d->persistService(id, service.value("url").toString());
  emit this->servicesChanged();
  return true;
}

//-----------------------------------------------------------------------------
QVariantMap qSlicerAstroVODatabase::serviceDefaults(int id) const
{
  Q_D(const qSlicerAstroVODatabase);
  const QString key = this->service(id).value("key").toString();
  if (key.isEmpty())
    {
    return QVariantMap();
    }
  QVariantMap defaults = d->builtins().value(key).toVariantMap();
  if (!defaults.contains("mode"))
    {
    defaults.insert("mode", "sync");
    }
  if (!defaults.contains("enabled"))
    {
    defaults.insert("enabled", true);
    }
  return defaults;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVODatabase::isServiceChanged(int id) const
{
  const QVariantMap service = this->service(id);
  const QVariantMap defaults = this->serviceDefaults(id);
  if (defaults.isEmpty())
    {
    return false;
    }
  for (const QString& field : qSlicerAstroVODatabasePrivate::editableFields())
    {
    if (field == "enabled")
      {
      if ((service.value("enabled").toInt() != 0) != defaults.value("enabled").toBool())
        {
        return true;
        }
      }
    else if (service.value(field).toString() != defaults.value(field).toString())
      {
      return true;
      }
    }
  return false;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVODatabase::resetService(int id)
{
  Q_D(qSlicerAstroVODatabase);
  const QVariantMap service = this->service(id);
  const QVariantMap defaults = this->serviceDefaults(id);
  if (defaults.isEmpty())
    {
    d->LastError = tr("Only the services of SlicerAstro have defaults");
    return false;
    }
  // another row with the address of the defaults (e.g. added by the user)
  const QVariant other = d->value("SELECT id FROM services WHERE url = ? AND id != ?",
                                  {defaults.value("url").toString(), id});
  if (other.isValid())
    {
    d->LastError = tr("Another service has the address of %1: remove it first").arg(defaults.value("name").toString());
    return false;
    }
  const QString geometry = defaults.value("geometry").toString();
  if (d->run("UPDATE services SET name = ?, title = ?, url = ?, mode = ?, geometry = ?, note = ?, enabled = ?, "
             "status = NULL, status_message = NULL, checked = NULL WHERE id = ?",
             {defaults.value("name").toString(), defaults.value("title").toString(), defaults.value("url").toString(),
              defaults.value("mode").toString(), geometry.isEmpty() ? QVariant() : QVariant(geometry),
              defaults.value("note").toString(), defaults.value("enabled").toBool() ? 1 : 0, id}) < 0)
    {
    return false;
    }
  d->forgetService(service);
  emit this->servicesChanged();
  return true;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVODatabase::restoreServices()
{
  Q_D(qSlicerAstroVODatabase);
  if (!this->isOpen())
    {
    d->LastError = tr("The database is not open");
    return false;
    }
  // the changes and the removals of the services of SlicerAstro forgotten
  QJsonObject settings = d->readSettings();
  settings.remove("builtin");
  settings.remove("removed");
  d->writeSettings(settings);
  d->addServices();
  bool ok = true;
  const QVariantList rows = d->rows("SELECT id FROM services WHERE key IS NOT NULL AND key != ''");
  for (const QVariant& row : rows)
    {
    const int id = row.toMap().value("id").toInt();
    if (this->isServiceChanged(id) && !this->resetService(id))
      {
      ok = false;
      }
    }
  emit this->servicesChanged();
  return ok;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVODatabase::setSettingsFile(const QString& path)
{
  Q_D(qSlicerAstroVODatabase);
  d->SettingsFile = path;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVODatabase::settingsFile() const
{
  Q_D(const qSlicerAstroVODatabase);
  return d->SettingsFile;
}

//-----------------------------------------------------------------------------
QVariantMap qSlicerAstroVODatabase::serviceAccount(int id) const
{
  Q_D(const qSlicerAstroVODatabase);
  const QString account = const_cast<qSlicerAstroVODatabasePrivate*>(d)->value(
    "SELECT account FROM services WHERE id = ?", {id}).toString();
  return account.isEmpty() ? QVariantMap() : QJsonDocument::fromJson(account.toUtf8()).object().toVariantMap();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVODatabase::setServiceAccount(int id, const QVariantMap& account)
{
  Q_D(qSlicerAstroVODatabase);
  d->run("UPDATE services SET account = ? WHERE id = ?",
         {account.isEmpty() ? QVariant() :
                              QVariant(QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(account))
                                                           .toJson(QJsonDocument::Compact))), id});
  emit this->servicesChanged();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVODatabase::resetProducts(int result)
{
  Q_D(qSlicerAstroVODatabase);
  d->run("UPDATE results SET products_status = NULL, products_message = NULL WHERE id = ?", {result});
  emit this->productsChanged(result);
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVODatabase::removeService(int id)
{
  Q_D(qSlicerAstroVODatabase);
  const QVariantMap service = this->service(id);
  if (service.isEmpty())
    {
    d->LastError = tr("The service is not in the database");
    return false;
    }
  const bool removed = d->run("DELETE FROM services WHERE id = ?", {id}) >= 0;
  if (removed)
    {
    d->forgetService(service);
    const QString key = service.value("key").toString();
    if (!key.isEmpty())
      {
      // a service of SlicerAstro: not added again (Restore brings it back)
      QJsonObject settings = d->readSettings();
      QJsonArray keys = settings.value("removed").toArray();
      if (!keys.contains(key))
        {
        keys.append(key);
        }
      settings.insert("removed", keys);
      d->writeSettings(settings);
      }
    emit this->servicesChanged();
    emit this->searchesChanged();
    }
  return removed;
}

//-----------------------------------------------------------------------------
int qSlicerAstroVODatabase::createSearch(const QVariantMap& search)
{
  Q_D(qSlicerAstroVODatabase);
  const qint64 id = d->run(
    "INSERT INTO searches (created, target, ra, dec, radius, product_type, em_min, em_max, spectral, status) "
    "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, 'running')",
    {Now(), search.value("target").toString(), Nullable(search.value("ra")), Nullable(search.value("dec")),
     search.value("radius", 0.1).toDouble(), search.value("product_type").toString(),
     Nullable(search.value("em_min")), Nullable(search.value("em_max")), search.value("spectral").toString()});
  if (id > 0)
    {
    emit this->searchesChanged();
    }
  return static_cast<int>(id > 0 ? id : -1);
}

//-----------------------------------------------------------------------------
QVariantMap qSlicerAstroVODatabase::search(int id) const
{
  Q_D(const qSlicerAstroVODatabase);
  return const_cast<qSlicerAstroVODatabasePrivate*>(d)->row("SELECT * FROM searches WHERE id = ?", {id});
}

//-----------------------------------------------------------------------------
void qSlicerAstroVODatabase::setSearchPosition(int id, double ra, double dec)
{
  Q_D(qSlicerAstroVODatabase);
  d->run("UPDATE searches SET ra = ?, dec = ? WHERE id = ?", {ra, dec, id});
  emit this->searchesChanged();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVODatabase::setSearchStatus(int id, const QString& status)
{
  Q_D(qSlicerAstroVODatabase);
  d->run("UPDATE searches SET status = ? WHERE id = ?", {status, id});
  emit this->searchesChanged();
}

//-----------------------------------------------------------------------------
QVariantList qSlicerAstroVODatabase::searchServices(int id) const
{
  Q_D(const qSlicerAstroVODatabase);
  return const_cast<qSlicerAstroVODatabasePrivate*>(d)->rows(
    "SELECT search_services.*, services.name AS name, services.title AS title FROM search_services "
    "JOIN services ON services.id = search_services.service_id WHERE search_id = ? ORDER BY services.name COLLATE NOCASE",
    {id});
}

//-----------------------------------------------------------------------------
void qSlicerAstroVODatabase::setSearchServiceStatus(int search, int service, const QString& status,
                                                    const QString& message)
{
  Q_D(qSlicerAstroVODatabase);
  if (!d->value("SELECT 1 FROM search_services WHERE search_id = ? AND service_id = ?", {search, service}).isValid())
    {
    d->run("INSERT INTO search_services (search_id, service_id, status, message) VALUES (?, ?, ?, ?)",
           {search, service, status, message.isEmpty() ? QVariant() : QVariant(message)});
    }
  else
    {
    d->run("UPDATE search_services SET status = ?, message = ? WHERE search_id = ? AND service_id = ?",
           {status, message.isEmpty() ? QVariant() : QVariant(message), search, service});
    }
  emit this->searchesChanged();
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVODatabase::removeSearch(int id)
{
  Q_D(qSlicerAstroVODatabase);
  const QVariantList thumbnails = d->rows(
    "SELECT thumbnail FROM results WHERE search_id = ? AND thumbnail IS NOT NULL AND thumbnail != ''", {id});
  const bool removed = d->run("DELETE FROM searches WHERE id = ?", {id}) >= 0;
  if (removed)
    {
    QDir folder(this->thumbnailsDirectory());
    for (const QVariant& thumbnail : thumbnails)
      {
      QFile::remove(folder.absoluteFilePath(thumbnail.toMap().value("thumbnail").toString()));
      }
    emit this->searchesChanged();
    emit this->resultsChanged(id);
    emit this->filesChanged();
    }
  return removed;
}

//-----------------------------------------------------------------------------
QVariantList qSlicerAstroVODatabase::searches() const
{
  Q_D(const qSlicerAstroVODatabase);
  return const_cast<qSlicerAstroVODatabasePrivate*>(d)->rows(
    "SELECT s.*, (SELECT COUNT(*) FROM results r WHERE r.search_id = s.id) AS results "
    "FROM searches s ORDER BY s.id DESC");
}

//-----------------------------------------------------------------------------
int qSlicerAstroVODatabase::searchCount() const
{
  Q_D(const qSlicerAstroVODatabase);
  return const_cast<qSlicerAstroVODatabasePrivate*>(d)->value("SELECT COUNT(*) FROM searches").toInt();
}

//-----------------------------------------------------------------------------
int qSlicerAstroVODatabase::resultCount(int search) const
{
  Q_D(const qSlicerAstroVODatabase);
  return const_cast<qSlicerAstroVODatabasePrivate*>(d)->value(
    "SELECT COUNT(*) FROM results WHERE search_id = ?", {search}).toInt();
}

//-----------------------------------------------------------------------------
QVariantMap qSlicerAstroVODatabase::result(int id) const
{
  Q_D(const qSlicerAstroVODatabase);
  return const_cast<qSlicerAstroVODatabasePrivate*>(d)->row(
    "SELECT results.*, services.name AS service, services.url AS service_url FROM results "
    "JOIN services ON services.id = results.service_id WHERE results.id = ?", {id});
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVODatabase::thumbnailPath(int result) const
{
  Q_D(const qSlicerAstroVODatabase);
  const QString name = const_cast<qSlicerAstroVODatabasePrivate*>(d)->value(
    "SELECT thumbnail FROM results WHERE id = ?", {result}).toString();
  return name.isEmpty() ? QString() : QDir(this->thumbnailsDirectory()).absoluteFilePath(name);
}

//-----------------------------------------------------------------------------
QVariantList qSlicerAstroVODatabase::products(int result) const
{
  Q_D(const qSlicerAstroVODatabase);
  return const_cast<qSlicerAstroVODatabasePrivate*>(d)->rows(
    "SELECT * FROM products WHERE result_id = ? ORDER BY id", {result});
}

//-----------------------------------------------------------------------------
QVariantMap qSlicerAstroVODatabase::product(int id) const
{
  Q_D(const qSlicerAstroVODatabase);
  return const_cast<qSlicerAstroVODatabasePrivate*>(d)->row("SELECT * FROM products WHERE id = ?", {id});
}

//-----------------------------------------------------------------------------
int qSlicerAstroVODatabase::addFile(const QVariantMap& file)
{
  Q_D(qSlicerAstroVODatabase);
  const QString path = this->relativePath(file.value("path").toString());
  if (path.isEmpty())
    {
    d->LastError = tr("No file");
    return -1;
    }
  d->run("DELETE FROM files WHERE path = ?", {path});
  const qint64 size = file.contains("size") ? file.value("size").toLongLong() :
                                              QFileInfo(this->absolutePath(path)).size();
  const qint64 id = d->run(
    "INSERT INTO files (result_id, product_id, path, url, size, cutout, did, service, collection, created, used) "
    "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
    {Nullable(file.value("result_id")), Nullable(file.value("product_id")), path, file.value("url").toString(), size,
     Nullable(file.value("cutout")), file.value("did").toString(), file.value("service").toString(),
     file.value("collection").toString(), Now(), Now()});
  if (id > 0)
    {
    emit this->filesChanged();
    }
  return static_cast<int>(id > 0 ? id : -1);
}

//-----------------------------------------------------------------------------
QVariantMap qSlicerAstroVODatabase::file(int id) const
{
  Q_D(const qSlicerAstroVODatabase);
  QVariantMap row = const_cast<qSlicerAstroVODatabasePrivate*>(d)->row("SELECT * FROM files WHERE id = ?", {id});
  if (!row.isEmpty())
    {
    row.insert("absolute_path", this->absolutePath(row.value("path").toString()));
    }
  return row;
}

//-----------------------------------------------------------------------------
QVariantList qSlicerAstroVODatabase::files(int result) const
{
  Q_D(const qSlicerAstroVODatabase);
  QVariantList rows = const_cast<qSlicerAstroVODatabasePrivate*>(d)->rows(
    "SELECT * FROM files WHERE result_id = ? ORDER BY created DESC, id DESC", {result});
  for (QVariant& row : rows)
    {
    QVariantMap map = row.toMap();
    map.insert("absolute_path", this->absolutePath(map.value("path").toString()));
    row = map;
    }
  return rows;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVODatabase::absolutePath(const QString& path) const
{
  Q_D(const qSlicerAstroVODatabase);
  if (path.isEmpty() || QFileInfo(path).isAbsolute() || d->Directory.isEmpty())
    {
    return path;
    }
  return QDir(d->Directory).absoluteFilePath(path);
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVODatabase::relativePath(const QString& path) const
{
  Q_D(const qSlicerAstroVODatabase);
  if (path.isEmpty() || d->Directory.isEmpty() || !QFileInfo(path).isAbsolute())
    {
    return QDir::fromNativeSeparators(path);
    }
  const QString relative = QDir(d->Directory).relativeFilePath(path);
  return relative.startsWith("..") ? QDir::fromNativeSeparators(path) : relative;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVODatabase::setFileUsed(int id)
{
  Q_D(qSlicerAstroVODatabase);
  d->run("UPDATE files SET used = ? WHERE id = ?", {Now(), id});
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVODatabase::removeFile(int id)
{
  Q_D(qSlicerAstroVODatabase);
  const QString path = this->absolutePath(d->value("SELECT path FROM files WHERE id = ?", {id}).toString());
  if (d->run("DELETE FROM files WHERE id = ?", {id}) < 0)
    {
    return false;
    }
  if (!path.isEmpty() && path.startsWith(this->dataDirectory()))
    {
    QFile::remove(path);
    }
  emit this->filesChanged();
  return true;
}

//-----------------------------------------------------------------------------
qint64 qSlicerAstroVODatabase::filesSize() const
{
  Q_D(const qSlicerAstroVODatabase);
  return const_cast<qSlicerAstroVODatabasePrivate*>(d)->value("SELECT COALESCE(SUM(size), 0) FROM files").toLongLong();
}

//-----------------------------------------------------------------------------
int qSlicerAstroVODatabase::trimFiles(qint64 maximumBytes, const QStringList& kept)
{
  Q_D(qSlicerAstroVODatabase);
  qint64 total = this->filesSize();
  if (total <= maximumBytes)
    {
    return 0;
    }
  QStringList keptPaths;
  for (const QString& path : kept)
    {
    keptPaths.append(QFileInfo(path).absoluteFilePath());
    }
  int removed = 0;
  const QVariantList rows = d->rows("SELECT id, path, size FROM files ORDER BY COALESCE(used, created), id");
  for (const QVariant& value : rows)
    {
    if (total <= maximumBytes)
      {
      break;
      }
    const QVariantMap row = value.toMap();
    const QString path = QFileInfo(this->absolutePath(row.value("path").toString())).absoluteFilePath();
    if (keptPaths.contains(path))
      {
      continue;
      }
    if (this->removeFile(row.value("id").toInt()))
      {
      total -= row.value("size").toLongLong();
      removed++;
      }
    }
  return removed;
}

//-----------------------------------------------------------------------------
int qSlicerAstroVODatabase::addJob(const QString& kind, const QString& title, const QVariantMap& parameters)
{
  Q_D(qSlicerAstroVODatabase);
  const qint64 id = d->run(
    "INSERT INTO jobs (kind, title, parameters, state, progress, created) VALUES (?, ?, ?, 'queued', 0, ?)",
    {kind, title, QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(parameters)).toJson(QJsonDocument::Compact)),
     Now()});
  return static_cast<int>(id > 0 ? id : -1);
}

//-----------------------------------------------------------------------------
void qSlicerAstroVODatabase::updateJob(int id, const QString& state, const QString& message, int progress)
{
  Q_D(qSlicerAstroVODatabase);
  if (id <= 0)
    {
    return;
    }
  const bool finished = state == "done" || state == "failed" || state == "cancelled";
  d->run("UPDATE jobs SET state = ?, message = ?, progress = ?, finished = ? WHERE id = ?",
         {state, message, progress, finished ? QVariant(Now()) : QVariant(), id});
}

//-----------------------------------------------------------------------------
void qSlicerAstroVODatabase::notifyResultsChanged(int search)
{
  emit this->resultsChanged(search);
  emit this->searchesChanged();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVODatabase::notifyProductsChanged(int result)
{
  emit this->productsChanged(result);
}

//-----------------------------------------------------------------------------
void qSlicerAstroVODatabase::notifyThumbnailChanged(int result)
{
  emit this->thumbnailChanged(result);
}
