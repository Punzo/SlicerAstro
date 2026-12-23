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

// Qt includes
#include <QDesktopServices>
#include <QDir>
#include <QPushButton>
#include <QUrl>

#include "qSlicerAstroFFmpeg.h"
#include "qSlicerAstroFFmpegMessage.h"

//-----------------------------------------------------------------------------
qSlicerAstroFFmpegMessage::qSlicerAstroFFmpegMessage(QWidget* parent)
  : qSlicerAstroMessageWidget(parent)
{
  QObject::connect(this, &qSlicerAstroMessageWidget::actionTriggered, this, &qSlicerAstroFFmpegMessage::onAction);
  QObject::connect(qSlicerAstroFFmpeg::instance(), &qSlicerAstroFFmpeg::changed, this, [this]()
    {
    this->updateState();
    emit this->programChanged();
    });
  this->updateState();
}

//-----------------------------------------------------------------------------
qSlicerAstroFFmpegMessage::~qSlicerAstroFFmpegMessage() = default;

//-----------------------------------------------------------------------------
bool qSlicerAstroFFmpegMessage::isWanted() const
{
  return this->Wanted;
}

//-----------------------------------------------------------------------------
void qSlicerAstroFFmpegMessage::setWanted(bool wanted)
{
  if (wanted != this->Wanted)
    {
    this->Wanted = wanted;
    this->updateState();
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroFFmpegMessage::updateState()
{
  qSlicerAstroFFmpeg* ffmpeg = qSlicerAstroFFmpeg::instance();
  const bool wasInstalling = this->Installing;
  this->Installing = ffmpeg->isInstalling();
  const QString program = ffmpeg->program(), chosen = ffmpeg->chosenProgram();
  QString state;
  if (this->Wanted && !this->Installing && !program.isEmpty() && !chosen.isEmpty() && program != chosen)
    {
    state = "other:" + chosen + "\n" + program;
    }
  else if (this->Wanted)
    {
    state = this->Installing ? "installing" : (!program.isEmpty() ? (wasInstalling ? "installed" : "") :
      (ffmpeg->installationError().isEmpty() ? "missing" : "failed:" + ffmpeg->installationError()));
    }
  // (what was installed stays written until something else changes)
  if (state == this->Shown || (state.isEmpty() && this->Shown == "installed" && this->Wanted))
    {
    return;
    }
  this->Shown = state;
  if (state.isEmpty())
    {
    this->clearMessage();
    return;
    }
  if (state == "installing")
    {
    this->showMessage("info", tr("Installing FFmpeg…"));
    return;
    }
  if (state.startsWith("other:"))
    {
    this->showMessage("warning", tr("%1 is not a program. Used in its place: %2").arg(
      QDir::toNativeSeparators(chosen), QDir::toNativeSeparators(program)));
    return;
    }
  if (state == "installed")
    {
    this->showMessage("success", tr("FFmpeg is installed."));
    return;
    }
  const bool failed = state != "missing";
  this->showMessage(failed ? "error" : "info", failed ?
    tr("FFmpeg was not installed: %1").arg(ffmpeg->installationError()) :
    tr("MP4 and GIF files are written by FFmpeg, a free program that is not on this computer. It is under the "
       "GPL-3 licence: by installing it you accept the licence (%1 MB to download).").arg(qSlicerAstroFFmpeg::downloadMegabytes()));
  this->addAction("install", failed ? tr("Try again") : tr("Accept and install"), true)
    ->setToolTip(tr("Accept the GPL-3 licence of FFmpeg, download it and install it in this application."));
  this->addAction("licence", tr("Read the licence"))
    ->setToolTip(tr("Open the text of the GPL-3 in the web browser."));
}

//-----------------------------------------------------------------------------
void qSlicerAstroFFmpegMessage::onAction(const QString& name)
{
  if (name == "install")
    {
    qSlicerAstroFFmpeg::instance()->install();
    }
  else if (name == "licence")
    {
    QDesktopServices::openUrl(QUrl("https://www.gnu.org/licenses/gpl-3.0.html"));
    }
}

//-----------------------------------------------------------------------------
QString qSlicerAstroFFmpegMessage::program() const
{
  return qSlicerAstroFFmpeg::instance()->program();
}

//-----------------------------------------------------------------------------
bool qSlicerAstroFFmpegMessage::isInstalling() const
{
  return qSlicerAstroFFmpeg::instance()->isInstalling();
}

//-----------------------------------------------------------------------------
void qSlicerAstroFFmpegMessage::setSearchEnabled(bool enabled)
{
  qSlicerAstroFFmpeg::instance()->setSearchEnabled(enabled);
}

//-----------------------------------------------------------------------------
void qSlicerAstroFFmpegMessage::setPackage(const QString& package)
{
  qSlicerAstroFFmpeg::instance()->setPackage(package);
}
