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

#ifndef __qSlicerAstroMovieMaker_h
#define __qSlicerAstroMovieMaker_h

// Qt includes
#include <QByteArray>
#include <QObject>
#include <QSize>
#include <QString>

// CTK includes
#include <ctkVTKObject.h>

// STD includes
#include <memory>

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class QProcess;
class QWidget;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// Movies of a view: the channels (the slices) of the data in a slice view,
/// a path of the camera around the data in a 3D view (it ends where it starts).
///
/// A frame is a figure of the view (qSlicerAstroFigureMaker::renderView): the
/// axes, the beam and the colour bar of the view are in the movie. One frame is
/// drawn in each turn of the event loop, so the application can be used
/// meanwhile. Each frame has its own slice or angle from the start of the
/// movie: a slow computer, or a user that moves the view, do not change it. The
/// view is at the end as it was.
///
/// MP4 (H.264) and GIF are written by FFmpeg, a program that is not part of
/// SlicerAstro (findFFmpeg()): it gets the frames while they are drawn. Without
/// it: a folder with a PNG file for each frame.
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroMovieMaker : public QObject
{
  Q_OBJECT
  QVTK_OBJECT
  /// "mp4", "gif" or "png" (a folder of images)
  Q_PROPERTY(QString format READ format WRITE setFormat)
  /// Width in pixels (0: as on the screen)
  Q_PROPERTY(int width READ width WRITE setWidth)
  /// Slices shown in a second
  Q_PROPERTY(double slicesPerSecond READ slicesPerSecond WRITE setSlicesPerSecond)
  /// First and last slice, from 0 (-1: the first or the last of the data)
  Q_PROPERTY(int firstSlice READ firstSlice WRITE setFirstSlice)
  Q_PROPERTY(int lastSlice READ lastSlice WRITE setLastSlice)
  /// Seconds of the path of the camera
  Q_PROPERTY(double cameraDuration READ cameraDuration WRITE setCameraDuration)
  /// Frames in a second of the path of the camera, 10-60 (a GIF has at most 50)
  Q_PROPERTY(double cameraFrameRate READ cameraFrameRate WRITE setCameraFrameRate)
  /// The path of the camera, from the view as it is now: "horizontal" (one turn
  /// around the vertical direction of the view), "vertical" (one turn around
  /// the horizontal direction) or "cinematic" (a turn from above and from
  /// below, then a close-up)
  Q_PROPERTY(QString cameraPath READ cameraPath WRITE setCameraPath)
  Q_PROPERTY(bool running READ isRunning)

public:
  typedef QObject Superclass;
  explicit qSlicerAstroMovieMaker(QObject* parent = nullptr);
  ~qSlicerAstroMovieMaker() override;

  QString format() const;
  int width() const;
  double slicesPerSecond() const;
  int firstSlice() const;
  int lastSlice() const;
  double cameraDuration() const;
  double cameraFrameRate() const;
  QString cameraPath() const;
  bool isRunning() const;

  /// The FFmpeg program: the one of the settings, the one of the system, the
  /// one of the Screen Capture module of Slicer, or the one of the Python
  /// package imageio-ffmpeg (empty: none)
  Q_INVOKABLE static QString findFFmpeg();
  /// The program chosen by the user (empty: found by findFFmpeg())
  Q_INVOKABLE static QString chosenFFmpeg();
  Q_INVOKABLE static void setChosenFFmpeg(const QString& path);

  /// Seconds that suit a path of the camera
  Q_INVOKABLE static double suggestedDuration(const QString& cameraPath);

  /// Number of slices of the data along the axis of a slice view (0: none)
  Q_INVOKABLE static int numberOfSlices(QWidget* view);
  /// Number of frames of the movie of a view with these options (0: no data)
  Q_INVOKABLE int numberOfFrames(QWidget* view) const;
  /// Size of its frames in pixels, even numbers: at most 4096 on a side in an MP4 file, the
  /// most that the players and the encoders of the systems read
  Q_INVOKABLE QSize frameSize(QWidget* view) const;

  /// Start the movie of a view, written in the folder of the figures. Returns
  /// false (and emits failed()) if it cannot start.
  Q_INVOKABLE bool start(QWidget* view);
  /// Process the events until the end of the movie (scripts and tests);
  /// false after the timeout
  Q_INVOKABLE bool waitForFinished(int timeoutMs = 600000);

public slots:
  void setFormat(const QString& format);
  void setWidth(int width);
  void setSlicesPerSecond(double rate);
  void setFirstSlice(int slice);
  void setLastSlice(int slice);
  void setCameraDuration(double seconds);
  void setCameraFrameRate(double rate);
  void setCameraPath(const QString& path);
  /// Stop the movie: nothing is left on the disk
  void cancel();

signals:
  void started(int frames);
  /// Percent of the frames that are drawn
  void progress(int percent);
  /// The movie (the folder of the images) is written
  void finished(const QString& path);
  void failed(const QString& reason);
  void cancelled();

protected slots:
  /// The nodes of the views stay with the values of the new scene
  void onSceneReplaced();
  void onSceneSaved();

private:
  void nextFrame();
  void finishImages();
  /// Call a method later, if this movie is still the one being made
  void later(int milliseconds, void (qSlicerAstroMovieMaker::*method)());
  Q_DISABLE_COPY(qSlicerAstroMovieMaker);
  QProcess* newProcess();
  void startEncoder(const QString& program, const QByteArray& encoders);
  void onEncoderFinished(int exitCode);
  void complete();
  /// The view as it was, the program stopped, incomplete files removed
  void clear();
  void stop(const QString& reason);

  class Private;
  std::unique_ptr<Private> d;
};

#endif
