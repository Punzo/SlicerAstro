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
#include <QApplication>
#include <QColorSpace>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QImageWriter>
#include <QPainter>
#include <QPdfWriter>
#include <QRegularExpression>
#include <QRunnable>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>
#include <QVariant>
#include <QWidget>

// CTK includes
#include <ctkVTKAbstractView.h>

// Slicer includes
#include <qMRMLSliceView.h>
#include <qMRMLThreeDView.h>

// MRML includes
#include <vtkMRMLScene.h>
#include <vtkMRMLSliceCompositeNode.h>
#include <vtkMRMLSliceNode.h>
#include <vtkMRMLViewNode.h>
#include <vtkMRMLVolumeNode.h>
#include "vtkMRMLAstroVolumeNode.h"

// VTK includes
#include <vtkActor.h>
#include <vtkActor2D.h>
#include <vtkAxesActor.h>
#include <vtkCaptionActor2D.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkImageData.h>
#include <vtkNew.h>
#include <vtkOpenGLFramebufferObject.h>
#include <vtkOpenGLGPUVolumeRayCastMapper.h>
#include <vtkOpenGLState.h>
#include <vtkPropCollection.h>
#include <vtkProperty.h>
#include <vtkProperty2D.h>
#include <vtkRenderer.h>
#include <vtkRendererCollection.h>
#include <vtkScalarBarActor.h>
#include <vtkSmartPointer.h>
#include <vtkTextActor.h>
#include <vtkTextProperty.h>
#include <vtkTextureObject.h>
#include <vtkTIFFWriter.h>
#include <vtkUnsignedCharArray.h>
#include <vtkVolume.h>
#include <vtkVolumeCollection.h>

// STD includes
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <vector>

#include "qSlicerAstroFigureMaker.h"
#include "qSlicerAstroViewFrame.h"

