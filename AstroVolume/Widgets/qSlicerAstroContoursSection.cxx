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
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>

// CTK includes
#include <ctkSliderWidget.h>
#include <QPixmap>
#include <QPushButton>
#include <QSignalBlocker>
#include <memory>
#include <QPointer>
#include <QToolButton>
#include <QVBoxLayout>

// VTK includes
#include <vtkCommand.h>
#include <vtkDataArray.h>
#include <vtkDoubleArray.h>
#include <vtkImageData.h>
#include <vtkIntArray.h>
#include <vtkNew.h>
#include <vtkOrientedImageData.h>
#include <vtkPointData.h>
#include <vtkStringArray.h>
#include <vtkSmartPointer.h>
#include <vtkSegmentationConverter.h>
#include <vtkSegmentation.h>
#include <vtkSegment.h>
#include <vtkWeakPointer.h>

// MRML includes
#include <vtkMRMLAstroVolumeDisplayNode.h>
#include <vtkMRMLAstroVolumeNode.h>
#include <vtkMRMLScene.h>
#include <vtkMRMLSegmentationDisplayNode.h>
#include <vtkMRMLSegmentationNode.h>

// Logic includes
#include <vtkSlicerAstroVolumeLogic.h>

// SlicerQt includes
#include <qSlicerAbstractCoreModule.h>
#include <qSlicerApplication.h>
#include <qSlicerModuleManager.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <string>
#include <vector>

#include "qSlicerAstroBackgroundRunner.h"
#include "qSlicerAstroRunButton.h"
#include "qSlicerAstroContoursSection.h"
#include "qSlicerAstroSegmentedButton.h"
#include "qSlicerAstroTheme.h"
#include "qSlicerAstroVolumeModuleWidget.h"

namespace
{
const double ColumnDensityUnit = 1e19;

//----------------------------------------------------------------------------
vtkSlicerAstroVolumeLogic* AstroVolumeLogic()
{
  qSlicerApplication* app = qSlicerApplication::application();
  qSlicerAbstractCoreModule* module = app && app->moduleManager() ? app->moduleManager()->module("AstroVolume") : nullptr;
  return module ? vtkSlicerAstroVolumeLogic::SafeDownCast(module->logic()) : nullptr;
}

//----------------------------------------------------------------------------
QPixmap FamilyStrip(const char* family)
{
  vtkNew<vtkDoubleArray> colors;
  vtkSlicerAstroVolumeLogic::GetContourFamilyColors(family, 5, colors);
  QImage image(50, 12, QImage::Format_ARGB32);
  image.fill(Qt::transparent);
  for (int i = 0; i < 5; i++)
    {
    double rgb[3];
    colors->GetTuple(i, rgb);
    const QRgb colour = QColor::fromRgbF(rgb[0], rgb[1], rgb[2]).rgb();
    for (int x = i * 10; x < i * 10 + 9; x++)
      {
      for (int y = 0; y < 12; y++)
        {
        image.setPixel(x, y, colour);
        }
      }
    }
  return QPixmap::fromImage(image);
}

//----------------------------------------------------------------------------
QToolButton* IconButton(const QString& iconName, const QString& toolTip, const QString& objectName, bool checkable,
                        QWidget* parent)
{
  QToolButton* button = new QToolButton(parent);
  button->setProperty("astroRole", "toolbar");
  button->setIcon(qSlicerAstroTheme::instance()->icon(iconName, "muted"));
  button->setIconSize(QSize(16, 16));
  button->setToolTip(toolTip);
  button->setCheckable(checkable);
  button->setAutoRaise(true);
  button->setObjectName(objectName);
  return button;
}

//----------------------------------------------------------------------------
QLabel* RowLabel(const QString& text, const QString& toolTip, QWidget* parent)
{
  QLabel* label = new QLabel(text, parent);
  label->setProperty("astroRole", "label");
  label->setToolTip(toolTip);
  return label;
}

} // end of anonymous namespace

//-----------------------------------------------------------------------------
class qSlicerAstroContoursSectionPrivate
{
public:
  vtkMRMLAstroVolumeNode* sourceVolume() const;
  vtkMRMLSegmentationNode* contoursNode(bool create) const;

