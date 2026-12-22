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
#include <QGridLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

// VTK includes
#include <vtkDoubleArray.h>
#include <vtkNew.h>

// Logic includes
#include <vtkSlicerAstroVolumeLogic.h>

#include <algorithm>
#include <string>

#include "qSlicerAstroSubCubePage.h"
#include "qSlicerAstroSubCubeWidget.h"

//-----------------------------------------------------------------------------
class qSlicerAstroSubCubeWidgetPrivate
{
public:
  QString FileName;
  int HDUNumber{0};
  int DefaultHDUNumber{0};
  int Dimensions[3]{1, 1, 1};
  int BytesPerVoxel{4};
  vtkNew<vtkDoubleArray> SpectralValues;
  QString SpectralUnit;
  QWidget* ExtensionRow{nullptr};
  QComboBox* Extension{nullptr};
  QLabel* Searching{nullptr};
  QLabel* Whole{nullptr};
  QLabel* Part{nullptr};
  QLabel* Velocities{nullptr};
  QSpinBox* First[3]{nullptr, nullptr, nullptr};
  QSpinBox* Last[3]{nullptr, nullptr, nullptr};
  QWidget* Dashes[3]{nullptr, nullptr, nullptr};
  QLabel* AxisLabels[3]{nullptr, nullptr, nullptr};
};

//-----------------------------------------------------------------------------
qSlicerAstroSubCubeWidget::qSlicerAstroSubCubeWidget(QWidget* parent)
  : QWidget(parent)
  , d_ptr(new qSlicerAstroSubCubeWidgetPrivate)
{
  Q_D(qSlicerAstroSubCubeWidget);
  this->setObjectName("AstroSubCubeWidget");
  QVBoxLayout* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(8);

  // the extension (files with several image extensions)
  d->ExtensionRow = new QWidget(this);
  d->ExtensionRow->setObjectName("SubCubeExtensionRow");
  QVBoxLayout* extensionLayout = new QVBoxLayout(d->ExtensionRow);
  extensionLayout->setContentsMargins(0, 0, 0, 0);
  extensionLayout->setSpacing(4);
  QLabel* extensionLabel = new QLabel(tr("Extension"), d->ExtensionRow);
  d->Extension = new QComboBox(d->ExtensionRow);
  d->Extension->setObjectName("SubCubeExtension");
  d->Extension->setToolTip(tr("The image extension of the file, e.g. the data (DATA) or the variance (STAT) of a "
                              "MUSE cube."));
  extensionLabel->setToolTip(d->Extension->toolTip());
  extensionLayout->addWidget(extensionLabel);
  extensionLayout->addWidget(d->Extension);
  layout->addWidget(d->ExtensionRow);
  QObject::connect(d->Extension, SIGNAL(currentIndexChanged(int)), this, SLOT(onExtensionChanged(int)));

  d->Searching = new QLabel(tr("Looking for other extensions in the compressed file"), this);
  d->Searching->setObjectName("SubCubeSearching");
  d->Searching->setProperty("astroRole", "label");
  d->Searching->setWordWrap(true);
  d->Searching->hide();
  layout->addWidget(d->Searching);

  d->Whole = new QLabel(this);
  d->Whole->setProperty("astroRole", "monoLabel");
  d->Whole->setObjectName("SubCubeWhole");
  d->Whole->setWordWrap(true);
  layout->addWidget(d->Whole);

  // the part: pixels on the sky and channels (1-based, as in FITS)
  QWidget* ranges = new QWidget(this);
  QGridLayout* grid = new QGridLayout(ranges);
  grid->setContentsMargins(0, 0, 0, 0);
  grid->setHorizontalSpacing(8);
  grid->setVerticalSpacing(6);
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
      box->setMinimumWidth(64);
      QObject::connect(box, SIGNAL(valueChanged(int)), this, SLOT(updateSummary()));
      }
    QLabel* dash = new QLabel(QString::fromUtf8("–"), ranges);
    d->Dashes[axis] = dash;
    grid->addWidget(d->AxisLabels[axis], axis, 0);
    grid->addWidget(d->First[axis], axis, 1);
    grid->addWidget(dash, axis, 2);
    grid->addWidget(d->Last[axis], axis, 3);
    }
  grid->setColumnStretch(1, 1);
  grid->setColumnStretch(3, 1);
  layout->addWidget(ranges);

  d->Velocities = new QLabel(this);
  d->Velocities->setProperty("astroRole", "monoLabel");
  d->Velocities->setObjectName("SubCubeVelocities");
  d->Velocities->setWordWrap(true);
  layout->addWidget(d->Velocities);
  d->Part = new QLabel(this);
  d->Part->setProperty("astroRole", "monoLabel");
  d->Part->setObjectName("SubCubePart");
  d->Part->setWordWrap(true);
  layout->addWidget(d->Part);
}

