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
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMutex>
#include <QPainter>
#include <QPointer>
#include <QProcess>
#include <QSemaphore>
#include <QSettings>
#include <QStandardPaths>
#include <QThreadPool>
#include <QTimer>
#include <QWidget>

// Slicer includes
#include <qMRMLSliceView.h>
#include <qMRMLThreeDView.h>
#include <qSlicerApplication.h>

// MRML includes
#include <vtkMRMLAbstractViewNode.h>
#include <vtkMRMLCameraNode.h>
#include <vtkMRMLDisplayNode.h>
#include <vtkMRMLDisplayableNode.h>
#include <vtkMRMLScene.h>
#include <vtkMRMLSegmentationNode.h>
#include <vtkMRMLSliceCompositeNode.h>
#include <vtkMRMLSliceNode.h>
#include <vtkMRMLTransformNode.h>
#include <vtkMRMLViewNode.h>
#include <vtkMRMLVolumeNode.h>

// VTK includes
#include <vtkCamera.h>
#include <vtkSegmentation.h>
#include <vtkImageData.h>
#include <vtkMath.h>
#include <vtkMatrix4x4.h>
#include <vtkNew.h>
#include <vtkRenderer.h>
#include <vtkSmartPointer.h>
#include <vtkTransform.h>
#include <vtkWeakPointer.h>

// STD includes
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "qSlicerAstroFigureMaker.h"
#include "qSlicerAstroMovieMaker.h"

namespace
{
const char* FFmpegKey = "SlicerAstro/FFmpeg/Path";
/// The delays of a GIF are in 1/100 s, and the browsers slow down those below 2
const double MaximumGifFrameRate = 50.;
/// Pixels
const double MaximumVideoSide = 4096.;
/// Milliseconds at most for the finest detail of a frame, and in one turn of
/// the event loop
const int RefinementTime = 20000;
const int RefinementTurn = 200;
/// Smallest rate of a file (some players have problems with a few frames per
/// second)
const double MinimumFrameRate = 20.;
/// Frames waiting for FFmpeg or for the disk
const int MaximumPendingFrames = 3;
/// The texts of the 3D axes are drawn as while the camera moves (vtkMRMLAstroThreeDAxesDisplayableManager::
/// GetRecordingAttributeName()). Not saved in a scene
const char* RecordingAttribute = "SlicerAstro.Recording";

//-----------------------------------------------------------------------------
bool IsProgram(const QString& path)
{
  const QFileInfo info(path);
  return !path.isEmpty() && info.isFile() && info.isExecutable();
}

//-----------------------------------------------------------------------------
vtkMRMLVolumeNode* ShownVolume(vtkMRMLSliceNode* sliceNode)
{
  vtkMRMLScene* scene = sliceNode ? sliceNode->GetScene() : nullptr;
  std::vector<vtkMRMLNode*> nodes;
  if (scene)
    {
    scene->GetNodesByClass("vtkMRMLSliceCompositeNode", nodes);
    }
  for (vtkMRMLNode* node : nodes)
    {
    vtkMRMLSliceCompositeNode* composite = vtkMRMLSliceCompositeNode::SafeDownCast(node);
    if (composite->GetLayoutName() && sliceNode->GetLayoutName() &&
        !strcmp(composite->GetLayoutName(), sliceNode->GetLayoutName()))
      {
      const char* id = composite->GetBackgroundVolumeID();
      return vtkMRMLVolumeNode::SafeDownCast(id ? scene->GetNodeByID(id) : nullptr);
      }
    }
  return nullptr;
}

//-----------------------------------------------------------------------------
/// The offsets of a slice view at the slices of its data, along the axis of the
/// data that is the closest to the normal of the view
std::vector<double> SliceOffsets(vtkMRMLSliceNode* sliceNode)
{
  std::vector<double> offsets;
  vtkMRMLVolumeNode* volume = ShownVolume(sliceNode);
  vtkImageData* image = volume ? volume->GetImageData() : nullptr;
  if (!image)
    {
    return offsets;
    }
  double normal[3];
  for (int row = 0; row < 3; row++)
    {
    normal[row] = sliceNode->GetSliceToRAS()->GetElement(row, 2);
    }
  vtkMath::Normalize(normal);
  vtkNew<vtkMatrix4x4> ijkToRAS;
  volume->GetIJKToRASMatrix(ijkToRAS);
  vtkNew<vtkMatrix4x4> parentToWorld;
  if (volume->GetParentTransformNode())
    {
    volume->GetParentTransformNode()->GetMatrixTransformToWorld(parentToWorld);
    }
  vtkNew<vtkMatrix4x4> ijkToWorld;
  vtkMatrix4x4::Multiply4x4(parentToWorld, ijkToRAS, ijkToWorld);
  int axis = 0;
  double best = -1.;
  for (int column = 0; column < 3; column++)
    {
    double direction[3] = {ijkToWorld->GetElement(0, column), ijkToWorld->GetElement(1, column),
                           ijkToWorld->GetElement(2, column)};
    vtkMath::Normalize(direction);
    const double along = std::fabs(vtkMath::Dot(direction, normal));
    if (along > best)
      {
      best = along;
      axis = column;
      }
    }
  const int* dimensions = image->GetDimensions();
  for (int index = 0; index < dimensions[axis]; index++)
    {
    double point[4] = {0.5 * (dimensions[0] - 1), 0.5 * (dimensions[1] - 1), 0.5 * (dimensions[2] - 1), 1.};
    point[axis] = index;
    ijkToWorld->MultiplyPoint(point, point);
    offsets.push_back(vtkMath::Dot(point, normal));
    }
  return offsets;
}

//-----------------------------------------------------------------------------
/// Whether a 3D view shows data: a volume rendering, segments, models, markups
bool ShowsData(vtkMRMLAbstractViewNode* viewNode)
{
  vtkMRMLScene* scene = viewNode ? viewNode->GetScene() : nullptr;
  std::vector<vtkMRMLNode*> nodes;
  if (scene)
    {
    scene->GetNodesByClass("vtkMRMLDisplayableNode", nodes);
    }
  for (vtkMRMLNode* node : nodes)
    {
    vtkMRMLDisplayableNode* data = vtkMRMLDisplayableNode::SafeDownCast(node);
    const bool volume = data->IsA("vtkMRMLVolumeNode");
    vtkMRMLSegmentationNode* mask = vtkMRMLSegmentationNode::SafeDownCast(data);
    if ((!volume && !mask && !data->IsA("vtkMRMLModelNode") && !data->IsA("vtkMRMLMarkupsNode")) ||
        (mask && !(mask->GetSegmentation() && mask->GetSegmentation()->GetNumberOfSegments() > 0)))
      {
      continue;
      }
    for (int index = 0; index < data->GetNumberOfDisplayNodes(); index++)
      {
      vtkMRMLDisplayNode* display = data->GetNthDisplayNode(index);
      if (display && (!volume || display->IsA("vtkMRMLVolumeRenderingDisplayNode")) && display->GetVisibility() &&
          display->GetVisibility3D() && display->GetOpacity() > 0. && display->IsDisplayableInView(viewNode->GetID()))
        {
        return true;
        }
      }
    }
  return false;
}
}

