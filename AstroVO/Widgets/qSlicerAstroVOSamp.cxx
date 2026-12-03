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
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPixmap>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QTimer>
#include <QUrl>

// Slicer includes
#include <qSlicerApplication.h>
#include <qSlicerCoreApplication.h>
#include <qSlicerCoreIOManager.h>
#include <vtkSlicerApplicationLogic.h>

// MRML includes
#include <vtkMRMLCrosshairNode.h>
#include <vtkMRMLMarkupsDisplayNode.h>
#include <vtkMRMLMarkupsFiducialNode.h>
#include <vtkMRMLMarkupsNode.h>
#include <vtkMRMLMessageCollection.h>
#include <vtkMRMLScene.h>
#include <vtkMRMLSelectionNode.h>
#include <vtkMRMLSliceNode.h>
#include <vtkMRMLStorageNode.h>
#include <vtkMRMLTableNode.h>

// VTK includes
#include <vtkAbstractArray.h>
#include <vtkCollection.h>
#include <vtkDataArray.h>
#include <vtkImageData.h>
#include <vtkIntArray.h>
#include <vtkMatrix4x4.h>
#include <vtkNew.h>
#include <vtkTable.h>
#include <vtkWeakPointer.h>

// STD includes
#include <algorithm>
#include <cmath>
#include <limits>

// AstroVolume includes
#include <qSlicerAstroSettingsPage.h>
#include <vtkMRMLAstroVolumeDisplayNode.h>
#include <vtkMRMLAstroVolumeNode.h>
#include <vtkMRMLAstroVolumeStorageNode.h>
#include <vtkSlicerAstroVolumeLogic.h>

// vtkAstroCoordinates includes
#include <vtkAstroFrames.h>

#include "qSlicerAstroVOBrowser.h"
#include "qSlicerAstroVOJobManager.h"
#include "qSlicerAstroVOSamp.h"

namespace
{
const char* AutoConnectKey = "SlicerAstro/SAMPAutoConnect";
const char* ShareCrosshairKey = "SlicerAstro/SAMPShareCrosshair";
// attributes of the tables and point lists exchanged by SAMP
const char* TableIdAttribute = "SlicerAstro.SAMP.TableId";
const char* UrlAttribute = "SlicerAstro.SAMP.URL";
const char* SenderAttribute = "SlicerAstro.SAMP.Sender";
const char* SenderNameAttribute = "SlicerAstro.SAMP.SenderName";
// rows of the table sent that have a source (only if some have none)
const char* RowsAttribute = "SlicerAstro.SAMP.Rows";
const int PollInterval = 3000;
const int MaximumActivity = 100;
const int MaximumLogLines = 200;

QPointer<qSlicerAstroVOSamp> Instance;

QString Tr(const char* text)
{
  return QCoreApplication::translate("qSlicerAstroVOSamp", text);
}

bool IsFITSName(const QString& name)
{
  const QString lower = name.toLower();
  for (const char* extension : {".fits", ".fit", ".fts", ".fits.gz", ".fit.gz", ".fts.gz", ".fits.fz", ".fz"})
    {
    if (lower.endsWith(QLatin1String(extension)))
      {
      return true;
      }
    }
  return false;
}

QString SafeName(const QString& name)
{
  QString safe = name;
  safe.replace(QRegularExpression("[^A-Za-z0-9._+-]+"), "_");
  while (safe.startsWith('.') || safe.startsWith('_'))
    {
    safe.remove(0, 1);
    }
  return safe.left(100).isEmpty() ? QString("data") : safe.left(100);
}

/// The name of a node from a file or a name: without its FITS extension
QString NodeName(QString name)
{
  const QStringList extensions = {".fits.gz", ".fit.gz", ".fts.gz", ".fits.fz", ".fits", ".fit", ".fts", ".fz",
                                   ".vot", ".votable", ".xml"};
  for (const QString& extension : extensions)
    {
    if (name.toLower().endsWith(extension))
      {
      name.chop(extension.size());
      break;
      }
    }
  return name.trimmed().isEmpty() ? QString("SAMP") : name.trimmed();
}

QString Attribute(vtkMRMLNode* node, const char* name)
{
  const char* value = node ? node->GetAttribute(name) : nullptr;
  return value ? QString::fromUtf8(value) : QString();
}

QVariant JsonNumber(double value)
{
  return std::isfinite(value) ? QVariant(value) : QVariant();
}

/// Column name, unit (in km/s or Hz), UCD and scale of the spectral axis of a WCS
bool SpectralColumn(const wcsprm* wcs, QString& name, QString& unit, QString& ucd, double& scale)
{
  if (!wcs || wcs->spec < 0)
    {
    return false;
    }
  const QString type = QString::fromLatin1(wcs->ctype[wcs->spec]).left(4).toUpper();
  const QString cunit = QString::fromLatin1(wcs->cunit[wcs->spec]).trimmed().toLower();
  scale = 1.;
  if (type == "VOPT" || type == "FELO" || type == "VRAD" || type == "VELO" || type == "ZOPT")
    {
    name = type == "VRAD" ? "v_rad" : type == "VELO" ? "v_app" : "v_opt";
    ucd = type == "VRAD" ? "spect.dopplerVeloc.radio" : type == "VELO" ? "spect.dopplerVeloc" :
                                                                         "spect.dopplerVeloc.opt";
    unit = "km/s";
    scale = cunit == "km/s" ? 1. : 1.e-3;
    if (type == "ZOPT")
      {
      // redshift: c z
      scale = 299792.458;
      }
    return true;
    }
  if (type == "FREQ")
    {
    name = "freq";
    ucd = "em.freq";
    unit = "Hz";
    scale = cunit == "ghz" ? 1.e9 : cunit == "mhz" ? 1.e6 : cunit == "khz" ? 1.e3 : 1.;
    return true;
    }
  if (type == "WAVE" || type == "AWAV")
    {
    name = "wavelength";
    ucd = "em.wl";
    unit = "m";
    scale = cunit == "um" ? 1.e-6 : cunit == "nm" ? 1.e-9 : cunit == "angstrom" ? 1.e-10 : 1.;
    return true;
    }
  return false;
}

/// Celestial frame of a WCS (vtkAstroFrames) and its equinox
int CelestialFrame(const wcsprm* wcs, double& equinox)
{
  equinox = 0.;
  if (!wcs || wcs->lng < 0)
    {
    return vtkAstroFrames::CelestialUnknown;
    }
  const double given = undefined(wcs->equinox) ? 0. : wcs->equinox;
  return vtkAstroFrames::GetCelestialFrame(wcs->ctype[wcs->lng], wcs->radesys, given, equinox);
}

double ObservationMJD(const wcsprm* wcs)
{
  return (wcs && !undefined(wcs->mjdobs)) ? wcs->mjdobs : 0.;
}
} // namespace

//-----------------------------------------------------------------------------
class qSlicerAstroVOSampPrivate
{
  Q_DECLARE_PUBLIC(qSlicerAstroVOSamp);

protected:
  qSlicerAstroVOSamp* const q_ptr;

public:
  qSlicerAstroVOSampPrivate(qSlicerAstroVOSamp& object);

  void startProcess(bool startHub);
  void stopProcess();
  void readOutput();
  void handleEvent(const QJsonObject& event);
  void processFinished();
  void setState(const QString& state);
  void addActivity(const QString& text, const QString& kind);
  void appendLog(const QString& text);
  int submit(const QString& action, const QVariantMap& parameters, const QString& title);
  void write(const QVariantMap& request);
  void reply(const QVariant& msgId, bool ok, const QString& error = QString());
  void poll();
  QString iconPath();
  QString clientName(const QString& id) const;

  vtkMRMLScene* scene() const;
  vtkMRMLAstroVolumeNode* activeVolume() const;

  // messages of the other applications
  void receiveImage(const QJsonObject& event);
  void receiveTable(const QJsonObject& event);
  void receivePointAt(const QJsonObject& event);
  void receiveSelection(const QJsonObject& event);

  // tables and point lists exchanged: selections both ways
  vtkMRMLNode* findTable(const QString& tableId, const QString& url) const;
  vtkMRMLMarkupsNode* pointsOf(vtkMRMLNode* owner) const;
  QList<int> rowsOf(vtkMRMLNode* owner) const;
  void observePoints(vtkMRMLNode* owner);
  void sendSelections();

  void observeCrosshair();
  void sendCrosshair();

  /// IJK position of a sky position (ICRS, degrees) on an AstroVolume, in a
  /// channel (-1: the central one); false where its projection has no pixel
  static bool ijkPosition(vtkMRMLAstroVolumeNode* volume, double ra, double dec, double ijk[3], double channel = -1.);

