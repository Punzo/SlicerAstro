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

#ifndef __qSlicerAstroOpenPage_h
#define __qSlicerAstroOpenPage_h

#include "qSlicerAstroPage.h"

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class qSlicerAstroOpenPagePrivate;
class qSlicerAstroSubCubeWidget;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// Open data from the disk, a page in place of the views (no dialog): the
/// files of a folder that SlicerAstro opens (FITS data cubes and images in
/// all their names, masks, SoFiA catalogues, tar packages, compressed
/// files, pictures) with their kind; they are loaded in the right order:
/// the packages unpacked, then the data, the masks and the catalogues
/// (placed on their data). When one FITS data file is chosen, a panel next
/// to the files chooses its extension and a part of it (pixel and channel
/// ranges): only those voxels are read (qSlicerAstroSubCubeWidget).
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroOpenPage : public qSlicerAstroPage
{
  Q_OBJECT

public:
  explicit qSlicerAstroOpenPage(QWidget* parent = nullptr);
  ~qSlicerAstroOpenPage() override;

  Q_INVOKABLE void setDirectory(const QString& directory);
  Q_INVOKABLE QString directory() const;
  /// The files chosen in the list
  Q_INVOKABLE void setSelectedFiles(const QStringList& paths);
  Q_INVOKABLE QStringList selectedFiles() const;
  /// The files of the folder shown in the list (the kinds SlicerAstro opens)
  Q_INVOKABLE QStringList listedFiles() const;
  /// Open the chosen files (the Open button): one FITS data file as chosen
  /// in the panel of the part (its extension, the part or the whole data),
  /// otherwise as openFiles; the IDs of the nodes loaded
  Q_INVOKABLE QStringList openSelection();
  /// The panel of the part is shown (one FITS data file chosen)
  Q_INVOKABLE bool isPartShown() const;
  /// The extension and the part of the chosen FITS data file
  Q_INVOKABLE qSlicerAstroSubCubeWidget* partWidget() const;
  /// Open files (see loadFiles); the IDs of the nodes loaded, the page
  /// closes when all were loaded (otherwise it says what failed). When the
  /// files are loaded in the background (qSlicerAstroFileLoader::isEnabled)
  /// the page closes at once and no ID is returned.
  Q_INVOKABLE QStringList openFiles(const QStringList& paths);
  /// The message of the last opening (what failed)
  Q_INVOKABLE QString lastMessage() const;
  /// Show what failed in an opening (some: some files were loaded)
  void showProblems(const QStringList& messages, bool some);
  /// The kind of a file by its name: data, mask, catalogue, package,
  /// compressed, picture; empty: not a file SlicerAstro opens
  Q_INVOKABLE QString kindOf(const QString& path) const;

  static QString fileKind(const QString& path);
  /// Load files: tar packages and .bz2 files unpacked (next to them, or in
  /// the temporary folder), then the data, the masks and last the
  /// catalogues (they are placed on their data); the IDs of the nodes
  /// loaded, messages: the files that could not be loaded. packageFiles:
  /// the files of the tar packages are not loaded but given there (the
  /// packages in packages), for the user to choose (qSlicerAstroPackagePage)
  static QStringList loadFiles(const QStringList& paths, QStringList* messages = nullptr,
                               QStringList* packages = nullptr, QStringList* packageFiles = nullptr);
  /// Load files as loadFiles, in the background (qSlicerAstroFileLoader):
  /// returns when they are given to the loader (the number of files), which
  /// has the progress and the errors of each. The first data become active
  /// when they are loaded.
  static int loadFilesInBackground(const QStringList& paths, QStringList* messages = nullptr,
                                   QStringList* packages = nullptr, QStringList* packageFiles = nullptr);
  /// The files of unpacked tar packages (see loadFiles): the user chooses
  /// those to load on a page (qSlicerAstroPackagePage, in the main window),
  /// which shows the messages too; true: the page is shown
  static bool askPackageFiles(const QStringList& packages, const QStringList& files,
                              const QStringList& messages = QStringList());
  /// Show the page in the window of a widget (the main window: in place of
  /// its views); the page (one per window)
  static qSlicerAstroOpenPage* showOpen(QWidget* parent = nullptr);

signals:
  /// Files were opened (loaded in the background: no ID yet)
  void filesOpened(const QStringList& nodeIDs);

protected:
  QScopedPointer<qSlicerAstroOpenPagePrivate> d_ptr;

private:
  Q_DECLARE_PRIVATE(qSlicerAstroOpenPage);
  Q_DISABLE_COPY(qSlicerAstroOpenPage);
};

#endif
