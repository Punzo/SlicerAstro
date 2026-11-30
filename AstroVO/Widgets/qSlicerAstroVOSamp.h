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

#ifndef __qSlicerAstroVOSamp_h
#define __qSlicerAstroVOSamp_h

// Qt includes
#include <QObject>
#include <QScopedPointer>
#include <QStringList>
#include <QVariant>

// CTK includes
#include <ctkVTKObject.h>

#include "qSlicerAstroVOModuleWidgetsExport.h"

class qSlicerAstroVOSampPrivate;
class vtkMRMLAstroVolumeNode;
class vtkMRMLNode;
class vtkObject;

/// \ingroup SlicerAstro_QtModules_AstroVO_Widgets
/// SAMP (Simple Application Messaging Protocol of the IVOA): SlicerAstro
/// with TOPCAT, Aladin, DS9, CARTA, Vaex and the other applications of the
/// Virtual Observatory, through a hub.
///
/// The SAMP client is a process (PythonSlicer -m AstroVOLib.samp, pyvo.samp)
/// that runs while SlicerAstro is connected: it starts a hub when none runs
/// and the user connects (the hub stops with it), and it makes the files of
/// the messages local before they come to Slicer. Received:
/// - image.load.fits: the image or cube is loaded as an AstroVolume;
/// - table.load.votable, table.load.fits: the sources of the table (its sky
///   positions, and its velocities or frequencies) are placed on the active
///   AstroVolume as a source catalogue (table and points);
/// - coord.pointAt.sky: the views and the crosshair go to the position;
/// - table.highlight.row, table.select.rowList: the sources of a table that
///   came by SAMP (or was sent by SAMP) are selected, the views go to the
///   highlighted one.
/// Sent: AstroVolumes (image.load.fits), tables and point lists (their sky
/// positions, table.load.votable), the selected sources of those tables
/// (table.highlight.row, table.select.rowList) and, when shared, the
/// position of the crosshair (coord.pointAt.sky).
///
/// While not connected, SlicerAstro connects when a hub starts (its lock
/// file appears; setting SlicerAstro/SAMPAutoConnect, on by default).
class Q_SLICERASTRO_QTMODULES_ASTROVO_WIDGETS_EXPORT qSlicerAstroVOSamp : public QObject
{
  Q_OBJECT
  QVTK_OBJECT
public:
  typedef QObject Superclass;
  explicit qSlicerAstroVOSamp(QObject* parent = nullptr);
  ~qSlicerAstroVOSamp() override;

  /// The SAMP client of the application (created on first use)
  static qSlicerAstroVOSamp* instance();

  /// "disconnected", "connecting" or "connected"
  Q_INVOKABLE QString state() const;
  Q_INVOKABLE bool isConnected() const;
  /// The hub is the one SlicerAstro started (it stops when SlicerAstro
  /// disconnects or quits: the other applications lose it)
  Q_INVOKABLE bool ownsHub() const;
  /// The name of the hub (its lock file) if it gives one
  Q_INVOKABLE QString hubLabel() const;
  /// Why the last connection failed or ended (empty if it did not)
  Q_INVOKABLE QString lastError() const;

  /// Connect to the hub; startHub: start one if none runs
  Q_INVOKABLE void connectToHub(bool startHub = true);
  Q_INVOKABLE void disconnectFromHub();

  /// Connect when a hub runs (its lock file is checked every few seconds
  /// while not connected); off after disconnectFromHub until connectToHub.
  /// Setting SlicerAstro/SAMPAutoConnect, on by default (off when testing).
  Q_INVOKABLE void setAutoConnect(bool autoConnect);
  Q_INVOKABLE bool autoConnect() const;

  /// Lock file of the hub (default: from the variable SAMP_HUB, otherwise
  /// ~/.samp); the tests use one of their own
  Q_INVOKABLE void setHubLockFile(const QString& path);
  Q_INVOKABLE QString hubLockFile() const;
  /// Folder of the files received and sent (default: SAMP in the VO folder)
  Q_INVOKABLE void setDirectory(const QString& directory);
  Q_INVOKABLE QString directory() const;
  /// The Python executable of the client (default: the one of the workers)
  Q_INVOKABLE void setPythonExecutable(const QString& path);

