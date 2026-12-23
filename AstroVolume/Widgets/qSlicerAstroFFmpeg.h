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

#ifndef __qSlicerAstroFFmpeg_h
#define __qSlicerAstroFFmpeg_h

// Qt includes
#include <QObject>
#include <QScopedPointer>
#include <QString>

// AstroVolume includes
#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class QProcess;
class QTemporaryDir;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// \brief The FFmpeg program, which writes the MP4 and GIF files of the movies
/// (qSlicerAstroMovieMaker).
///
/// It is a separate program under the GPL-3. SlicerAstroApp comes with it; in
/// 3D Slicer the user installs it (install()) after accepting its licence, see
/// qSlicerAstroFFmpegMessage. Both take it from the Python package
/// imageio-ffmpeg.
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroFFmpeg
  : public QObject
{
  Q_OBJECT
public:
  static qSlicerAstroFFmpeg* instance();
  ~qSlicerAstroFFmpeg() override;

  /// The program: the one chosen by the user, the one of the Python package
  /// imageio-ffmpeg, the one of the system, the one of the Screen Capture
  /// module. Empty if there is none.
  QString program() const;

  /// The program chosen by the user (empty: found by program())
  QString chosenProgram() const;
  void setChosenProgram(const QString& path);

  /// Install the Python package in the Python of the application, in a process
  /// of its own: the application can be used meanwhile
  void install();
  /// The size of what install() downloads for this system, in MB
  static int downloadMegabytes();
  bool isInstalling() const;
  /// Why the last installation failed; empty if it did not
  QString installationError() const;

  /// For the tests: as on a computer without FFmpeg, and the package installed
  void setSearchEnabled(bool enabled);
  void setPackage(const QString& package);

signals:
  /// The program, or the state of the installation
  void changed();

private:
  explicit qSlicerAstroFFmpeg(QObject* parent);
  void endInstallation(const QString& error);

  QProcess* Installation{nullptr};
  QScopedPointer<QTemporaryDir> Folder;
  QString Error;
  QString Package;
  bool SearchEnabled{true};
};

#endif
