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

#ifndef __qSlicerAstroSubCubeWidget_h
#define __qSlicerAstroSubCubeWidget_h

// Qt includes
#include <QScopedPointer>
#include <QVariantMap>
#include <QWidget>

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class qSlicerAstroSubCubeWidgetPrivate;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// Which part of a FITS file to load: the image extension (for files with
/// several, e.g. DATA and STAT of a MUSE cube), the pixel ranges on the sky
/// and the range of channels (with their velocities), with the memory of the
/// whole data and of the part. In the page to open data (next to the files)
/// and in the page shown for large data (qSlicerAstroSubCubePage).
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroSubCubeWidget : public QWidget
{
  Q_OBJECT

public:
  explicit qSlicerAstroSubCubeWidget(QWidget* parent = nullptr);
  ~qSlicerAstroSubCubeWidget() override;

  /// The file and its image extension (HDU; 0: the first image HDU with
  /// data), the whole data chosen; false if its header can not be read. The
  /// other extensions of a file compressed as a whole (.gz) are found in the
  /// background (all its data are decompressed), and listed then
  Q_INVOKABLE bool setFile(const QString& fileName, int hduNumber = 0);
  Q_INVOKABLE QString fileName() const;
  /// The chosen extension (HDU number)
  Q_INVOKABLE int hduNumber() const;
  /// The first image extension of the file (the one loaded by default)
  Q_INVOKABLE int defaultHDUNumber() const;
  /// Sub-cube (i0, i1, j0, j1, k0, k1; 0-based, inclusive)
  Q_INVOKABLE void setSubExtent(int i0, int i1, int j0, int j1, int k0, int k1);
  Q_INVOKABLE QList<int> subExtent() const;
  /// The ranges cover the whole data of the extension
  Q_INVOKABLE bool isWhole() const;
  /// The ranges back to the whole data (the extension is kept)
  Q_INVOKABLE void resetToWhole();
  /// Bytes of the whole data and of the sub-cube when loaded
  Q_INVOKABLE double wholeBytes() const;
  Q_INVOKABLE double subCubeBytes() const;
  /// The properties to load the choice with the reader of AstroVolume
  /// (fileName, hdu, the subExtent when a part; askLargeData false: the
  /// size was shown); whole: the whole data of the extension
  Q_INVOKABLE QVariantMap loadProperties(bool whole = false) const;

  /// "1.5 GB"
  static QString formatBytes(double bytes);

signals:
  /// The extension or the ranges changed
  void changed();

protected slots:
  void updateSummary();
  void onExtensionChanged(int index);

protected:
  bool readDescription(int hduNumber);
  /// The extensions listed, hduNumber the current one (0: the first); the
  /// index of the current one, -1: not in the list
  int setExtensions(const QList<int>& numbers, const QStringList& texts, int hduNumber);

  QScopedPointer<qSlicerAstroSubCubeWidgetPrivate> d_ptr;

private:
  Q_DECLARE_PRIVATE(qSlicerAstroSubCubeWidget);
  Q_DISABLE_COPY(qSlicerAstroSubCubeWidget);
};

#endif
