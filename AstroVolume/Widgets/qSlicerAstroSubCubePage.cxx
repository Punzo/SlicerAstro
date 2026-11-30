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
#include <QAbstractItemView>
#include <QComboBox>
#include <QDateTime>
#include <QEventLoop>
#include <QFileInfo>
#include <QHash>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

// VTK includes
#include <vtkCollection.h>
#include <vtkDoubleArray.h>
#include <vtkIntArray.h>
#include <vtkNew.h>
#include <vtkStringArray.h>
#include <vtksys/SystemInformation.hxx>

// Logic includes
#include <vtkSlicerAstroVolumeLogic.h>
#include <vtkFITSReader.h>

// Slicer includes
#include <qSlicerCoreApplication.h>
#include <qSlicerCoreIOManager.h>
#include <qSlicerIO.h>
#include <vtkMRMLNode.h>
#include <vtkMRMLSelectionNode.h>
#include <vtkSlicerApplicationLogic.h>

#include <string>

#include "qSlicerAstroSubCubePage.h"
#include "qSlicerAstroTheme.h"

namespace
{
//-----------------------------------------------------------------------------
QString FormatBytes(double bytes)
{
  const char* units[5] = {"B", "KB", "MB", "GB", "TB"};
  int unit = 0;
  while (bytes >= 1024. && unit < 4)
    {
    bytes /= 1024.;
    unit++;
    }
  return QString("%1 %2").arg(bytes, 0, 'f', bytes < 10. && unit > 0 ? 1 : 0).arg(units[unit]);
}
} // end of anonymous namespace

//-----------------------------------------------------------------------------
class qSlicerAstroSubCubePagePrivate
{
public:
  QString FileName;
  int HDUNumber{0};
  QLabel* ExtensionLabel{nullptr};
  QComboBox* Extension{nullptr};
  int Dimensions[3]{1, 1, 1};
  int BytesPerVoxel{4};
  vtkNew<vtkDoubleArray> SpectralValues;
  QString SpectralUnit;
  QLabel* Title{nullptr};
  QLabel* Whole{nullptr};
  QLabel* Part{nullptr};
  QLabel* Velocities{nullptr};
  QSpinBox* First[3]{nullptr, nullptr, nullptr};
  QSpinBox* Last[3]{nullptr, nullptr, nullptr};
  QLabel* AxisLabels[3]{nullptr, nullptr, nullptr};
  int Choice{qSlicerAstroSubCubePage::Cancelled};
  bool Decided{false};
  QWidget* ExtensionRow{nullptr};
};

