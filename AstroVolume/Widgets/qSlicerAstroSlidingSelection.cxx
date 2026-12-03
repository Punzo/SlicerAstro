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
#include <QAbstractButton>
#include <QButtonGroup>
#include <QEasingCurve>
#include <QEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStyle>
#include <QVariantAnimation>

// STD includes
#include <algorithm>
#include <cmath>

#include "qSlicerAstroAnimation.h"
#include "qSlicerAstroSlidingSelection.h"
#include "qSlicerAstroTheme.h"

namespace
{
const char* SelectionProperty = "astroSlidingSelection";
const int SlideDuration = 260;

/// Interpolation of an edge from a to b
double Mix(double a, double b, double t)
{
  return a + (b - a) * t;
}
}

//-----------------------------------------------------------------------------
qSlicerAstroSlidingSelection* qSlicerAstroSlidingSelection::attach(QButtonGroup* group, const QString& style)
{
  if (!group)
    {
    return nullptr;
    }
  if (qSlicerAstroSlidingSelection* existing =
        qobject_cast<qSlicerAstroSlidingSelection*>(group->property(SelectionProperty).value<QObject*>()))
    {
    return existing;
    }
  QWidget* parent = nullptr;
  for (QAbstractButton* button : group->buttons())
    {
    parent = button->parentWidget();
    break;
    }
  if (!parent)
    {
    return nullptr;
    }
  qSlicerAstroSlidingSelection* selection = new qSlicerAstroSlidingSelection(group, style, parent);
  group->setProperty(SelectionProperty, QVariant::fromValue<QObject*>(selection));
  return selection;
}