  QProcess* Process{nullptr};
  QByteArray Buffer;
  QString State{"disconnected"};
  bool OwnsHub{false};
  QString HubLabel;
  QString LastError;
  bool StartHub{false};
  bool AutoConnect{true};
  bool ExplicitDisconnect{false};
  QDateTime FailedLockTime;
  QString LockFile;
  QString Directory;
  QString PythonExecutable;
  QStringList Log;
  QVariantList Clients;
  QList<QVariantMap> Activity;
  QHash<int, QVariantMap> Requests;
  int NextRequest{1};
  QTimer* PollTimer{nullptr};

  // echo guard: the changes of the scene made for a message are not sent
  bool Applying{false};
  // point lists observed (their selection is sent) -> the node with the SAMP
  // table id (the table of a catalogue, or the point list itself)
  QHash<QString, QString> ObservedPoints;
  QSet<QString> PendingSelections;
  QHash<QString, QList<int>> LastSelections;
  QTimer* SelectionTimer{nullptr};

  bool ShareCrosshair{false};
  // (the observers of nodes go with the nodes: no observer of the scene)
  vtkWeakPointer<vtkMRMLCrosshairNode> Crosshair;
  double LastCrosshair[3]{0., 0., 0.};
  QTimer* CrosshairTimer{nullptr};
};

//-----------------------------------------------------------------------------
qSlicerAstroVOSampPrivate::qSlicerAstroVOSampPrivate(qSlicerAstroVOSamp& object)
  : q_ptr(&object)
{
}

//-----------------------------------------------------------------------------
vtkMRMLScene* qSlicerAstroVOSampPrivate::scene() const
{
  qSlicerCoreApplication* app = qSlicerCoreApplication::application();
  return app ? app->mrmlScene() : nullptr;
}

