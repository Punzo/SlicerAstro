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
#include <QDoubleSpinBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QStyle>

#include <algorithm>
#include <cmath>
#include <limits>

#include "qSlicerAstroValueField.h"
#include "qSlicerAstroTheme.h"

namespace
{
//-----------------------------------------------------------------------------
// A spin box that can step to the next power of 2 (the arrow keys, the wheel)
class StepSpinBox : public QDoubleSpinBox
{
public:
  using QDoubleSpinBox::QDoubleSpinBox;

  bool PowersOfTwo{false};
  // the last step up (0: none)
  double LastStep{0.};

  void stepBy(int steps) override
  {
    if (!this->PowersOfTwo)
      {
      QDoubleSpinBox::stepBy(steps);
      return;
      }
    // what is being typed counts first, as in QDoubleSpinBox
    this->interpretText();
    double value = this->value();
    const int direction = steps > 0 ? 1 : -1;
    for (int step = 0; step != steps && value > 0.; step += direction)
      {
      // from a value between two powers (e.g. 12), the nearest on that side
      const double exponent = std::log2(value);
      const double next = std::exp2(direction > 0 ? std::floor(exponent) + 1. : std::ceil(exponent) - 1.);
      // (a larger value typed stays)
      value = direction > 0 && this->LastStep > 0. ? std::max(value, std::min(next, this->LastStep)) : next;
      }
    this->setValue(value);
    this->selectAll();
  }

  QString textFromValue(double value) const override
  {
    QString text = QDoubleSpinBox::textFromValue(value);
    const QString point = this->locale().decimalPoint();
    if (this->PowersOfTwo && text.contains(point))
      {
      while (text.endsWith(this->locale().zeroDigit()))
        {
        text.chop(1);
        }
      if (text.endsWith(point))
        {
        text.chop(point.size());
        }
      }
    return text;
  }
};
}

//-----------------------------------------------------------------------------
qSlicerAstroValueField::qSlicerAstroValueField(QWidget* parent)
  : QFrame(parent)
  , SpinBox(new StepSpinBox(this))
  , LeadingLabel(new QLabel(this))
  , UnitLabel(new QLabel(this))
{
  this->setProperty("astroRole", "field");
  this->setCursor(Qt::IBeamCursor);
  this->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  QHBoxLayout* layout = new QHBoxLayout(this);
  layout->setContentsMargins(9, 1, 9, 1);
  layout->setSpacing(6);
  this->LeadingLabel->setProperty("astroRole", "unit");
  this->LeadingLabel->hide();
  this->UnitLabel->setProperty("astroRole", "unit");
  this->UnitLabel->hide();
  // no steppers: the buttons have no width in the style sheet (a spin box
  // without buttons and with a styled box loses its edit area in Qt)
  this->SpinBox->setFrame(false);
  this->SpinBox->setKeyboardTracking(false);
  this->SpinBox->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
  this->SpinBox->setRange(-std::numeric_limits<double>::max(), std::numeric_limits<double>::max());
  this->SpinBox->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  this->SpinBox->setMinimumWidth(30);
  this->SpinBox->installEventFilter(this);
  layout->addWidget(this->LeadingLabel);
  layout->addWidget(this->SpinBox, 1);
  layout->addWidget(this->UnitLabel);
  this->setFocusProxy(this->SpinBox);
  QObject::connect(this->SpinBox, SIGNAL(valueChanged(double)), this, SLOT(onSpinBoxValueChanged(double)));
  QObject::connect(this->SpinBox, SIGNAL(editingFinished()), this, SIGNAL(editingFinished()));
}

//-----------------------------------------------------------------------------
qSlicerAstroValueField::~qSlicerAstroValueField() = default;

//-----------------------------------------------------------------------------
double qSlicerAstroValueField::value() const
{
  return this->Value;
}

namespace
{
//-----------------------------------------------------------------------------
// the value a spin box shows for a value (QDoubleSpinBox rounds to its decimals)
double Shown(const QDoubleSpinBox* spinBox, double value)
{
  return QString::number(value, 'f', spinBox->decimals()).toDouble();
}
}

//-----------------------------------------------------------------------------
double qSlicerAstroValueField::valueFromShown(double shown) const
{
  // the rounded limits of the spin box stand for the exact limits of the
  // field (e.g. the data maximum, not its rounding, which would exclude it)
  if (shown == this->SpinBox->maximum() && Shown(this->SpinBox, this->Maximum) == shown)
    {
    return this->Maximum;
    }
  if (shown == this->SpinBox->minimum() && Shown(this->SpinBox, this->Minimum) == shown)
    {
    return this->Minimum;
    }
  return shown;
}