//-----------------------------------------------------------------------------
qSlicerAstroSlidingSelection::qSlicerAstroSlidingSelection(QButtonGroup* group, const QString& style,
                                                           QWidget* parent)
  : QWidget(parent)
  , Group(group)
  , Style(style)
  , Animation(new QVariantAnimation(this))
{
  this->setObjectName("AstroSlidingSelection");
  this->setAttribute(Qt::WA_TransparentForMouseEvents, true);
  this->setAttribute(Qt::WA_NoSystemBackground, true);
  this->setFocusPolicy(Qt::NoFocus);
  this->Animation->setStartValue(0.);
  this->Animation->setEndValue(1.);
  QObject::connect(this->Animation, &QVariantAnimation::valueChanged, this, [this](const QVariant& value)
    {
    // the leading edge goes first, the trailing one catches up (a little
    // stretch on the way)
    const double t = value.toDouble();
    const QRectF target = this->targetRect();
    const double lead = QEasingCurve(QEasingCurve::OutCubic).valueForProgress(std::min(1., t * 1.45));
    const double trail = QEasingCurve(QEasingCurve::InOutCubic).valueForProgress(t);
    const double across = QEasingCurve(QEasingCurve::OutCubic).valueForProgress(t);
    QRectF rect;
    const bool horizontal = std::abs(target.center().x() - this->Start.center().x()) >=
                            std::abs(target.center().y() - this->Start.center().y());
    if (horizontal)
      {
      const bool forward = target.center().x() > this->Start.center().x();
      const double left = Mix(this->Start.left(), target.left(), forward ? trail : lead);
      const double right = Mix(this->Start.right(), target.right(), forward ? lead : trail);
      rect = QRectF(QPointF(left, Mix(this->Start.top(), target.top(), across)),
                    QPointF(right, Mix(this->Start.bottom(), target.bottom(), across)));
      }
    else
      {
      const bool forward = target.center().y() > this->Start.center().y();
      const double top = Mix(this->Start.top(), target.top(), forward ? trail : lead);
      const double bottom = Mix(this->Start.bottom(), target.bottom(), forward ? lead : trail);
      rect = QRectF(QPointF(Mix(this->Start.left(), target.left(), across), top),
                    QPointF(Mix(this->Start.right(), target.right(), across), bottom));
      }
    this->setCurrentRect(rect);
    });
  QObject::connect(this->Animation, &QVariantAnimation::finished, this, [this]() { this->follow(false); });
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
  // (Qt 5 also has buttonToggled(int, bool))
  QObject::connect(group, &QButtonGroup::buttonToggled, this, [this](QAbstractButton*, bool checked)
#else
  QObject::connect(group, QOverload<QAbstractButton*, bool>::of(&QButtonGroup::buttonToggled), this,
                   [this](QAbstractButton*, bool checked)
#endif
    {
    if (checked)
      {
      this->follow(true);
      }
    else if (this->Group && !this->Group->checkedButton())
      {
      // none checked (e.g. a layout that is not in the choices)
      this->follow(false);
      }
    });
  QObject::connect(qSlicerAstroTheme::instance(), &qSlicerAstroTheme::themeChanged, this,
                   [this]() { this->update(); });
  parent->installEventFilter(this);
  this->trackButtons();
  this->lower();
  this->follow(false);
}

//-----------------------------------------------------------------------------
qSlicerAstroSlidingSelection::~qSlicerAstroSlidingSelection() = default;

//-----------------------------------------------------------------------------
QAbstractButton* qSlicerAstroSlidingSelection::currentButton() const
{
  return this->Current;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroSlidingSelection::isSliding() const
{
  return this->Animation->state() == QAbstractAnimation::Running;
}

//-----------------------------------------------------------------------------
void qSlicerAstroSlidingSelection::trackButtons()
{
  if (!this->Group)
    {
    return;
    }
  for (QAbstractButton* button : this->Group->buttons())
    {
    if (this->Tracked.contains(button) || button->parentWidget() != this->parentWidget())
      {
      continue;
      }
    this->Tracked.insert(button);
    // (the style sheet leaves their checked background to the selection)
    button->setProperty("astroSliding", true);
    button->style()->unpolish(button);
    button->style()->polish(button);
    button->update();
    button->installEventFilter(this);
    QObject::connect(button, &QObject::destroyed, this, [this, button]() { this->Tracked.remove(button); });
    }
}

//-----------------------------------------------------------------------------
QRectF qSlicerAstroSlidingSelection::targetRect() const
{
  QAbstractButton* button = this->Group ? this->Group->checkedButton() : nullptr;
  if (!button || button->isHidden() || !this->Tracked.contains(button))
    {
    return QRectF();
    }
  return QRectF(button->geometry());
}

//-----------------------------------------------------------------------------
void qSlicerAstroSlidingSelection::setCurrentRect(const QRectF& rect)
{
  this->Rect = rect;
  if (rect.isEmpty())
    {
    this->hide();
    return;
    }
  this->setGeometry(rect.toAlignedRect());
  this->show();
  this->lower();
  this->update();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSlidingSelection::follow(bool animate)
{
  this->trackButtons();
  QAbstractButton* button = this->Group ? this->Group->checkedButton() : nullptr;
  const QRectF target = this->targetRect();
  const bool moving = animate && button != this->Current && this->Current && !this->Rect.isEmpty() &&
                      !target.isEmpty() && this->parentWidget()->isVisible() &&
                      qSlicerAstroAnimation::duration(SlideDuration) > 0;
  this->Current = button;
  if (moving)
    {
    this->Start = this->Rect;
    this->Animation->stop();
    this->Animation->setDuration(SlideDuration);
    this->Animation->start();
    return;
    }
  if (this->isSliding())
    {
    // (a button moved while sliding: the slide goes on to its new place)
    return;
    }
  this->setCurrentRect(target);
}

//-----------------------------------------------------------------------------
bool qSlicerAstroSlidingSelection::eventFilter(QObject* object, QEvent* event)
{
  switch (event->type())
    {
    case QEvent::Move:
    case QEvent::Resize:
    case QEvent::Show:
    case QEvent::Hide:
    case QEvent::LayoutRequest:
    case QEvent::ChildAdded:
      this->follow(false);
      break;
    case QEvent::EnabledChange:
      this->update();
      break;
    default:
      break;
    }
  return QWidget::eventFilter(object, event);
}

//-----------------------------------------------------------------------------
void qSlicerAstroSlidingSelection::paintEvent(QPaintEvent* event)
{
  Q_UNUSED(event);
  qSlicerAstroTheme* theme = qSlicerAstroTheme::instance();
  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing);
  const QRectF box = QRectF(this->rect()).adjusted(0.5, 0.5, -0.5, -0.5);
  const bool enabled = !this->Current || this->Current->isEnabled();
  painter.setOpacity(enabled ? 1. : 0.5);
  QPainterPath path;
  if (this->Style == "toolbar")
    {
    path.addRoundedRect(box, 8., 8.);
    painter.fillPath(path, theme->color("accent-soft"));
    }
  else if (this->Style == "rail")
    {
    path.addRoundedRect(box, 10., 10.);
    painter.fillPath(path, theme->color("raised"));
    // the accent bar on the left
    painter.setClipPath(path);
    painter.fillRect(QRectF(0., 0., 3., this->height()), theme->color("accent"));
    }
  else if (this->Style == "tab")
    {
    path.addRoundedRect(box.adjusted(0.5, 0.5, -0.5, -0.5), 8., 8.);
    QColor fill = theme->color("accent");
    fill.setAlpha(40);
    painter.fillPath(path, fill);
    }
  else
    {
    // segmented
    path.addRoundedRect(box, 6., 6.);
    painter.fillPath(path, theme->color("raised"));
    painter.setPen(QPen(theme->color("line-strong"), 1.));
    painter.drawPath(path);
    }
}