//-----------------------------------------------------------------------------
qSlicerAstroSubCubePage::qSlicerAstroSubCubePage(QWidget* parent)
  : qSlicerAstroPage(parent)
  , d_ptr(new qSlicerAstroSubCubePagePrivate)
{
  Q_D(qSlicerAstroSubCubePage);
  this->setObjectName("AstroSubCubePage");
  this->setTitle(tr("Load a part of the data"));
  this->setBackText(tr("Cancel"));
  this->setContentWidth(680);

  // the file: its extension and the size of its data
  QWidget* file = this->addCard(tr("The file"), "fileData");
  QVBoxLayout* fileLayout = this->cardLayout(file);
  d->Title = new QLabel(file);
  d->Title->setWordWrap(true);
  d->Title->setObjectName("SubCubeTitle");
  fileLayout->addWidget(d->Title);
  d->Extension = new QComboBox(this);
  d->Extension->setObjectName("SubCubeExtension");
  d->Extension->setMinimumWidth(260);
  QObject::connect(d->Extension, SIGNAL(currentIndexChanged(int)), this, SLOT(onExtensionChanged(int)));
  d->ExtensionRow = this->addRow(file, tr("Extension"), tr("The image extension of the file, e.g. the data (DATA) "
                                                            "or the variance (STAT) of a MUSE cube."), d->Extension);
  d->ExtensionLabel = d->ExtensionRow->findChild<QLabel*>("AstroPageRowLabel");
  d->Whole = new QLabel(file);
  d->Whole->setProperty("astroRole", "monoLabel");
  d->Whole->setObjectName("SubCubeWhole");
  d->Whole->setWordWrap(true);
  fileLayout->addWidget(d->Whole);

  // the part: pixels on the sky and channels
  QWidget* part = this->addCard(tr("A part"), "crop", tr("Only these pixels and channels are read from the file."));
  QVBoxLayout* partLayout = this->cardLayout(part);
  QWidget* ranges = new QWidget(part);
  QGridLayout* grid = new QGridLayout(ranges);
  grid->setContentsMargins(0, 0, 0, 0);
  grid->setHorizontalSpacing(10);
  grid->setVerticalSpacing(8);
  const QString axisNames[3] = {tr("x (pixels)"), tr("y (pixels)"), tr("Channels")};
  const QString axisToolTips[3] = {tr("First and last pixel along the first axis (right ascension)"),
                                   tr("First and last pixel along the second axis (declination)"),
                                   tr("First and last channel (spectral axis)")};
  for (int axis = 0; axis < 3; axis++)
    {
    d->AxisLabels[axis] = new QLabel(axisNames[axis], ranges);
    d->AxisLabels[axis]->setToolTip(axisToolTips[axis]);
    d->First[axis] = new QSpinBox(ranges);
    d->Last[axis] = new QSpinBox(ranges);
    d->First[axis]->setObjectName(QString("SubCubeFirst%1").arg(axis));
    d->Last[axis]->setObjectName(QString("SubCubeLast%1").arg(axis));
    for (QSpinBox* box : {d->First[axis], d->Last[axis]})
      {
      box->setToolTip(axisToolTips[axis]);
      box->setKeyboardTracking(false);
      QObject::connect(box, SIGNAL(valueChanged(int)), this, SLOT(updateSummary()));
      }
    QLabel* dash = new QLabel(QString::fromUtf8("–"), ranges);
    grid->addWidget(d->AxisLabels[axis], axis, 0);
    grid->addWidget(d->First[axis], axis, 1);
    grid->addWidget(dash, axis, 2);
    grid->addWidget(d->Last[axis], axis, 3);
    }
  grid->setColumnStretch(1, 1);
  grid->setColumnStretch(3, 1);
  partLayout->addWidget(ranges);
  d->Velocities = new QLabel(part);
  d->Velocities->setProperty("astroRole", "monoLabel");
  d->Velocities->setObjectName("SubCubeVelocities");
  partLayout->addWidget(d->Velocities);
  d->Part = new QLabel(part);
  d->Part->setProperty("astroRole", "monoLabel");
  d->Part->setObjectName("SubCubePart");
  partLayout->addWidget(d->Part);

  // the choice
  QHBoxLayout* buttons = new QHBoxLayout();
  buttons->setSpacing(8);
  buttons->addStretch(1);
  QPushButton* whole = new QPushButton(tr("Load the whole data"), this);
  whole->setObjectName("SubCubeLoadWhole");
  whole->setIcon(qSlicerAstroTheme::instance()->icon("cube3d", "text"));
  whole->setToolTip(tr("Load all the data of the file"));
  QPushButton* load = new QPushButton(tr("Load the part"), this);
  load->setObjectName("SubCubeLoadPart");
  load->setProperty("astroRole", "primary");
  load->setIcon(qSlicerAstroTheme::instance()->icon("crop", "on-accent"));
  load->setToolTip(tr("Load only the chosen part (only these voxels are read from the file)"));
  QObject::connect(whole, SIGNAL(clicked()), this, SLOT(onWholeClicked()));
  QObject::connect(load, SIGNAL(clicked()), this, SLOT(onPartClicked()));
  buttons->addWidget(whole);
  buttons->addWidget(load);
  this->contentLayout()->addLayout(buttons);
  this->contentLayout()->addStretch(1);
  // closed without a choice (Cancel): cancelled
  QObject::connect(this, &qSlicerAstroPage::closed, this, [this]()
    {
    Q_D(qSlicerAstroSubCubePage);
    if (!d->Decided)
      {
      d->Choice = Cancelled;
      d->Decided = true;
      emit this->chosen(Cancelled);
      }
    });
}

//-----------------------------------------------------------------------------
qSlicerAstroSubCubePage::~qSlicerAstroSubCubePage() = default;