//-----------------------------------------------------------------------------
qSlicerAstroSubCubeWidget::~qSlicerAstroSubCubeWidget() = default;

//-----------------------------------------------------------------------------
QString qSlicerAstroSubCubeWidget::formatBytes(double bytes)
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

//-----------------------------------------------------------------------------
bool qSlicerAstroSubCubeWidget::setFile(const QString& fileName, int hduNumber)
{
  Q_D(qSlicerAstroSubCubeWidget);
  d->FileName = fileName;
  QList<int> numbers;
  QStringList texts;
  const bool complete = qSlicerAstroSubCubePage::findImageExtensions(fileName, numbers, texts, this,
    [this, fileName, hduNumber](const QList<int>& allNumbers, const QStringList& allTexts)
      {
      Q_D(qSlicerAstroSubCubeWidget);
      if (d->FileName != fileName)
        {
        return;
        }
      d->Searching->hide();
      if (!allNumbers.isEmpty())
        {
        d->DefaultHDUNumber = allNumbers.first();
        // (the choice made meanwhile is kept)
        this->setExtensions(allNumbers, allTexts, d->HDUNumber > 0 ? d->HDUNumber : hduNumber);
        }
      });
  d->Searching->setVisible(!complete);
  d->DefaultHDUNumber = numbers.isEmpty() ? hduNumber : numbers.first();
  const int current = this->setExtensions(numbers, texts, hduNumber);
  return this->readDescription(current >= 0 ? numbers[current] : hduNumber);
}

