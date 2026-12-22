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

#ifndef __qSlicerAstroSubCubePage_h
#define __qSlicerAstroSubCubePage_h

#include "qSlicerAstroPage.h"
#include <QScopedPointer>
#include <QVariantMap>

// STD includes
#include <functional>

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class qSlicerAstroSubCubePagePrivate;
class vtkMRMLNode;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// Which part of a FITS file to load, a page in place of the views (no
/// dialog): the whole data or a sub-cube (pixel ranges on the sky and a range
/// of channels, with their velocities), with the memory each takes
/// (qSlicerAstroSubCubeWidget). Shown when the data of a file would take a
/// large part of the memory; the page to open data chooses a part next to
/// the files (qSlicerAstroOpenPage).
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroSubCubePage : public qSlicerAstroPage
{
  Q_OBJECT

public:
  /// Result of ask(): cancelled, the whole data, or the sub-cube
  enum Choice
    {
    Cancelled = 0,
    WholeData,
    SubCube
    };

  explicit qSlicerAstroSubCubePage(QWidget* parent = nullptr);
  ~qSlicerAstroSubCubePage() override;

  /// The file and its image extension (HDU; 0: the first image HDU with
  /// data); the Extension row lists the image extensions of files with several
  Q_INVOKABLE bool setFile(const QString& fileName, int hduNumber = 0);
  /// The chosen extension (HDU number)
  Q_INVOKABLE int hduNumber() const;
  /// Loads the choice (the whole data or the part of the chosen extension) as
  /// a new dataset, made active; returns it (nullptr: cancelled or failed)
  Q_INVOKABLE vtkMRMLNode* load();
  /// Sub-cube (i0, i1, j0, j1, k0, k1; 0-based, inclusive)
  Q_INVOKABLE void setSubExtent(int i0, int i1, int j0, int j1, int k0, int k1);
  Q_INVOKABLE QList<int> subExtent() const;
  /// Bytes of the whole data and of the sub-cube when loaded
  Q_INVOKABLE double wholeBytes() const;
  Q_INVOKABLE double subCubeBytes() const;
  Q_INVOKABLE int choice() const;

  /// Physical memory of the computer (bytes)
  static double physicalMemory();
  /// Bytes of the data of a FITS HDU when loaded (header only; 0 if unknown)
  static double dataBytes(const QString& fileName, int hduNumber = 0);
  /// Asks which extension and part of the file to load (the page, waiting
  /// for the choice): hduNumber (in and out) and subExtent (out); returns
  /// the choice
  static int ask(const QString& fileName, int* hduNumber, QWidget* parent, int subExtent[6]);
  /// Data that would take a large part of the memory (more than
  /// SlicerAstro/LargeDataFraction of the settings, default a quarter): asks
  /// which extension and part to load (ask), set in the properties of the
  /// loading ("hdu", "subExtent"). Not asked if already chosen ("subExtent",
  /// "askLargeData" = false), without a main window and in the tests. False:
  /// the user cancelled the loading.
  static bool askLargeData(QVariantMap& properties);
  /// The image extensions of a file (HDU numbers and "NAME · 134×70×83 ·
  /// Jy/beam" texts), read from the headers and kept until the file changes.
  /// All the data of a file compressed as a whole (.gz) are decompressed to find
  /// its extensions: false if they are not all known yet (numbers and texts: up
  /// to the first image), then they are searched in a worker thread and found is
  /// called with all of them in the GUI thread, if context still exists. The
  /// search is stopped when nobody waits for it.
  static bool findImageExtensions(const QString& fileName, QList<int>& numbers, QStringList& texts, QObject* context,
                                  const std::function<void(const QList<int>&, const QStringList&)>& found);
  /// The application quits: the searches are stopped
  static void stopFindingExtensions();

signals:
  /// The choice is made (Cancelled when the page is closed)
  void chosen(int choice);

protected slots:
  void onWholeClicked();
  void onPartClicked();

protected:
  QScopedPointer<qSlicerAstroSubCubePagePrivate> d_ptr;

private:
  Q_DECLARE_PRIVATE(qSlicerAstroSubCubePage);
  Q_DISABLE_COPY(qSlicerAstroSubCubePage);
};

#endif