//-----------------------------------------------------------------------------
bool qSlicerAstroSubCubePage::setFile(const QString& fileName, int hduNumber)
{
  Q_D(qSlicerAstroSubCubePage);
  d->FileName = fileName;
  d->Decided = false;
  d->Choice = Cancelled;
  d->Title->setText(tr("Which part of %1 to load?").arg(QFileInfo(fileName).fileName()));
  this->setSubtitle(QFileInfo(fileName).fileName());
  QList<int> numbers;
  QStringList texts;
  qSlicerAstroSubCubePage::imageExtensions(fileName, numbers, texts);
  int current = -1;
  {
  const QSignalBlocker blocker(d->Extension);
  d->Extension->clear();
  for (int index = 0; index < numbers.size(); index++)
    {
    d->Extension->addItem(texts[index], numbers[index]);
    if (numbers[index] == hduNumber || (hduNumber <= 0 && index == 0))
      {
      current = index;
      }
    }
  d->Extension->setCurrentIndex(current);
  }
  QAbstractItemView* view = d->Extension->view();
  view->setTextElideMode(Qt::ElideNone);
  view->setMinimumWidth(view->sizeHintForColumn(0) + 2 * view->frameWidth() + 16);
  const bool several = numbers.size() > 1;
  d->ExtensionRow->setVisible(several);
  return this->readDescription(current >= 0 ? numbers[current] : hduNumber);
}

//-----------------------------------------------------------------------------
int qSlicerAstroSubCubePage::hduNumber() const
{
  Q_D(const qSlicerAstroSubCubePage);
  return d->HDUNumber;
}

//-----------------------------------------------------------------------------
void qSlicerAstroSubCubePage::onExtensionChanged(int index)
{
  Q_D(qSlicerAstroSubCubePage);
  if (index >= 0)
    {
    this->readDescription(d->Extension->itemData(index).toInt());
    }
}

//-----------------------------------------------------------------------------
bool qSlicerAstroSubCubePage::readDescription(int hduNumber)
{
  Q_D(qSlicerAstroSubCubePage);
  std::string unit;
  if (!vtkSlicerAstroVolumeLogic::GetFITSDataDescription(d->FileName.toUtf8().constData(), hduNumber, d->Dimensions,
                                                         &d->BytesPerVoxel, d->SpectralValues, &unit))
    {
    return false;
    }
  d->HDUNumber = hduNumber;
  d->SpectralUnit = QString::fromStdString(unit);
  for (int axis = 0; axis < 3; axis++)
    {
    const bool used = d->Dimensions[axis] > 1 || axis < 2;
    for (QWidget* widget : {static_cast<QWidget*>(d->First[axis]), static_cast<QWidget*>(d->Last[axis]),
                            static_cast<QWidget*>(d->AxisLabels[axis])})
      {
      widget->setVisible(used);
      }
    // shown 1-based (FITS pixels and channels)
    const QSignalBlocker firstBlocker(d->First[axis]);
    const QSignalBlocker lastBlocker(d->Last[axis]);
    d->First[axis]->setRange(1, d->Dimensions[axis]);
    d->Last[axis]->setRange(1, d->Dimensions[axis]);
    d->First[axis]->setValue(1);
    d->Last[axis]->setValue(d->Dimensions[axis]);
    }
  this->updateSummary();
  return true;
}

//-----------------------------------------------------------------------------
void qSlicerAstroSubCubePage::setSubExtent(int i0, int i1, int j0, int j1, int k0, int k1)
{
  Q_D(qSlicerAstroSubCubePage);
  const int extent[6] = {i0, i1, j0, j1, k0, k1};
  for (int axis = 0; axis < 3; axis++)
    {
    d->First[axis]->setValue(extent[2 * axis] + 1);
    d->Last[axis]->setValue(extent[2 * axis + 1] + 1);
    }
}

//-----------------------------------------------------------------------------
QList<int> qSlicerAstroSubCubePage::subExtent() const
{
  Q_D(const qSlicerAstroSubCubePage);
  QList<int> extent;
  for (int axis = 0; axis < 3; axis++)
    {
    const int first = std::min(d->First[axis]->value(), d->Last[axis]->value());
    const int last = std::max(d->First[axis]->value(), d->Last[axis]->value());
    extent << first - 1 << last - 1;
    }
  return extent;
}