//-----------------------------------------------------------------------------
void qSlicerAstroValueField::showValue(double value)
{
  const double previous = this->Value;
  if (!std::isnan(value))
    {
    value = std::min(std::max(value, this->Minimum), this->Maximum);
    }
  this->Updating = true;
  this->SpinBox->setValue(value);
  this->Updating = false;
  // the exact value, unless the spin box could not show it (e.g. a limit of
  // the spin box itself)
  const double shown = this->SpinBox->value();
  this->Value = Shown(this->SpinBox, value) == shown ? value : this->valueFromShown(shown);
  if (this->Value != previous && !(std::isnan(this->Value) && std::isnan(previous)))
    {
    emit this->valueChanged(this->Value);
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroValueField::setValue(double value)
{
  this->showValue(value);
}

//-----------------------------------------------------------------------------
void qSlicerAstroValueField::onSpinBoxValueChanged(double shown)
{
  if (this->Updating)
    {
    return;
    }
  // edited by the user (or a limit of the spin box changed directly)
  this->Value = this->valueFromShown(shown);
  emit this->valueChanged(this->Value);
}

//-----------------------------------------------------------------------------
QString qSlicerAstroValueField::unit() const
{
  return this->UnitLabel->text();
}

//-----------------------------------------------------------------------------
void qSlicerAstroValueField::setUnit(const QString& unit)
{
  this->UnitLabel->setText(qSlicerAstroTheme::displayUnit(unit));
  this->UnitLabel->setVisible(!unit.isEmpty());
}

//-----------------------------------------------------------------------------
QString qSlicerAstroValueField::leadingText() const
{
  return this->LeadingLabel->text();
}

//-----------------------------------------------------------------------------
void qSlicerAstroValueField::setLeadingText(const QString& text)
{
  this->LeadingLabel->setText(text);
  this->LeadingLabel->setVisible(!text.isEmpty());
}

//-----------------------------------------------------------------------------
int qSlicerAstroValueField::decimals() const
{
  return this->SpinBox->decimals();
}

//-----------------------------------------------------------------------------
void qSlicerAstroValueField::setDecimals(int decimals)
{
  // only the display changes: the value is shown again at the new precision
  this->Updating = true;
  this->SpinBox->setDecimals(decimals);
  this->Updating = false;
  this->showValue(this->Value);
}

//-----------------------------------------------------------------------------
void qSlicerAstroValueField::setRange(double minimum, double maximum)
{
  // as QDoubleSpinBox: a maximum below the minimum leaves the minimum only
  this->Minimum = minimum;
  this->Maximum = std::max(minimum, maximum);
  this->Updating = true;
  this->SpinBox->setRange(minimum, maximum);
  this->Updating = false;
  // the value changes (valueChanged) only when the range excludes it
  this->showValue(this->Value);
}

//-----------------------------------------------------------------------------
void qSlicerAstroValueField::setSingleStep(double step)
{
  this->SpinBox->setSingleStep(step);
}

//-----------------------------------------------------------------------------
void qSlicerAstroValueField::setPowerOfTwoSteps(bool powers, double last)
{
  StepSpinBox* spinBox = static_cast<StepSpinBox*>(this->SpinBox);
  spinBox->PowersOfTwo = powers;
  spinBox->LastStep = last;
  // the value shown again, with or without trailing zeros
  this->setDecimals(this->decimals());
}

//-----------------------------------------------------------------------------
QDoubleSpinBox* qSlicerAstroValueField::spinBox() const
{
  return this->SpinBox;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroValueField::eventFilter(QObject* watched, QEvent* event)
{
  if (watched == this->SpinBox && (event->type() == QEvent::FocusIn || event->type() == QEvent::FocusOut))
    {
    // the field shows the focus of its spin box (no :focus-within in style sheets)
    this->setProperty("focused", event->type() == QEvent::FocusIn);
    this->style()->unpolish(this);
    this->style()->polish(this);
    this->update();
    }
  return QFrame::eventFilter(watched, event);
}

//-----------------------------------------------------------------------------
void qSlicerAstroValueField::mousePressEvent(QMouseEvent* event)
{
  this->SpinBox->setFocus(Qt::MouseFocusReason);
  QFrame::mousePressEvent(event);
}