  vtkWeakPointer<vtkMRMLAstroVolumeNode> Volume;
  vtkWeakPointer<vtkMRMLScene> Scene;
  QComboBox* Source{nullptr};
  QLineEdit* Levels{nullptr};
  qSlicerAstroSegmentedButton* Unit{nullptr};
  QLabel* UnitInfo{nullptr};
  QComboBox* Colours{nullptr};
  qSlicerAstroRunButton* DrawButton{nullptr};
  QToolButton* ShowButton{nullptr};
  QToolButton* SmoothButton{nullptr};
  QToolButton* DeleteButton{nullptr};
  QLabel* Status{nullptr};
  QLabel* ChannelLabel{nullptr};
  ctkSliderWidget* Channel{nullptr};
  QLabel* ChannelInfo{nullptr};
  bool isChannelMap() const;
  QWidget* Sources{nullptr};
  QVBoxLayout* SourcesLayout{nullptr};
};

//-----------------------------------------------------------------------------
vtkMRMLAstroVolumeNode* qSlicerAstroContoursSectionPrivate::sourceVolume() const
{
  const QString nodeID = this->Source->currentData().toString();
  vtkMRMLAstroVolumeNode* source = (this->Scene && !nodeID.isEmpty()) ?
    vtkMRMLAstroVolumeNode::SafeDownCast(this->Scene->GetNodeByID(nodeID.toUtf8().constData())) : nullptr;
  return source ? source : this->Volume.GetPointer();
}

//-----------------------------------------------------------------------------
vtkMRMLSegmentationNode* qSlicerAstroContoursSectionPrivate::contoursNode(bool create) const
{
  vtkSlicerAstroVolumeLogic* logic = AstroVolumeLogic();
  return (logic && this->Volume) ? logic->GetContoursSegmentationForVolume(this->Volume, create) : nullptr;
}

