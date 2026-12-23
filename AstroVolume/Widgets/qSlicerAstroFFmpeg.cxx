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
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QStringList>
#include <QTemporaryDir>

// Slicer includes
#include <qSlicerApplication.h>

#include "qSlicerAstroFFmpeg.h"

namespace
{
const char* ProgramKey = "SlicerAstro/FFmpeg/Path";
/// The version in the Python requirements of SlicerAstroApp
const char* DefaultPackage = "imageio-ffmpeg==0.8.2";
/// and the SHA-256 of its files: nothing else is installed
const char* const DefaultPackageHashes[] = {
  "f9cbd6416cf0238f0e94167d91b3326b22d4588eeae1fd788c2e7cac9fc0c7c5",
  "113f7c0b6ea4bbc67005ddb0d8b63ed27a35b01c13c79ea9c459442f627aa4f3",
  "adc2265a001ea60b92b11898c01e47a4d1f3ff8443d7d5992c8e907dbfe8da92",
  "4749aa8d7c46c0c194373e97d0dba0b8cee66cd1c4fcea84a91ac37d46f79dc1",
  "e969f58f6aff16028943ee3185728a689cb9b74f7d7a43156a7d94318c1ed2cd",
  "c5d528e1daa9c17c71d7a600c31e1a0983ca739a20dd014159b2b7431b0b1ea7",
  "bfff5584740caa1e84375f53d3e7dc2dd12051d5c56e3bc3611c76c6e2300c76",
};
/// The size of its download for this system, in MB
#if defined(Q_OS_WIN)
const int DefaultPackageMegabytes = 39;
#elif defined(Q_OS_MACOS) && defined(Q_PROCESSOR_ARM)
const int DefaultPackageMegabytes = 23;
#elif defined(Q_OS_MACOS)
const int DefaultPackageMegabytes = 27;
#elif defined(Q_PROCESSOR_ARM)
const int DefaultPackageMegabytes = 61;
#else
const int DefaultPackageMegabytes = 68;
#endif

//-----------------------------------------------------------------------------
bool IsProgram(const QString& path)
{
  const QFileInfo info(path);
  return !path.isEmpty() && info.isFile() && info.isExecutable();
}

//-----------------------------------------------------------------------------
QString PythonExecutable()
{
  // on the PATH of the application (as sys.executable of Slicer)
  const QString executable = QStandardPaths::findExecutable("PythonSlicer");
  return executable.isEmpty() ?
    QStandardPaths::findExecutable("PythonSlicer", {QCoreApplication::applicationDirPath(),
                                                    QCoreApplication::applicationDirPath() + "/../bin"}) : executable;
}

//-----------------------------------------------------------------------------
/// The program of the package imageio-ffmpeg in the Python of the application
QString PackageProgram()
{
  qSlicerApplication* application = qSlicerApplication::application();
  if (!application)
    {
    return QString();
    }
  // the packages of the Python of Slicer: lib/Python/Lib in Windows,
  // lib/Python/lib/python3.12 in the other systems
  QStringList libraries = {application->slicerHome() + "/lib/Python/Lib"};
  const QDir versions(application->slicerHome() + "/lib/Python/lib");
  for (const QString& name : versions.entryList({"python3*"}, QDir::Dirs))
    {
    libraries << versions.filePath(name);
    }
  for (const QString& library : libraries)
    {
    const QDir programs(library + "/site-packages/imageio_ffmpeg/binaries");
    for (const QString& name : programs.entryList({"ffmpeg-*"}, QDir::Files))
      {
      if (IsProgram(programs.filePath(name)))
        {
        return programs.filePath(name);
        }
      }
    }
  return QString();
}

} // end of anonymous namespace

//-----------------------------------------------------------------------------
qSlicerAstroFFmpeg* qSlicerAstroFFmpeg::instance()
{
  // (deleted with the application)
  static QPointer<qSlicerAstroFFmpeg> instance;
  if (!instance)
    {
    instance = new qSlicerAstroFFmpeg(QCoreApplication::instance());
    }
  return instance;
}

//-----------------------------------------------------------------------------
qSlicerAstroFFmpeg::qSlicerAstroFFmpeg(QObject* parent)
  : QObject(parent)
  , Package(DefaultPackage)
{
  QObject::connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, [this]()
    {
    if (this->Installation)
      {
      this->Installation->disconnect(this);
      this->Installation->kill();
      this->Installation->waitForFinished(2000);
      }
    });
}

//-----------------------------------------------------------------------------
qSlicerAstroFFmpeg::~qSlicerAstroFFmpeg() = default;

//-----------------------------------------------------------------------------
QString qSlicerAstroFFmpeg::chosenProgram() const
{
  return QSettings().value(ProgramKey).toString();
}