//-----------------------------------------------------------------------------
double qSlicerAstroSubCubePage::wholeBytes() const
{
  Q_D(const qSlicerAstroSubCubePage);
  return static_cast<double>(d->Dimensions[0]) * d->Dimensions[1] * d->Dimensions[2] * d->BytesPerVoxel;
}

//-----------------------------------------------------------------------------
double qSlicerAstroSubCubePage::subCubeBytes() const
{
  Q_D(const qSlicerAstroSubCubePage);
  const QList<int> extent = this->subExtent();
  return static_cast<double>(extent[1] - extent[0] + 1) * (extent[3] - extent[2] + 1) *
         (extent[5] - extent[4] + 1) * d->BytesPerVoxel;
}

//-----------------------------------------------------------------------------
int qSlicerAstroSubCubePage::choice() const
{
  Q_D(const qSlicerAstroSubCubePage);
  return d->Choice;
}

//-----------------------------------------------------------------------------
void qSlicerAstroSubCubePage::updateSummary()
{
  Q_D(qSlicerAstroSubCubePage);
  const QString times = QString::fromUtf8("×");
  const QString dims = d->Dimensions[2] > 1 ?
    QString("%1%2%3%4%5").arg(d->Dimensions[0]).arg(times).arg(d->Dimensions[1]).arg(times).arg(d->Dimensions[2]) :
    QString("%1%2%3").arg(d->Dimensions[0]).arg(times).arg(d->Dimensions[1]);
  const double memory = qSlicerAstroSubCubePage::physicalMemory();
  d->Whole->setText(tr("Whole data: %1 · %2%3").arg(dims, FormatBytes(this->wholeBytes()),
    memory > 0. ? tr(" (memory of the computer: %1)").arg(FormatBytes(memory)) : QString()));
  const QList<int> extent = this->subExtent();
  QString part = QString("%1%2%3").arg(extent[1] - extent[0] + 1).arg(times).arg(extent[3] - extent[2] + 1);
  if (d->Dimensions[2] > 1)
    {
    part += times + QString::number(extent[5] - extent[4] + 1);
    }
  d->Part->setText(tr("Part: %1 · %2").arg(part, FormatBytes(this->subCubeBytes())));
  // the spectral range of the channels
  const vtkIdType channels = d->SpectralValues->GetNumberOfValues();
  if (channels > 0 && extent[4] < channels && extent[5] < channels)
    {
    d->Velocities->setText(tr("Channels %1–%2: %3 to %4 %5")
                             .arg(extent[4] + 1).arg(extent[5] + 1)
                             .arg(d->SpectralValues->GetValue(extent[4]), 0, 'f', 1)
                             .arg(d->SpectralValues->GetValue(extent[5]), 0, 'f', 1)
                             .arg(d->SpectralUnit));
    d->Velocities->show();
    }
  else
    {
    d->Velocities->hide();
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroSubCubePage::onWholeClicked()
{
  Q_D(qSlicerAstroSubCubePage);
  d->Choice = WholeData;
  d->Decided = true;
  this->closePage();
  emit this->chosen(WholeData);
}

//-----------------------------------------------------------------------------
void qSlicerAstroSubCubePage::onPartClicked()
{
  Q_D(qSlicerAstroSubCubePage);
  d->Choice = SubCube;
  d->Decided = true;
  this->closePage();
  emit this->chosen(SubCube);
}

//-----------------------------------------------------------------------------
double qSlicerAstroSubCubePage::physicalMemory()
{
  vtksys::SystemInformation information;
  information.RunMemoryCheck();
  // MiB
  return static_cast<double>(information.GetTotalPhysicalMemory()) * 1024. * 1024.;
}

//-----------------------------------------------------------------------------
double qSlicerAstroSubCubePage::dataBytes(const QString& fileName, int hduNumber)
{
  int dimensions[3] = {1, 1, 1};
  int bytesPerVoxel = 4;
  if (!vtkSlicerAstroVolumeLogic::GetFITSDataDescription(fileName.toUtf8().constData(), hduNumber, dimensions,
                                                         &bytesPerVoxel, nullptr, nullptr))
    {
    return 0.;
    }
  return static_cast<double>(dimensions[0]) * dimensions[1] * dimensions[2] * bytesPerVoxel;
}

//-----------------------------------------------------------------------------
int qSlicerAstroSubCubePage::ask(const QString& fileName, int* hduNumber, QWidget* parent, int subExtent[6])
{
  // the page in place of the views (no dialog), waiting for the choice
  QScopedPointer<qSlicerAstroSubCubePage> page(new qSlicerAstroSubCubePage());
  if (!page->setFile(fileName, hduNumber ? *hduNumber : 0))
    {
    return WholeData;
    }
  QEventLoop loop;
  QObject::connect(page.data(), &qSlicerAstroSubCubePage::chosen, &loop, &QEventLoop::quit);
  page->showIn(parent);
  loop.exec();
  const int choice = page->choice();
  if (choice != Cancelled)
    {
    const QList<int> extent = page->subExtent();
    for (int index = 0; index < 6 && subExtent; index++)
      {
      subExtent[index] = extent[index];
      }
    if (hduNumber)
      {
      *hduNumber = page->hduNumber();
      }
    }
  return choice;
}

//-----------------------------------------------------------------------------
vtkMRMLNode* qSlicerAstroSubCubePage::load()
{
  Q_D(qSlicerAstroSubCubePage);
  qSlicerCoreApplication* app = qSlicerCoreApplication::application();
  if (d->FileName.isEmpty() || d->Choice == Cancelled || !app || !app->coreIOManager())
    {
    return nullptr;
    }
  qSlicerIO::IOProperties properties;
  properties["fileName"] = d->FileName;
  properties["hdu"] = d->HDUNumber;
  if (d->Choice == SubCube)
    {
    QVariantList extent;
    const QList<int> values = this->subExtent();
    for (int index = 0; index < values.size(); index++)
      {
      extent << values[index];
      }
    properties["subExtent"] = extent;
    }
  else
    {
    // the whole data: already chosen here
    properties["askLargeData"] = false;
    }
  vtkNew<vtkCollection> loaded;
  if (!app->coreIOManager()->loadNodes("AstroVolumeFile", properties, loaded))
    {
    return nullptr;
    }
  vtkMRMLNode* node = vtkMRMLNode::SafeDownCast(loaded->GetItemAsObject(0));
  vtkMRMLSelectionNode* selection = app->applicationLogic() ? app->applicationLogic()->GetSelectionNode() : nullptr;
  if (node && selection)
    {
    selection->SetActiveVolumeID(node->GetID());
    }
  return node;
}

//-----------------------------------------------------------------------------
void qSlicerAstroSubCubePage::imageExtensions(const QString& fileName, QList<int>& numbers, QStringList& texts)
{
  struct CachedExtensions
    {
    QDateTime Modified;
    QList<int> Numbers;
    QStringList Texts;
    };
  static QHash<QString, CachedExtensions> cache;
  const QDateTime modified = QFileInfo(fileName).lastModified();
  if (!cache.contains(fileName) || cache[fileName].Modified != modified)
    {
    vtkNew<vtkIntArray> hdus;
    vtkNew<vtkStringArray> names;
    vtkNew<vtkStringArray> descriptions;
    vtkFITSReader::GetImageHDUs(fileName.toUtf8().constData(), hdus, names, descriptions);
    CachedExtensions entry;
    entry.Modified = modified;
    for (vtkIdType index = 0; index < hdus->GetNumberOfValues(); index++)
      {
      entry.Numbers << hdus->GetValue(index);
      // "134 x 70 x 83 · JY/BEAM" written as the facts: "134×70×83 · Jy/beam"
      QStringList parts = QString::fromStdString(descriptions->GetValue(index)).split(" · ");
      parts[0].replace(" x ", QString::fromUtf8("×"));
      if (parts.size() > 1)
        {
        parts[1] = qSlicerAstroTheme::displayUnit(parts[1]);
        }
      parts.prepend(QString::fromStdString(names->GetValue(index)));
      entry.Texts << parts.join(" · ");
      }
    cache.insert(fileName, entry);
    }
  numbers = cache[fileName].Numbers;
  texts = cache[fileName].Texts;
}
