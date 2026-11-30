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

#ifndef __qSlicerAstroVOBrowser_h
#define __qSlicerAstroVOBrowser_h

// Qt includes
#include <QScopedPointer>
#include <QStringList>
#include <QVariant>
#include <QWidget>

#include "qSlicerAstroVOModuleWidgetsExport.h"

class qSlicerAstroVOBrowserPrivate;
class qSlicerAstroVODatabase;
class qSlicerAstroVOJobManager;
class qSlicerAstroVOServicesPage;

/// \ingroup SlicerAstro_QtModules_AstroVO_Widgets
/// The sky browser: searches of the Virtual Observatory archives (ObsCore
/// tables of TAP services) by object name or coordinates, with filters on
/// the type of data and on the spectral range (e.g. the HI line at a range
/// of velocities). Its own window, as the DICOM browser of 3D Slicer:
/// - the searches (history), kept in the database of the VO folder;
/// - the results of a search as a table or as cards with pictures (the
///   previews of the archives, otherwise the sky at their position);
/// - the details of a result with its products (DataLink): download the
///   data or a cutout (SODA: a circle on the sky, a spectral range);
/// - the retrieved files, imported into the scene on request (they stay in
///   the VO folder; the nodes carry their provenance in the attributes
///   SlicerAstro.VO.*);
/// - the jobs (searches, downloads) with their progress, cancel and retry.
class Q_SLICERASTRO_QTMODULES_ASTROVO_WIDGETS_EXPORT qSlicerAstroVOBrowser : public QWidget
{
  Q_OBJECT
public:
  typedef QWidget Superclass;
  explicit qSlicerAstroVOBrowser(QWidget* parent = nullptr);
  ~qSlicerAstroVOBrowser() override;

  /// The browser of the application (created on first use)
  static qSlicerAstroVOBrowser* instance();

  Q_INVOKABLE qSlicerAstroVODatabase* database() const;
  Q_INVOKABLE qSlicerAstroVOJobManager* jobManager() const;

  /// Folder of the AstroVOLib package of the workers (set by the module)
  static void setPythonPath(const QString& folder);
  static QString pythonPath();

  /// Open the database of a VO folder (empty: the folder of the settings,
  /// again after a change of the settings); false on error
  Q_INVOKABLE bool openDatabase(const QString& directory = QString());

  /// Start a search: target (name or coordinates), radius (arcmin), product
  /// type (cube, image, spectrum or empty), spectral range in metres (both
  /// <= 0: any) and its description. Returns the id of the search (its
  /// results come in as the services answer), -1 on error.
  Q_INVOKABLE int search(const QString& target, double radiusArcmin, const QString& productType = QString("cube"),
                         double emMinimum = -1., double emMaximum = -1., const QString& spectral = QString());
  /// The search shown
  Q_INVOKABLE int currentSearch() const;
  Q_INVOKABLE void showSearch(int id);
  /// The result shown in the details (its products are read if needed)
  Q_INVOKABLE int currentResult() const;
  Q_INVOKABLE void selectResult(int id);
  /// Show a result: its search, the result chosen in the list (and the
  /// cards), scrolled to it
  Q_INVOKABLE void showResult(int id);
  /// The result of a job (downloads, cutouts, products; -1: none)
  Q_INVOKABLE int resultOfJob(int jobId) const;
  /// Results of the search shown, in the order shown
  Q_INVOKABLE QList<int> resultIds() const;

  /// Download a product (DataLink row) of a result; imported into the scene
  /// when done if import. Returns the id of the job.
  Q_INVOKABLE int downloadProduct(int productId, bool import = true);
  /// Download a cutout of the data of a product: circle on the sky (deg),
  /// spectral range (m; both <= 0: whole). Returns the id of the job that
  /// asks the URL of the cutout (the download follows).
  Q_INVOKABLE int downloadCutout(int productId, double ra, double dec, double radius, double emMinimum = -1.,
                                 double emMaximum = -1., bool import = true);
  /// Download the data of a result of an archive that prepares (stages) its
  /// files and needs an account (CASDA), or a cutout of them (radius > 0:
  /// circle on the sky, deg; spectral range in m). Returns the id of the job
  /// that prepares the files (the downloads follow).
  Q_INVOKABLE int downloadStaged(int resultId, double ra = 0., double dec = 0., double radius = -1.,
                                 double emMinimum = -1., double emMaximum = -1., bool import = true);
  /// Make a cutout of a survey cube of the CDS (a result of the survey
  /// service: HiPS3D), built by the worker from the tiles of the survey:
  /// circle on the sky (deg), spectral range (m; both <= 0: the whole
  /// survey). Returns the id of the job.
  Q_INVOKABLE int downloadSurveyCutout(int resultId, double ra, double dec, double radius, double emMinimum = -1.,
                                       double emMaximum = -1., bool import = true);
  /// Import a retrieved file into the scene; the IDs of the nodes loaded
  Q_INVOKABLE QStringList importFile(int fileId);

  /// Accounts of the archives (e.g. CASDA, a CSIRO OPAL account): sign in,
  /// checked by the archive. remember: the password goes to the keyring of
  /// the system; otherwise it is kept for this session only. It is never
  /// written to the settings or the database. Returns the id of the job.
  Q_INVOKABLE int signIn(int serviceId, const QString& username, const QString& password, bool remember = true);
  Q_INVOKABLE void signOut(int serviceId);
  /// The user name of the account of a service (empty: not signed in)
  Q_INVOKABLE QString accountUser(int serviceId) const;
  /// The sign in of the account of a service: a form in its card of the
  /// details (user name, password, remember)
  Q_INVOKABLE void showSignIn(int serviceId);

  /// "table" or "cards"
  Q_INVOKABLE void setResultsView(const QString& view);
  Q_INVOKABLE QString resultsView() const;

  /// The archives (their page in place of the results: list, editor, test)
  Q_INVOKABLE void showArchives(bool show = true);
  Q_INVOKABLE qSlicerAstroVOServicesPage* servicesPage() const;

  /// The browser in another widget (the AstroWorkbench: the area of the
  /// views, as its home page), over it with its size; nullptr: a window of
  /// its own (the default).
  Q_INVOKABLE void setOverlayTarget(QWidget* target);
  Q_INVOKABLE QWidget* overlayTarget() const;

public slots:
  /// Show the window (raised) with the search field in focus; in another
  /// widget (setOverlayTarget), showRequested() lets its owner show it.
  void showBrowser();

signals:
  /// A retrieved file was imported (the IDs of the loaded nodes)
  void fileImported(int fileId, const QStringList& nodeIds);
  /// A search finished (all the services answered or failed)
  void searchFinished(int searchId);
  /// The archive answered a sign in (ok, or the reason)
  void signedIn(int serviceId, bool ok, const QString& message);
  /// showBrowser() while the browser is in another widget: its owner shows
  /// its page (e.g. the Sky page of the AstroWorkbench)
  void showRequested();

protected:
  void closeEvent(QCloseEvent* event) override;
  bool eventFilter(QObject* watched, QEvent* event) override;

  QScopedPointer<qSlicerAstroVOBrowserPrivate> d_ptr;

private:
  Q_DECLARE_PRIVATE(qSlicerAstroVOBrowser);
  Q_DISABLE_COPY(qSlicerAstroVOBrowser);
};

#endif