//-----------------------------------------------------------------------------
class qSlicerAstroMovieMaker::Private
{
public:
  /// The images are written by the threads of the application
  struct ImageFiles
    {
    QSemaphore Free{MaximumPendingFrames};
    QMutex Mutex;
    QString Error;
    };

  void setFrame(int frame);
  void restore();
  /// (H.264: even numbers of pixels)
  static QSize evenSize(const QSize& size)
  {
    return QSize(std::max(2, size.width() / 2 * 2), std::max(2, size.height() / 2 * 2));
  }
  bool writeFrame(QImage image);
  QStringList arguments(const QString& target) const;
  void removeOutput();
  void setCamera(double position[3], double up[3], double parallelScale);
  /// The camera at a time of its path (0 to 1): degrees from the start, zoom
  void cameraPose(double time, double& azimuth, double& elevation, double& zoom) const;

  QString Format{"mp4"};
  int Width{1920};
  double SlicesPerSecond{10.};
  int FirstSlice{-1};
  int LastSlice{-1};
  double CameraDuration{12.};
  double CameraFrameRate{30.};
  /// Frames in a second of the movie of a 3D view
  double cameraRate() const
    {
    return this->Format == "gif" ? std::min(this->CameraFrameRate, MaximumGifFrameRate) : this->CameraFrameRate;
    }
  QString CameraPath{"horizontal"};

  qSlicerAstroFigureMaker* Maker{nullptr};
  bool Running{false};
  /// Turns of the event loop asked for before are of an earlier movie
  int Movie{0};
  int Frame{0};
  int Frames{0};
  /// Since the first drawing of this frame (a cube drawn from bricks: again
  /// until it has the finest ones)
  QElapsedTimer FrameTime;
  double Rate{0.};
  QSize Size;
  QString Path;
  /// The file (the folder) until it is complete
  QString PartPath;
  QString Program;
  QString Encoder;
  QPointer<QProcess> Process;
  std::shared_ptr<ImageFiles> Images;