namespace
{
const char* DirectoryKey = "SlicerAstro/Figures/Directory";
const char* FormatKey = "SlicerAstro/Figures/Format";
const char* WidthKey = "SlicerAstro/Figures/WidthMillimeters";
const char* ResolutionKey = "SlicerAstro/Figures/Resolution";
const char* QualityKey = "SlicerAstro/Figures/Quality";
const char* WhiteKey = "SlicerAstro/Figures/WhiteBackground";

const double MillimetersPerInch = 25.4;
const double PointsPerInch = 72.;
/// The labels are 12 points on the screen (72 pixels per inch) and 8 in print
const double LabelPointsOnScreen = 12.;
const double LabelPointsInPrint = 8.;
/// Largest side of a figure (less if the graphics card has a smaller limit)
const int MaximumSide = 16384;
/// Pixels of the longest side of the thumbnail of a figure
const int ThumbnailSize = 320;
/// Longest name of the data in the name of a figure (bytes: the file systems
/// have a limit of 255 for the whole name)
const int MaximumNameSize = 150;

//-----------------------------------------------------------------------------
/// All the figure makers: the options are common
std::vector<qSlicerAstroFigureMaker*>& Makers()
{
  static std::vector<qSlicerAstroFigureMaker*> makers;
  return makers;
}

//-----------------------------------------------------------------------------
/// Finer bricks of a cube larger than the graphics card to be drawn by the
/// next render (VTK of SlicerAstroApp only: the VTK of 3D Slicer has none)
template <class Mapper>
auto IsRefinementPending(Mapper* mapper, int) -> decltype(mapper->GetOutOfCoreRefinementPending(), bool())
{
  return mapper->GetOutOfCoreRefinementPending();
}
template <class Mapper>
bool IsRefinementPending(Mapper*, long)
{
  return false;
}

//-----------------------------------------------------------------------------
bool IsRefinementPending(vtkRenderWindow* window)
{
  vtkRendererCollection* renderers = window->GetRenderers();
  vtkCollectionSimpleIterator rendererIt;
  renderers->InitTraversal(rendererIt);
  while (vtkRenderer* renderer = renderers->GetNextRenderer(rendererIt))
    {
    vtkVolumeCollection* volumes = renderer->GetVolumes();
    vtkCollectionSimpleIterator volumeIt;
    volumes->InitTraversal(volumeIt);
    while (vtkVolume* volume = volumes->GetNextVolume(volumeIt))
      {
      vtkOpenGLGPUVolumeRayCastMapper* mapper = vtkOpenGLGPUVolumeRayCastMapper::SafeDownCast(volume->GetMapper());
      if (mapper && volume->GetVisibility() && IsRefinementPending(mapper, 0))
        {
        return true;
        }
      }
    }
  return false;
}

//-----------------------------------------------------------------------------
/// What a view shows for the name of its figure
QString ShownDataName(vtkMRMLAbstractViewNode* viewNode)
{
  vtkMRMLScene* scene = viewNode ? viewNode->GetScene() : nullptr;
  if (!scene)
    {
    return QString();
    }
  vtkMRMLNode* volume = nullptr;
  if (vtkMRMLSliceNode::SafeDownCast(viewNode))
    {
    std::vector<vtkMRMLNode*> nodes;
    scene->GetNodesByClass("vtkMRMLSliceCompositeNode", nodes);
    for (vtkMRMLNode* node : nodes)
      {
      vtkMRMLSliceCompositeNode* composite = vtkMRMLSliceCompositeNode::SafeDownCast(node);
      if (composite && composite->GetLayoutName() && viewNode->GetLayoutName() &&
          !strcmp(composite->GetLayoutName(), viewNode->GetLayoutName()))
        {
        volume = composite->GetBackgroundVolumeID() ? scene->GetNodeByID(composite->GetBackgroundVolumeID()) : nullptr;
        }
      }
    }
  else
    {
    volume = vtkMRMLAstroVolumeNode::GetAxes3DVolume(viewNode);
    }
  return volume && volume->GetName() ? QString::fromUtf8(volume->GetName()) : QString();
}

//-----------------------------------------------------------------------------
QImage ReadPixels(vtkRenderWindow* window)
{
  // (not with vtkWindowToImageFilter: it changes the cameras, that request more
  // renders of the view)
  const int width = window->GetSize()[0], height = window->GetSize()[1];
  vtkNew<vtkUnsignedCharArray> pixels;
  const std::size_t rowSize = 3 * static_cast<std::size_t>(width);
  if (window->GetPixelData(0, 0, width - 1, height - 1, 0, pixels) != VTK_OK ||
      static_cast<std::size_t>(pixels->GetNumberOfValues()) < rowSize * height)
    {
    return QImage();
    }
  QImage image(width, height, QImage::Format_RGB888);
  for (int row = 0; row < height && !image.isNull(); row++)
    {
    const unsigned char* line = pixels->GetPointer(0) + rowSize * (height - 1 - row);
    std::copy(line, line + rowSize, image.scanLine(row));
    }
  return image;
}

//-----------------------------------------------------------------------------
/// The window has the buffers for its size (memory of the graphics card)
bool HasFramebuffer(vtkRenderWindow* window)
{
  vtkOpenGLRenderWindow* openGLWindow = vtkOpenGLRenderWindow::SafeDownCast(window);
  vtkOpenGLFramebufferObject* framebuffer = openGLWindow ? openGLWindow->GetRenderFramebuffer() : nullptr;
  if (!framebuffer || !framebuffer->GetFBOIndex())
    {
    return true;
    }
  vtkOpenGLState* state = openGLWindow->GetState();
  state->PushFramebufferBindings();
  framebuffer->Bind();
  const char* description = nullptr;
  const unsigned int GLFramebuffer = 0x8D40;
  const bool complete = vtkOpenGLFramebufferObject::GetFrameBufferStatus(GLFramebuffer, description);
  state->PopFramebufferBindings();
  return complete;
}

//-----------------------------------------------------------------------------
/// What 3D Slicer draws with a fixed number of pixels (outlines and contours,
/// slice intersections, crosshair) or for the size of the screen (measurements,
/// markers), at the scale of the labels of a figure; and in black what is white
/// on the screen, for a white background. As before when it is deleted.
class FigureStyle
{
public:
  /// Before the change of the size of the window
  FigureStyle(vtkRenderWindow* window, double labelScale)
    : Window(window)
    , LabelScale(labelScale)
  {
    std::copy(window->GetScreenSize(), window->GetScreenSize() + 2, this->ScreenSize);
    this->Stereo = window->GetStereoRender() != 0;
    this->Visit([this](vtkProperty* property)
      {
      this->Properties[property] = {{property->GetLineWidth(), property->GetPointSize()}};
      }, [this](vtkProperty2D* property)
      {
      this->Properties2D[property] = {{property->GetLineWidth(), property->GetPointSize()}};
      });
    if (vtkGenericOpenGLRenderWindow* genericWindow = vtkGenericOpenGLRenderWindow::SafeDownCast(window))
      {
      genericWindow->SetScreenSize(static_cast<int>(std::lround(this->ScreenSize[0] * labelScale)),
                                   static_cast<int>(std::lround(this->ScreenSize[1] * labelScale)));
      }
    if (this->Stereo)
      {
      window->StereoRenderOff();
      }
  }

  /// After the update of the views for the new size, before the render. The
  /// sizes are the ones on the screen times the scale (also for the axes and
  /// the beam of SlicerAstro, that already have it)
  void Apply(bool white)
  {
    for (auto& [property, sizes] : this->Properties)
      {
      property->SetLineWidth(sizes[0] * this->LabelScale);
      property->SetPointSize(sizes[1] * this->LabelScale);
      }
    for (auto& [property, sizes] : this->Properties2D)
      {
      property->SetLineWidth(sizes[0] * this->LabelScale);
      property->SetPointSize(sizes[1] * this->LabelScale);
      }
    this->VisitProps([&](vtkProp* prop)
      {
      if (vtkAxesActor* axes = vtkAxesActor::SafeDownCast(prop))
        {
        // the letters of the orientation marker follow the size of the view and
        // the resolution: once is enough
        for (vtkCaptionActor2D* caption : {axes->GetXAxisCaptionActor2D(), axes->GetYAxisCaptionActor2D(),
                                           axes->GetZAxisCaptionActor2D()})
          {
          vtkTextProperty* text = caption->GetTextActor()->GetTextProperty();
          this->Keep(text);
          text->SetFontSize(std::max(1, static_cast<int>(std::lround(text->GetFontSize() / this->LabelScale))));
          if (white)
            {
            this->Blacken(text);
            this->Blacken(caption->GetCaptionTextProperty());
            }
          }
        }
      else if (vtkScalarBarActor* legend = vtkScalarBarActor::SafeDownCast(prop))
        {
        if (white)
          {
          this->Blacken(legend->GetTitleTextProperty());
          this->Blacken(legend->GetLabelTextProperty());
          }
        }
      });
  }