//-----------------------------------------------------------------------------
qSlicerAstroContoursSection::qSlicerAstroContoursSection(QWidget* parent)
  : QWidget(parent)
  , d_ptr(new qSlicerAstroContoursSectionPrivate)
{
  Q_D(qSlicerAstroContoursSection);
  this->setObjectName("ContoursSection");
  this->setToolTip(tr("Contour levels drawn over the data in the 2D views."));
  QVBoxLayout* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(8);
  QGridLayout* grid = new QGridLayout();
  grid->setHorizontalSpacing(8);
  grid->setVerticalSpacing(6);

  d->Source = new QComboBox(this);
  d->Source->setObjectName("ContoursSource");
  d->Source->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  d->Source->setMinimumContentsLength(8);
  d->Source->setToolTip(tr("Data of the contours: these data, or other data (e.g. an HI cube or moment-0 map over "
                           "an optical image), reprojected on the sky grid of these data."));
  QObject::connect(d->Source, SIGNAL(currentIndexChanged(int)), this, SLOT(onSourceChanged(int)));
  grid->addWidget(RowLabel(tr("Source"), d->Source->toolTip(), this), 0, 0);
  grid->addWidget(d->Source, 0, 1, 1, 2);

  d->Levels = new QLineEdit("3, 6, 12, 24", this);
  d->Levels->setObjectName("ContoursLevels");
  d->Levels->setToolTip(tr("Contour levels separated by commas, in the unit on the right. A negative level selects "
                           "the values below it."));
  d->Unit = new qSlicerAstroSegmentedButton(this);
  d->Unit->setObjectName("ContoursUnit");
  d->Unit->setToolTip(tr("Unit of the levels."));
  d->Unit->addButton(QString::fromUtf8("σ"), tr("Levels in units of the noise σ of the source."));
  d->Unit->addButton("N_HI", tr("Levels in HI column density, units of 10¹⁹ cm⁻² (HI moment-0 maps with a beam)."));
  d->Unit->addButton(tr("value"), tr("Levels in the units of the source data."));
  QObject::connect(d->Unit, SIGNAL(currentIndexChanged(int)), this, SLOT(onUnitChanged(int)));
  grid->addWidget(RowLabel(tr("Levels"), d->Levels->toolTip(), this), 1, 0);
  grid->addWidget(d->Levels, 1, 1);
  grid->addWidget(d->Unit, 1, 2);
  d->UnitInfo = new QLabel(this);
  d->UnitInfo->setObjectName("ContoursUnitInfo");
  d->UnitInfo->setProperty("astroRole", "monoLabel");
  d->UnitInfo->setToolTip(tr("Noise and unit of the source data."));
  grid->addWidget(d->UnitInfo, 2, 1, 1, 2);

  d->Colours = new QComboBox(this);
  d->Colours->setObjectName("ContoursColours");
  d->Colours->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  d->Colours->setMinimumContentsLength(8);
  d->Colours->setIconSize(QSize(50, 12));
  d->Colours->setToolTip(tr("Colours of the levels, from the lowest to the highest."));
  vtkNew<vtkStringArray> families;
  vtkSlicerAstroVolumeLogic::GetContourColorFamilies(families);
  for (vtkIdType i = 0; i < families->GetNumberOfValues(); i++)
    {
    d->Colours->addItem(QIcon(FamilyStrip(families->GetValue(i).c_str())), QString::fromStdString(families->GetValue(i)));
    }
  grid->addWidget(RowLabel(tr("Colours"), d->Colours->toolTip(), this), 3, 0);
  grid->addWidget(d->Colours, 3, 1, 1, 2);

  // channel map: contours of a cube over a 2D image
  d->Channel = new ctkSliderWidget(this);
  d->Channel->setObjectName("ContoursChannel");
  d->Channel->setDecimals(0);
  d->Channel->setSingleStep(1.);
  d->Channel->setPageStep(1.);
  d->Channel->setToolTip(tr("Channel map: the channel of the cube whose contours are shown over the image (the "
                            "image and the XY views move to it)."));
  QObject::connect(d->Channel, SIGNAL(valueChanged(double)), this, SLOT(setChannel(double)));
  d->ChannelLabel = RowLabel(tr("Channel"), d->Channel->toolTip(), this);
  grid->addWidget(d->ChannelLabel, 4, 0);
  grid->addWidget(d->Channel, 4, 1, 1, 2);
  d->ChannelInfo = new QLabel(this);
  d->ChannelInfo->setObjectName("ContoursChannelInfo");
  d->ChannelInfo->setProperty("astroRole", "monoLabel");
  d->ChannelInfo->setToolTip(tr("Channel of the cube over the image and its velocity."));
  grid->addWidget(d->ChannelInfo, 5, 1, 1, 2);
  grid->setColumnStretch(1, 1);
  layout->addLayout(grid);

  QHBoxLayout* buttons = new QHBoxLayout();
  buttons->setSpacing(4);
  // a run button: the work of the contours (e.g. the reprojection of the
  // data of another grid, the smoothing of the lines) shows its progress and
  // Cancel here
  d->DrawButton = new qSlicerAstroRunButton(this);
  d->DrawButton->setText(tr("Draw contours"));
  d->DrawButton->setObjectName("ContoursDraw");
  d->DrawButton->pushButton()->setIcon(qSlicerAstroTheme::instance()->icon("contour", "on-accent"));
  d->DrawButton->setToolTip(tr("Draw the levels. The contours of the same source are replaced, those of other "
                               "sources are kept."));
  QObject::connect(d->DrawButton, &qSlicerAstroRunButton::clicked, this, [this]() { this->startDrawContours(); });
  buttons->addWidget(d->DrawButton, 1);
  d->ShowButton = IconButton("eye", tr("Show or hide all the contours of the data."), "ContoursShow", true, this);
  d->SmoothButton = IconButton("smoothing", tr("Smooth contour lines (slower) instead of the outlines of the pixels."),
                               "ContoursSmooth", true, this);
  d->DeleteButton = IconButton("trash", tr("Delete all the contours of the data."), "ContoursDelete", false, this);
  QObject::connect(d->ShowButton, SIGNAL(toggled(bool)), this, SLOT(setContoursVisible(bool)));
  // the smoothing reports to the run button of the section
  QObject::connect(d->SmoothButton, &QToolButton::toggled, this, [this](bool smooth)
    {
    Q_D(qSlicerAstroContoursSection);
    d->DrawButton->runAsActive([this, smooth]() { this->setContoursSmooth(smooth); });
    });
  QObject::connect(d->DeleteButton, SIGNAL(clicked()), this, SLOT(deleteContours()));
  buttons->addWidget(d->ShowButton);
  buttons->addWidget(d->SmoothButton);
  buttons->addWidget(d->DeleteButton);
  layout->addLayout(buttons);

  d->Status = new QLabel(this);
  d->Status->setObjectName("ContoursStatus");
  d->Status->setProperty("astroRole", "monoLabel");
  d->Status->setWordWrap(true);
  d->Status->setToolTip(tr("Result of the last contours."));
  layout->addWidget(d->Status);
  d->Sources = new QWidget(this);
  d->SourcesLayout = new QVBoxLayout(d->Sources);
  d->SourcesLayout->setContentsMargins(0, 0, 0, 0);
  d->SourcesLayout->setSpacing(2);
  layout->addWidget(d->Sources);
  for (QWidget* widget : {static_cast<QWidget*>(d->ChannelLabel), static_cast<QWidget*>(d->Channel),
                          static_cast<QWidget*>(d->ChannelInfo)})
    {
    widget->setVisible(false);
    }
  this->setEnabled(false);
}

//-----------------------------------------------------------------------------
qSlicerAstroContoursSection::~qSlicerAstroContoursSection() = default;

