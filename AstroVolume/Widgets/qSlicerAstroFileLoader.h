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

#ifndef __qSlicerAstroFileLoader_h
#define __qSlicerAstroFileLoader_h

// Qt includes
#include <QObject>
#include <QScopedPointer>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// STD includes
#include <functional>

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class qSlicerAstroFileLoaderPrivate;
class vtkObject;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// Loads files in the background: the user interface is not blocked while
/// the voxels of FITS data cubes and masks are read.
///
/// The files are loaded one after the other, in the order they are given (a
/// mask or a catalogue after its data). What takes long (reading the voxels,
/// their range, their noise: vtkMRMLAstroFileRead) runs in a worker thread,
/// without the scene. Then the nodes are made in the GUI thread by the usual
/// readers of the application (loadNodes of the IO manager), which find the
/// voxels already read: the nodes are the same as those of a direct loading.
/// Other files (catalogues, scenes, pictures) are loaded in the GUI thread
/// at their turn.
///
/// FITS files are saved in the background too (save): the data are those of
/// the moment of the call. The user can go on: a mask is copied, and the
/// tools of the application make new data instead of changing the voxels of
/// a cube. A script that does change them in place (and calls Modified on
/// their array) makes the saving fail, with a message to save again: the
/// file would have voxels of both states. The files are saved and loaded one
/// after the other in the order asked, so a file being written is never
/// read. An existing file is replaced only when the new one is complete.
///
/// The Workbench shows the jobs (jobs(), jobsChanged(), progressChanged()) as
/// cards in the list of the datasets; the status bar of 3D Slicer, which the
/// Workbench hides, shows them otherwise (qSlicerAstroFileLoaderBar).
///
/// Scripts load as before: slicer.util.loadVolume and loadNodes return when
/// the data are loaded.
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroFileLoader : public QObject
{
  Q_OBJECT
public:
  typedef QObject Superclass;
  explicit qSlicerAstroFileLoader(QObject* parent = nullptr);
  ~qSlicerAstroFileLoader() override;

  /// The loader of the application (property SlicerAstroFileLoader of the
  /// application, for Python)
  static qSlicerAstroFileLoader* instance();

  /// The files opened by the user are loaded in the background: by default
  /// with a main window and not in the tests (which expect the data when the
  /// loading returns); off with SlicerAstro/BackgroundLoading = false in
  /// the settings.
  Q_INVOKABLE bool isEnabled() const;
  Q_INVOKABLE void setEnabled(bool enabled);

  /// Load a file (type and properties: as loadNodes of the IO manager) after
  /// those already given; the number of its job, 0: not loaded (the user
  /// cancelled the question about large data). loaded is called in the GUI
  /// thread with the IDs of the nodes, only when the file is loaded. A data
  /// cube is not made active nor shown in the views (the user may be working on
  /// other data), unless the property "show" is true or loaded does it.
  Q_INVOKABLE int load(const QString& fileType, const QVariantMap& properties);
  int load(const QString& fileType, const QVariantMap& properties,
           const std::function<void(const QStringList&)>& loaded);

  /// Save a data cube or a mask in a FITS file, in the background; the number
  /// of its job, 0: it can not be saved (saveError). Its storage node must
  /// be one of SlicerAstro (vtkSlicerAstroVolumeLogic::PrepareFITSMaskStorage
  /// for the masks). The node is saved, and has the new file name, when
  /// jobFinished is emitted with "done"; if it was modified meanwhile
  /// it is still modified.
  Q_INVOKABLE int save(vtkObject* node, const QString& fileName);
  Q_INVOKABLE QString saveError() const;

  /// The files being loaded or saved, waiting or failed, in their order: id,
  /// name, fileName, save (true: a file being saved), state ("waiting",
  /// "reading", "writing", "cancelling", "adding": to the scene, "failed"),
  /// progress (0 to 1), error
  Q_INVOKABLE QVariantList jobs() const;
  /// Files being loaded or saved, or waiting
  Q_INVOKABLE int runningJobs() const;
  /// Stop the loading of a file (nothing is added to the scene), or remove a
  /// failed one from the list
  Q_INVOKABLE void cancel(int id);
  /// Stop the loading of all the files: the scene is closed. It does not wait
  /// for the worker thread, which does not use the scene (its file is
  /// "cancelling" until it stops). Not when the scene is closed by a file being
  /// loaded (a scene file). The files being saved are not stopped: their data
  /// do not depend on the scene. force: the application quits, it waits until
  /// the worker thread has stopped and the files to save are written.
  Q_INVOKABLE void cancelAll(bool force = false);
  /// Process the events until the files are loaded; false: timeout (scripts
  /// and tests)
  Q_INVOKABLE bool waitForLoads(int timeoutMs = 600000);

signals:
  /// A job is added, removed or its state changed
  void jobsChanged();
  /// Progress of the file being read, 0 to 1
  void progressChanged(int id, double progress);
  /// The end of a job: result "done" (the file is loaded, the IDs of its nodes;
  /// or saved, the ID of its node if it still exists), "failed" (error) or
  /// "cancelled"
  void jobFinished(int id, const QString& result, const QStringList& nodeIDs, const QString& error);

protected slots:
  void poll();

protected:
  QScopedPointer<qSlicerAstroFileLoaderPrivate> d_ptr;

private:
  Q_DECLARE_PRIVATE(qSlicerAstroFileLoader);
  Q_DISABLE_COPY(qSlicerAstroFileLoader);
};

#endif