  ~FigureStyle()
  {
    for (auto& [property, sizes] : this->Properties)
      {
      property->SetLineWidth(sizes[0]);
      property->SetPointSize(sizes[1]);
      }
    for (auto& [property, sizes] : this->Properties2D)
      {
      property->SetLineWidth(sizes[0]);
      property->SetPointSize(sizes[1]);
      }
    for (auto& [property, kept] : this->Texts)
      {
      property->SetFontSize(static_cast<int>(kept[0]));
      property->SetColor(kept[1], kept[2], kept[3]);
      }
    if (vtkGenericOpenGLRenderWindow* window = vtkGenericOpenGLRenderWindow::SafeDownCast(this->Window))
      {
      window->SetScreenSize(this->ScreenSize);
      }
    if (this->Stereo)
      {
      this->Window->StereoRenderOn();
      }
  }

private:
  void VisitProps(const std::function<void(vtkProp*)>& visit)
  {
    vtkRendererCollection* renderers = this->Window->GetRenderers();
    vtkCollectionSimpleIterator rendererIt;
    renderers->InitTraversal(rendererIt);
    while (vtkRenderer* renderer = renderers->GetNextRenderer(rendererIt))
      {
      vtkPropCollection* props = renderer->GetViewProps();
      vtkCollectionSimpleIterator propIt;
      props->InitTraversal(propIt);
      while (vtkProp* prop = props->GetNextProp(propIt))
        {
        visit(prop);
        }
      }
  }

  void Visit(const std::function<void(vtkProperty*)>& visit, const std::function<void(vtkProperty2D*)>& visit2D)
  {
    this->VisitProps([&](vtkProp* prop)
      {
      // (the parts of the assemblies and of the markups too)
      vtkNew<vtkPropCollection> parts;
      prop->GetActors(parts);
      prop->GetActors2D(parts);
      vtkCollectionSimpleIterator partIt;
      parts->InitTraversal(partIt);
      while (vtkProp* part = parts->GetNextProp(partIt))
        {
        if (vtkActor* actor = vtkActor::SafeDownCast(part))
          {
          visit(actor->GetProperty());
          }
        else if (vtkActor2D* actor2D = vtkActor2D::SafeDownCast(part))
          {
          visit2D(actor2D->GetProperty());
          }
        }
      });
  }

  void Keep(vtkTextProperty* property)
  {
    const double* color = property->GetColor();
    this->Texts.emplace(property, std::array<double, 4>{{static_cast<double>(property->GetFontSize()),
                                                        color[0], color[1], color[2]}});
  }

  void Blacken(vtkTextProperty* property)
  {
    this->Keep(property);
    const double* color = property->GetColor();
    if (std::min({color[0], color[1], color[2]}) > 0.6)
      {
      property->SetColor(0., 0., 0.);
      }
  }

