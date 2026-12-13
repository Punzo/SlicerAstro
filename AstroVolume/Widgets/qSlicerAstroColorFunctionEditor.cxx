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
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

// CTK includes
#include <ctkDoubleSpinBox.h>
#include <ctkVTKScalarsToColorsView.h>

// VTK includes
#include <vtkAxis.h>
#include <vtkBrush.h>
#include <vtkChartXY.h>
#include <vtkColorTransferControlPointsItem.h>
#include <vtkColorTransferFunction.h>
#include <vtkColorTransferFunctionItem.h>
#include <vtkCommand.h>
#include <vtkCompositeTransferFunctionItem.h>
#include <vtkContextScene.h>
#include <vtkControlPointsItem.h>
#include <vtkDoubleArray.h>
#include <vtkPen.h>
#include <vtkPiecewiseControlPointsItem.h>
#include <vtkPiecewiseFunction.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>
#include <vtkRendererCollection.h>
#include <vtkStringArray.h>
#include <vtkTextProperty.h>
#include <vtkVolumeProperty.h>
#include <vtkWeakPointer.h>

// MRML includes
#include <vtkMRMLAstroVolumeNode.h>
#include <vtkMRMLVolumePropertyNode.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "qSlicerAstroColorFunctionEditor.h"
#include "qSlicerAstroColorPicker.h"
#include "qSlicerAstroTheme.h"

namespace
{
const char* OpacityFunction = "opacity";
const char* ColorFunction = "color";

//----------------------------------------------------------------------------
QToolButton* IconButton(const QString& iconName, const QString& toolTip, const QString& objectName, QWidget* parent)
{
  QToolButton* button = new QToolButton(parent);
  button->setObjectName(objectName);
  button->setToolTip(toolTip);
  button->setAutoRaise(true);
  button->setIcon(qSlicerAstroTheme::instance()->icon(iconName, "muted"));
  button->setIconSize(QSize(16, 16));
  return button;
}

//----------------------------------------------------------------------------
QString SigmaText(double multiple)
{
  // 3σ, 0.5σ, −3σ
  QString number = QString::number(multiple, 'g', 3);
  number.replace('-', QChar(0x2212));
  return number + QString::fromUtf8("σ");
}

//----------------------------------------------------------------------------
QString PointSigmaText(double multiple)
{
  // the value of a point: one decimal (16.1σ, −2.9σ), none from 100σ
  QString number = QString::number(multiple, 'f', std::fabs(multiple) < 99.95 ? 1 : 0);
  if (number == "-0.0")
    {
    number = "0.0";
    }
  number.replace('-', QChar(0x2212));
  return number + QString::fromUtf8("σ");
}

// the widest usual value of a point: the width kept by its label (the row
// does not move while a point is dragged)
const char* const WidestPointSigma = "\u221299.9\u03c3";

//----------------------------------------------------------------------------
// The labels of the value axis under the opacity chart, drawn by Qt (the
// fonts of VTK have no σ): at the tick marks of the chart
class TickStrip : public QWidget
{
public:
  using QWidget::QWidget;
  QVector<double> Values;
  QStringList Labels;
  double Minimum{0.};
  double Maximum{1.};
  // the ends of the axis, in the coordinates of the strip
  double Left{0.};
  double Right{0.};

protected:
  void paintEvent(QPaintEvent*) override
  {
    if (this->Values.isEmpty() || !(this->Maximum > this->Minimum) || !(this->Right > this->Left))
      {
      return;
      }
    QPainter painter(this);
    painter.setRenderHint(QPainter::TextAntialiasing);
    QFont font = qSlicerAstroTheme::instance()->font("mono");
    font.setPixelSize(10);
    painter.setFont(font);
    painter.setPen(qSlicerAstroTheme::instance()->color("muted"));
    const QFontMetrics metrics(font);
    int lastRight = -1000;
    for (int index = 0; index < this->Values.size() && index < this->Labels.size(); index++)
      {
      const double x = this->Left + (this->Values[index] - this->Minimum) / (this->Maximum - this->Minimum) *
        (this->Right - this->Left);
      const int width = metrics.horizontalAdvance(this->Labels[index]);
      int left = static_cast<int>(std::round(x - width / 2.));
      left = std::max(0, std::min(left, this->width() - width));
      // no labels on top of each other
      if (left < lastRight + 6)
        {
        continue;
        }
      painter.drawText(QRect(left, 0, width, this->height()), Qt::AlignCenter, this->Labels[index]);
      lastRight = left + width;
      }
  }
};

//----------------------------------------------------------------------------
template <class T>
T* FirstPlot(ctkVTKScalarsToColorsView* view)
{
  vtkChartXY* chart = view ? view->chart() : nullptr;
  for (vtkIdType index = 0; chart && index < chart->GetNumberOfPlots(); index++)
    {
    if (T* plot = T::SafeDownCast(chart->GetPlot(index)))
      {
      return plot;
      }
    }
  return nullptr;
}
} // end of anonymous namespace

//-----------------------------------------------------------------------------
class qSlicerAstroColorFunctionEditorPrivate
{
public:
  vtkPiecewiseFunction* opacityFunction() const;
  vtkColorTransferFunction* colorFunction() const;
  vtkControlPointsItem* currentItem() const;
  double noise() const;
  QString unit() const;