  QPointer<QWidget> View;
  vtkWeakPointer<vtkMRMLAbstractViewNode> ViewNode;
  vtkWeakPointer<vtkMRMLVolumeNode> Volume;
  std::vector<double> Offsets;
  double StartOffset{0.};
  vtkWeakPointer<vtkMRMLCameraNode> CameraNode;
  double Position[3]{0., 0., 0.};
  double FocalPoint[3]{0., 0., 0.};
  double ViewUp[3]{0., 1., 0.};
  double ParallelScale{1.};
  /// Zoom of the close-up of the cinematic path
  double CloseUp{1.};
};

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::Private::setFrame(int frame)
{
  if (vtkMRMLSliceNode* sliceNode = vtkMRMLSliceNode::SafeDownCast(this->ViewNode))
    {
    sliceNode->SetSliceOffset(this->Offsets[frame]);
    return;
    }
  if (!this->CameraNode)
    {
    return;
    }
  // from the start: the camera of the user has no part in it
  double azimuth = 0., elevation = 0., zoom = 1.;
  this->cameraPose(static_cast<double>(frame) / this->Frames, azimuth, elevation, zoom);
  double direction[3], up[3], right[3];
  vtkMath::Subtract(this->FocalPoint, this->Position, direction);
  vtkMath::Cross(direction, this->ViewUp, right);
  vtkMath::Cross(right, direction, up);
  vtkNew<vtkTransform> transform;
  transform->Translate(this->FocalPoint);
  transform->RotateWXYZ(azimuth, up);
  transform->RotateWXYZ(-elevation, right);
  transform->Scale(1. / zoom, 1. / zoom, 1. / zoom);
  transform->Translate(-this->FocalPoint[0], -this->FocalPoint[1], -this->FocalPoint[2]);
  double position[3];
  transform->TransformPoint(this->Position, position);
  transform->TransformVector(this->ViewUp, up);
  vtkMath::Normalize(up);
  this->setCamera(position, up, this->ParallelScale / zoom);
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::Private::setCamera(double position[3], double up[3], double parallelScale)
{
  const int wasModifying = this->CameraNode->StartModify();
  this->CameraNode->SetFocalPoint(this->FocalPoint);
  this->CameraNode->SetPosition(position);
  this->CameraNode->SetViewUp(up);
  this->CameraNode->SetParallelScale(parallelScale);
  this->CameraNode->ResetClippingRange();
  this->CameraNode->EndModify(wasModifying);
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::Private::cameraPose(double time, double& azimuth, double& elevation, double& zoom) const
{
  azimuth = this->CameraPath == "horizontal" ? 360. * time : 0.;
  elevation = this->CameraPath == "vertical" ? 360. * time : 0.;
  zoom = 1.;
  if (this->CameraPath != "cinematic")
    {
    return;
    }
  // from 0 to 1 between two times, without a jerk at the ends
  const auto ease = [time](double begin, double end)
    {
    const double t = std::max(0., std::min(1., (time - begin) / (end - begin)));
    return t * t * (3. - 2. * t);
    };
  // the same at a constant speed, except near the ends
  const auto steady = [time](double begin, double end)
    {
    const double t = std::max(0., std::min(1., (time - begin) / (end - begin)));
    const double part = 0.2;
    const double speed = 1. / (1. - part);
    return t < part ? 0.5 * speed * t * t / part :
      (t > 1. - part ? 1. - 0.5 * speed * (1. - t) * (1. - t) / part : speed * (t - 0.5 * part));
    };
  // most of a turn, seen from above and then from below; closer; the rest of
  // the turn slowly; back
  azimuth = 250. * steady(0., 0.6) + 110. * steady(0.55, 1.);
  elevation = 22. * std::sin(2. * vtkMath::Pi() * ease(0., 0.6)) + 10. * (ease(0.6, 0.75) - ease(0.8, 0.98));
  zoom = 1. + (this->CloseUp - 1.) * (ease(0.45, 0.65) - ease(0.8, 1.));
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::Private::restore()
{
  if (vtkMRMLSliceNode* sliceNode = vtkMRMLSliceNode::SafeDownCast(this->ViewNode))
    {
    sliceNode->SetSliceOffset(this->StartOffset);
    }
  else if (this->CameraNode)
    {
    this->setCamera(this->Position, this->ViewUp, this->ParallelScale);
    }
  if (this->ViewNode)
    {
    this->ViewNode->RemoveAttribute(RecordingAttribute);
    }
  this->ViewNode = nullptr;
  this->CameraNode = nullptr;
  this->Volume = nullptr;
  this->View = nullptr;
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroMovieMaker::Private::arguments(const QString& target) const
{
  QStringList arguments = {"-hide_banner", "-loglevel", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24",
    "-video_size", QString("%1x%2").arg(this->Size.width()).arg(this->Size.height()),
    "-framerate", QString::number(this->Rate, 'f', 4), "-i", "-"};
  if (this->Format == "gif")
    {
    // the best 256 colours of each frame (those of the whole movie: FFmpeg
    // would keep all the frames in the memory, 10 GB for 10 s in 4K)
    arguments << "-filter_complex"
              << "split[a][b];[a]palettegen=stats_mode=single[p];[b][p]paletteuse=new=1:dither=sierra2_4a"
              << "-loop" << "0" << "-f" << "gif";
    }
  else
    {
    arguments << "-r" << QString::number(this->Rate * std::max(1., std::ceil(MinimumFrameRate / this->Rate)), 'f', 4)
              << "-vf" << "scale=out_color_matrix=bt709:out_range=tv:flags=accurate_rnd,format=yuv420p"
              << "-c:v" << this->Encoder;
    if (this->Encoder == "libx264")
      {
      arguments << "-preset" << "medium" << "-crf" << "17";
      }
    else
      {
      // (the encoders of the systems have no constant quality: about 0.15 bits
      // for each pixel)
      arguments << "-b:v" << QString::number(static_cast<qint64>(
        0.15 * this->Size.width() * this->Size.height() * std::max(this->Rate, MinimumFrameRate)));
      }
    arguments << "-colorspace" << "bt709" << "-color_primaries" << "bt709" << "-color_trc" << "bt709"
              << "-color_range" << "tv" << "-movflags" << "+faststart" << "-f" << "mp4";
    }
  return arguments << target;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroMovieMaker::Private::writeFrame(QImage image)
{
  image = image.convertToFormat(QImage::Format_RGB888);
  if (this->Size.isEmpty())
    {
    this->Size = evenSize(image.size());
    }
  if (image.size() != this->Size)
    {
    // one pixel less, or a view that changed its shape meanwhile
    const bool cut = image.width() - this->Size.width() <= 1 && image.width() >= this->Size.width() &&
      image.height() - this->Size.height() <= 1 && image.height() >= this->Size.height();
    QImage frame(this->Size, QImage::Format_RGB888);
    frame.fill(image.pixelColor(0, 0));
    QPainter painter(&frame);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const QSize size = cut ? image.size() : image.size().scaled(this->Size, Qt::KeepAspectRatio);
    const QPoint corner = cut ? QPoint(0, 0) :
      QPoint((this->Size.width() - size.width()) / 2, (this->Size.height() - size.height()) / 2);
    painter.drawImage(QRect(corner, size), image);
    painter.end();
    image = frame;
    }
  if (this->Images)
    {
    std::shared_ptr<ImageFiles> images = this->Images;
    const QString path = QDir(this->PartPath).filePath(QString("frame_%1.png").arg(this->Frame, 5, 10, QChar('0')));
    images->Free.acquire();
    QThreadPool::globalInstance()->start([images, image, path]()
      {
      QFile file(path);
      const bool written = file.open(QIODevice::WriteOnly) && image.save(&file, "PNG", 80) && file.flush();
      if (!written)
        {
        QMutexLocker locker(&images->Mutex);
        images->Error = file.errorString();
        }
      file.close();
      images->Free.release();
      });
    return true;
    }
  if (!this->Process)
    {
    return false;
    }
  const qint64 rowSize = 3 * static_cast<qint64>(image.width());
  for (int row = 0; row < image.height(); row++)
    {
    if (this->Process->write(reinterpret_cast<const char*>(image.constScanLine(row)), rowSize) != rowSize)
      {
      return false;
      }
    }
  return true;
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::Private::removeOutput()
{
  if (this->Images)
    {
    // the images still in the threads, then the folder made for this movie
    this->Images->Free.acquire(MaximumPendingFrames);
    this->Images->Free.release(MaximumPendingFrames);
    // (no path: they are complete, under their name)
    QDir folder(this->PartPath);
    const QStringList names = this->PartPath.isEmpty() ? QStringList() :
      folder.entryList({"frame_*.png"}, QDir::Files);
    for (const QString& name : names)
      {
      folder.remove(name);
      }
    if (!this->PartPath.isEmpty())
      {
      QDir().rmdir(this->PartPath);
      }
    this->Images.reset();
    }
  else if (!this->PartPath.isEmpty())
    {
    QFile::remove(this->PartPath);
    }
  this->PartPath.clear();
}

//-----------------------------------------------------------------------------
qSlicerAstroMovieMaker::qSlicerAstroMovieMaker(QObject* parent)
  : Superclass(parent)
  , d(new Private)
{
  d->Maker = new qSlicerAstroFigureMaker(this);
  d->Maker->setRefinementTime(RefinementTurn);
}

//-----------------------------------------------------------------------------
qSlicerAstroMovieMaker::~qSlicerAstroMovieMaker()
{
  this->blockSignals(true);
  this->cancel();
}

//-----------------------------------------------------------------------------
QString qSlicerAstroMovieMaker::format() const
{
  return d->Format;
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::setFormat(const QString& format)
{
  d->Format = QStringList({"gif", "png"}).contains(format) ? format : QString("mp4");
}

//-----------------------------------------------------------------------------
int qSlicerAstroMovieMaker::width() const
{
  return d->Width;
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::setWidth(int width)
{
  d->Width = std::max(0, std::min(7680, width));
}

//-----------------------------------------------------------------------------
double qSlicerAstroMovieMaker::slicesPerSecond() const
{
  return d->SlicesPerSecond;
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::setSlicesPerSecond(double rate)
{
  d->SlicesPerSecond = std::isfinite(rate) ? std::max(0.5, std::min(60., rate)) : d->SlicesPerSecond;
}

//-----------------------------------------------------------------------------
int qSlicerAstroMovieMaker::firstSlice() const
{
  return d->FirstSlice;
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::setFirstSlice(int slice)
{
  d->FirstSlice = slice;
}

//-----------------------------------------------------------------------------
int qSlicerAstroMovieMaker::lastSlice() const
{
  return d->LastSlice;
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::setLastSlice(int slice)
{
  d->LastSlice = slice;
}

//-----------------------------------------------------------------------------
double qSlicerAstroMovieMaker::cameraDuration() const
{
  return d->CameraDuration;
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::setCameraDuration(double seconds)
{
  d->CameraDuration = std::isfinite(seconds) ? std::max(1., std::min(120., seconds)) : d->CameraDuration;
}

//-----------------------------------------------------------------------------
double qSlicerAstroMovieMaker::cameraFrameRate() const
{
  return d->CameraFrameRate;
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::setCameraFrameRate(double rate)
{
  d->CameraFrameRate = std::isfinite(rate) ? std::max(10., std::min(60., rate)) : d->CameraFrameRate;
}

//-----------------------------------------------------------------------------
double qSlicerAstroMovieMaker::suggestedDuration(const QString& cameraPath)
{
  // about the same speed of the camera, slow enough to look at the data
  return cameraPath == "cinematic" ? 24. : 12.;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroMovieMaker::cameraPath() const
{
  return d->CameraPath;
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::setCameraPath(const QString& path)
{
  d->CameraPath = path == "vertical" || path == "cinematic" ? path : QString("horizontal");
}

//-----------------------------------------------------------------------------
bool qSlicerAstroMovieMaker::isRunning() const
{
  return d->Running;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroMovieMaker::chosenFFmpeg()
{
  return QSettings().value(FFmpegKey).toString();
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::setChosenFFmpeg(const QString& path)
{
  if (path.isEmpty())
    {
    QSettings().remove(FFmpegKey);
    }
  else
    {
    QSettings().setValue(FFmpegKey, path);
    }
}

//-----------------------------------------------------------------------------
QString qSlicerAstroMovieMaker::findFFmpeg()
{
  // (the path of the Screen Capture module may be relative to Slicer)
  const QString captureKey = "General/ffmpegPath";
  const QString capture = QSettings().contains(captureKey) && qSlicerApplication::application() ?
    qSlicerApplication::application()->toSlicerHomeAbsolutePath(QSettings().value(captureKey).toString()) : QString();
  for (const QString& path : {qSlicerAstroMovieMaker::chosenFFmpeg(), QStandardPaths::findExecutable("ffmpeg"),
                              capture})
    {
    if (IsProgram(path))
      {
      return path;
      }
    }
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

//-----------------------------------------------------------------------------
int qSlicerAstroMovieMaker::numberOfSlices(QWidget* view)
{
  qMRMLSliceView* sliceView = qobject_cast<qMRMLSliceView*>(view);
  return sliceView ? static_cast<int>(SliceOffsets(sliceView->mrmlSliceNode()).size()) : 0;
}

//-----------------------------------------------------------------------------
int qSlicerAstroMovieMaker::numberOfFrames(QWidget* view) const
{
  if (qMRMLThreeDView* threeDView = qobject_cast<qMRMLThreeDView*>(view))
    {
    return ShowsData(threeDView->mrmlViewNode()) ?
      static_cast<int>(std::lround(d->CameraDuration * d->cameraRate())) : 0;
    }
  const int slices = qSlicerAstroMovieMaker::numberOfSlices(view);
  const int first = std::max(0, d->FirstSlice);
  const int last = d->LastSlice < 0 ? slices - 1 : std::min(slices - 1, d->LastSlice);
  return std::max(0, last - first + 1);
}

//-----------------------------------------------------------------------------
QSize qSlicerAstroMovieMaker::frameSize(QWidget* view) const
{
  if (!view || view->width() < 1 || view->height() < 1)
    {
    return QSize();
    }
  double width = d->Width > 0 ? d->Width : view->width() * view->devicePixelRatioF();
  const double shape = static_cast<double>(view->height()) / view->width();
  if (d->Format == "mp4")
    {
    width = std::min(width, MaximumVideoSide / std::max(1., shape));
    }
  // (the height is that of the width in even pixels, the one that is drawn)
  width = std::max(2, static_cast<int>(std::lround(width)) / 2 * 2);
  return Private::evenSize(QSize(static_cast<int>(width), static_cast<int>(std::lround(width * shape))));
}

//-----------------------------------------------------------------------------
bool qSlicerAstroMovieMaker::start(QWidget* view)
{
  if (d->Running)
    {
    emit this->failed(tr("A movie is being made."));
    return false;
    }
  qMRMLSliceView* sliceView = qobject_cast<qMRMLSliceView*>(view);
  qMRMLThreeDView* threeDView = qobject_cast<qMRMLThreeDView*>(view);
  vtkMRMLSliceNode* sliceNode = sliceView ? sliceView->mrmlSliceNode() : nullptr;
  vtkMRMLCameraNode* cameraNode = threeDView ? threeDView->cameraNode() : nullptr;
  d->Frames = this->numberOfFrames(view);
  if ((!sliceNode && !cameraNode) || d->Frames < 1)
    {
    emit this->failed(tr("No data in this view."));
    return false;
    }
  const QString program = d->Format == "png" ? QString() : qSlicerAstroMovieMaker::findFFmpeg();
  if (d->Format != "png" && program.isEmpty())
    {
    emit this->failed(tr("FFmpeg is not installed: it writes the MP4 and GIF files."));
    return false;
    }
  const QString path = d->Maker->newPath(d->Maker->figureName(view), d->Format == "png" ? QString() : d->Format);
  if (path.isEmpty())
    {
    emit this->failed(tr("The folder of the figures cannot be created: %1")
      .arg(QDir::toNativeSeparators(d->Maker->directory())));
    return false;
    }

  d->View = view;
  d->Size = QSize();
  d->Frame = 0;
  d->Path = path;
  if (sliceNode)
    {
    d->ViewNode = sliceNode;
    d->Volume = ShownVolume(sliceNode);
    const std::vector<double> offsets = SliceOffsets(sliceNode);
    const auto first = offsets.begin() + std::max(0, d->FirstSlice);
    d->Offsets.assign(first, first + d->Frames);
    d->StartOffset = sliceNode->GetSliceOffset();
    d->Rate = d->SlicesPerSecond;
    }
  else
    {
    d->ViewNode = threeDView->mrmlViewNode();
    d->CameraNode = cameraNode;
    cameraNode->GetPosition(d->Position);
    cameraNode->GetFocalPoint(d->FocalPoint);
    cameraNode->GetViewUp(d->ViewUp);
    d->ParallelScale = cameraNode->GetParallelScale();
    // the close-up stays out of the data
    double bounds[6] = {0., 0., 0., 0., 0., 0.};
    threeDView->renderer()->ComputeVisiblePropBounds(bounds);
    const double radius = vtkMath::AreBoundsInitialized(bounds) ? 0.5 * std::sqrt(
      std::pow(bounds[1] - bounds[0], 2) + std::pow(bounds[3] - bounds[2], 2) + std::pow(bounds[5] - bounds[4], 2)) : 0.;
    const double distance = std::sqrt(vtkMath::Distance2BetweenPoints(d->Position, d->FocalPoint));
    d->CloseUp = radius > 0. ? std::max(1., std::min(2.3, distance / (1.2 * radius))) : 1.;
    d->Rate = d->cameraRate();
    d->ViewNode->SetAttribute(RecordingAttribute, "on");
    }

  // (disconnected here: the end of a movie can be in one of these events)
  this->qvtkDisconnectAll();
  this->qvtkConnect(d->ViewNode->GetScene(), vtkMRMLScene::StartCloseEvent, this, SLOT(onSceneReplaced()));
  this->qvtkConnect(d->ViewNode->GetScene(), vtkMRMLScene::StartImportEvent, this, SLOT(onSceneReplaced()));
  this->qvtkConnect(d->ViewNode->GetScene(), vtkMRMLScene::StartSaveEvent, this, SLOT(onSceneSaved()));

  // under another name until it is complete
  d->PartPath = path + ".part";
  const int movie = ++d->Movie;
  d->Running = true;
  if (program.isEmpty())
    {
    if (!QDir().mkpath(d->PartPath))
      {
      d->PartPath.clear();
      this->stop(tr("The folder of the images cannot be created: %1").arg(QDir::toNativeSeparators(path)));
      return false;
      }
    d->Images = std::make_shared<Private::ImageFiles>();
    this->later(0, &qSlicerAstroMovieMaker::nextFrame);
    }
  else
    {
    // which H.264 encoder this FFmpeg has (not all of them have x264)
    QProcess* probe = this->newProcess();
    QObject::connect(probe, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, probe, program, movie]()
      {
      if (d->Running && d->Movie == movie && probe == d->Process)
        {
        const QByteArray encoders = probe->readAllStandardOutput();
        this->startEncoder(program, encoders);
        }
      });
    probe->start(program, {"-hide_banner", "-encoders"});
    }
  emit this->started(d->Frames);
  return d->Running;
}

//-----------------------------------------------------------------------------
QProcess* qSlicerAstroMovieMaker::newProcess()
{
  if (d->Process)
    {
    // (deleted here, this may be one of its signals)
    d->Process->disconnect(this);
    d->Process->deleteLater();
    }
  QProcess* process = new QProcess(this);
  d->Process = process;
  // a program of the system: not with the libraries of Slicer
  if (qSlicerApplication* application = qSlicerApplication::application())
    {
    process->setProcessEnvironment(application->startupEnvironment());
    }
  QObject::connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error)
    {
    if (d->Running && process == d->Process && error == QProcess::FailedToStart)
      {
      this->stop(tr("FFmpeg cannot be started (%1): %2").arg(process->program(), process->errorString()));
      }
    }, Qt::QueuedConnection);
  return process;
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::startEncoder(const QString& program, const QByteArray& encoders)
{
  if (d->Format == "mp4")
    {
    d->Encoder.clear();
    for (const char* name : {"libx264", "h264_videotoolbox", "libopenh264", "h264_mf", "mpeg4"})
      {
      if (encoders.contains(QByteArray(" ") + name + " "))
        {
        d->Encoder = name;
        break;
        }
      }
    if (d->Encoder.isEmpty())
      {
      this->stop(tr("This FFmpeg cannot write MP4 files: %1").arg(QDir::toNativeSeparators(program)));
      return;
      }
    }
  // (it needs the size of the frames: started with the first one)
  d->Program = program;
  this->nextFrame();
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::onEncoderFinished(int exitCode)
{
  const QString error = QString::fromUtf8(d->Process->readAllStandardError()).trimmed();
  if (exitCode != 0 || d->Process->exitStatus() != QProcess::NormalExit || d->Frame < d->Frames)
    {
    this->stop(tr("FFmpeg stopped: %1").arg(error.isEmpty() ? tr("no reason given") : error.right(300)));
    return;
    }
  this->complete();
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::nextFrame()
{
  if (!d->Running)
    {
    return;
    }
  const bool scene = d->ViewNode && d->ViewNode->GetScene() && !d->ViewNode->GetScene()->IsClosing();
  const bool camera = !d->Offsets.empty() || (d->CameraNode && d->CameraNode->GetScene());
  const bool data = d->Offsets.empty() ? ShowsData(vtkMRMLAbstractViewNode::SafeDownCast(d->ViewNode)) :
    d->Volume && d->Volume->GetScene();
  if (!d->View || !scene || !camera || !data)
    {
    this->stop(tr("The data or the view of the movie were removed."));
    return;
    }
  // the frames before this one first: they stay in the memory
  const qint64 frameSize = 3 * static_cast<qint64>(d->Size.width()) * d->Size.height();
  if (d->Images ? d->Images->Free.available() < 1 :
      (!d->Size.isEmpty() && d->Process && d->Process->bytesToWrite() > (MaximumPendingFrames - 1) * frameSize))
    {
    this->later(5, &qSlicerAstroMovieMaker::nextFrame);
    return;
    }

  if (d->Offsets.empty() && !d->ViewNode->GetAttribute(RecordingAttribute))
    {
    d->ViewNode->SetAttribute(RecordingAttribute, "on");
    }
  d->setFrame(d->Frame);
  const int screenWidth = std::max(1, static_cast<int>(std::lround(d->View->width() * d->View->devicePixelRatioF())));
  const int width = this->frameSize(d->View).width();
  const QImage image = d->Maker->renderView(d->View, width, static_cast<double>(width) / screenWidth);
  if (image.isNull())
    {
    this->stop(tr("The view could not be drawn at this size."));
    return;
    }
  if (!d->FrameTime.isValid())
    {
    d->FrameTime.start();
    }
  if (!d->Maker->isComplete() && d->FrameTime.elapsed() < RefinementTime)
    {
    this->later(0, &qSlicerAstroMovieMaker::nextFrame);
    return;
    }
  d->FrameTime.invalidate();
  if (!d->Images && d->Size.isEmpty())
    {
    d->Size = Private::evenSize(image.size());
    QProcess* encoder = this->newProcess();
    QObject::connect(encoder, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, encoder](int exitCode)
      {
      if (d->Running && encoder == d->Process)
        {
        this->onEncoderFinished(exitCode);
        }
      });
    encoder->start(d->Program, d->arguments(d->PartPath));
    }
  if (!d->writeFrame(image))
    {
    // (the reason comes with the end of the program)
    if (!d->Process || d->Process->state() == QProcess::NotRunning)
      {
      this->stop(tr("The frames cannot be written."));
      }
    return;
    }
  if (d->Images)
    {
    QMutexLocker locker(&d->Images->Mutex);
    const QString error = d->Images->Error;
    locker.unlock();
    if (!error.isEmpty())
      {
      this->stop(tr("The images cannot be written: %1").arg(error));
      return;
      }
    }
  d->Frame++;
  if (d->Frame >= d->Frames)
    {
    // the scene is not needed any more: it may be closed while the file is
    // completed
    d->restore();
    this->qvtkDisconnectAll();
    }
  emit this->progress(static_cast<int>(100. * d->Frame / d->Frames));
  if (!d->Running)
    {
    return;
    }
  if (d->Frame < d->Frames)
    {
    this->later(0, &qSlicerAstroMovieMaker::nextFrame);
    return;
    }
  if (d->Images)
    {
    this->finishImages();
    }
  else
    {
    d->Process->closeWriteChannel();
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::later(int milliseconds, void (qSlicerAstroMovieMaker::*method)())
{
  const int movie = d->Movie;
  QTimer::singleShot(milliseconds, this, [this, movie, method]()
    {
    if (d->Running && d->Movie == movie)
      {
      (this->*method)();
      }
    });
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::onSceneReplaced()
{
  if (!d->Running)
    {
    return;
    }
  if (d->ViewNode)
    {
    d->ViewNode->RemoveAttribute(RecordingAttribute);
    }
  d->ViewNode = nullptr;
  d->CameraNode = nullptr;
  this->stop(tr("The scene was closed or replaced."));
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::onSceneSaved()
{
  // set again for the next frame
  if (d->Running && d->ViewNode)
    {
    d->ViewNode->RemoveAttribute(RecordingAttribute);
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::finishImages()
{
  if (!d->Running || !d->Images)
    {
    return;
    }
  if (d->Images->Free.available() < MaximumPendingFrames)
    {
    this->later(10, &qSlicerAstroMovieMaker::finishImages);
    return;
    }
  if (!d->Images->Error.isEmpty())
    {
    this->stop(tr("The images cannot be written: %1").arg(d->Images->Error));
    return;
    }
  this->complete();
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::complete()
{
  // (a file with this name made meanwhile stays)
  const QFileInfo info(d->Path);
  const QString suffix = info.suffix().isEmpty() || d->Images ? QString() : info.suffix();
  const QString name = d->Images ? info.fileName() : info.completeBaseName();
  const QString path = QFileInfo::exists(d->Path) ? d->Maker->newPath(name, suffix) : d->Path;
  if (path.isEmpty() || !QDir().rename(d->PartPath, path))
    {
    this->stop(tr("The movie cannot be written: %1").arg(QDir::toNativeSeparators(d->Path)));
    return;
    }
  d->PartPath.clear();
  this->clear();
  emit this->finished(path);
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::clear()
{
  d->Running = false;
  d->FrameTime.invalidate();
  d->restore();
  d->Offsets.clear();
  if (d->Process)
    {
    QProcess* process = d->Process;
    d->Process = nullptr;
    process->disconnect(this);
    if (process->state() != QProcess::NotRunning)
      {
      // (the file it writes cannot be removed before its end in Windows)
      process->kill();
      process->waitForFinished(3000);
      }
    process->deleteLater();
    }
  d->removeOutput();
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::stop(const QString& reason)
{
  this->clear();
  emit this->failed(reason);
}

//-----------------------------------------------------------------------------
void qSlicerAstroMovieMaker::cancel()
{
  if (!d->Running)
    {
    return;
    }
  this->clear();
  emit this->cancelled();
}

//-----------------------------------------------------------------------------
bool qSlicerAstroMovieMaker::waitForFinished(int timeoutMs)
{
  QElapsedTimer timer;
  timer.start();
  while (d->Running && timer.elapsed() < timeoutMs)
    {
    QCoreApplication::processEvents(QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents, 50);
    }
  return !d->Running;
}