  /// The other applications: maps with id, name, description, icon (URL),
  /// accepts (the message types of SlicerAstro they take)
  Q_INVOKABLE QVariantList clients() const;
  /// The applications that take a message type
  Q_INVOKABLE QVariantList clientsAccepting(const QString& mtype) const;

  /// The message type a node is sent with (image.load.fits for an
  /// AstroVolume, table.load.votable for a table or a point list), empty if
  /// it cannot be sent
  Q_INVOKABLE static QString messageTypeOfNode(vtkMRMLNode* node);
  /// Send a node (by its class: sendVolume, sendTable or sendPoints) to an
  /// application (recipient: its id) or to all those that take it. Returns
  /// the id of the request (requestFinished), -1 on error (lastError).
  Q_INVOKABLE int sendNode(vtkMRMLNode* node, const QString& recipient = QString());
  /// An AstroVolume as a FITS file: its file if it is unchanged, otherwise
  /// written into the folder
  Q_INVOKABLE int sendVolume(vtkMRMLNode* node, const QString& recipient = QString());
  /// A table (its columns; the sources of a catalogue)
  Q_INVOKABLE int sendTable(vtkMRMLNode* node, const QString& recipient = QString());
  /// A point list: label, sky position (ICRS) and spectral position of each
  /// point on the active AstroVolume
  Q_INVOKABLE int sendPoints(vtkMRMLNode* node, const QString& recipient = QString());
  /// A file or URL: image.load.fits, table.load.votable,
  /// spectrum.load.ssa-generic...
  Q_INVOKABLE int sendUrl(const QString& mtype, const QString& url, const QString& name,
                          const QString& recipient = QString());
  /// A table from columns (maps with name, unit, ucd, values)
  Q_INVOKABLE int sendColumns(const QString& name, const QVariantList& columns, const QString& recipient = QString(),
                              const QString& tableId = QString());
  /// coord.pointAt.sky (ICRS degrees)
  Q_INVOKABLE int pointAt(double ra, double dec, const QString& recipient = QString());

  /// Send the position of the crosshair (Shift + mouse move in the views)
  /// on the active AstroVolume (coord.pointAt.sky); setting
  /// SlicerAstro/SAMPShareCrosshair, off by default
  Q_INVOKABLE void setShareCrosshair(bool share);
  Q_INVOKABLE bool shareCrosshair() const;

  /// The last events: maps with time, text, kind (received, sent, info,
  /// error), newest last
  Q_INVOKABLE QVariantList activity() const;

  /// A request: state (running, done, failed), result, message
  Q_INVOKABLE QVariantMap request(int id) const;
  /// Process the events until the state is reached (true) or timeoutMs
  /// (false); for scripts and tests
  Q_INVOKABLE bool waitForState(const QString& state, int timeoutMs = 15000);
  Q_INVOKABLE bool waitForRequest(int id, int timeoutMs = 15000);
  /// Last lines of the error output of the client process (diagnostics)
  Q_INVOKABLE QString processLog() const;

  /// Sky position (ICRS, degrees) of a RAS position on an AstroVolume, and
  /// its spectral world coordinate (spectral: NaN for an image); false
  /// outside its world coordinates
  static bool skyPosition(vtkMRMLAstroVolumeNode* volume, const double ras[3], double sky[2],
                          double* spectral = nullptr);
  /// RAS position of a sky position (ICRS, degrees) on an AstroVolume, in
  /// the channel of the RAS position given in ras; false outside the data
  static bool rasPosition(vtkMRMLAstroVolumeNode* volume, double ra, double dec, double ras[3]);

signals:
  void stateChanged(const QString& state);
  void clientsChanged();
  void activityAdded(const QString& text, const QString& kind);
  /// A message of another application was imported (the IDs of the nodes)
  void messageReceived(const QString& mtype, const QString& senderName, const QStringList& nodeIDs);
  void requestFinished(int id, bool ok, const QVariantMap& result, const QString& message);

protected slots:
  void onCrosshairModified(vtkObject* caller);
  void onPointsModified(vtkObject* caller);

protected:
  QScopedPointer<qSlicerAstroVOSampPrivate> d_ptr;

private:
  Q_DECLARE_PRIVATE(qSlicerAstroVOSamp);
  Q_DISABLE_COPY(qSlicerAstroVOSamp);
};

#endif