//-----------------------------------------------------------------------------
int qSlicerAstroSubCubeWidget::setExtensions(const QList<int>& numbers, const QStringList& texts, int hduNumber)
{
  Q_D(qSlicerAstroSubCubeWidget);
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
  d->ExtensionRow->setVisible(numbers.size() > 1);
  return current;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroSubCubeWidget::fileName() const
{
  Q_D(const qSlicerAstroSubCubeWidget);
  return d->FileName;
}

//-----------------------------------------------------------------------------
int qSlicerAstroSubCubeWidget::hduNumber() const
{
  Q_D(const qSlicerAstroSubCubeWidget);
  return d->HDUNumber;
}

//-----------------------------------------------------------------------------
int qSlicerAstroSubCubeWidget::defaultHDUNumber() const
{
  Q_D(const qSlicerAstroSubCubeWidget);
  return d->DefaultHDUNumber;
}

//-----------------------------------------------------------------------------
void qSlicerAstroSubCubeWidget::onExtensionChanged(int index)
{
  Q_D(qSlicerAstroSubCubeWidget);
  if (index >= 0)
    {
    this->readDescription(d->Extension->itemData(index).toInt());
    }
}

//-----------------------------------------------------------------------------
bool qSlicerAstroSubCubeWidget::readDescription(int hduNumber)
{
  Q_D(qSlicerAstroSubCubeWidget);
  std::string unit;
  if (d->FileName.isEmpty() ||
      !vtkSlicerAstroVolumeLogic::GetFITSDataDescription(d->FileName.toUtf8().constData(), hduNumber, d->Dimensions,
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
                            static_cast<QWidget*>(d->AxisLabels[axis]), d->Dashes[axis]})
      {
      widget->setVisible(used);
      }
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
void qSlicerAstroSubCubeWidget::setSubExtent(int i0, int i1, int j0, int j1, int k0, int k1)
{
  Q_D(qSlicerAstroSubCubeWidget);
  const int extent[6] = {i0, i1, j0, j1, k0, k1};
  for (int axis = 0; axis < 3; axis++)
    {
    const QSignalBlocker firstBlocker(d->First[axis]);
    const QSignalBlocker lastBlocker(d->Last[axis]);
    d->First[axis]->setValue(extent[2 * axis] + 1);
    d->Last[axis]->setValue(extent[2 * axis + 1] + 1);
    }
  this->updateSummary();
}

//-----------------------------------------------------------------------------
QList<int> qSlicerAstroSubCubeWidget::subExtent() const
{
  Q_D(const qSlicerAstroSubCubeWidget);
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
bool qSlicerAstroSubCubeWidget::isWhole() const
{
  Q_D(const qSlicerAstroSubCubeWidget);
  const QList<int> extent = this->subExtent();
  for (int axis = 0; axis < 3; axis++)
    {
    if (extent[2 * axis] != 0 || extent[2 * axis + 1] != d->Dimensions[axis] - 1)
      {
      return false;
      }
    }
  return true;
}

//-----------------------------------------------------------------------------
void qSlicerAstroSubCubeWidget::resetToWhole()
{
  Q_D(qSlicerAstroSubCubeWidget);
  this->setSubExtent(0, d->Dimensions[0] - 1, 0, d->Dimensions[1] - 1, 0, d->Dimensions[2] - 1);
}

//-----------------------------------------------------------------------------
double qSlicerAstroSubCubeWidget::wholeBytes() const
{
  Q_D(const qSlicerAstroSubCubeWidget);
  return static_cast<double>(d->Dimensions[0]) * d->Dimensions[1] * d->Dimensions[2] * d->BytesPerVoxel;
}

//-----------------------------------------------------------------------------
double qSlicerAstroSubCubeWidget::subCubeBytes() const
{
  Q_D(const qSlicerAstroSubCubeWidget);
  const QList<int> extent = this->subExtent();
  return static_cast<double>(extent[1] - extent[0] + 1) * (extent[3] - extent[2] + 1) *
         (extent[5] - extent[4] + 1) * d->BytesPerVoxel;
}

//-----------------------------------------------------------------------------
QVariantMap qSlicerAstroSubCubeWidget::loadProperties(bool whole) const
{
  Q_D(const qSlicerAstroSubCubeWidget);
  QVariantMap properties;
  properties["fileName"] = d->FileName;
  properties["hdu"] = d->HDUNumber;
  if (!whole && !this->isWhole())
    {
    QVariantList extent;
    for (int value : this->subExtent())
      {
      extent << value;
      }
    properties["subExtent"] = extent;
    }
  else
    {
    // the whole data: its size was shown
    properties["askLargeData"] = false;
    }
  return properties;
}

//-----------------------------------------------------------------------------
void qSlicerAstroSubCubeWidget::updateSummary()
{
  Q_D(qSlicerAstroSubCubeWidget);
  const QString times = QString::fromUtf8("×");
  const QString dims = d->Dimensions[2] > 1 ?
    QString("%1%2%3%4%5").arg(d->Dimensions[0]).arg(times).arg(d->Dimensions[1]).arg(times).arg(d->Dimensions[2]) :
    QString("%1%2%3").arg(d->Dimensions[0]).arg(times).arg(d->Dimensions[1]);
  const double memory = qSlicerAstroSubCubePage::physicalMemory();
  d->Whole->setText(tr("Whole data: %1 · %2%3").arg(dims, formatBytes(this->wholeBytes()),
    memory > 0. ? tr(" (memory of the computer: %1)").arg(formatBytes(memory)) : QString()));
  const QList<int> extent = this->subExtent();
  QString part = QString("%1%2%3").arg(extent[1] - extent[0] + 1).arg(times).arg(extent[3] - extent[2] + 1);
  if (d->Dimensions[2] > 1)
    {
    part += times + QString::number(extent[5] - extent[4] + 1);
    }
  d->Part->setText(tr("Part: %1 · %2").arg(part, formatBytes(this->subCubeBytes())));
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
  emit this->changed();
}
