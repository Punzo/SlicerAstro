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

#ifndef __qSlicerAstroFigureMaker_h
#define __qSlicerAstroFigureMaker_h

// Qt includes
#include <QImage>
#include <QObject>
#include <QPointer>
#include <QSize>
#include <QString>
#include <QStringList>

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class QWidget;

/// \brief Figures of the 2D and 3D views, for publications and slides.
///
/// The one implementation used by the camera buttons of the views, the Export
/// panel and the settings of SlicerAstro. A figure is not the picture of the
/// screen made larger: the view is drawn once at the size of the figure, with
/// labels that can be read in print (8 points), in the same call: the view on
/// the screen does not change. The file is compressed and written in the
/// background.
///
/// The options are settings of the application, the same for all the figure
/// makers: optionsChanged() is emitted by all of them.
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroFigureMaker : public QObject
{
  Q_OBJECT
  /// Folder of the figures (default: <home>/SlicerAstro/Figures)
  Q_PROPERTY(QString directory READ directory WRITE setDirectory NOTIFY optionsChanged)
  /// "png" (default), "jpg", "tif", "pdf" or "eps"
  Q_PROPERTY(QString format READ format WRITE setFormat NOTIFY optionsChanged)
  /// Width of the figure in mm: 88 (one column of a journal), 180 (two
  /// columns, default); 0: the pixels of the view on the screen
  Q_PROPERTY(double widthMillimeters READ widthMillimeters WRITE setWidthMillimeters NOTIFY optionsChanged)
  /// Pixels per inch at that width (72 to 1200, default 300)
  Q_PROPERTY(int resolution READ resolution WRITE setResolution NOTIFY optionsChanged)
  /// Quality of the JPEG files (1 to 100, default 95)
  Q_PROPERTY(int quality READ quality WRITE setQuality NOTIFY optionsChanged)
  /// White background and black axes in the figures of the 3D views (default
  /// false: as on the screen)
  Q_PROPERTY(bool whiteBackground READ whiteBackground WRITE setWhiteBackground NOTIFY optionsChanged)

public:
  explicit qSlicerAstroFigureMaker(QObject* parent = nullptr);
  ~qSlicerAstroFigureMaker() override;

  QString directory() const;
  QString format() const;
  double widthMillimeters() const;
  int resolution() const;
  int quality() const;
  bool whiteBackground() const;

  /// Size in pixels of the figure of a view with these options
  Q_INVOKABLE QSize figureSize(QWidget* view) const;

  /// The figure of a view (qMRMLSliceView or qMRMLThreeDView); null if it
  /// cannot be drawn. The width is the one of the options if it is 0.
  /// \param widthPixels width in pixels
  /// \param labelScale size of the labels and lines relative to the screen (0:
  /// readable at the width of the options)
  Q_INVOKABLE QImage renderView(QWidget* view, int widthPixels = 0, double labelScale = 0.);

  /// Whether the last figure drawn has the finest detail of the data: a cube
  /// larger than the memory of the graphics card is drawn from bricks, for
  /// 20 seconds at most
  Q_INVOKABLE bool isComplete() const;
  /// Milliseconds at most for the finest detail of a figure (a movie waits for
  /// it in several turns of the event loop)
  void setRefinementTime(int milliseconds);

  /// The last figure written, at the size of an icon
  Q_INVOKABLE QImage thumbnail() const;

  /// Path of a new file in the folder of the figures (created if needed), not
  /// used by a file nor by a figure being written: a number is added to the
  /// name otherwise. Empty, with failed(), if the folder cannot be created.
  /// \param besides suffixes of the files written beside it, not used either
  Q_INVOKABLE QString newPath(const QString& name, const QString& suffix, const QStringList& besides = QStringList());

  /// Draws the figure of a view and writes it in the background in the folder
  /// of the figures, with a new name (data, view and time). Returns its path
  /// (empty on failure); saved() or failed() tell how the writing ended.
  Q_INVOKABLE QString saveView(QWidget* view);

  /// Writes a figure, in the background, in the format of the extension of the
  /// path (a file with this name is replaced once the new one is complete)
  Q_INVOKABLE void saveImage(const QImage& image, const QString& path);

  /// Files being written
  Q_INVOKABLE int numberOfPendingFiles() const;
  /// Waits for the files being written (at most some milliseconds, -1: no
  /// limit); false if they are not complete
  Q_INVOKABLE bool waitForFiles(int milliseconds = -1);

  /// Name of a new figure of a view, without folder and extension
  Q_INVOKABLE QString figureName(QWidget* view) const;
  /// A text without the characters that names of files cannot have, not too long
  static QString fileName(const QString& text);

  /// Opens the folder of the figures in the file manager (created if needed)
  Q_INVOKABLE void openDirectory();

  /// Writes an image; returns the reason of a failure, empty if it is written.
  /// Can be called from any thread.
  static QString writeImage(const QImage& image, const QString& path, int resolution, int quality);

public slots:
  void setDirectory(const QString& directory);
  void setFormat(const QString& format);
  void setWidthMillimeters(double width);
  void setResolution(int resolution);
  void setQuality(int quality);
  void setWhiteBackground(bool white);

signals:
  void optionsChanged();
  /// A figure is written
  void saved(const QString& path);
  /// A figure could not be written: the reason, to be shown to the user
  void failed(const QString& path, const QString& reason);

private:
  void setOption(const char* key, const QVariant& value);

  int PendingFiles{0};
  bool Complete{true};
  int RefinementTime{20000};
  QImage Thumbnail;
};

#endif