//-----------------------------------------------------------------------------
QString qSlicerAstroContoursSection::status() const
{
  Q_D(const qSlicerAstroContoursSection);
  return d->Status->text();
}

//-----------------------------------------------------------------------------
void qSlicerAstroContoursSection::setVolumeNode(vtkMRMLNode* node)
{
  Q_D(qSlicerAstroContoursSection);
  vtkMRMLAstroVolumeNode* volume = vtkMRMLAstroVolumeNode::SafeDownCast(node);
  if (volume && !volume->GetScene())
    {
    // removed from the scene (e.g. while the scene is closed)
    volume = nullptr;
    }
  const bool changed = volume != d->Volume.GetPointer();
  vtkMRMLScene* scene = volume ? volume->GetScene() : nullptr;
  if (scene != d->Scene.GetPointer())
    {
    this->qvtkReconnect(d->Scene, scene, vtkMRMLScene::NodeAddedEvent, this, SLOT(onSceneNodeAddedOrRemoved()));
    this->qvtkReconnect(d->Scene, scene, vtkMRMLScene::NodeRemovedEvent, this, SLOT(onSceneNodeAddedOrRemoved()));
    d->Scene = scene;
    }
  d->Volume = volume;
  this->setEnabled(volume != nullptr);
  if (changed)
    {
    d->Status->clear();
    }
  // sources: this dataset, then the other data (its own contours by default
  // for another dataset)
  const QString current = changed ? QString() : d->Source->currentData().toString();
    {
    const QSignalBlocker blocker(d->Source);
    d->Source->clear();
    if (volume)
      {
      d->Source->addItem(tr("This dataset"), QString::fromUtf8(volume->GetID()));
      std::vector<vtkMRMLNode*> volumes;
      scene->GetNodesByClass("vtkMRMLAstroVolumeNode", volumes);
      for (vtkMRMLNode* other : volumes)
        {
        vtkMRMLAstroVolumeNode* otherVolume = vtkMRMLAstroVolumeNode::SafeDownCast(other);
        if (!otherVolume || otherVolume == volume || !otherVolume->GetImageData() || otherVolume->GetHideFromEditors())
          {
          continue;
          }
        const char* naxis = otherVolume->GetAttribute("SlicerAstro.NAXIS");
        const bool hiMap = vtkSlicerAstroVolumeLogic::GetHIColumnDensityFactor(otherVolume) > 0.;
        const QString kind = hiMap ? tr("HI map") : (naxis && QString(naxis).toInt() >= 3 ? tr("cube") : tr("image"));
        d->Source->addItem(QString::fromUtf8("%1 · %2").arg(QString::fromUtf8(otherVolume->GetName()), kind),
                           QString::fromUtf8(otherVolume->GetID()));
        }
      }
    const int index = current.isEmpty() ? 0 : d->Source->findData(current);
    d->Source->setCurrentIndex(std::max(index, 0));
    }
  this->onUnitChanged(d->Unit->currentIndex());
  this->updateSources();
}