  vtkWeakPointer<vtkMRMLAstroVolumeNode> Volume;
  vtkWeakPointer<vtkMRMLVolumePropertyNode> PropertyNode;
  vtkWeakPointer<vtkPiecewiseFunction> OpacityTF;
  vtkWeakPointer<vtkColorTransferFunction> ColorTF;
  vtkWeakPointer<vtkControlPointsItem> OpacityPoints;
  vtkWeakPointer<vtkControlPointsItem> ColorPoints;
  vtkWeakPointer<vtkCompositeTransferFunctionItem> Composite;

  ctkVTKScalarsToColorsView* OpacityView{nullptr};
  ctkVTKScalarsToColorsView* ColorView{nullptr};
  TickStrip* Ticks{nullptr};
  QFrame* Charts{nullptr};
  QWidget* PointRow{nullptr};
  QLabel* PointTitle{nullptr};
  ctkDoubleSpinBox* ValueSpin{nullptr};
  QLabel* SigmaLabel{nullptr};
  QLabel* OpacityLabel{nullptr};
  ctkDoubleSpinBox* OpacitySpin{nullptr};
  QToolButton* ColorButton{nullptr};
  QToolButton* RemoveButton{nullptr};
  QLabel* Hint{nullptr};
  qSlicerAstroColorPicker* Picker{nullptr};

  QString CurrentFunction;
  double Range[2]{0., 1.};
  bool RangeSet{false};
  QStringList TickLabels;
};

//-----------------------------------------------------------------------------
vtkPiecewiseFunction* qSlicerAstroColorFunctionEditorPrivate::opacityFunction() const
{
  return this->OpacityTF.GetPointer();
}

//-----------------------------------------------------------------------------
vtkColorTransferFunction* qSlicerAstroColorFunctionEditorPrivate::colorFunction() const
{
  return this->ColorTF.GetPointer();
}

//-----------------------------------------------------------------------------
vtkControlPointsItem* qSlicerAstroColorFunctionEditorPrivate::currentItem() const
{
  if (this->CurrentFunction == OpacityFunction)
    {
    return this->OpacityPoints;
    }
  if (this->CurrentFunction == ColorFunction)
    {
    return this->ColorPoints;
    }
  return nullptr;
}