//-----------------------------------------------------------------------------
void qSlicerAstroFFmpeg::setChosenProgram(const QString& path)
{
  if (path == this->chosenProgram())
    {
    return;
    }
  if (path.isEmpty())
    {
    QSettings().remove(ProgramKey);
    }
  else
    {
    QSettings().setValue(ProgramKey, path);
    }
  emit this->changed();
}

//-----------------------------------------------------------------------------
QString qSlicerAstroFFmpeg::program() const
{
  if (!this->SearchEnabled)
    {
    return QString();
    }
  // (the path of the Screen Capture module may be relative to Slicer)
  const QString captureKey = "General/ffmpegPath";
  const QString capture = QSettings().contains(captureKey) && qSlicerApplication::application() ?
    qSlicerApplication::application()->toSlicerHomeAbsolutePath(QSettings().value(captureKey).toString()) : QString();
  // the one of the package before the one of the system: it is known, and has
  // x264 (some systems have an FFmpeg without H.264)
  for (const QString& path : {this->chosenProgram(), PackageProgram(), QStandardPaths::findExecutable("ffmpeg"),
                              capture})
    {
    if (IsProgram(path))
      {
      return path;
      }
    }
  return QString();
}

//-----------------------------------------------------------------------------
int qSlicerAstroFFmpeg::downloadMegabytes()
{
  return DefaultPackageMegabytes;
}

//-----------------------------------------------------------------------------
void qSlicerAstroFFmpeg::install()
{
  if (this->Installation)
    {
    return;
    }
  this->Error.clear();
  const QString python = PythonExecutable();
  if (python.isEmpty())
    {
    this->endInstallation(tr("the Python of the application was not found"));
    return;
    }
  this->Installation = new QProcess(this);
  this->Installation->setProcessChannelMode(QProcess::MergedChannels);
  QObject::connect(this->Installation, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error)
    {
    // (the other errors: also finished())
    if (error == QProcess::FailedToStart)
      {
      this->endInstallation(this->Installation->errorString());
      }
    });
  QObject::connect(this->Installation, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                   [this](int code, QProcess::ExitStatus status)
    {
    if (status == QProcess::NormalExit && code == 0)
      {
      this->endInstallation(QString());
      return;
      }
    // the reason: the last error of pip, otherwise its last line
    QString reason, last;
    const QStringList lines = QString::fromUtf8(this->Installation->readAll()).split('\n');
    for (const QString& line : lines)
      {
      if (line.startsWith("ERROR:"))
        {
        reason = line.mid(6).trimmed();
        }
      last = line.trimmed().isEmpty() ? last : line.trimmed();
      }
    this->endInstallation(!reason.isEmpty() ? reason : (!last.isEmpty() ? last :
      tr("the installer stopped (code %1)").arg(code)));
    });
  // in the Python of the application, where program() looks for it (not in the
  // folder of the user), and never built from its sources
  QStringList arguments = {"-m", "pip", "install", "--disable-pip-version-check", "--no-input", "--no-user",
                           "--only-binary=:all:"};
  if (this->Package == DefaultPackage)
    {
    // (pip takes the hashes from a file only)
    this->Folder.reset(new QTemporaryDir());
    QFile requirements(this->Folder->filePath("requirements.txt"));
    QByteArray requirement = DefaultPackage;
    for (const char* hash : DefaultPackageHashes)
      {
      requirement += QByteArray(" --hash=sha256:") + hash;
      }
    if (!requirements.open(QIODevice::WriteOnly) || requirements.write(requirement + "\n") < 0 || !requirements.flush())
      {
      this->endInstallation(requirements.errorString());
      return;
      }
    requirements.close();
    arguments << "--no-deps" << "--require-hashes" << "-r" << QDir::toNativeSeparators(requirements.fileName());
    }
  else
    {
    arguments << this->Package;
    }
  this->Installation->start(python, arguments);
  emit this->changed();
}

//-----------------------------------------------------------------------------
void qSlicerAstroFFmpeg::endInstallation(const QString& error)
{
  if (this->Installation)
    {
    this->Installation->deleteLater();
    this->Installation = nullptr;
    }
  this->Folder.reset();
  this->Error = error;
  if (error.isEmpty() && this->program().isEmpty())
    {
    this->Error = tr("the program is not in the package");
    }
  emit this->changed();
}

//-----------------------------------------------------------------------------
bool qSlicerAstroFFmpeg::isInstalling() const
{
  return this->Installation != nullptr;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroFFmpeg::installationError() const
{
  return this->Error;
}

//-----------------------------------------------------------------------------
void qSlicerAstroFFmpeg::setSearchEnabled(bool enabled)
{
  this->SearchEnabled = enabled;
  this->Error.clear();
  emit this->changed();
}

//-----------------------------------------------------------------------------
void qSlicerAstroFFmpeg::setPackage(const QString& package)
{
  this->Package = package.isEmpty() ? QString(DefaultPackage) : package;
}