//-----------------------------------------------------------------------------
void qSlicerAstroContoursSection::onSceneNodeAddedOrRemoved()
{
  Q_D(qSlicerAstroContoursSection);
  if (d->Scene && !d->Scene->IsBatchProcessing())
    {
    this->setVolumeNode(d->Volume);
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroContoursSection::setSourceNode(vtkMRMLNode* node)
{
  Q_D(qSlicerAstroContoursSection);
  const int index = node ? d->Source->findData(QString::fromUtf8(node->GetID())) : 0;
  d->Source->setCurrentIndex(std::max(index, 0));
}

//-----------------------------------------------------------------------------
void qSlicerAstroContoursSection::setLevels(const QString& levels, int unit)
{
  Q_D(qSlicerAstroContoursSection);
  d->Levels->setText(levels);
  d->Unit->setCurrentIndex(unit);
}

//-----------------------------------------------------------------------------
void qSlicerAstroContoursSection::onSourceChanged(int index)
{
  Q_UNUSED(index);
  Q_D(qSlicerAstroContoursSection);
  this->onUnitChanged(d->Unit->currentIndex());
  // channel map (a cube over the image): from the middle channel
  const bool channelMap = d->isChannelMap();
  for (QWidget* widget : {static_cast<QWidget*>(d->ChannelLabel), static_cast<QWidget*>(d->Channel),
                          static_cast<QWidget*>(d->ChannelInfo)})
    {
    widget->setVisible(channelMap);
    }
  if (channelMap)
    {
    const int channels = d->sourceVolume()->GetImageData()->GetDimensions()[2];
    {
    const QSignalBlocker blocker(d->Channel);
    d->Channel->setRange(0., channels - 1);
    d->Channel->setValue(std::floor(channels * 0.5));
    }
    this->setChannel(d->Channel->value());
    }
}

//-----------------------------------------------------------------------------
bool qSlicerAstroContoursSectionPrivate::isChannelMap() const
{
  vtkMRMLAstroVolumeNode* source = this->sourceVolume();
  const char* imageAxes = this->Volume ? this->Volume->GetAttribute("SlicerAstro.NAXIS") : nullptr;
  const char* sourceAxes = source ? source->GetAttribute("SlicerAstro.NAXIS") : nullptr;
  return source && source != this->Volume.GetPointer() && source->GetImageData() && imageAxes && sourceAxes &&
    QString(imageAxes).toInt() == 2 && QString(sourceAxes).toInt() == 3;
}

//-----------------------------------------------------------------------------
void qSlicerAstroContoursSection::setChannel(double channel)
{
  Q_D(qSlicerAstroContoursSection);
  if (!d->isChannelMap())
    {
    return;
    }
  if (d->Channel->value() != channel)
    {
    const QSignalBlocker blocker(d->Channel);
    d->Channel->setValue(channel);
    }
  vtkMRMLAstroVolumeNode* source = d->sourceVolume();
  vtkSlicerAstroVolumeLogic::SetContoursChannel(d->Volume, source, d->Channel->value());
  double velocity = 0.;
  const int index = vtkSlicerAstroVolumeLogic::GetContoursChannel(d->Volume, source, &velocity);
  if (index < 0)
    {
    d->ChannelInfo->setText(tr("outside of the data"));
    return;
    }
  QString unit = QString::fromUtf8(source->GetAttribute("SlicerAstro.CUNIT3")).trimmed();
  unit = unit.compare("m/s", Qt::CaseInsensitive) == 0 ? QString("km/s") : unit;
  vtkMRMLAstroVolumeDisplayNode* display = source->GetAstroVolumeDisplayNode();
  const QString definition = display ? QString::fromStdString(display->GetVelocityDefinition()) : QString();
  d->ChannelInfo->setText(std::isfinite(velocity) ?
    tr("channel %1: %2 %3 %4").arg(index).arg(velocity, 0, 'f', 1).arg(unit, definition).trimmed() :
    tr("channel %1").arg(index));
}

//-----------------------------------------------------------------------------
int qSlicerAstroContoursSection::channel() const
{
  Q_D(const qSlicerAstroContoursSection);
  return d->isChannelMap() ? static_cast<int>(d->Channel->value()) : -1;
}

//-----------------------------------------------------------------------------
void qSlicerAstroContoursSection::onUnitChanged(int index)
{
  Q_D(qSlicerAstroContoursSection);
  vtkMRMLAstroVolumeNode* source = d->sourceVolume();
  if (!source)
    {
    d->UnitInfo->clear();
    return;
    }
  const double factor = vtkSlicerAstroVolumeLogic::GetHIColumnDensityFactor(source);
  d->Unit->button(ColumnDensity)->setEnabled(factor > 0.);
  if (index == ColumnDensity && factor <= 0.)
    {
    d->Unit->setCurrentIndex(Sigma);
    return;
    }
  const QString unit = QString::fromUtf8(source->GetAttribute("SlicerAstro.BUNIT"));
  const double noise = source->GetDisplayThreshold();
  if (index == Sigma)
    {
    d->UnitInfo->setText(noise > 0. ? QString::fromUtf8("σ = %1").arg(qSlicerAstroTheme::formatFlux(noise, unit)) : tr("σ unknown"));
    }
  else if (index == ColumnDensity)
    {
    d->UnitInfo->setText(QString("1 = %1 %2").arg(ColumnDensityUnit / factor, 0, 'g', 3)
                           .arg(qSlicerAstroTheme::displayUnit(unit)));
    }
  else
    {
    d->UnitInfo->setText(qSlicerAstroTheme::displayUnit(unit));
    }
}

//-----------------------------------------------------------------------------
bool qSlicerAstroContoursSection::prepareContours(vtkDoubleArray* levels, vtkDoubleArray* colours)
{
  Q_D(qSlicerAstroContoursSection);
  vtkMRMLAstroVolumeNode* source = d->sourceVolume();
  if (!d->Volume || !source || !AstroVolumeLogic())
    {
    return false;
    }
  std::vector<double> values;
  for (QString text : d->Levels->text().replace(';', ',').split(',', Qt::SkipEmptyParts))
    {
    bool ok = false;
    const double value = text.trimmed().replace(QChar(0x2212), '-').toDouble(&ok);
    if (!ok)
      {
      d->Status->setText(tr("Levels: numbers separated by commas"));
      return false;
      }
    values.push_back(value);
    }
  if (values.empty())
    {
    d->Status->setText(tr("No levels"));
    return false;
    }
  double scale = 1.;
  if (d->Unit->currentIndex() == Sigma)
    {
    scale = source->GetDisplayThreshold();
    if (!(scale > 0.))
      {
      d->Status->setText(tr("The noise of the source is unknown: use values"));
      return false;
      }
    }
  else if (d->Unit->currentIndex() == ColumnDensity)
    {
    scale = ColumnDensityUnit / vtkSlicerAstroVolumeLogic::GetHIColumnDensityFactor(source);
    }
  for (double value : values)
    {
    levels->InsertNextValue(value * scale);
    }
  vtkSlicerAstroVolumeLogic::GetContourFamilyColors(d->Colours->currentText().toUtf8().constData(),
                                                    static_cast<int>(values.size()), colours);
  return true;
}

//-----------------------------------------------------------------------------
void qSlicerAstroContoursSection::showContoursResult(int created)
{
  Q_D(qSlicerAstroContoursSection);
  vtkSlicerAstroVolumeLogic* logic = AstroVolumeLogic();
  const QString message = logic ? QString::fromStdString(logic->GetLastContoursMessage()) : QString();
  if (created > 0)
    {
    // lines of 2 points, whatever the scale of the screen (thicker ones,
    // chosen in the Segmentations module, are kept)
    vtkMRMLSegmentationNode* contours = d->contoursNode(false);
    if (contours && contours->GetDisplayNode())
      {
      vtkMRMLDisplayNode* displayNode = contours->GetDisplayNode();
      displayNode->SetSliceIntersectionThickness(
        std::max(displayNode->GetSliceIntersectionThickness(), qRound(2. * this->devicePixelRatioF())));
      }
    d->Status->setText((created == 1 ? tr("1 level drawn") : tr("%1 levels drawn").arg(created)) +
                       (message.isEmpty() ? QString() : QString::fromUtf8(" · ") + message));
    }
  else
    {
    d->Status->setText(message == "cancelled" ? tr("Cancelled") : (message.isEmpty() ? tr("No contours") : message));
    }
  this->updateSources();
}

//-----------------------------------------------------------------------------
int qSlicerAstroContoursSection::drawContours()
{
  Q_D(qSlicerAstroContoursSection);
  vtkNew<vtkDoubleArray> levels;
  vtkNew<vtkDoubleArray> colours;
  if (!this->prepareContours(levels, colours))
    {
    return 0;
    }
  int created = 0;
  // synchronous (scripts): the progress in the run button of the section
  d->DrawButton->runAsActive([this, d, &levels, &colours, &created]()
    {
    AstroVolumeLogic()->StartCreateContours(d->Volume, d->sourceVolume(), levels, false, true, colours, false,
                                            [&created](int count) { created = count; }, true);
    });
  this->showContoursResult(created);
  return created;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroContoursSection::startDrawContours()
{
  Q_D(qSlicerAstroContoursSection);
  vtkNew<vtkDoubleArray> levels;
  vtkNew<vtkDoubleArray> colours;
  if (d->DrawButton->isRunning() || !this->prepareContours(levels, colours))
    {
    return false;
    }
  // in the background: the reprojection of other data and the levels show
  // their progress and Cancel in the run button of the section (no dialog,
  // the user interface is not blocked)
  d->Status->clear();
  QPointer<qSlicerAstroContoursSection> self(this);
  d->DrawButton->runAsActive([this, d, &levels, &colours, self]()
    {
    AstroVolumeLogic()->StartCreateContours(d->Volume, d->sourceVolume(), levels, false, true, colours, false,
      [self](int count)
      {
      if (self)
        {
        self->showContoursResult(count);
        }
      }, false);
    });
  return true;
}

//-----------------------------------------------------------------------------
void qSlicerAstroContoursSection::setContoursVisible(bool visible)
{
  Q_D(qSlicerAstroContoursSection);
  vtkMRMLSegmentationNode* contours = d->contoursNode(false);
  if (contours && contours->GetDisplayNode())
    {
    contours->GetDisplayNode()->SetVisibility(visible);
    }
  this->updateSources();
}

//-----------------------------------------------------------------------------
void qSlicerAstroContoursSection::setContoursSmooth(bool smooth)
{
  Q_D(qSlicerAstroContoursSection);
  vtkMRMLSegmentationNode* contours = d->contoursNode(false);
  vtkSegmentation* segmentation = contours ? contours->GetSegmentation() : nullptr;
  if (!segmentation)
    {
    return;
    }
  const char* labelmapName = vtkSegmentationConverter::GetSegmentationBinaryLabelmapRepresentationName();
  const char* surfaceName = vtkSegmentationConverter::GetSegmentationClosedSurfaceRepresentationName();
  if (!smooth || segmentation->ContainsRepresentation(surfaceName))
    {
    vtkSlicerAstroVolumeLogic::SetContoursSmooth2D(contours, smooth);
    return;
    }

  // Closed surfaces of the contours, in the background (one segment at a
  // time: progress and cancel). The worker converts segments of its own
  // (no scene objects), with images and arrays of its own that share the
  // voxels of the contours (not copied): a contour removed meanwhile can
  // replace the voxels of a labelmap that other contours use, or erase its
  // label there, which the surfaces of the others do not see. The arrays of the
  // contours are held too: VTK reuses the memory of an array (here shared with
  // the worker) when nothing else refers to it. The surfaces are
  // added to the segments of the contours afterwards, in the GUI thread.
  std::vector<std::string> segmentIDs;
  segmentation->GetSegmentIDs(segmentIDs);
  std::vector<vtkSmartPointer<vtkSegmentation> > copies;
  std::vector<vtkSmartPointer<vtkDataArray> > sharedArrays;
  for (const std::string& segmentID : segmentIDs)
    {
    vtkSmartPointer<vtkSegmentation> copy = vtkSmartPointer<vtkSegmentation>::New();
    copy->SetSourceRepresentationName(labelmapName);
    vtkSegment* segment = segmentation->GetSegment(segmentID);
    vtkNew<vtkSegment> segmentCopy;
    segmentCopy->DeepCopyMetadata(segment);
    vtkOrientedImageData* labelmap =
      vtkOrientedImageData::SafeDownCast(segment->GetRepresentation(labelmapName));
    if (labelmap)
      {
      vtkNew<vtkOrientedImageData> labelmapCopy;
      labelmapCopy->ShallowCopy(labelmap);
      if (vtkDataArray* scalars = labelmap->GetPointData()->GetScalars())
        {
        vtkSmartPointer<vtkDataArray> scalarsCopy = vtkSmartPointer<vtkDataArray>::Take(scalars->NewInstance());
        scalarsCopy->ShallowCopy(scalars);
        labelmapCopy->GetPointData()->SetScalars(scalarsCopy);
        sharedArrays.push_back(scalars);
        }
      segmentCopy->AddRepresentation(labelmapName, labelmapCopy);
      }
    copy->AddSegment(segmentCopy, segmentID);
    copies.push_back(copy);
    }
  // the job (it outlives this function: the user interface is not blocked)
  struct SmoothJob
    {
    std::vector<vtkSmartPointer<vtkSegmentation> > Copies;
    std::vector<vtkSmartPointer<vtkDataArray> > SharedArrays;
    std::atomic<int> Converted{0};
    std::atomic<bool> Cancelled{false};
    };
  std::shared_ptr<SmoothJob> job = std::make_shared<SmoothJob>();
  job->Copies = copies;
  job->SharedArrays = sharedArrays;
  const int total = static_cast<int>(copies.size());
  const std::string surface = surfaceName;
  const std::function<void()> work = [job, surface]()
    {
    for (const vtkSmartPointer<vtkSegmentation>& copy : job->Copies)
      {
      if (job->Cancelled)
        {
        return;
        }
      copy->CreateRepresentation(surface);
      job->Converted++;
      }
    };
  const std::function<int()> progress = [job, total]()
    {
    return total > 0 ? (100 * job->Converted) / total : 100;
    };
  const std::function<void()> cancel = [job]() { job->Cancelled = true; };
  // the surfaces to the segments of the contours afterwards, in the GUI
  // thread (the contours may have been removed or replaced meanwhile)
  QPointer<qSlicerAstroContoursSection> self(this);
  vtkSmartPointer<vtkMRMLSegmentationNode> contoursHold = contours;
  const std::function<void()> finish = [self, job, contoursHold, segmentIDs, surface]()
    {
    if (!self)
      {
      return;
      }
    qSlicerAstroContoursSectionPrivate* d = self->d_func();
    vtkSegmentation* segmentation = contoursHold->GetSegmentation();
    if (job->Cancelled || d->contoursNode(false) != contoursHold.GetPointer() || !segmentation)
      {
      const QSignalBlocker blocker(d->SmoothButton);
      d->SmoothButton->setChecked(false);
      return;
      }
    for (size_t ii = 0; ii < segmentIDs.size(); ii++)
      {
      vtkSegment* segment = segmentation->GetSegment(segmentIDs[ii]);
      vtkSegment* segmentCopy = job->Copies[ii]->GetSegment(segmentIDs[ii]);
      vtkDataObject* surfaceData = segmentCopy ? segmentCopy->GetRepresentation(surface) : nullptr;
      if (segment && surfaceData)
        {
        segment->AddRepresentation(surface, surfaceData);
        segmentation->InvokeEvent(vtkSegmentation::RepresentationModified, (void*)segmentIDs[ii].c_str());
        }
      }
    segmentation->InvokeEvent(vtkSegmentation::ContainedRepresentationNamesModified);
    vtkSlicerAstroVolumeLogic::SetContoursSmooth2D(contoursHold, true);
    };
  // through the logic: the computation is known as running (e.g. the timers
  // of the Workbench wait for it)
  vtkSlicerAstroVolumeLogic* logic = AstroVolumeLogic();
  if (logic)
    {
    logic->StartInBackground(tr("Computing the smooth contour lines...").toStdString(), work, progress, cancel,
                             finish, false);
    }
  else
    {
    work();
    finish();
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroContoursSection::deleteContours()
{
  Q_D(qSlicerAstroContoursSection);
  vtkMRMLSegmentationNode* contours = d->contoursNode(false);
  if (contours && contours->GetSegmentation())
    {
    contours->GetSegmentation()->RemoveAllSegments();
    }
  d->Status->clear();
  this->updateSources();
}

//-----------------------------------------------------------------------------
void qSlicerAstroContoursSection::updateSources()
{
  Q_D(qSlicerAstroContoursSection);
  while (QLayoutItem* item = d->SourcesLayout->takeAt(0))
    {
    delete item->widget();
    delete item;
    }
  vtkMRMLSegmentationNode* contours = d->contoursNode(false);
  vtkNew<vtkStringArray> sourceIDs;
  vtkNew<vtkIntArray> levels;
  vtkSlicerAstroVolumeLogic::GetContourSources(contours, sourceIDs, levels);
  const bool hasContours = sourceIDs->GetNumberOfValues() > 0;
  for (QToolButton* button : {d->ShowButton, d->SmoothButton, d->DeleteButton})
    {
    button->setEnabled(hasContours);
    }
    {
    const QSignalBlocker blocker(d->ShowButton);
    d->ShowButton->setChecked(hasContours && contours->GetDisplayNode() && contours->GetDisplayNode()->GetVisibility());
    }
  for (vtkIdType i = 0; i < sourceIDs->GetNumberOfValues(); i++)
    {
    const std::string sourceID = sourceIDs->GetValue(i);
    vtkMRMLNode* source = d->Scene ? d->Scene->GetNodeByID(sourceID) : nullptr;
    const QString name = source && source->GetName() ? QString::fromUtf8(source->GetName()) : QString::fromStdString(sourceID);
    QWidget* row = new QWidget(d->Sources);
    QHBoxLayout* rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(0, 0, 0, 0);
    rowLayout->setSpacing(6);
    QToolButton* eye = IconButton("eye", tr("Show or hide the contours of %1.").arg(name),
                                  QString("ContoursSourceShow_%1").arg(QString::fromStdString(sourceID)), true, row);
    eye->setChecked(vtkSlicerAstroVolumeLogic::GetContourSourceVisibility(contours, sourceID.c_str()));
    eye->setProperty("sourceID", QString::fromStdString(sourceID));
    QObject::connect(eye, SIGNAL(toggled(bool)), this, SLOT(onSourceVisibilityToggled(bool)));
    const int count = levels->GetValue(i);
    QLabel* text = new QLabel(QString::fromUtf8("%1 · %2").arg(name,
      count == 1 ? tr("1 level") : tr("%1 levels").arg(count)), row);
    text->setProperty("astroRole", "mono");
    text->setToolTip(tr("Contours of %1 drawn over %2.").arg(name, QString::fromUtf8(d->Volume->GetName())));
    rowLayout->addWidget(eye);
    rowLayout->addWidget(text, 1);
    d->SourcesLayout->addWidget(row);
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroContoursSection::onSourceVisibilityToggled(bool visible)
{
  Q_D(qSlicerAstroContoursSection);
  QObject* button = this->sender();
  if (button)
    {
    vtkSlicerAstroVolumeLogic::SetContourSourceVisibility(d->contoursNode(false),
      button->property("sourceID").toString().toUtf8().constData(), visible);
    }
}