  vtkRenderWindow* Window;
  double LabelScale;
  int ScreenSize[2]{0, 0};
  bool Stereo{false};
  std::map<vtkSmartPointer<vtkProperty>, std::array<double, 2>> Properties;
  std::map<vtkSmartPointer<vtkProperty2D>, std::array<double, 2>> Properties2D;
  std::map<vtkSmartPointer<vtkTextProperty>, std::array<double, 4>> Texts;
};

//-----------------------------------------------------------------------------
/// Paths given to figures that are not complete yet, of all the makers
QSet<QString>& ReservedPaths()
{
  static QSet<QString> paths;
  return paths;
}

//-----------------------------------------------------------------------------
/// The folder as the user means it: ~ is the home folder, a relative one is in
/// the home folder (the current folder of the application is anywhere)
QString FullDirectory(const QString& text)
{
  QString directory = QDir::fromNativeSeparators(text.trimmed());
  if (directory.isEmpty())
    {
    return directory;
    }
  if (directory == "~" || directory.startsWith("~/"))
    {
    directory = QDir::homePath() + directory.mid(1);
    }
  return QDir::cleanPath(QDir(QDir::homePath()).absoluteFilePath(directory));
}

//-----------------------------------------------------------------------------
/// Encapsulated PostScript (language level 3) with the exact pixels: Qt has no
/// PostScript any more, and journals still ask for it (LaTeX with dvips)
bool WriteEPS(QIODevice* file, const QImage& input, int resolution)
{
  const QImage image = input.convertToFormat(QImage::Format_RGB888);
  const int width = image.width(), height = image.height();
  const double points[2] = {width * PointsPerInch / resolution, height * PointsPerInch / resolution};
  // the rows, each as the difference from the pixel at the left (a filter of
  // PNG, that the PostScript interpreters know): half the size or less
  const std::size_t rowSize = 3 * static_cast<std::size_t>(width);
  QByteArray rows;
  rows.resize(static_cast<qsizetype>((rowSize + 1) * height));
  unsigned char* out = reinterpret_cast<unsigned char*>(rows.data());
  for (int row = 0; row < height; row++)
    {
    const unsigned char* line = image.constScanLine(row);
    *out++ = 1;
    for (std::size_t byte = 0; byte < rowSize; byte++)
      {
      *out++ = static_cast<unsigned char>(line[byte] - (byte < 3 ? 0 : line[byte - 3]));
      }
    }
  // (qCompress: the size in 4 bytes, then a zlib stream)
  const QByteArray data = qCompress(rows, 6);
  rows.clear();
  if (data.size() < 5)
    {
    return false;
    }
  const QByteArray header = QString(
    "%!PS-Adobe-3.0 EPSF-3.0\n"
    "%%Creator: SlicerAstro\n"
    "%%BoundingBox: 0 0 @1 @2\n"
    "%%HiResBoundingBox: 0 0 @3 @4\n"
    "%%LanguageLevel: 3\n"
    "%%DocumentData: Clean7Bit\n"
    "%%Pages: 1\n"
    "%%EndComments\n"
    "%%Page: 1 1\n"
    "gsave\n"
    "@3 @4 scale\n"
    "/DeviceRGB setcolorspace\n"
    "<< /ImageType 1 /Width @5 /Height @6 /BitsPerComponent 8 /Decode [0 1 0 1 0 1]\n"
    "/ImageMatrix [@5 0 0 -@6 0 @6] /DataSource currentfile /ASCII85Decode filter\n"
    "<< /Predictor 15 /Colors 3 /BitsPerComponent 8 /Columns @5 >> /FlateDecode filter >> image\n")
    .replace("@1", QString::number(static_cast<int>(std::ceil(points[0]))))
    .replace("@2", QString::number(static_cast<int>(std::ceil(points[1]))))
    .replace("@3", QString::number(points[0], 'f', 4)).replace("@4", QString::number(points[1], 'f', 4))
    .replace("@5", QString::number(width)).replace("@6", QString::number(height)).toLatin1();
  if (file->write(header) != header.size())
    {
    return false;
    }
  // the data in base 85: 4 bytes in 5 characters
  QByteArray text;
  int column = 0;
  const auto append = [&text, &column](char character)
    {
    // (a line that starts with % is a comment of the document)
    if (column == 0 && character == '%')
      {
      text.append(' ');
      column++;
      }
    text.append(character);
    if (++column >= 100)
      {
      text.append('\n');
      column = 0;
      }
    };
  for (qsizetype position = 4; position < data.size(); position += 4)
    {
    const int bytes = static_cast<int>(std::min<qsizetype>(4, data.size() - position));
    quint32 value = 0;
    for (int byte = 0; byte < 4; byte++)
      {
      value = (value << 8) | (byte < bytes ? static_cast<unsigned char>(data.constData()[position + byte]) : 0u);
      }
    if (value == 0 && bytes == 4)
      {
      append('z');
      continue;
      }
    char characters[5];
    for (int digit = 4; digit >= 0; digit--)
      {
      characters[digit] = static_cast<char>('!' + value % 85);
      value /= 85;
      }
    for (int digit = 0; digit <= bytes; digit++)
      {
      append(characters[digit]);
      }
    if (text.size() > (1 << 20))
      {
      if (file->write(text) != text.size())
        {
        return false;
        }
      text.clear();
      }
    }
  text.append("~>\ngrestore\nshowpage\n%%EOF\n");
  return file->write(text) == text.size();
}
} // end of anonymous namespace

//-----------------------------------------------------------------------------
qSlicerAstroFigureMaker::qSlicerAstroFigureMaker(QObject* parent)
  : QObject(parent)
{
  Makers().push_back(this);
}

//-----------------------------------------------------------------------------
qSlicerAstroFigureMaker::~qSlicerAstroFigureMaker()
{
  std::vector<qSlicerAstroFigureMaker*>& makers = Makers();
  makers.erase(std::remove(makers.begin(), makers.end(), this), makers.end());
}