//-----------------------------------------------------------------------------
double qSlicerAstroColorFunctionEditorPrivate::noise() const
{
  return this->Volume ? this->Volume->GetDisplayThreshold() : 0.;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroColorFunctionEditorPrivate::unit() const
{
  return this->Volume ?
    qSlicerAstroTheme::displayUnit(QString::fromUtf8(this->Volume->GetAttribute("SlicerAstro.BUNIT"))) : QString();
}

//-----------------------------------------------------------------------------
qSlicerAstroColorFunctionEditor::qSlicerAstroColorFunctionEditor(QWidget* parent)
  : QWidget(parent)
  , d_ptr(new qSlicerAstroColorFunctionEditorPrivate)
{
  Q_D(qSlicerAstroColorFunctionEditor);
  this->setObjectName("ColorFunctionEditor");
  QVBoxLayout* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(6);

  // the charts in one rounded frame: the opacity curve (filled with the
  // colours) above the colour strip
  d->Charts = new QFrame(this);
  d->Charts->setObjectName("ColorFunctionCharts");
  d->Charts->setProperty("astroRole", "chart");
  QVBoxLayout* charts = new QVBoxLayout(d->Charts);
  charts->setContentsMargins(6, 6, 6, 6);
  charts->setSpacing(2);
  d->OpacityView = new ctkVTKScalarsToColorsView(d->Charts);
  d->OpacityView->setObjectName("ColorFunctionOpacityView");
  d->OpacityView->setMinimumHeight(140);
  d->OpacityView->setToolTip(tr("Opacity over the data values (the colours below the curve). Click to add a "
                                "point, drag a point to move it, Delete or the middle button removes it."));
  d->ColorView = new ctkVTKScalarsToColorsView(d->Charts);
  d->ColorView->setObjectName("ColorFunctionColorView");
  d->ColorView->setFixedHeight(40);
  d->ColorView->setToolTip(tr("Colours over the data values. Click to add a point, drag a point to move it, "
                              "double-click it to change its colour."));
  d->Ticks = new TickStrip(d->Charts);
  d->Ticks->setObjectName("ColorFunctionTicks");
  d->Ticks->setFixedHeight(14);
  d->Ticks->setToolTip(tr("Data values in units of the noise σ."));
  for (ctkVTKScalarsToColorsView* view : { d->OpacityView, d->ColorView })
    {
    view->setFocusPolicy(Qt::ClickFocus);
    view->installEventFilter(this);
    charts->addWidget(view);
    if (view == d->OpacityView)
      {
      charts->addWidget(d->Ticks);
      }
    }
  layout->addWidget(d->Charts);

  // the selected point
  d->PointRow = new QWidget(this);
  d->PointRow->setObjectName("ColorFunctionPoint");
  // two lines (no wider than the panel): the point and its removal, then
  // its value, opacity and colour
  QVBoxLayout* pointLines = new QVBoxLayout(d->PointRow);
  pointLines->setContentsMargins(0, 0, 0, 0);
  pointLines->setSpacing(4);
  QHBoxLayout* titleRow = new QHBoxLayout;
  titleRow->setSpacing(6);
  pointLines->addLayout(titleRow);
  QHBoxLayout* pointRow = new QHBoxLayout;
  pointRow->setSpacing(6);
  pointLines->addLayout(pointRow);
  d->PointTitle = new QLabel(d->PointRow);
  d->PointTitle->setProperty("astroRole", "label");
  titleRow->addWidget(d->PointTitle, 1);
  d->ValueSpin = new ctkDoubleSpinBox(d->PointRow);
  d->ValueSpin->setObjectName("ColorFunctionPointValue");
  d->ValueSpin->setToolTip(tr("Data value of the point."));
  d->ValueSpin->setMinimumWidth(96);
  QObject::connect(d->ValueSpin, SIGNAL(valueChanged(double)), this, SLOT(setCurrentPointValue(double)));
  pointRow->addWidget(d->ValueSpin, 1);
  d->SigmaLabel = new QLabel(d->PointRow);
  d->SigmaLabel->setObjectName("ColorFunctionPointSigma");
  d->SigmaLabel->setProperty("astroRole", "monoLabel");
  d->SigmaLabel->setToolTip(tr("The value in units of the noise σ of the data."));
  d->SigmaLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
  pointRow->addWidget(d->SigmaLabel);
  d->OpacityLabel = new QLabel(tr("opacity"), d->PointRow);
  d->OpacityLabel->setProperty("astroRole", "label");
  pointRow->addWidget(d->OpacityLabel);
  d->OpacitySpin = new ctkDoubleSpinBox(d->PointRow);
  d->OpacitySpin->setObjectName("ColorFunctionPointOpacity");
  d->OpacitySpin->setToolTip(tr("Opacity of the point (0 transparent, 1 opaque)."));
  d->OpacitySpin->setRange(0., 1.);
  d->OpacitySpin->setSingleStep(0.01);
  d->OpacitySpin->setDecimals(3);
  QObject::connect(d->OpacitySpin, SIGNAL(valueChanged(double)), this, SLOT(setCurrentPointOpacity(double)));
  pointRow->addWidget(d->OpacitySpin);
  d->ColorButton = new QToolButton(d->PointRow);
  d->ColorButton->setObjectName("ColorFunctionPointColor");
  d->ColorButton->setProperty("astroRole", "swatch");
  d->ColorButton->setCheckable(true);
  d->ColorButton->setIconSize(QSize(18, 18));
  d->ColorButton->setToolTip(tr("Colour of the point: show or hide the colours."));
  QObject::connect(d->ColorButton, &QToolButton::toggled, this, [d](bool shown) { d->Picker->setVisible(shown); });
  pointRow->addWidget(d->ColorButton);
  d->RemoveButton = IconButton("trash", tr("Remove the point (the first and last points stay)."),
                               "ColorFunctionPointRemove", d->PointRow);
  QObject::connect(d->RemoveButton, SIGNAL(clicked()), this, SLOT(removeCurrentPoint()));
  titleRow->addWidget(d->RemoveButton);
  layout->addWidget(d->PointRow);

  d->Picker = new qSlicerAstroColorPicker(this);
  d->Picker->setObjectName("ColorFunctionColorPicker");
  d->Picker->setVisible(false);
  QObject::connect(d->Picker, SIGNAL(colorChanged(QColor)), this, SLOT(setCurrentPointColor(QColor)));
  layout->addWidget(d->Picker);

  d->Hint = new QLabel(tr("Click to add a point · drag to move it · double-click a colour to change it"), this);
  d->Hint->setObjectName("ColorFunctionHint");
  d->Hint->setProperty("astroRole", "label");
  d->Hint->setWordWrap(true);
  layout->addWidget(d->Hint);

  QObject::connect(qSlicerAstroTheme::instance(), SIGNAL(themeChanged()), this, SLOT(applyTheme()));
  this->applyTheme();
  this->updateFromProperty();
}

//-----------------------------------------------------------------------------
qSlicerAstroColorFunctionEditor::~qSlicerAstroColorFunctionEditor() = default;

//-----------------------------------------------------------------------------
ctkVTKScalarsToColorsView* qSlicerAstroColorFunctionEditor::opacityView() const
{
  Q_D(const qSlicerAstroColorFunctionEditor);
  return d->OpacityView;
}

//-----------------------------------------------------------------------------
ctkVTKScalarsToColorsView* qSlicerAstroColorFunctionEditor::colorView() const
{
  Q_D(const qSlicerAstroColorFunctionEditor);
  return d->ColorView;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroColorFunctionEditor::currentFunction() const
{
  Q_D(const qSlicerAstroColorFunctionEditor);
  return d->currentItem() && d->currentItem()->GetCurrentPoint() >= 0 ? d->CurrentFunction : QString();
}

//-----------------------------------------------------------------------------
int qSlicerAstroColorFunctionEditor::currentPoint() const
{
  Q_D(const qSlicerAstroColorFunctionEditor);
  return d->currentItem() ? static_cast<int>(d->currentItem()->GetCurrentPoint()) : -1;
}

//-----------------------------------------------------------------------------
int qSlicerAstroColorFunctionEditor::pointCount(const QString& function) const
{
  Q_D(const qSlicerAstroColorFunctionEditor);
  if (function == OpacityFunction && d->opacityFunction())
    {
    return d->opacityFunction()->GetSize();
    }
  if (function == ColorFunction && d->colorFunction())
    {
    return d->colorFunction()->GetSize();
    }
  return 0;
}

//-----------------------------------------------------------------------------
QList<double> qSlicerAstroColorFunctionEditor::visibleRange() const
{
  Q_D(const qSlicerAstroColorFunctionEditor);
  return QList<double>() << d->Range[0] << d->Range[1];
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroColorFunctionEditor::tickLabels() const
{
  Q_D(const qSlicerAstroColorFunctionEditor);
  return d->TickLabels;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroColorFunctionEditor::pointText() const
{
  Q_D(const qSlicerAstroColorFunctionEditor);
  return d->PointRow->isHidden() ? QString() : (d->PointTitle->text() + " " + d->SigmaLabel->text()).trimmed();
}

//-----------------------------------------------------------------------------
void qSlicerAstroColorFunctionEditor::setVolumeNode(vtkMRMLNode* node)
{
  Q_D(qSlicerAstroColorFunctionEditor);
  vtkMRMLAstroVolumeNode* volume = vtkMRMLAstroVolumeNode::SafeDownCast(node);
  if (volume && !volume->GetScene())
    {
    volume = nullptr;
    }
  const bool changed = volume != d->Volume.GetPointer();
  this->qvtkReconnect(d->Volume, volume, vtkCommand::ModifiedEvent, this, SLOT(onPropertyModified()));
  this->qvtkReconnect(d->Volume, volume, vtkMRMLAstroVolumeNode::DisplayThresholdModifiedEvent,
                      this, SLOT(fitRange()));
  d->Volume = volume;
  if (changed)
    {
    d->RangeSet = false;
    d->CurrentFunction.clear();
    d->Picker->setVisible(false);
    }
  this->updateFromProperty();
}

//-----------------------------------------------------------------------------
void qSlicerAstroColorFunctionEditor::onPropertyModified()
{
  // after the changes of the property (a preset copied, a shift): once
  QTimer::singleShot(0, this, SLOT(updateFromProperty()));
}

//-----------------------------------------------------------------------------
void qSlicerAstroColorFunctionEditor::updateFromProperty()
{
  Q_D(qSlicerAstroColorFunctionEditor);
  vtkMRMLVolumePropertyNode* propertyNode = d->Volume ?
    vtkMRMLVolumePropertyNode::SafeDownCast(d->Volume->GetVolumePropertyNode()) : nullptr;
  if (propertyNode != d->PropertyNode.GetPointer())
    {
    this->qvtkReconnect(d->PropertyNode, propertyNode, vtkCommand::ModifiedEvent, this, SLOT(onPropertyModified()));
    d->PropertyNode = propertyNode;
    }
  vtkVolumeProperty* property = propertyNode ? propertyNode->GetVolumeProperty() : nullptr;
  vtkPiecewiseFunction* opacityTF = property ? property->GetScalarOpacity() : nullptr;
  vtkColorTransferFunction* colorTF = property ? property->GetRGBTransferFunction() : nullptr;

  // the plots (again when the functions are other objects)
  if (opacityTF != d->OpacityTF.GetPointer() || colorTF != d->ColorTF.GetPointer())
    {
    if (d->OpacityPoints)
      {
      this->qvtkDisconnect(d->OpacityPoints, vtkCommand::NoEvent, this, nullptr);
      }
    if (d->ColorPoints)
      {
      this->qvtkDisconnect(d->ColorPoints, vtkCommand::NoEvent, this, nullptr);
      }
    d->OpacityView->removeAllPlots();
    d->ColorView->removeAllPlots();
    d->OpacityTF = opacityTF;
    d->ColorTF = colorTF;
    d->OpacityPoints = nullptr;
    d->ColorPoints = nullptr;
    d->Composite = nullptr;
    if (opacityTF && colorTF)
      {
      // the points stay in the range of the data, opacities in 0-1 (the
      // charts show a margin around them)
      double range[2];
      colorTF->GetRange(range);
      double validBounds[4] = { range[0], range[1], 0., 1. };
      d->OpacityView->setValidBounds(validBounds);
      d->ColorView->setValidBounds(validBounds);
      d->Composite = vtkCompositeTransferFunctionItem::SafeDownCast(
        d->OpacityView->addCompositeFunction(colorTF, opacityTF, false, true));
      d->ColorView->addColorTransferFunction(colorTF, true);
      d->OpacityPoints = FirstPlot<vtkPiecewiseControlPointsItem>(d->OpacityView);
      d->ColorPoints = FirstPlot<vtkColorTransferControlPointsItem>(d->ColorView);
      for (vtkControlPointsItem* points : { d->OpacityPoints.GetPointer(), d->ColorPoints.GetPointer() })
        {
        if (!points)
          {
          continue;
          }
        // the first and last points hold the range of the data
        points->SetEndPointsXMovable(false);
        points->SetEndPointsRemovable(false);
        this->qvtkConnect(points, vtkControlPointsItem::CurrentPointChangedEvent,
                          this, SLOT(onCurrentPointChanged(vtkObject*)));
        this->qvtkConnect(points, vtkCommand::EndEvent, this, SLOT(onPointsEdited(vtkObject*)));
        }
      d->RangeSet = false;
      }
    this->applyTheme();
    }

  const bool hasFunctions = opacityTF && colorTF;
  d->Charts->setEnabled(hasFunctions);
  d->Hint->setVisible(hasFunctions);
  if (hasFunctions)
    {
    bool outside = !d->RangeSet;
    // a point outside the visible range (moved by the shift or stretch):
    // the range follows
    for (int index = 1; !outside && index + 1 < opacityTF->GetSize(); index++)
      {
      double node[4];
      opacityTF->GetNodeValue(index, node);
      outside = node[0] < d->Range[0] || node[0] > d->Range[1];
      }
    for (int index = 1; !outside && index + 1 < colorTF->GetSize(); index++)
      {
      double node[6];
      colorTF->GetNodeValue(index, node);
      outside = node[0] < d->Range[0] || node[0] > d->Range[1];
      }
    if (outside)
      {
      this->fitRange();
      }
    }

  // the selected point
  vtkControlPointsItem* item = d->currentItem();
  const int point = item ? static_cast<int>(item->GetCurrentPoint()) : -1;
  const bool opacity = d->CurrentFunction == OpacityFunction;
  const bool selected = hasFunctions && point >= 0 &&
    point < (opacity ? opacityTF->GetSize() : colorTF->GetSize());
  d->PointRow->setVisible(selected);
  if (!selected)
    {
    d->Picker->setVisible(false);
    const QSignalBlocker blocker(d->ColorButton);
    d->ColorButton->setChecked(false);
    return;
    }
  const int count = opacity ? opacityTF->GetSize() : colorTF->GetSize();
  double node[6] = { 0., 0., 0., 0., 0.5, 0. };
  if (opacity)
    {
    opacityTF->GetNodeValue(point, node);
    }
  else
    {
    colorTF->GetNodeValue(point, node);
    }
  d->PointTitle->setText(opacity ? tr("Opacity point %1/%2").arg(point + 1).arg(count) :
                                   tr("Colour point %1/%2").arg(point + 1).arg(count));
  const double width = d->Range[1] - d->Range[0];
  const double step = width > 0. ? std::pow(10., std::floor(std::log10(width)) - 2.) : 0.001;
  const bool endPoint = point == 0 || point == count - 1;
    {
    const QSignalBlocker blocker(d->ValueSpin);
    const QString unit = d->unit();
    d->ValueSpin->setSuffix(unit.isEmpty() ? QString() : QString(" ") + unit);
    d->ValueSpin->setDecimals(std::max(0, -static_cast<int>(std::floor(std::log10(step)))));
    d->ValueSpin->setSingleStep(step);
    d->ValueSpin->setRange(-1e30, 1e30);
    d->ValueSpin->setValue(node[0]);
    d->ValueSpin->setEnabled(!endPoint);
    }
  const double noise = d->noise();
  d->SigmaLabel->setText(noise > 0. ? PointSigmaText(node[0] / noise) : QString());
  d->SigmaLabel->setVisible(noise > 0.);
  d->OpacityLabel->setVisible(opacity);
  d->OpacitySpin->setVisible(opacity);
  if (opacity)
    {
    const QSignalBlocker blocker(d->OpacitySpin);
    d->OpacitySpin->setValue(node[1]);
    }
  d->ColorButton->setVisible(!opacity);
  if (!opacity)
    {
    const QColor color = QColor::fromRgbF(node[1], node[2], node[3]);
    d->ColorButton->setIcon(qSlicerAstroColorPicker::swatchIcon(color, 18));
    const QSignalBlocker blocker(d->Picker);
    d->Picker->setColor(color);
    }
  else
    {
    d->Picker->setVisible(false);
    const QSignalBlocker blocker(d->ColorButton);
    d->ColorButton->setChecked(false);
    }
  d->RemoveButton->setEnabled(!endPoint);
}

//-----------------------------------------------------------------------------
void qSlicerAstroColorFunctionEditor::fitRange()
{
  Q_D(qSlicerAstroColorFunctionEditor);
  vtkPiecewiseFunction* opacityTF = d->opacityFunction();
  vtkColorTransferFunction* colorTF = d->colorFunction();
  if (!opacityTF || !colorTF || opacityTF->GetSize() < 2)
    {
    return;
    }
  // around the inner points (and 0): the first and last points hold the
  // range of the data, mostly far from the points of the presets (deep
  // noise, bright sources)
  double first[4], last[4];
  opacityTF->GetNodeValue(0, first);
  opacityTF->GetNodeValue(opacityTF->GetSize() - 1, last);
  double innerMinimum = 0.;
  double innerMaximum = 0.;
  bool inner = false;
  auto include = [&](double value)
    {
    innerMinimum = inner ? std::min(innerMinimum, value) : std::min(0., value);
    innerMaximum = inner ? std::max(innerMaximum, value) : std::max(0., value);
    inner = true;
    };
  for (int index = 1; index + 1 < opacityTF->GetSize(); index++)
    {
    double node[4];
    opacityTF->GetNodeValue(index, node);
    include(node[0]);
    }
  for (int index = 1; index + 1 < colorTF->GetSize(); index++)
    {
    double node[6];
    colorTF->GetNodeValue(index, node);
    include(node[0]);
    }
  double minimum = first[0];
  double maximum = last[0];
  if (inner && innerMaximum > innerMinimum)
    {
    const double span = innerMaximum - innerMinimum;
    minimum = std::max(minimum, innerMinimum - 0.15 * span);
    maximum = std::min(maximum, innerMaximum + 0.3 * span);
    }
  if (!(maximum > minimum))
    {
    minimum = first[0];
    maximum = last[0] > first[0] ? last[0] : first[0] + 1.;
    }
  d->Range[0] = minimum;
  d->Range[1] = maximum;
  d->RangeSet = true;
  // room around the points: those at the ends of the range, at opacity 0
  // and 1, are not on the edges of the charts (easy to grab)
  const double margin = 0.03 * (maximum - minimum);
  const double left = minimum - margin;
  const double right = maximum + margin;
  for (ctkVTKScalarsToColorsView* view : { d->OpacityView, d->ColorView })
    {
    const double bottom = view == d->OpacityView ? -0.08 : 0.;
    const double top = view == d->OpacityView ? 1.08 : 1.;
    // the limits of the axes (per axis: left, bottom, right, top), then
    // their ranges (bottom, left, top, right)
    double bounds[8] = { bottom, top, left, right, bottom, top, left, right };
    view->setChartUserBounds(bounds);
    double extent[8] = { left, right, bottom, top, left, right, bottom, top };
    view->setChartUserExtent(extent);
    }

  // the ticks of the values: multiples of the noise (or plain values)
  vtkAxis* axis = d->OpacityView->chart()->GetAxis(vtkAxis::BOTTOM);
  vtkNew<vtkDoubleArray> positions;
  vtkNew<vtkStringArray> labels;
  d->TickLabels.clear();
  d->Ticks->Values.clear();
  const double noise = d->noise();
  if (noise > 0.)
    {
    const double span = (maximum - minimum) / noise;
    std::vector<double> multiples;
    if (span <= 40.)
      {
      multiples = { -15., -7., -3., 0., 3., 7., 15., 25., 35. };
      }
    else
      {
      // wider: 4 or 5 round multiples of σ
      const double step = std::pow(10., std::floor(std::log10(span / 4.)));
      const double rounded = span / step > 20. ? 5. * step : (span / step > 8. ? 2. * step : step);
      for (double multiple = std::ceil(minimum / noise / rounded) * rounded; multiple <= maximum / noise;
           multiple += rounded)
        {
        multiples.push_back(multiple);
        }
      }
    for (double multiple : multiples)
      {
      const double value = multiple * noise;
      if (value >= minimum && value <= maximum)
        {
        positions->InsertNextValue(value);
        labels->InsertNextValue("");
        d->TickLabels << SigmaText(multiple);
        d->Ticks->Values << value;
        }
      }
    }
  else
    {
    for (double value : qSlicerAstroTheme::niceTicks(minimum, maximum, 4))
      {
      positions->InsertNextValue(value);
      labels->InsertNextValue("");
      d->TickLabels << qSlicerAstroTheme::tickLabel(value);
      d->Ticks->Values << value;
      }
    }
  // the tick marks in the chart, their labels under it (Qt)
  axis->SetCustomTickPositions(positions, labels);
  axis->SetLabelsVisible(false);
  axis->SetTicksVisible(true);
  axis->Update();
  d->Ticks->Labels = d->TickLabels;
  d->Ticks->Minimum = left;
  d->Ticks->Maximum = right;
  d->OpacityView->scene()->SetDirty(true);
  d->ColorView->scene()->SetDirty(true);
  d->OpacityView->renderWindow()->Render();
  d->ColorView->renderWindow()->Render();
  this->updateTickLabels();
}

//-----------------------------------------------------------------------------
void qSlicerAstroColorFunctionEditor::updateTickLabels()
{
  Q_D(qSlicerAstroColorFunctionEditor);
  // the ends of the value axis (scene pixels of the chart, from its last
  // render) in the coordinates of the strip
  vtkAxis* axis = d->OpacityView->chart()->GetAxis(vtkAxis::BOTTOM);
  const double scale = d->OpacityView->devicePixelRatioF() > 0. ? d->OpacityView->devicePixelRatioF() : 1.;
  const int offset = d->OpacityView->mapTo(d->Charts, QPoint(0, 0)).x() - d->Ticks->mapTo(d->Charts, QPoint(0, 0)).x();
  d->Ticks->Left = offset + axis->GetPoint1()[0] / scale;
  d->Ticks->Right = offset + axis->GetPoint2()[0] / scale;
  d->Ticks->update();
}

//-----------------------------------------------------------------------------
void qSlicerAstroColorFunctionEditor::onCurrentPointChanged(vtkObject* caller)
{
  Q_D(qSlicerAstroColorFunctionEditor);
  vtkControlPointsItem* item = vtkControlPointsItem::SafeDownCast(caller);
  if (!item || item->GetCurrentPoint() < 0)
    {
    // the point of the other chart stays selected
    if (item && item == d->currentItem())
      {
      this->updateFromProperty();
      }
    return;
    }
  d->CurrentFunction = item == d->OpacityPoints.GetPointer() ? OpacityFunction : ColorFunction;
  // one selected point: the one of the other chart is deselected
  vtkControlPointsItem* other = item == d->OpacityPoints.GetPointer() ? d->ColorPoints : d->OpacityPoints;
  if (other && other->GetCurrentPoint() >= 0)
    {
    other->SetCurrentPoint(-1);
    }
  this->updateFromProperty();
}

//-----------------------------------------------------------------------------
void qSlicerAstroColorFunctionEditor::onPointsEdited(vtkObject* caller)
{
  Q_UNUSED(caller);
  emit this->edited();
  this->updateFromProperty();
}

//-----------------------------------------------------------------------------
void qSlicerAstroColorFunctionEditor::selectPoint(const QString& function, int index)
{
  Q_D(qSlicerAstroColorFunctionEditor);
  vtkControlPointsItem* item = function == OpacityFunction ? d->OpacityPoints :
    (function == ColorFunction ? d->ColorPoints : nullptr);
  if (!item)
    {
    d->CurrentFunction.clear();
    this->updateFromProperty();
    return;
    }
  d->CurrentFunction = function;
  item->SetCurrentPoint(index);
  this->updateFromProperty();
}

//-----------------------------------------------------------------------------
void qSlicerAstroColorFunctionEditor::setCurrentPointValue(double value)
{
  Q_D(qSlicerAstroColorFunctionEditor);
  const int point = this->currentPoint();
  if (point < 0)
    {
    return;
    }
  // between its neighbours, as when dragged
  if (d->CurrentFunction == OpacityFunction && d->opacityFunction())
    {
    vtkPiecewiseFunction* tf = d->opacityFunction();
    if (point == 0 || point + 1 >= tf->GetSize())
      {
      return;
      }
    double previous[4], node[4], next[4];
    tf->GetNodeValue(point - 1, previous);
    tf->GetNodeValue(point, node);
    tf->GetNodeValue(point + 1, next);
    const double margin = 1e-6 * (next[0] - previous[0]);
    node[0] = std::min(std::max(value, previous[0] + margin), next[0] - margin);
    tf->SetNodeValue(point, node);
    }
  else if (d->CurrentFunction == ColorFunction && d->colorFunction())
    {
    vtkColorTransferFunction* tf = d->colorFunction();
    if (point == 0 || point + 1 >= tf->GetSize())
      {
      return;
      }
    double previous[6], node[6], next[6];
    tf->GetNodeValue(point - 1, previous);
    tf->GetNodeValue(point, node);
    tf->GetNodeValue(point + 1, next);
    const double margin = 1e-6 * (next[0] - previous[0]);
    node[0] = std::min(std::max(value, previous[0] + margin), next[0] - margin);
    tf->SetNodeValue(point, node);
    }
  else
    {
    return;
    }
  emit this->edited();
  this->updateFromProperty();
}

//-----------------------------------------------------------------------------
void qSlicerAstroColorFunctionEditor::setCurrentPointOpacity(double opacity)
{
  Q_D(qSlicerAstroColorFunctionEditor);
  const int point = this->currentPoint();
  vtkPiecewiseFunction* tf = d->opacityFunction();
  if (point < 0 || d->CurrentFunction != OpacityFunction || !tf || point >= tf->GetSize())
    {
    return;
    }
  double node[4];
  tf->GetNodeValue(point, node);
  node[1] = std::min(1., std::max(0., opacity));
  tf->SetNodeValue(point, node);
  emit this->edited();
  this->updateFromProperty();
}

//-----------------------------------------------------------------------------
void qSlicerAstroColorFunctionEditor::setCurrentPointColor(const QColor& color)
{
  Q_D(qSlicerAstroColorFunctionEditor);
  const int point = this->currentPoint();
  vtkColorTransferFunction* tf = d->colorFunction();
  if (point < 0 || d->CurrentFunction != ColorFunction || !tf || point >= tf->GetSize() || !color.isValid())
    {
    return;
    }
  double node[6];
  tf->GetNodeValue(point, node);
  node[1] = color.redF();
  node[2] = color.greenF();
  node[3] = color.blueF();
  tf->SetNodeValue(point, node);
  emit this->edited();
  this->updateFromProperty();
}

//-----------------------------------------------------------------------------
void qSlicerAstroColorFunctionEditor::removeCurrentPoint()
{
  Q_D(qSlicerAstroColorFunctionEditor);
  vtkControlPointsItem* item = d->currentItem();
  const int point = this->currentPoint();
  const int count = this->pointCount(d->CurrentFunction);
  if (!item || point <= 0 || point + 1 >= count)
    {
    return;
    }
  if (d->CurrentFunction == OpacityFunction)
    {
    double node[4];
    d->opacityFunction()->GetNodeValue(point, node);
    d->opacityFunction()->RemovePoint(node[0]);
    }
  else
    {
    double node[6];
    d->colorFunction()->GetNodeValue(point, node);
    d->colorFunction()->RemovePoint(node[0]);
    }
  item->SetCurrentPoint(-1);
  emit this->edited();
  this->updateFromProperty();
}

//-----------------------------------------------------------------------------
bool qSlicerAstroColorFunctionEditor::eventFilter(QObject* object, QEvent* event)
{
  Q_D(qSlicerAstroColorFunctionEditor);
  if (object == d->OpacityView && (event->type() == QEvent::Resize || event->type() == QEvent::Show))
    {
    // the axis follows the size of the chart (after its render)
    QTimer::singleShot(0, this, [this, d]()
      {
      d->OpacityView->renderWindow()->Render();
      this->updateTickLabels();
      });
    }
  if (object == d->OpacityView || object == d->ColorView)
    {
    if (event->type() == QEvent::MouseButtonDblClick)
      {
      // no colour dialog: the colours of the point inline
      if (object == d->ColorView && this->currentFunction() == ColorFunction)
        {
        d->ColorButton->setChecked(true);
        }
      return true;
      }
    if (event->type() == QEvent::KeyPress)
      {
      QKeyEvent* key = static_cast<QKeyEvent*>(event);
      if (key->key() == Qt::Key_Delete || key->key() == Qt::Key_Backspace)
        {
        this->removeCurrentPoint();
        return true;
        }
      }
    }
  return this->QWidget::eventFilter(object, event);
}

//-----------------------------------------------------------------------------
void qSlicerAstroColorFunctionEditor::applyTheme()
{
  Q_D(qSlicerAstroColorFunctionEditor);
  qSlicerAstroTheme* theme = qSlicerAstroTheme::instance();
  // (the font of the theme: after the style sheet)
  d->SigmaLabel->ensurePolished();
  d->SigmaLabel->setMinimumWidth(d->SigmaLabel->fontMetrics().horizontalAdvance(QString::fromUtf8(WidestPointSigma)) + 2);
  const QColor background = theme->color("bg");
  const QColor line = theme->color("line-strong");
  const QColor muted = theme->color("muted");
  const QColor text = theme->color("text");
  const QColor accent = theme->color("accent");
  const double scale = this->devicePixelRatioF();
  for (ctkVTKScalarsToColorsView* view : { d->OpacityView, d->ColorView })
    {
    vtkRenderer* renderer = view->renderWindow() && view->renderWindow()->GetRenderers() ?
      view->renderWindow()->GetRenderers()->GetFirstRenderer() : nullptr;
    if (renderer)
      {
      renderer->SetBackground(background.redF(), background.greenF(), background.blueF());
      }
    vtkChartXY* chart = view->chart();
    for (int index = 0; index < 4; index++)
      {
      vtkAxis* axis = chart->GetAxis(index);
      axis->GetPen()->SetColorF(line.redF(), line.greenF(), line.blueF());
      axis->GetPen()->SetOpacityF(0.6);
      axis->GetGridPen()->SetOpacityF(0.);
      }
    for (vtkIdType index = 0; index < chart->GetNumberOfPlots(); index++)
      {
      if (vtkControlPointsItem* points = vtkControlPointsItem::SafeDownCast(chart->GetPlot(index)))
        {
        points->SetScreenPointRadius(6.f * scale);
        points->GetPen()->SetColorF(text.redF(), text.greenF(), text.blueF());
        points->GetPen()->SetWidth(1.5f * scale);
        points->GetSelectedPointPen()->SetColorF(accent.redF(), accent.greenF(), accent.blueF());
        points->GetSelectedPointPen()->SetWidth(2.5f * scale);
        points->GetSelectedPointBrush()->SetColorF(accent.redF(), accent.greenF(), accent.blueF());
        }
      }
    }
  // the opacity curve, and the values in σ under it
  if (d->Composite)
    {
    d->Composite->GetPolyLinePen()->SetLineType(vtkPen::SOLID_LINE);
    d->Composite->GetPolyLinePen()->SetColorF(text.redF(), text.greenF(), text.blueF());
    d->Composite->GetPolyLinePen()->SetWidth(1.5f * scale);
    }
  vtkAxis* bottom = d->OpacityView->chart()->GetAxis(vtkAxis::BOTTOM);
  bottom->GetLabelProperties()->SetColor(muted.redF(), muted.greenF(), muted.blueF());
  bottom->GetLabelProperties()->SetFontSize(static_cast<int>(std::round(10 * scale)));
  bottom->GetLabelProperties()->SetFontFamilyToArial();
  for (ctkVTKScalarsToColorsView* view : { d->OpacityView, d->ColorView })
    {
    view->scene()->SetDirty(true);
    if (view->renderWindow())
      {
      view->renderWindow()->Render();
      }
    }
}