//-----------------------------------------------------------------------------
vtkMRMLAstroVolumeNode* qSlicerAstroVOSampPrivate::activeVolume() const
{
  vtkMRMLScene* scene = this->scene();
  qSlicerCoreApplication* app = qSlicerCoreApplication::application();
  if (!scene)
    {
    return nullptr;
    }
  vtkMRMLSelectionNode* selection = (app && app->applicationLogic()) ? app->applicationLogic()->GetSelectionNode()
                                                                     : nullptr;
  if (selection && selection->GetActiveVolumeID())
    {
    vtkMRMLAstroVolumeNode* active =
      vtkMRMLAstroVolumeNode::SafeDownCast(scene->GetNodeByID(selection->GetActiveVolumeID()));
    if (active)
      {
      return active;
      }
    }
  std::vector<vtkMRMLNode*> volumes;
  scene->GetNodesByClass("vtkMRMLAstroVolumeNode", volumes);
  return volumes.empty() ? nullptr : vtkMRMLAstroVolumeNode::SafeDownCast(volumes.back());
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPrivate::setState(const QString& state)
{
  Q_Q(qSlicerAstroVOSamp);
  if (this->State == state)
    {
    return;
    }
  this->State = state;
  emit q->stateChanged(state);
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPrivate::addActivity(const QString& text, const QString& kind)
{
  Q_Q(qSlicerAstroVOSamp);
  QVariantMap entry;
  entry["time"] = QDateTime::currentDateTime();
  entry["text"] = text;
  entry["kind"] = kind;
  this->Activity.append(entry);
  while (this->Activity.size() > MaximumActivity)
    {
    this->Activity.removeFirst();
    }
  emit q->activityAdded(text, kind);
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPrivate::appendLog(const QString& text)
{
  const QStringList lines = text.split('\n', Qt::SkipEmptyParts);
  this->Log.append(lines);
  while (this->Log.size() > MaximumLogLines)
    {
    this->Log.removeFirst();
    }
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVOSampPrivate::iconPath()
{
  // the icon of SlicerAstro for the other applications (TOPCAT shows it)
  const QString path = QDir(this->Directory).absoluteFilePath("SlicerAstro.png");
  if (!QFileInfo::exists(path))
    {
    const QIcon icon = QFile::exists(":/Icons/AstroVO.png") ? QIcon(":/Icons/AstroVO.png")
                                                            : QGuiApplication::windowIcon();
    if (!icon.isNull())
      {
      icon.pixmap(64, 64).save(path, "PNG");
      }
    }
  return QFileInfo::exists(path) ? path : QString();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPrivate::startProcess(bool startHub)
{
  Q_Q(qSlicerAstroVOSamp);
  if (this->Process)
    {
    return;
    }
  QDir().mkpath(this->Directory);
  this->StartHub = startHub;
  this->LastError.clear();
  this->setState("connecting");
  this->Process = new QProcess(q);
  QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
  const QString pythonPath = qSlicerAstroVOBrowser::pythonPath();
  if (!pythonPath.isEmpty())
    {
    const QString existing = environment.value("PYTHONPATH");
    environment.insert("PYTHONPATH", QDir::toNativeSeparators(pythonPath) +
                                       (existing.isEmpty() ? QString() : QString(QDir::listSeparator()) + existing));
    }
  environment.insert("PYTHONIOENCODING", "utf-8");
  environment.insert("PYTHONUNBUFFERED", "1");
  if (!this->LockFile.isEmpty())
    {
    environment.insert("SAMP_HUB", "std-lockurl:" + QUrl::fromLocalFile(this->LockFile).toString());
    }
  this->Process->setProcessEnvironment(environment);
  QProcess* process = this->Process;
  QObject::connect(process, &QProcess::readyReadStandardOutput, q, [this]() { this->readOutput(); });
  QObject::connect(process, &QProcess::readyReadStandardError, q, [this, process]()
    {
    this->appendLog(QString::fromUtf8(process->readAllStandardError()));
    });
  QObject::connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), q,
                   [this, process](int, QProcess::ExitStatus)
    {
    if (this->Process == process)
      {
      this->processFinished();
      }
    });
  QObject::connect(process, &QProcess::errorOccurred, q, [this, process](QProcess::ProcessError error)
    {
    if (error == QProcess::FailedToStart && this->Process == process)
      {
      this->LastError = Tr("The SAMP client did not start (%1).").arg(process->errorString());
      this->processFinished();
      }
    });
  QStringList arguments;
  arguments << "-m" << "AstroVOLib.samp" << "--directory" << this->Directory;
  if (startHub)
    {
    arguments << "--start-hub";
    }
  const QString icon = this->iconPath();
  if (!icon.isEmpty())
    {
    arguments << "--icon" << icon;
    }
  const QString python = this->PythonExecutable.isEmpty() ? qSlicerAstroVOJobManager::defaultPythonExecutable()
                                                          : this->PythonExecutable;
  this->Process->start(python, arguments);
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPrivate::stopProcess()
{
  if (!this->Process)
    {
    return;
    }
  QProcess* process = this->Process;
  if (process->state() == QProcess::Running)
    {
    // the client unregisters and the hub of SlicerAstro stops (it tells the
    // other applications and removes its lock file)
    this->write(QVariantMap{{"action", "quit"}});
    if (!process->waitForFinished(4000))
      {
      process->kill();
      process->waitForFinished(1000);
      }
    }
  if (this->Process == process)
    {
    this->processFinished();
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPrivate::processFinished()
{
  Q_Q(qSlicerAstroVOSamp);
  if (!this->Process)
    {
    return;
    }
  QProcess* process = this->Process;
  this->Process = nullptr;
  process->disconnect(q);
  process->deleteLater();
  this->Buffer.clear();
  const bool wasConnected = this->State == "connected";
  for (auto it = this->Requests.begin(); it != this->Requests.end(); ++it)
    {
    if (it.value().value("state").toString() == "running")
      {
      it.value()["state"] = "failed";
      it.value()["message"] = Tr("Disconnected from the SAMP hub.");
      emit q->requestFinished(it.key(), false, QVariantMap(), it.value()["message"].toString());
      }
    }
  if (!this->Clients.isEmpty())
    {
    this->Clients.clear();
    emit q->clientsChanged();
    }
  this->OwnsHub = false;
  if (!wasConnected && !this->StartHub)
    {
    // an automatic connection that failed (a lock file left by a hub that is
    // gone, packages missing): not again until the lock file changes
    this->FailedLockTime = QFileInfo(q->hubLockFile()).lastModified();
    }
  if (wasConnected && this->LastError.isEmpty() && !this->ExplicitDisconnect)
    {
    this->LastError = Tr("The SAMP client stopped.");
    }
  this->setState("disconnected");
  if (wasConnected)
    {
    this->addActivity(this->ExplicitDisconnect ? Tr("Disconnected") :
                                                 Tr("Disconnected: %1").arg(this->LastError), "info");
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPrivate::write(const QVariantMap& request)
{
  if (!this->Process || this->Process->state() != QProcess::Running)
    {
    return;
    }
  const QByteArray line = QJsonDocument(QJsonObject::fromVariantMap(request)).toJson(QJsonDocument::Compact);
  this->Process->write(line + "\n");
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOSampPrivate::submit(const QString& action, const QVariantMap& parameters, const QString& title)
{
  if (this->State != "connected")
    {
    this->LastError = Tr("Not connected to a SAMP hub.");
    return -1;
    }
  const int id = this->NextRequest++;
  QVariantMap request;
  request["state"] = "running";
  request["title"] = title;
  request["action"] = action;
  this->Requests.insert(id, request);
  this->write(QVariantMap{{"id", id}, {"action", action}, {"parameters", parameters}});
  return id;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPrivate::reply(const QVariant& msgId, bool ok, const QString& error)
{
  if (msgId.isNull() || msgId.toString().isEmpty())
    {
    // a notification: no answer
    return;
    }
  QVariantMap parameters;
  parameters["msgId"] = msgId;
  parameters["ok"] = ok;
  parameters["error"] = error;
  this->write(QVariantMap{{"action", "reply"}, {"parameters", parameters}});
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVOSampPrivate::clientName(const QString& id) const
{
  for (const QVariant& client : this->Clients)
    {
    const QVariantMap map = client.toMap();
    if (map.value("id").toString() == id)
      {
      return map.value("name").toString();
      }
    }
  return id;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPrivate::readOutput()
{
  if (!this->Process)
    {
    return;
    }
  this->Buffer.append(this->Process->readAllStandardOutput());
  int end = this->Buffer.indexOf('\n');
  while (end >= 0)
    {
    const QByteArray line = this->Buffer.left(end).trimmed();
    this->Buffer.remove(0, end + 1);
    if (!line.isEmpty())
      {
      QJsonParseError error;
      const QJsonDocument document = QJsonDocument::fromJson(line, &error);
      if (error.error == QJsonParseError::NoError && document.isObject())
        {
        this->handleEvent(document.object());
        }
      else
        {
        this->appendLog(QString::fromUtf8(line));
        }
      }
    if (!this->Process)
      {
      return;
      }
    end = this->Buffer.indexOf('\n');
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPrivate::handleEvent(const QJsonObject& event)
{
  Q_Q(qSlicerAstroVOSamp);
  const QString name = event.value("event").toString();
  if (event.contains("id") && !event.value("id").isNull())
    {
    // the end of a request of Slicer
    const int id = event.value("id").toInt();
    if (!this->Requests.contains(id))
      {
      return;
      }
    QVariantMap& request = this->Requests[id];
    const bool ok = name == "done";
    const QVariantMap result = event.value("result").toObject().toVariantMap();
    request["state"] = ok ? "done" : "failed";
    request["result"] = result;
    request["message"] = event.value("message").toString();
    if (!request.value("title").toString().isEmpty())
      {
      if (ok)
        {
        QStringList names;
        for (const QVariant& recipient : result.value("recipients").toList())
          {
          names << recipient.toMap().value("name").toString();
          }
        this->addActivity(Tr("Sent %1 to %2").arg(request.value("title").toString(), names.join(", ")), "sent");
        }
      else
        {
        this->addActivity(Tr("%1 not sent: %2").arg(request.value("title").toString(), request["message"].toString()),
                          "error");
        }
      }
    emit q->requestFinished(id, ok, result, request["message"].toString());
    return;
    }
  if (name == "connected")
    {
    const QJsonObject hub = event.value("hub").toObject();
    this->OwnsHub = hub.value("own").toBool();
    this->HubLabel = hub.value("label").toString();
    this->LastError.clear();
    this->FailedLockTime = QDateTime();
    this->setState("connected");
    this->addActivity(this->OwnsHub ? Tr("Connected: SlicerAstro started the SAMP hub") :
                                      Tr("Connected to the SAMP hub"), "info");
    this->observeCrosshair();
    }
  else if (name == "failed" && !event.contains("msgId"))
    {
    // the connection failed (no hub, packages missing)
    this->LastError = event.value("message").toString();
    if (this->StartHub)
      {
      this->addActivity(Tr("Not connected: %1").arg(this->LastError), "error");
      }
    }
  else if (name == "clients")
    {
    QStringList before;
    for (const QVariant& client : this->Clients)
      {
      before << client.toMap().value("name").toString();
      }
    this->Clients = event.value("clients").toArray().toVariantList();
    QStringList after;
    for (const QVariant& client : this->Clients)
      {
      after << client.toMap().value("name").toString();
      }
    for (const QString& client : after)
      {
      if (!before.contains(client) && !client.startsWith("cli#"))
        {
        this->addActivity(Tr("%1 joined").arg(client), "info");
        }
      }
    for (const QString& client : before)
      {
      if (!after.contains(client) && !client.startsWith("cli#"))
        {
        this->addActivity(Tr("%1 left").arg(client), "info");
        }
      }
    emit q->clientsChanged();
    }
  else if (name == "disconnected")
    {
    const QString reason = event.value("reason").toString();
    if (reason != "quit")
      {
      this->LastError = reason;
      }
    }
  else if (name == "receiving")
    {
    // (downloads of an HTTP URL: the activity says it once)
    if (event.value("received").toDouble() <= (1 << 20))
      {
      this->addActivity(Tr("Receiving %1 from %2…").arg(event.value("name").toString(),
                                                        event.value("senderName").toString()), "received");
      }
    }
  else if (name == "failed")
    {
    this->addActivity(Tr("%1 (%2) not received: %3")
                        .arg(event.value("senderName").toString(), event.value("mtype").toString(),
                             event.value("message").toString()), "error");
    }
  else if (name == "response")
    {
    const int id = event.value("request").toInt();
    const QString title = this->Requests.value(id).value("title").toString();
    if (event.value("ok").toBool())
      {
      this->addActivity(Tr("%1 took %2").arg(event.value("clientName").toString(), title), "sent");
      }
    else
      {
      this->addActivity(Tr("%1 did not take %2: %3")
                          .arg(event.value("clientName").toString(), title, event.value("message").toString()),
                        "error");
      }
    }
  else if (name == "message")
    {
    const QString mtype = event.value("mtype").toString();
    if (mtype == "image.load.fits")
      {
      this->receiveImage(event);
      }
    else if (mtype == "table.load.votable" || mtype == "table.load.fits")
      {
      this->receiveTable(event);
      }
    else if (mtype == "coord.pointAt.sky")
      {
      this->receivePointAt(event);
      }
    else if (mtype == "table.highlight.row" || mtype == "table.select.rowList")
      {
      this->receiveSelection(event);
      }
    else
      {
      this->reply(event.value("msgId").toVariant(), false, Tr("SlicerAstro does not take %1").arg(mtype));
      }
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPrivate::receiveImage(const QJsonObject& event)
{
  Q_Q(qSlicerAstroVOSamp);
  const QVariant msgId = event.value("msgId").toVariant();
  const QString sender = event.value("senderName").toString();
  const QJsonObject params = event.value("params").toObject();
  const QString path = event.value("path").toString();
  qSlicerCoreApplication* app = qSlicerCoreApplication::application();
  if (!app || !app->coreIOManager())
    {
    this->reply(msgId, false, Tr("No scene"));
    return;
    }
  QString name = params.value("name").toString();
  name = NodeName(name.isEmpty() ? QFileInfo(path).fileName() : name);
  qSlicerIO::IOProperties properties;
  properties["fileName"] = path;
  properties["name"] = name;
  vtkNew<vtkCollection> loaded;
  vtkNew<vtkMRMLMessageCollection> messages;
  const bool success = app->coreIOManager()->loadNodes("AstroVolumeFile", properties, loaded, messages);
  QStringList ids;
  for (int index = 0; index < loaded->GetNumberOfItems(); ++index)
    {
    vtkMRMLNode* node = vtkMRMLNode::SafeDownCast(loaded->GetItemAsObject(index));
    if (!node || !node->GetID())
      {
      continue;
      }
    node->SetAttribute(SenderNameAttribute, sender.toUtf8().constData());
    node->SetAttribute(UrlAttribute, params.value("url").toString().toUtf8().constData());
    if (params.contains("image-id"))
      {
      node->SetAttribute("SlicerAstro.SAMP.ImageId", params.value("image-id").toString().toUtf8().constData());
      }
    ids << QString::fromUtf8(node->GetID());
    }
  if (!success || ids.isEmpty())
    {
    QString error = QString::fromStdString(messages->GetAllMessagesAsString()).trimmed();
    if (error.isEmpty())
      {
      error = Tr("%1 could not be loaded").arg(QFileInfo(path).fileName());
      }
    this->reply(msgId, false, error);
    this->addActivity(Tr("%1: %2 not loaded: %3").arg(sender, name, error), "error");
    return;
    }
  // the data in the views
  vtkSlicerApplicationLogic* logic = app->applicationLogic();
  if (logic && logic->GetSelectionNode())
    {
    logic->GetSelectionNode()->SetActiveVolumeID(ids.first().toUtf8().constData());
    logic->PropagateVolumeSelection(1);
    }
  this->reply(msgId, true);
  this->addActivity(Tr("%1 sent %2").arg(sender, name), "received");
  emit q->messageReceived(event.value("mtype").toString(), sender, ids);
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPrivate::receiveTable(const QJsonObject& event)
{
  Q_Q(qSlicerAstroVOSamp);
  const QVariant msgId = event.value("msgId").toVariant();
  const QString sender = event.value("senderName").toString();
  const QJsonObject params = event.value("params").toObject();
  const QString path = event.value("path").toString();
  const QString name = event.value("name").toString();
  qSlicerCoreApplication* app = qSlicerCoreApplication::application();
  vtkMRMLAstroVolumeNode* volume = this->activeVolume();
  if (!app || !app->coreIOManager() || !volume)
    {
    const QString error = Tr("Load a data cube or an image first: the sources of the table are placed on its sky "
                             "coordinates");
    this->reply(msgId, false, error);
    this->addActivity(Tr("%1: table %2 not loaded: %3").arg(sender, name, error), "error");
    return;
    }
  if (!event.value("filtered").toBool())
    {
    // the sources that cannot be placed on the sky of the data (e.g. on the
    // other side of the sky for its projection) are left out
    const QJsonArray positions = event.value("positions").toArray();
    QVariantList keep;
    for (int index = 0; index < positions.size(); ++index)
      {
      const QJsonArray position = positions.at(index).toArray();
      double ijk[3] = {0., 0., 0.};
      if (qSlicerAstroVOSampPrivate::ijkPosition(volume, position.at(0).toDouble(), position.at(1).toDouble(), ijk))
        {
        keep << index;
        }
      }
    if (keep.isEmpty())
      {
      const QString error = Tr("none of the sources is on the sky of %1").arg(QString::fromUtf8(volume->GetName()));
      this->reply(msgId, false, error);
      this->addActivity(Tr("%1: table %2 not loaded: %3").arg(sender, name, error), "error");
      return;
      }
    if (keep.size() < positions.size())
      {
      QJsonObject filtered = event;
      const QJsonArray rows = event.value("rows").toArray();
      QJsonArray kept;
      for (const QVariant& index : keep)
        {
        kept.append(rows.isEmpty() ? index.toInt() : rows.at(index.toInt()).toInt());
        }
      filtered["rows"] = kept;
      filtered["sources"] = static_cast<int>(keep.size());
      filtered["outside"] = static_cast<int>(positions.size() - keep.size());
      filtered["filtered"] = true;
      const int id = this->submit("filterTable", QVariantMap{{"path", path}, {"keep", keep}}, QString());
      QObject* context = new QObject(q);
      QObject::connect(q, &qSlicerAstroVOSamp::requestFinished, context,
                       [this, id, context, filtered, msgId](int finished, bool ok, const QVariantMap&,
                                                            const QString& message)
        {
        if (finished != id)
          {
          return;
          }
        context->deleteLater();
        if (ok)
          {
          this->receiveTable(filtered);
          }
        else
          {
          this->reply(msgId, false, message);
          }
        });
      return;
      }
    }
  qSlicerIO::IOProperties properties;
  properties["fileName"] = path;
  properties["referenceNodeID"] = QString::fromUtf8(volume->GetID());
  vtkNew<vtkCollection> loaded;
  vtkNew<vtkMRMLMessageCollection> messages;
  const bool success = app->coreIOManager()->loadNodes("SoFiACatalogFile", properties, loaded, messages);
  vtkMRMLTableNode* table = nullptr;
  QStringList ids;
  for (int index = 0; index < loaded->GetNumberOfItems(); ++index)
    {
    vtkMRMLNode* node = vtkMRMLNode::SafeDownCast(loaded->GetItemAsObject(index));
    if (node && node->GetID())
      {
      ids << QString::fromUtf8(node->GetID());
      if (!table)
        {
        table = vtkMRMLTableNode::SafeDownCast(node);
        }
      }
    }
  if (!success || !table)
    {
    QString error = QString::fromStdString(messages->GetAllMessagesAsString()).trimmed();
    if (error.isEmpty())
      {
      error = Tr("the sources could not be placed on %1").arg(QString::fromUtf8(volume->GetName()));
      }
    this->reply(msgId, false, error);
    this->addActivity(Tr("%1: table %2 not loaded: %3").arg(sender, name, error), "error");
    return;
    }
  table->SetName(QString("%1 (%2)").arg(name, sender).toUtf8().constData());
  table->SetAttribute(TableIdAttribute, params.value("table-id").toString().toUtf8().constData());
  table->SetAttribute(UrlAttribute, params.value("url").toString().toUtf8().constData());
  table->SetAttribute(SenderAttribute, event.value("sender").toString().toUtf8().constData());
  table->SetAttribute(SenderNameAttribute, sender.toUtf8().constData());
  const QJsonArray rows = event.value("rows").toArray();
  if (!rows.isEmpty())
    {
    QStringList values;
    for (const QJsonValue& row : rows)
      {
      values << QString::number(row.toInt());
      }
    table->SetAttribute(RowsAttribute, values.join(',').toUtf8().constData());
    }
  vtkMRMLMarkupsNode* points = this->pointsOf(table);
  if (points)
    {
    points->SetName(QString("%1 sources (%2)").arg(name, sender).toUtf8().constData());
    vtkImageData* image = volume->GetImageData();
    vtkMRMLMarkupsDisplayNode* display = vtkMRMLMarkupsDisplayNode::SafeDownCast(points->GetDisplayNode());
    if (display && image && image->GetDimensions()[2] <= 1)
      {
      // an image: the sources on it in the slice view
      display->SetVisibility2D(true);
      }
    }
  this->observePoints(table);
  this->reply(msgId, true);
  const int sources = event.value("sources").toInt();
  const int rowCount = event.value("rowCount").toInt();
  QString text = Tr("%1 sent %2: %3 sources on %4")
                   .arg(sender, name).arg(sources).arg(QString::fromUtf8(volume->GetName()));
  const int outside = event.value("outside").toInt();
  if (outside > 0)
    {
    text += Tr(" (%1 not on its sky)").arg(outside);
    }
  if (rowCount > sources + outside)
    {
    text += Tr(" (%1 rows without a sky position)").arg(rowCount - sources - outside);
    }
  this->addActivity(text, "received");
  emit q->messageReceived(event.value("mtype").toString(), sender, ids);
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPrivate::receivePointAt(const QJsonObject& event)
{
  Q_Q(qSlicerAstroVOSamp);
  const QVariant msgId = event.value("msgId").toVariant();
  const QString sender = event.value("senderName").toString();
  const double ra = event.value("ra").toDouble();
  const double dec = event.value("dec").toDouble();
  vtkMRMLAstroVolumeNode* volume = this->activeVolume();
  vtkMRMLScene* scene = this->scene();
  double ras[3] = {0., 0., 0.};
  if (this->Crosshair)
    {
    this->Crosshair->GetCrosshairRAS(ras);
    }
  if (!volume || !scene || !qSlicerAstroVOSamp::rasPosition(volume, ra, dec, ras))
    {
    const QString error = volume ? Tr("the position is outside %1").arg(QString::fromUtf8(volume->GetName())) :
                                   Tr("no data loaded");
    this->reply(msgId, false, error);
    this->addActivity(Tr("%1 pointed at %2, %3: %4").arg(sender).arg(ra, 0, 'f', 5).arg(dec, 0, 'f', 5).arg(error),
                      "info");
    return;
    }
  this->Applying = true;
  vtkMRMLSliceNode::JumpAllSlices(scene, ras[0], ras[1], ras[2], vtkMRMLSliceNode::CenteredJumpSlice);
  vtkMRMLCrosshairNode* crosshair =
    vtkMRMLCrosshairNode::SafeDownCast(scene->GetFirstNodeByClass("vtkMRMLCrosshairNode"));
  if (crosshair)
    {
    crosshair->SetCrosshairRAS(ras);
    std::copy(ras, ras + 3, this->LastCrosshair);
    }
  this->Applying = false;
  this->reply(msgId, true);
  this->addActivity(Tr("%1 pointed at %2, %3").arg(sender).arg(ra, 0, 'f', 5).arg(dec, 0, 'f', 5), "received");
  emit q->messageReceived(event.value("mtype").toString(), sender, QStringList());
}

//-----------------------------------------------------------------------------
vtkMRMLNode* qSlicerAstroVOSampPrivate::findTable(const QString& tableId, const QString& url) const
{
  vtkMRMLScene* scene = this->scene();
  if (!scene)
    {
    return nullptr;
    }
  std::vector<vtkMRMLNode*> nodes;
  scene->GetNodesByClass("vtkMRMLTableNode", nodes);
  std::vector<vtkMRMLNode*> points;
  scene->GetNodesByClass("vtkMRMLMarkupsNode", points);
  nodes.insert(nodes.end(), points.begin(), points.end());
  // the newest first (a table sent twice)
  std::reverse(nodes.begin(), nodes.end());
  for (vtkMRMLNode* node : nodes)
    {
    if (!tableId.isEmpty() && Attribute(node, TableIdAttribute) == tableId)
      {
      return node;
      }
    }
  for (vtkMRMLNode* node : nodes)
    {
    if (!url.isEmpty() && Attribute(node, UrlAttribute) == url)
      {
      return node;
      }
    }
  return nullptr;
}

//-----------------------------------------------------------------------------
vtkMRMLMarkupsNode* qSlicerAstroVOSampPrivate::pointsOf(vtkMRMLNode* owner) const
{
  if (vtkMRMLMarkupsNode* points = vtkMRMLMarkupsNode::SafeDownCast(owner))
    {
    return points;
    }
  return vtkSlicerAstroVolumeLogic::GetSourceCataloguePoints(vtkMRMLTableNode::SafeDownCast(owner));
}

//-----------------------------------------------------------------------------
QList<int> qSlicerAstroVOSampPrivate::rowsOf(vtkMRMLNode* owner) const
{
  QList<int> rows;
  const QString text = Attribute(owner, RowsAttribute);
  for (const QString& value : text.split(',', Qt::SkipEmptyParts))
    {
    rows << value.toInt();
    }
  return rows;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPrivate::receiveSelection(const QJsonObject& event)
{
  Q_Q(qSlicerAstroVOSamp);
  const QVariant msgId = event.value("msgId").toVariant();
  const QJsonObject params = event.value("params").toObject();
  vtkMRMLNode* owner = this->findTable(params.value("table-id").toString(), params.value("url").toString());
  vtkMRMLMarkupsNode* points = this->pointsOf(owner);
  if (!owner || !points)
    {
    this->reply(msgId, false, Tr("SlicerAstro does not have this table"));
    return;
    }
  // rows of the table of the other application -> points
  const QList<int> rows = this->rowsOf(owner);
  QList<int> wanted;
  if (event.value("mtype").toString() == "table.highlight.row")
    {
    wanted << event.value("row").toInt();
    }
  else
    {
    for (const QJsonValue& row : event.value("rowList").toArray())
      {
      wanted << row.toInt();
      }
    }
  QList<int> indices;
  for (int row : wanted)
    {
    const int index = rows.isEmpty() ? row : rows.indexOf(row);
    if (index >= 0 && index < points->GetNumberOfControlPoints())
      {
      indices << index;
      }
    }
  this->Applying = true;
  vtkMRMLTableNode* table = vtkMRMLTableNode::SafeDownCast(owner);
  if (event.value("mtype").toString() == "table.highlight.row" && indices.size() == 1)
    {
    if (table)
      {
      // selected, the views on it (as a click on its row in the Sources)
      vtkSlicerAstroVolumeLogic::SelectSource(table, indices.first());
      }
    else
      {
      const int wasModifying = points->StartModify();
      for (int index = 0; index < points->GetNumberOfControlPoints(); ++index)
        {
        points->SetNthControlPointSelected(index, index == indices.first());
        }
      points->EndModify(wasModifying);
      double position[3] = {0., 0., 0.};
      points->GetNthControlPointPositionWorld(indices.first(), position);
      vtkMRMLSliceNode::JumpAllSlices(points->GetScene(), position[0], position[1], position[2],
                                      vtkMRMLSliceNode::CenteredJumpSlice);
      }
    }
  else
    {
    const int wasModifying = points->StartModify();
    for (int index = 0; index < points->GetNumberOfControlPoints(); ++index)
      {
      points->SetNthControlPointSelected(index, indices.contains(index));
      }
    points->EndModify(wasModifying);
    }
  std::sort(indices.begin(), indices.end());
  this->LastSelections[QString::fromUtf8(points->GetID())] = indices;
  this->PendingSelections.remove(QString::fromUtf8(points->GetID()));
  this->Applying = false;
  this->reply(msgId, true);
  emit q->messageReceived(event.value("mtype").toString(), event.value("senderName").toString(),
                          QStringList() << QString::fromUtf8(owner->GetID()));
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPrivate::observePoints(vtkMRMLNode* owner)
{
  Q_Q(qSlicerAstroVOSamp);
  vtkMRMLMarkupsNode* points = this->pointsOf(owner);
  if (!points || !points->GetID() || !owner->GetID())
    {
    return;
    }
  const QString id = QString::fromUtf8(points->GetID());
  if (!this->ObservedPoints.contains(id))
    {
    q->qvtkConnect(points, vtkMRMLMarkupsNode::PointModifiedEvent, q, SLOT(onPointsModified(vtkObject*)));
    }
  this->ObservedPoints.insert(id, QString::fromUtf8(owner->GetID()));
  QList<int> selected;
  for (int index = 0; index < points->GetNumberOfControlPoints(); ++index)
    {
    if (points->GetNthControlPointSelected(index))
      {
      selected << index;
      }
    }
  this->LastSelections.insert(id, selected);
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPrivate::sendSelections()
{
  vtkMRMLScene* scene = this->scene();
  const QSet<QString> pending = this->PendingSelections;
  this->PendingSelections.clear();
  if (!scene || this->State != "connected")
    {
    return;
    }
  for (const QString& pointsId : pending)
    {
    vtkMRMLMarkupsNode* points = vtkMRMLMarkupsNode::SafeDownCast(scene->GetNodeByID(pointsId.toUtf8().constData()));
    vtkMRMLNode* owner = scene->GetNodeByID(this->ObservedPoints.value(pointsId).toUtf8().constData());
    if (!points || !owner)
      {
      continue;
      }
    if (Attribute(owner, UrlAttribute).isEmpty())
      {
      // its table is being sent (no address yet): sent when it is done
      this->PendingSelections.insert(pointsId);
      continue;
      }
    QList<int> selected;
    for (int index = 0; index < points->GetNumberOfControlPoints(); ++index)
      {
      if (points->GetNthControlPointSelected(index))
        {
        selected << index;
        }
      }
    if (selected == this->LastSelections.value(pointsId))
      {
      continue;
      }
    this->LastSelections.insert(pointsId, selected);
    // points -> rows of the table of the other application
    const QList<int> rows = this->rowsOf(owner);
    QVariantList rowList;
    for (int index : selected)
      {
      rowList << QString::number(rows.isEmpty() || index >= rows.size() ? index : rows.at(index));
      }
    QString recipient = Attribute(owner, SenderAttribute);
    bool present = false;
    for (const QVariant& client : this->Clients)
      {
      present = present || client.toMap().value("id").toString() == recipient;
      }
    if (!present)
      {
      recipient.clear();
      }
    QVariantMap params;
    params["table-id"] = Attribute(owner, TableIdAttribute);
    params["url"] = Attribute(owner, UrlAttribute);
    QString mtype = "table.select.rowList";
    if (rowList.size() == 1)
      {
      mtype = "table.highlight.row";
      params["row"] = rowList.first();
      }
    else
      {
      params["row-list"] = rowList;
      }
    QVariantMap parameters;
    parameters["mtype"] = mtype;
    parameters["params"] = params;
    parameters["recipient"] = recipient;
    // (no entry in the activity: frequent)
    this->submit("send", parameters, QString());
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPrivate::observeCrosshair()
{
  Q_Q(qSlicerAstroVOSamp);
  vtkMRMLScene* scene = this->scene();
  vtkMRMLCrosshairNode* crosshair =
    scene ? vtkMRMLCrosshairNode::SafeDownCast(scene->GetFirstNodeByClass("vtkMRMLCrosshairNode")) : nullptr;
  if (crosshair == this->Crosshair)
    {
    return;
    }
  q->qvtkReconnect(this->Crosshair.GetPointer(), crosshair, vtkCommand::ModifiedEvent, q,
                   SLOT(onCrosshairModified(vtkObject*)));
  this->Crosshair = crosshair;
  if (crosshair)
    {
    crosshair->GetCrosshairRAS(this->LastCrosshair);
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPrivate::sendCrosshair()
{
  Q_Q(qSlicerAstroVOSamp);
  if (!this->Crosshair || this->State != "connected" || !this->ShareCrosshair)
    {
    return;
    }
  vtkMRMLAstroVolumeNode* volume = this->activeVolume();
  double ras[3] = {0., 0., 0.};
  this->Crosshair->GetCrosshairRAS(ras);
  double sky[2] = {0., 0.};
  if (!volume || !qSlicerAstroVOSamp::skyPosition(volume, ras, sky) || q->clientsAccepting("coord.pointAt.sky").isEmpty())
    {
    return;
    }
  QVariantMap parameters;
  parameters["mtype"] = "coord.pointAt.sky";
  parameters["params"] = QVariantMap{{"ra", sky[0]}, {"dec", sky[1]}};
  this->submit("send", parameters, QString());
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSampPrivate::poll()
{
  Q_Q(qSlicerAstroVOSamp);
  if (this->Process || !this->AutoConnect || this->ExplicitDisconnect)
    {
    return;
    }
  const QFileInfo lockFile(q->hubLockFile());
  if (!lockFile.exists() || !lockFile.isFile())
    {
    this->FailedLockTime = QDateTime();
    return;
    }
  if (this->FailedLockTime.isValid() && lockFile.lastModified() == this->FailedLockTime)
    {
    return;
    }
  // a hub runs (or its lock file is left): connect, without starting one
  this->startProcess(false);
}

//-----------------------------------------------------------------------------
// qSlicerAstroVOSamp methods

//-----------------------------------------------------------------------------
qSlicerAstroVOSamp::qSlicerAstroVOSamp(QObject* parent)
  : Superclass(parent)
  , d_ptr(new qSlicerAstroVOSampPrivate(*this))
{
  Q_D(qSlicerAstroVOSamp);
  const QSettings settings;
  const bool testing = qSlicerCoreApplication::application() &&
                       qSlicerCoreApplication::testAttribute(qSlicerCoreApplication::AA_EnableTesting);
  d->AutoConnect = !testing && settings.value(AutoConnectKey, true).toBool();
  d->ShareCrosshair = settings.value(ShareCrosshairKey, false).toBool();
  d->Directory = QDir(qSlicerAstroSettingsPage::voDirectory()).absoluteFilePath("SAMP");
  d->PollTimer = new QTimer(this);
  d->PollTimer->setInterval(PollInterval);
  QObject::connect(d->PollTimer, &QTimer::timeout, this, [d]() { d->poll(); });
  d->SelectionTimer = new QTimer(this);
  d->SelectionTimer->setSingleShot(true);
  d->SelectionTimer->setInterval(150);
  QObject::connect(d->SelectionTimer, &QTimer::timeout, this, [d]() { d->sendSelections(); });
  d->CrosshairTimer = new QTimer(this);
  d->CrosshairTimer->setSingleShot(true);
  d->CrosshairTimer->setInterval(200);
  QObject::connect(d->CrosshairTimer, &QTimer::timeout, this, [d]() { d->sendCrosshair(); });
  if (QCoreApplication::instance())
    {
    QObject::connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, [this, d]()
      {
      d->PollTimer->stop();
      d->ExplicitDisconnect = true;
      d->stopProcess();
      // (the observers of the scene, before VTK checks its objects at exit)
      this->qvtkDisconnectAll();
      d->Crosshair = nullptr;
      d->ObservedPoints.clear();
      });
    }
  if (d->AutoConnect)
    {
    d->PollTimer->start();
    QTimer::singleShot(0, this, [d]() { d->poll(); });
    }
}

//-----------------------------------------------------------------------------
qSlicerAstroVOSamp::~qSlicerAstroVOSamp()
{
  Q_D(qSlicerAstroVOSamp);
  d->ExplicitDisconnect = true;
  if (d->Process)
    {
    d->Process->disconnect(this);
    if (d->Process->state() == QProcess::Running)
      {
      d->write(QVariantMap{{"action", "quit"}});
      if (!d->Process->waitForFinished(3000))
        {
        d->Process->kill();
        d->Process->waitForFinished(1000);
        }
      }
    }
}

//-----------------------------------------------------------------------------
qSlicerAstroVOSamp* qSlicerAstroVOSamp::instance()
{
  if (!Instance)
    {
    Instance = new qSlicerAstroVOSamp(QCoreApplication::instance());
    }
  return Instance;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVOSamp::state() const
{
  Q_D(const qSlicerAstroVOSamp);
  return d->State;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVOSamp::isConnected() const
{
  Q_D(const qSlicerAstroVOSamp);
  return d->State == "connected";
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVOSamp::ownsHub() const
{
  Q_D(const qSlicerAstroVOSamp);
  return d->OwnsHub;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVOSamp::hubLabel() const
{
  Q_D(const qSlicerAstroVOSamp);
  return d->HubLabel;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVOSamp::lastError() const
{
  Q_D(const qSlicerAstroVOSamp);
  return d->LastError;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSamp::connectToHub(bool startHub)
{
  Q_D(qSlicerAstroVOSamp);
  d->ExplicitDisconnect = false;
  if (d->Process)
    {
    return;
    }
  d->FailedLockTime = QDateTime();
  d->startProcess(startHub);
  if (d->AutoConnect)
    {
    d->PollTimer->start();
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSamp::disconnectFromHub()
{
  Q_D(qSlicerAstroVOSamp);
  d->ExplicitDisconnect = true;
  d->stopProcess();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSamp::setAutoConnect(bool autoConnect)
{
  Q_D(qSlicerAstroVOSamp);
  d->AutoConnect = autoConnect;
  QSettings().setValue(AutoConnectKey, autoConnect);
  if (autoConnect)
    {
    d->ExplicitDisconnect = false;
    d->PollTimer->start();
    d->poll();
    }
  else
    {
    d->PollTimer->stop();
    }
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVOSamp::autoConnect() const
{
  Q_D(const qSlicerAstroVOSamp);
  return d->AutoConnect;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSamp::setHubLockFile(const QString& path)
{
  Q_D(qSlicerAstroVOSamp);
  d->LockFile = path;
  d->FailedLockTime = QDateTime();
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVOSamp::hubLockFile() const
{
  Q_D(const qSlicerAstroVOSamp);
  if (!d->LockFile.isEmpty())
    {
    return d->LockFile;
    }
  const QString variable = QProcessEnvironment::systemEnvironment().value("SAMP_HUB");
  if (variable.startsWith("std-lockurl:"))
    {
    const QUrl url(variable.mid(QString("std-lockurl:").size()));
    if (url.isLocalFile())
      {
      return url.toLocalFile();
      }
    }
  return QDir::home().absoluteFilePath(".samp");
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSamp::setDirectory(const QString& directory)
{
  Q_D(qSlicerAstroVOSamp);
  d->Directory = directory;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVOSamp::directory() const
{
  Q_D(const qSlicerAstroVOSamp);
  return d->Directory;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSamp::setPythonExecutable(const QString& path)
{
  Q_D(qSlicerAstroVOSamp);
  d->PythonExecutable = path;
}

//-----------------------------------------------------------------------------
QVariantList qSlicerAstroVOSamp::clients() const
{
  Q_D(const qSlicerAstroVOSamp);
  return d->Clients;
}

//-----------------------------------------------------------------------------
QVariantList qSlicerAstroVOSamp::clientsAccepting(const QString& mtype) const
{
  Q_D(const qSlicerAstroVOSamp);
  QVariantList clients;
  for (const QVariant& client : d->Clients)
    {
    if (client.toMap().value("accepts").toStringList().contains(mtype))
      {
      clients << client;
      }
    }
  return clients;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVOSamp::messageTypeOfNode(vtkMRMLNode* node)
{
  if (vtkMRMLAstroVolumeNode::SafeDownCast(node))
    {
    return "image.load.fits";
    }
  if (vtkMRMLTableNode::SafeDownCast(node) || vtkMRMLMarkupsNode::SafeDownCast(node))
    {
    return "table.load.votable";
    }
  return QString();
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOSamp::sendNode(vtkMRMLNode* node, const QString& recipient)
{
  Q_D(qSlicerAstroVOSamp);
  if (vtkMRMLAstroVolumeNode::SafeDownCast(node))
    {
    return this->sendVolume(node, recipient);
    }
  if (vtkMRMLTableNode::SafeDownCast(node))
    {
    return this->sendTable(node, recipient);
    }
  if (vtkMRMLMarkupsNode::SafeDownCast(node))
    {
    return this->sendPoints(node, recipient);
    }
  d->LastError = tr("SAMP sends data cubes and images, tables and point lists.");
  return -1;
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOSamp::sendVolume(vtkMRMLNode* node, const QString& recipient)
{
  Q_D(qSlicerAstroVOSamp);
  vtkMRMLAstroVolumeNode* volume = vtkMRMLAstroVolumeNode::SafeDownCast(node);
  if (!volume || !volume->GetImageData())
    {
    d->LastError = tr("No data to send.");
    return -1;
    }
  if (!this->isConnected())
    {
    d->LastError = tr("Not connected to a SAMP hub.");
    return -1;
    }
  // its file if the data are those of the file, otherwise a FITS file written
  // for the other applications
  vtkMRMLStorageNode* storage = volume->GetStorageNode();
  QString path = (storage && storage->GetFileName()) ? QString::fromUtf8(storage->GetFileName()) : QString();
  if (path.isEmpty() || !QFileInfo::exists(path) || !IsFITSName(path) || volume->GetModifiedSinceRead())
    {
    QDir folder(QDir(d->Directory).absoluteFilePath("sent"));
    folder.mkpath(".");
    path = folder.absoluteFilePath(SafeName(QString::fromUtf8(volume->GetName())) + ".fits");
    QFile::remove(path);
    vtkNew<vtkMRMLAstroVolumeStorageNode> writer;
    writer->SetFileName(path.toUtf8().constData());
    if (!writer->WriteData(volume))
      {
      d->LastError = tr("%1 could not be written as a FITS file.").arg(QString::fromUtf8(volume->GetName()));
      return -1;
      }
    }
  QVariantMap params;
  params["url"] = QUrl::fromLocalFile(path).toString();
  params["name"] = QString::fromUtf8(volume->GetName());
  params["image-id"] = QString("slicerastro:%1").arg(QString::fromUtf8(volume->GetID()));
  QVariantMap parameters;
  parameters["mtype"] = "image.load.fits";
  parameters["params"] = params;
  parameters["recipient"] = recipient;
  return d->submit("send", parameters, QString::fromUtf8(volume->GetName()));
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOSamp::sendTable(vtkMRMLNode* node, const QString& recipient)
{
  Q_D(qSlicerAstroVOSamp);
  vtkMRMLTableNode* tableNode = vtkMRMLTableNode::SafeDownCast(node);
  vtkTable* table = tableNode ? tableNode->GetTable() : nullptr;
  if (!table || table->GetNumberOfColumns() == 0)
    {
    d->LastError = tr("No table to send.");
    return -1;
    }
  QVariantList columns;
  for (vtkIdType column = 0; column < table->GetNumberOfColumns(); ++column)
    {
    vtkAbstractArray* array = table->GetColumn(column);
    if (!array || !array->GetName())
      {
      continue;
      }
    const QString name = QString::fromUtf8(array->GetName());
    QVariantList values;
    vtkDataArray* numbers = vtkDataArray::SafeDownCast(array);
    for (vtkIdType row = 0; row < table->GetNumberOfRows(); ++row)
      {
      if (numbers && numbers->GetNumberOfComponents() == 1)
        {
        values << JsonNumber(numbers->GetTuple1(row));
        }
      else
        {
        values << QString::fromStdString(array->GetVariantValue(row).ToString());
        }
      }
    QVariantMap entry;
    entry["name"] = name;
    entry["unit"] = QString::fromStdString(tableNode->GetColumnUnitLabel(array->GetName()));
    if (name.toLower() == "ra")
      {
      entry["ucd"] = "pos.eq.ra;meta.main";
      }
    else if (name.toLower() == "dec")
      {
      entry["ucd"] = "pos.eq.dec;meta.main";
      }
    entry["values"] = values;
    columns << entry;
    }
  QString tableId = Attribute(tableNode, TableIdAttribute);
  if (tableId.isEmpty() || !Attribute(tableNode, SenderAttribute).isEmpty())
    {
    // (a table of another application sent on: a table of SlicerAstro)
    tableId = QString("slicerastro:%1").arg(QString::fromUtf8(tableNode->GetID()));
    }
  const int id = this->sendColumns(QString::fromUtf8(tableNode->GetName()), columns, recipient, tableId);
  if (id > 0)
    {
    // the selections of its sources go to the other applications
    tableNode->SetAttribute(TableIdAttribute, tableId.toUtf8().constData());
    tableNode->RemoveAttribute(SenderAttribute);
    tableNode->RemoveAttribute(RowsAttribute);
    d->Requests[id]["owner"] = QString::fromUtf8(tableNode->GetID());
    }
  return id;
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOSamp::sendPoints(vtkMRMLNode* node, const QString& recipient)
{
  Q_D(qSlicerAstroVOSamp);
  vtkMRMLMarkupsNode* points = vtkMRMLMarkupsNode::SafeDownCast(node);
  if (!points || points->GetNumberOfControlPoints() == 0)
    {
    d->LastError = tr("No points to send.");
    return -1;
    }
  vtkMRMLAstroVolumeNode* volume = d->activeVolume();
  if (!volume)
    {
    d->LastError = tr("The sky positions of the points are those of the data: load a data cube or an image.");
    return -1;
    }
  vtkMRMLAstroVolumeDisplayNode* display = volume->GetAstroVolumeDisplayNode();
  QString spectralName, spectralUnit, spectralUcd;
  double spectralScale = 1.;
  const bool cube = volume->GetImageData() && volume->GetImageData()->GetDimensions()[2] > 1;
  const bool spectral = cube && display &&
                        SpectralColumn(display->GetWCSStruct(), spectralName, spectralUnit, spectralUcd, spectralScale);
  QVariantList labels, ras, decs, spectra;
  for (int index = 0; index < points->GetNumberOfControlPoints(); ++index)
    {
    double position[3] = {0., 0., 0.};
    points->GetNthControlPointPositionWorld(index, position);
    double sky[2] = {0., 0.};
    double world = std::numeric_limits<double>::quiet_NaN();
    const bool inside = qSlicerAstroVOSamp::skyPosition(volume, position, sky, &world);
    labels << QString::fromStdString(points->GetNthControlPointLabel(index));
    ras << (inside ? QVariant(sky[0]) : QVariant());
    decs << (inside ? QVariant(sky[1]) : QVariant());
    spectra << (inside ? JsonNumber(world * spectralScale) : QVariant());
    }
  QVariantList columns;
  columns << QVariantMap{{"name", "label"}, {"ucd", "meta.id;meta.main"}, {"values", labels}};
  columns << QVariantMap{{"name", "ra"}, {"unit", "deg"}, {"ucd", "pos.eq.ra;meta.main"}, {"values", ras}};
  columns << QVariantMap{{"name", "dec"}, {"unit", "deg"}, {"ucd", "pos.eq.dec;meta.main"}, {"values", decs}};
  if (spectral)
    {
    columns << QVariantMap{{"name", spectralName}, {"unit", spectralUnit}, {"ucd", spectralUcd}, {"values", spectra}};
    }
  const QString tableId = QString("slicerastro:%1").arg(QString::fromUtf8(points->GetID()));
  const int id = this->sendColumns(QString::fromUtf8(points->GetName()), columns, recipient, tableId);
  if (id > 0)
    {
    points->SetAttribute(TableIdAttribute, tableId.toUtf8().constData());
    // (a table sent again: its new address when it is done)
    points->RemoveAttribute(UrlAttribute);
    d->Requests[id]["owner"] = QString::fromUtf8(points->GetID());
    // the selection followed at once (a change made while the table is being
    // sent goes when it is done)
    d->observePoints(points);
    }
  return id;
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOSamp::sendUrl(const QString& mtype, const QString& url, const QString& name,
                                const QString& recipient)
{
  Q_D(qSlicerAstroVOSamp);
  QVariantMap params;
  params["url"] = url;
  if (!name.isEmpty())
    {
    params["name"] = name;
    }
  QVariantMap parameters;
  parameters["mtype"] = mtype;
  parameters["params"] = params;
  parameters["recipient"] = recipient;
  return d->submit("send", parameters, name.isEmpty() ? url : name);
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOSamp::sendColumns(const QString& name, const QVariantList& columns, const QString& recipient,
                                    const QString& tableId)
{
  Q_D(qSlicerAstroVOSamp);
  QVariantMap parameters;
  parameters["name"] = name;
  parameters["columns"] = columns;
  parameters["recipient"] = recipient;
  parameters["tableId"] = tableId;
  const int id = d->submit("sendTable", parameters, name);
  if (id > 0)
    {
    // the URL of the table (a file of the folder) identifies it in the
    // selections, with its id
    QObject* context = new QObject(this);
    QObject::connect(this, &qSlicerAstroVOSamp::requestFinished, context,
                     [this, d, id, context](int finished, bool ok, const QVariantMap& result, const QString&)
      {
      if (finished != id)
        {
        return;
        }
      context->deleteLater();
      vtkMRMLScene* scene = d->scene();
      vtkMRMLNode* owner = scene ? scene->GetNodeByID(d->Requests.value(id).value("owner").toString().toUtf8().constData())
                                 : nullptr;
      if (ok && owner)
        {
        owner->SetAttribute(UrlAttribute, result.value("url").toString().toUtf8().constData());
        if (!d->ObservedPoints.values().contains(QString::fromUtf8(owner->GetID())))
          {
          d->observePoints(owner);
          }
        // the selections made while it was being sent
        if (!d->PendingSelections.isEmpty())
          {
          d->SelectionTimer->start();
          }
        }
      });
    }
  return id;
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOSamp::pointAt(double ra, double dec, const QString& recipient)
{
  Q_D(qSlicerAstroVOSamp);
  QVariantMap parameters;
  parameters["mtype"] = "coord.pointAt.sky";
  parameters["params"] = QVariantMap{{"ra", ra}, {"dec", dec}};
  parameters["recipient"] = recipient;
  return d->submit("send", parameters, QString());
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSamp::setShareCrosshair(bool share)
{
  Q_D(qSlicerAstroVOSamp);
  d->ShareCrosshair = share;
  QSettings().setValue(ShareCrosshairKey, share);
  if (share)
    {
    d->observeCrosshair();
    }
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVOSamp::shareCrosshair() const
{
  Q_D(const qSlicerAstroVOSamp);
  return d->ShareCrosshair;
}

//-----------------------------------------------------------------------------
QVariantList qSlicerAstroVOSamp::activity() const
{
  Q_D(const qSlicerAstroVOSamp);
  QVariantList entries;
  for (const QVariantMap& entry : d->Activity)
    {
    entries << entry;
    }
  return entries;
}

//-----------------------------------------------------------------------------
QVariantMap qSlicerAstroVOSamp::request(int id) const
{
  Q_D(const qSlicerAstroVOSamp);
  return d->Requests.value(id);
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVOSamp::waitForState(const QString& state, int timeoutMs)
{
  Q_D(qSlicerAstroVOSamp);
  QElapsedTimer timer;
  timer.start();
  while (d->State != state && timer.elapsed() < timeoutMs)
    {
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    if (d->Process)
      {
      d->Process->waitForReadyRead(20);
      }
    }
  return d->State == state;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVOSamp::waitForRequest(int id, int timeoutMs)
{
  Q_D(qSlicerAstroVOSamp);
  QElapsedTimer timer;
  timer.start();
  while (d->Requests.value(id).value("state").toString() == "running" && timer.elapsed() < timeoutMs)
    {
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    if (d->Process)
      {
      d->Process->waitForReadyRead(20);
      }
    }
  return d->Requests.value(id).value("state").toString() == "done";
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVOSamp::processLog() const
{
  Q_D(const qSlicerAstroVOSamp);
  return d->Log.join('\n');
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVOSamp::skyPosition(vtkMRMLAstroVolumeNode* volume, const double ras[3], double sky[2],
                                     double* spectral)
{
  vtkMRMLAstroVolumeDisplayNode* display = volume ? volume->GetAstroVolumeDisplayNode() : nullptr;
  wcsprm* wcs = display ? display->GetWCSStruct() : nullptr;
  if (!wcs || wcs->lng < 0 || wcs->lat < 0)
    {
    return false;
    }
  vtkNew<vtkMatrix4x4> rasToIJK;
  volume->GetRASToIJKMatrix(rasToIJK);
  const double point[4] = {ras[0], ras[1], ras[2], 1.};
  double ijk4[4] = {0., 0., 0., 0.};
  rasToIJK->MultiplyPoint(point, ijk4);
  const double ijk[3] = {ijk4[0], ijk4[1], ijk4[2]};
  double world[3] = {0., 0., 0.};
  if (!display->GetReferenceSpace(ijk, world))
    {
    return false;
    }
  double equinox = 0.;
  const int frame = CelestialFrame(wcs, equinox);
  sky[0] = world[wcs->lng];
  sky[1] = world[wcs->lat];
  if (frame != vtkAstroFrames::ICRS && frame != vtkAstroFrames::CelestialUnknown)
    {
    double icrs[2] = {sky[0], sky[1]};
    if (!vtkAstroFrames::ConvertCelestial(sky[0], sky[1], frame, equinox, vtkAstroFrames::ICRS, 0.,
                                          ObservationMJD(wcs), icrs))
      {
      return false;
      }
    sky[0] = icrs[0];
    sky[1] = icrs[1];
    }
  if (spectral)
    {
    *spectral = (wcs->spec >= 0 && wcs->spec < 3) ? world[wcs->spec] : std::numeric_limits<double>::quiet_NaN();
    }
  return std::isfinite(sky[0]) && std::isfinite(sky[1]);
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVOSampPrivate::ijkPosition(vtkMRMLAstroVolumeNode* volume, double ra, double dec, double ijk[3],
                                            double channel)
{
  vtkMRMLAstroVolumeDisplayNode* display = volume ? volume->GetAstroVolumeDisplayNode() : nullptr;
  wcsprm* wcs = display ? display->GetWCSStruct() : nullptr;
  vtkImageData* image = volume ? volume->GetImageData() : nullptr;
  if (!wcs || !image || wcs->lng < 0 || wcs->lat < 0 || !std::isfinite(ra) || !std::isfinite(dec))
    {
    return false;
    }
  int dimensions[3] = {0, 0, 0};
  image->GetDimensions(dimensions);
  if (channel < 0 || channel > dimensions[2] - 1)
    {
    channel = std::floor((dimensions[2] - 1) * 0.5);
    }
  // the sky position in the celestial frame of the data
  double equinox = 0.;
  const int frame = CelestialFrame(wcs, equinox);
  double position[2] = {ra, dec};
  if (frame != vtkAstroFrames::ICRS && frame != vtkAstroFrames::CelestialUnknown)
    {
    if (!vtkAstroFrames::ConvertCelestial(ra, dec, vtkAstroFrames::ICRS, 0., frame, equinox, ObservationMJD(wcs),
                                          position))
      {
      return false;
      }
    }
  const double center[3] = {(dimensions[0] - 1) * 0.5, (dimensions[1] - 1) * 0.5, channel};
  double world[3] = {0., 0., 0.};
  if (!display->GetReferenceSpace(center, world))
    {
    return false;
    }
  world[wcs->lng] = position[0];
  world[wcs->lat] = position[1];
  if (!display->GetIJKSpace(world, ijk) || !std::isfinite(ijk[0]) || !std::isfinite(ijk[1]))
    {
    return false;
    }
  ijk[2] = channel;
  return true;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVOSamp::rasPosition(vtkMRMLAstroVolumeNode* volume, double ra, double dec, double ras[3])
{
  vtkImageData* image = volume ? volume->GetImageData() : nullptr;
  if (!image)
    {
    return false;
    }
  int dimensions[3] = {0, 0, 0};
  image->GetDimensions(dimensions);
  // the channel of the position given (the crosshair), else the central one
  vtkNew<vtkMatrix4x4> rasToIJK;
  volume->GetRASToIJKMatrix(rasToIJK);
  const double point[4] = {ras[0], ras[1], ras[2], 1.};
  double current[4] = {0., 0., 0., 0.};
  rasToIJK->MultiplyPoint(point, current);
  const double channel = std::isfinite(current[2]) ? std::round(current[2]) : -1.;
  double ijk[3] = {0., 0., 0.};
  if (!qSlicerAstroVOSampPrivate::ijkPosition(volume, ra, dec, ijk, channel))
    {
    return false;
    }
  if (ijk[0] < -0.5 || ijk[0] > dimensions[0] - 0.5 || ijk[1] < -0.5 || ijk[1] > dimensions[1] - 0.5)
    {
    return false;
    }
  vtkNew<vtkMatrix4x4> ijkToRAS;
  volume->GetIJKToRASMatrix(ijkToRAS);
  const double ijk4[4] = {ijk[0], ijk[1], ijk[2], 1.};
  double result[4] = {0., 0., 0., 0.};
  ijkToRAS->MultiplyPoint(ijk4, result);
  std::copy(result, result + 3, ras);
  return true;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSamp::onCrosshairModified(vtkObject* caller)
{
  Q_D(qSlicerAstroVOSamp);
  vtkMRMLCrosshairNode* crosshair = vtkMRMLCrosshairNode::SafeDownCast(caller);
  if (!crosshair || d->Applying || !d->ShareCrosshair || d->State != "connected")
    {
    return;
    }
  double ras[3] = {0., 0., 0.};
  crosshair->GetCrosshairRAS(ras);
  if (ras[0] == d->LastCrosshair[0] && ras[1] == d->LastCrosshair[1] && ras[2] == d->LastCrosshair[2])
    {
    return;
    }
  std::copy(ras, ras + 3, d->LastCrosshair);
  // at most a few messages a second while the crosshair moves
  if (!d->CrosshairTimer->isActive())
    {
    d->CrosshairTimer->start();
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOSamp::onPointsModified(vtkObject* caller)
{
  Q_D(qSlicerAstroVOSamp);
  vtkMRMLNode* points = vtkMRMLNode::SafeDownCast(caller);
  if (!points || !points->GetID() || d->Applying)
    {
    return;
    }
  d->PendingSelections.insert(QString::fromUtf8(points->GetID()));
  d->SelectionTimer->start();
}
