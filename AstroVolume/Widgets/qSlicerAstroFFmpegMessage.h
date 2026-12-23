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

#ifndef __qSlicerAstroFFmpegMessage_h
#define __qSlicerAstroFFmpegMessage_h

#include "qSlicerAstroMessageWidget.h"

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// \brief Shown only where FFmpeg is missing (qSlicerAstroFFmpeg): what it is
/// for, its licence, and a button that accepts it and installs FFmpeg.
///
/// In the Export panel of the AstroWorkbench and in the settings of
/// SlicerAstro: both show the same state.
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroFFmpegMessage
  : public qSlicerAstroMessageWidget
{
  Q_OBJECT
  Q_PROPERTY(bool wanted READ isWanted WRITE setWanted)
public:
  explicit qSlicerAstroFFmpegMessage(QWidget* parent = nullptr);
  ~qSlicerAstroFFmpegMessage() override;

  /// Whether FFmpeg is needed here now (default: yes); never shown otherwise
  bool isWanted() const;
  void setWanted(bool wanted);

  /// qSlicerAstroFFmpeg, for Python
  Q_INVOKABLE QString program() const;
  Q_INVOKABLE bool isInstalling() const;
  Q_INVOKABLE void setSearchEnabled(bool enabled);
  Q_INVOKABLE void setPackage(const QString& package);

public slots:
  void updateState();

signals:
  /// FFmpeg was installed, chosen or removed
  void programChanged();

private slots:
  void onAction(const QString& name);

private:
  QString Shown;
  bool Wanted{true};
  bool Installing{false};
};

#endif