//-----------------------------------------------------------------------------
QString qSlicerAstroFigureMaker::directory() const
{
  const QString defaultDirectory = QDir(QDir::homePath()).filePath("SlicerAstro/Figures");
  const QString directory = FullDirectory(QSettings().value(DirectoryKey).toString());
  return directory.isEmpty() ? defaultDirectory : directory;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroFigureMaker::format() const
{
  const QString format = QSettings().value(FormatKey, "png").toString();
  return QStringList({"png", "jpg", "tif", "pdf", "eps"}).contains(format) ? format : QString("png");
}

//-----------------------------------------------------------------------------
double qSlicerAstroFigureMaker::widthMillimeters() const
{
  return std::max(0., std::min(1000., QSettings().value(WidthKey, 180.).toDouble()));
}

//-----------------------------------------------------------------------------
int qSlicerAstroFigureMaker::resolution() const
{
  return std::max(72, std::min(1200, QSettings().value(ResolutionKey, 300).toInt()));
}

//-----------------------------------------------------------------------------
int qSlicerAstroFigureMaker::quality() const
{
  return std::max(1, std::min(100, QSettings().value(QualityKey, 95).toInt()));
}

//-----------------------------------------------------------------------------
bool qSlicerAstroFigureMaker::whiteBackground() const
{
  return QSettings().value(WhiteKey, false).toBool();
}

//-----------------------------------------------------------------------------
void qSlicerAstroFigureMaker::setOption(const char* key, const QVariant& value)
{
  QSettings settings;
  if (settings.value(key) == value)
    {
    return;
    }
  settings.setValue(key, value);
  // (a slot may delete a maker)
  std::vector<QPointer<qSlicerAstroFigureMaker>> makers(Makers().begin(), Makers().end());
  for (const QPointer<qSlicerAstroFigureMaker>& maker : makers)
    {
    if (maker)
      {
      emit maker->optionsChanged();
      }
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroFigureMaker::setDirectory(const QString& directory)
{
  this->setOption(DirectoryKey, FullDirectory(directory));
}

//-----------------------------------------------------------------------------
void qSlicerAstroFigureMaker::setFormat(const QString& format)
{
  this->setOption(FormatKey, format);
}

//-----------------------------------------------------------------------------
void qSlicerAstroFigureMaker::setWidthMillimeters(double width)
{
  this->setOption(WidthKey, width);
}

//-----------------------------------------------------------------------------
void qSlicerAstroFigureMaker::setResolution(int resolution)
{
  this->setOption(ResolutionKey, resolution);
}

//-----------------------------------------------------------------------------
void qSlicerAstroFigureMaker::setQuality(int quality)
{
  this->setOption(QualityKey, quality);
}

//-----------------------------------------------------------------------------
void qSlicerAstroFigureMaker::setWhiteBackground(bool white)
{
  this->setOption(WhiteKey, white);
}

//-----------------------------------------------------------------------------
QSize qSlicerAstroFigureMaker::figureSize(QWidget* widget) const
{
  ctkVTKAbstractView* view = qobject_cast<ctkVTKAbstractView*>(widget);
  const int* size = view && view->renderWindow() ? view->renderWindow()->GetSize() : nullptr;
  if (!size || size[0] < 1 || size[1] < 1)
    {
    return QSize();
    }
  const double millimeters = this->widthMillimeters();
  const double width = millimeters > 0. ? millimeters / MillimetersPerInch * this->resolution() : size[0];
  int largest = MaximumSide;
  vtkOpenGLRenderWindow* openGLWindow = vtkOpenGLRenderWindow::SafeDownCast(view->renderWindow());
  if (openGLWindow && openGLWindow->GetInitialized())
    {
    openGLWindow->MakeCurrent();
    const int maximum = vtkTextureObject::GetMaximumTextureSize(openGLWindow);
    largest = maximum > 0 ? std::min(largest, maximum) : largest;
    }
  const double limit = std::min(1., largest / (width * std::max(1., static_cast<double>(size[1]) / size[0])));
  return QSize(std::max(1, static_cast<int>(std::lround(width * limit))),
               std::max(1, static_cast<int>(std::lround(width * limit * size[1] / size[0]))));
}

//-----------------------------------------------------------------------------
QImage qSlicerAstroFigureMaker::renderView(QWidget* widget, int widthPixels, double labelScale)
{
  ctkVTKAbstractView* view = qobject_cast<ctkVTKAbstractView*>(widget);
  qMRMLSliceView* sliceView = qobject_cast<qMRMLSliceView*>(widget);
  qMRMLThreeDView* threeDView = qobject_cast<qMRMLThreeDView*>(widget);
  vtkRenderWindow* window = view ? view->renderWindow() : nullptr;
  QSize size = this->figureSize(widget);
  if (!window || size.isEmpty() || (!sliceView && !threeDView))
    {
    return QImage();
    }
  this->Complete = true;
  const int screenSize[2] = {window->GetSize()[0], window->GetSize()[1]};
  const int screenDPI = window->GetDPI();
  if (widthPixels > 0)
    {
    size = QSize(widthPixels, std::max(1, static_cast<int>(std::lround(
      static_cast<double>(widthPixels) * screenSize[1] / screenSize[0]))));
    }
  const double scale = static_cast<double>(size.width()) / screenSize[0];
  if (labelScale <= 0.)
    {
    // 8 points at the width of the figure; as on the screen without a width
    labelScale = this->widthMillimeters() > 0. ?
      size.width() / (this->widthMillimeters() / MillimetersPerInch * PointsPerInch) * LabelPointsInPrint / LabelPointsOnScreen *
        PointsPerInch / screenDPI : scale;
    }

  // The view at the size of the figure, then again as it is on the screen:
  // the widget is not painted in between, and the changes below draw nothing.
  const bool wasRenderEnabled = view->renderEnabled();
  view->setRenderEnabled(false);
  auto style = std::make_unique<FigureStyle>(window, labelScale);
  window->SetDPI(std::max(1, static_cast<int>(std::lround(screenDPI * labelScale))));
  window->SetSize(size.width(), size.height());
  vtkMRMLSliceNode* sliceNode = sliceView ? sliceView->mrmlSliceNode() : nullptr;
  int sliceDimensions[3] = {0, 0, 0};
  double fieldOfView[3] = {0., 0., 0.};
  if (sliceNode)
    {
    sliceNode->GetDimensions(sliceDimensions);
    sliceNode->GetFieldOfView(fieldOfView);
    const int wasModifying = sliceNode->StartModify();
    sliceNode->SetDimensions(size.width(), size.height(), sliceDimensions[2]);
    // the pixels of the figure as those of the view (not square for a dataset
    // expanded to the view, e.g. a PV diagram)
    const double pixelRatio = sliceDimensions[0] > 0 && sliceDimensions[1] > 0 && fieldOfView[0] > 0. ?
      (fieldOfView[1] / sliceDimensions[1]) / (fieldOfView[0] / sliceDimensions[0]) : 1.;
    sliceNode->SetFieldOfView(fieldOfView[0], fieldOfView[0] * size.height() / size.width() * pixelRatio, fieldOfView[2]);
    sliceNode->EndModify(wasModifying);
    }
  vtkMRMLViewNode* viewNode = threeDView ? threeDView->mrmlViewNode() : nullptr;
  double backgrounds[2][3] = {{0., 0., 0.}, {0., 0., 0.}};
  int rulerColor = 0;
  const bool white = viewNode && this->whiteBackground();
  if (white)
    {
    viewNode->GetBackgroundColor(backgrounds[0]);
    viewNode->GetBackgroundColor2(backgrounds[1]);
    rulerColor = viewNode->GetRulerColor();
    const int wasModifying = viewNode->StartModify();
    viewNode->SetBackgroundColor(1., 1., 1.);
    viewNode->SetBackgroundColor2(1., 1., 1.);
    viewNode->SetRulerColor(vtkMRMLAbstractViewNode::RulerColorBlack);
    viewNode->EndModify(wasModifying);
    }

  style->Apply(white);
  QElapsedTimer timer;
  timer.start();
  window->Render();
  // (a cube drawn from bricks: the finest ones follow in the next renders)
  while (IsRefinementPending(window) && timer.elapsed() < this->RefinementTime)
    {
    window->Render();
    }
  this->Complete = !IsRefinementPending(window);
  QImage image = HasFramebuffer(window) ? ReadPixels(window) : QImage();
  if (!image.isNull())
    {
    // the width in print, and the colours of the screens (read by the
    // programs that manage the colours)
    const double pixelsPerInch = this->widthMillimeters() > 0. ?
      image.width() / (this->widthMillimeters() / MillimetersPerInch) : 96. * view->devicePixelRatioF();
    image.setDotsPerMeterX(static_cast<int>(std::lround(pixelsPerInch / MillimetersPerInch * 1000.)));
    image.setDotsPerMeterY(image.dotsPerMeterX());
    image.setColorSpace(QColorSpace(QColorSpace::SRgb));
    }

  if (white)
    {
    const int wasModifying = viewNode->StartModify();
    viewNode->SetBackgroundColor(backgrounds[0]);
    viewNode->SetBackgroundColor2(backgrounds[1]);
    viewNode->SetRulerColor(rulerColor);
    viewNode->EndModify(wasModifying);
    }
  window->SetDPI(screenDPI);
  window->SetSize(screenSize[0], screenSize[1]);
  if (sliceNode)
    {
    const int wasModifying = sliceNode->StartModify();
    sliceNode->SetDimensions(sliceDimensions[0], sliceDimensions[1], sliceDimensions[2]);
    sliceNode->SetFieldOfView(fieldOfView[0], fieldOfView[1], fieldOfView[2]);
    sliceNode->EndModify(wasModifying);
    }
  style.reset();
  window->Render();
  view->setRenderEnabled(wasRenderEnabled);

  // the compass, drawn over the view by its frame
  for (QWidget* parent = view->parentWidget(); parent && !image.isNull(); parent = parent->parentWidget())
    {
    bool found = false;
    for (qSlicerAstroViewFrame* frame : parent->findChildren<qSlicerAstroViewFrame*>())
      {
      if (frame->view() == view)
        {
        QPainter painter(&image);
        // (the frame is drawn in the units of the widgets)
        const double ratio = view->devicePixelRatioF();
        frame->paintCompass(painter, QRectF(QPointF(0., 0.), QSizeF(image.size())), labelScale * ratio);
        found = true;
        }
      }
    if (found)
      {
      break;
      }
    }
  return image;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroFigureMaker::figureName(QWidget* widget) const
{
  qMRMLSliceView* sliceView = qobject_cast<qMRMLSliceView*>(widget);
  qMRMLThreeDView* threeDView = qobject_cast<qMRMLThreeDView*>(widget);
  vtkMRMLAbstractViewNode* viewNode = nullptr;
  QString viewName;
  if (sliceView && sliceView->mrmlSliceNode())
    {
    viewNode = sliceView->mrmlSliceNode();
    viewName = QString::fromStdString(sliceView->mrmlSliceNode()->GetOrientation());
    }
  else if (threeDView)
    {
    viewNode = threeDView->mrmlViewNode();
    viewName = "3D";
    }
  const QString name = qSlicerAstroFigureMaker::fileName(ShownDataName(viewNode));
  return QString("%1_%2_%3").arg(name.isEmpty() ? QString("SlicerAstro") : name,
    viewName.isEmpty() ? QString("view") : viewName, QDateTime::currentDateTime().toString("yyyy-MM-dd_HHmmss"));
}

//-----------------------------------------------------------------------------
QString qSlicerAstroFigureMaker::fileName(const QString& text)
{
  QString name = text;
  // (no characters with a meaning for the file systems)
  name.replace(QRegularExpression("[\\x00-\\x1f<>:\"/\\\\|?*%\\s]+"), "_");
  // (a name that begins with a dot is hidden)
  name.remove(QRegularExpression("^\\.+"));
  while (name.toUtf8().size() > MaximumNameSize)
    {
    // (a character may be a pair)
    name.chop(name.size() > 1 && name.at(name.size() - 1).isLowSurrogate() ? 2 : 1);
    }
  return name;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroFigureMaker::newPath(const QString& name, const QString& suffix, const QStringList& besides)
{
  const QString directory = this->directory();
  if (!QDir().mkpath(directory))
    {
    emit this->failed(directory, tr("The folder of the figures cannot be created: %1")
      .arg(QDir::toNativeSeparators(directory)));
    return QString();
    }
  const QString extension = suffix.isEmpty() ? QString() : "." + suffix;
  const auto isUsed = [&](const QString& base)
    {
    const QString path = QDir(directory).filePath(base + extension);
    return QFileInfo::exists(path) || ReservedPaths().contains(path) ||
      std::any_of(besides.begin(), besides.end(), [&](const QString& beside)
        {
        return QFileInfo::exists(QDir(directory).filePath(base + "." + beside));
        });
    };
  QString base = name;
  for (int number = 2; isUsed(base); number++)
    {
    base = name + "_" + QString::number(number);
    }
  return QDir(directory).filePath(base + extension);
}

//-----------------------------------------------------------------------------
bool qSlicerAstroFigureMaker::isComplete() const
{
  return this->Complete;
}

//-----------------------------------------------------------------------------
void qSlicerAstroFigureMaker::setRefinementTime(int milliseconds)
{
  this->RefinementTime = std::max(0, milliseconds);
}

//-----------------------------------------------------------------------------
QImage qSlicerAstroFigureMaker::thumbnail() const
{
  return this->Thumbnail;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroFigureMaker::saveView(QWidget* view)
{
  const QString path = this->newPath(this->figureName(view), this->format());
  if (path.isEmpty())
    {
    return QString();
    }
  const QImage image = this->renderView(view);
  if (image.isNull())
    {
    emit this->failed(path, tr("The view could not be drawn at this size: choose a smaller width or resolution."));
    return QString();
    }
  this->saveImage(image, path);
  return path;
}

//-----------------------------------------------------------------------------
void qSlicerAstroFigureMaker::saveImage(const QImage& image, const QString& path)
{
  // The resolution written in the file gives its width in print.
  const int resolution = image.dotsPerMeterX() > 0 ?
    std::max(1, static_cast<int>(std::lround(image.dotsPerMeterX() * MillimetersPerInch / 1000.))) : 96;
  const int quality = this->quality();
  this->PendingFiles++;
  // (no other figure gets this path until the file is there)
  ReservedPaths().insert(path);
  QPointer<qSlicerAstroFigureMaker> self(this);
  QThreadPool::globalInstance()->start(QRunnable::create([self, image, path, resolution, quality]()
    {
    const QString reason = qSlicerAstroFigureMaker::writeImage(image, path, resolution, quality);
    // (made here: a figure can have a hundred million pixels)
    const QImage thumbnail = reason.isEmpty() ?
      image.scaled(ThumbnailSize, ThumbnailSize, Qt::KeepAspectRatio, Qt::SmoothTransformation) : QImage();
    if (!qApp)
      {
      return;
      }
    QMetaObject::invokeMethod(qApp, [self, path, reason, thumbnail]()
      {
      ReservedPaths().remove(path);
      if (!self)
        {
        return;
        }
      self->PendingFiles--;
      if (reason.isEmpty())
        {
        self->Thumbnail = thumbnail;
        emit self->saved(path);
        }
      else
        {
        emit self->failed(path, reason);
        }
      }, Qt::QueuedConnection);
    }));
}

//-----------------------------------------------------------------------------
int qSlicerAstroFigureMaker::numberOfPendingFiles() const
{
  return this->PendingFiles;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroFigureMaker::waitForFiles(int milliseconds)
{
  if (this->PendingFiles == 0)
    {
    return true;
    }
  QEventLoop loop;
  const auto check = [this, &loop]()
    {
    if (this->PendingFiles == 0)
      {
      loop.quit();
      }
    };
  QObject::connect(this, &qSlicerAstroFigureMaker::saved, &loop, check);
  QObject::connect(this, &qSlicerAstroFigureMaker::failed, &loop, check);
  if (milliseconds >= 0)
    {
    QTimer::singleShot(milliseconds, &loop, &QEventLoop::quit);
    }
  loop.exec(QEventLoop::ExcludeUserInputEvents);
  return this->PendingFiles == 0;
}

//-----------------------------------------------------------------------------
void qSlicerAstroFigureMaker::openDirectory()
{
  const QString directory = this->directory();
  if (!QDir().mkpath(directory) || !QDesktopServices::openUrl(QUrl::fromLocalFile(directory)))
    {
    emit this->failed(directory, tr("The folder of the figures cannot be opened: %1")
      .arg(QDir::toNativeSeparators(directory)));
    }
}

//-----------------------------------------------------------------------------
QString qSlicerAstroFigureMaker::writeImage(const QImage& input, const QString& path, int resolution, int quality)
{
  const QString suffix = QFileInfo(path).suffix().toLower();
  const QString name = QDir::toNativeSeparators(path);
  if (suffix == "tif" || suffix == "tiff")
    {
    // (the TIFF format is not in the Qt of 3D Slicer)
    const QImage image = input.convertToFormat(QImage::Format_RGB888);
    vtkNew<vtkImageData> pixels;
    pixels->SetDimensions(image.width(), image.height(), 1);
    // (the writer takes the resolution from the size of the pixels in mm)
    pixels->SetSpacing(MillimetersPerInch / resolution, MillimetersPerInch / resolution, 1.);
    pixels->AllocateScalars(VTK_UNSIGNED_CHAR, 3);
    for (int row = 0; row < image.height(); row++)
      {
      std::copy(image.constScanLine(row), image.constScanLine(row) + 3 * static_cast<std::size_t>(image.width()),
                static_cast<unsigned char*>(pixels->GetScalarPointer(0, image.height() - 1 - row, 0)));
      }
    const QString temporary = path + "." + QString::number(QCoreApplication::applicationPid()) + ".part";
    vtkNew<vtkTIFFWriter> writer;
    writer->SetInputData(pixels);
    writer->SetFileName(temporary.toUtf8().constData());
    // (lossless; the TIFF library of VTK has no LZW)
    writer->SetCompressionToPackBits();
    writer->Write();
    if (writer->GetErrorCode() != 0 || !QFileInfo::exists(temporary))
      {
      QFile::remove(temporary);
      return tr("The figure could not be written: %1").arg(name);
      }
    QFile::remove(path);
    return QFile::rename(temporary, path) ? QString() : tr("The figure could not be written: %1").arg(name);
    }

  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly))
    {
    return tr("The figure could not be written: %1 (%2)").arg(name, file.errorString());
    }
  if (suffix == "pdf")
    {
    const QSizeF millimeters(input.width() * MillimetersPerInch / resolution, input.height() * MillimetersPerInch / resolution);
    QPdfWriter writer(&file);
    writer.setCreator("SlicerAstro");
    writer.setResolution(resolution);
    writer.setPageSize(QPageSize(millimeters, QPageSize::Millimeter, QString(), QPageSize::ExactMatch));
    writer.setPageMargins(QMarginsF(0., 0., 0., 0.));
    QPainter painter;
    if (!painter.begin(&writer))
      {
      return tr("The figure could not be written: %1").arg(name);
      }
    // (otherwise the image is compressed as JPEG)
    painter.setRenderHint(QPainter::LosslessImageRendering);
    // to the edges of the page (width() and height() are rounded down to whole
    // pixels: a white line would stay at two sides)
    const QSizeF points(writer.pageLayout().fullRectPoints().size());
    painter.drawImage(QRectF(QPointF(0., 0.), points * (resolution / PointsPerInch)), input);
    if (!painter.end())
      {
      return tr("The figure could not be written: %1").arg(name);
      }
    }
  else if (suffix == "eps")
    {
    if (!WriteEPS(&file, input, resolution))
      {
      return tr("The figure could not be written: %1 (%2)").arg(name, file.errorString());
      }
    }
  else
    {
    QImage image(input);
    image.setDotsPerMeterX(static_cast<int>(std::lround(resolution / MillimetersPerInch * 1000.)));
    image.setDotsPerMeterY(image.dotsPerMeterX());
    QImageWriter writer(&file, suffix == "jpg" || suffix == "jpeg" ? "jpeg" : "png");
    if (writer.format() == "jpeg")
      {
      writer.setQuality(quality);
      writer.setOptimizedWrite(true);
      }
    if (!writer.write(image))
      {
      // (the reason of the file, e.g. a full disk, if it has one)
      return tr("The figure could not be written: %1 (%2)")
        .arg(name, file.error() != QFileDevice::NoError ? file.errorString() : writer.errorString());
      }
    }
  return file.commit() ? QString() : tr("The figure could not be written: %1 (%2)").arg(name, file.errorString());
}
