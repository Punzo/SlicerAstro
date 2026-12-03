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
#include <QEasingCurve>
#include <QGraphicsOpacityEffect>
#include <QPointer>
#include <QPropertyAnimation>
#include <QSettings>
#include <QStackedWidget>
#include <QVariant>
#include <QWidget>

#include "qSlicerAstroAnimation.h"

namespace
{
const char* ExpandAnimationName = "AstroExpandAnimation";
const char* FadeAnimationName = "AstroFadeAnimation";
const char* ExpandedProperty = "astroExpanded";

/// Stops (and deletes) a running animation of the widget
void StopAnimation(QWidget* widget, const char* name)
{
  if (QPropertyAnimation* running = widget->findChild<QPropertyAnimation*>(name, Qt::FindDirectChildrenOnly))
    {
    running->stop();
    delete running;
    }
}
}

//-----------------------------------------------------------------------------
bool qSlicerAstroAnimation::enabled()
{
  if (qEnvironmentVariable("SLICERASTRO_ANIMATIONS") == "0")
    {
    return false;
    }
  return QSettings().value("SlicerAstro/Animations", true).toBool();
}

//-----------------------------------------------------------------------------
int qSlicerAstroAnimation::duration(int milliseconds)
{
  return qSlicerAstroAnimation::enabled() ? milliseconds : 0;
}

//-----------------------------------------------------------------------------
void qSlicerAstroAnimation::setExpanded(QWidget* widget, bool expanded, int milliseconds)
{
  if (!widget)
    {
    return;
    }
  const bool wasShown = !widget->isHidden();
  StopAnimation(widget, ExpandAnimationName);
  widget->setProperty(ExpandedProperty, expanded);
  const int start = wasShown ? widget->height() : 0;
  if (milliseconds <= 0 || !qSlicerAstroAnimation::enabled() || !widget->window()->isVisible())
    {
    widget->setMaximumHeight(QWIDGETSIZE_MAX);
    widget->setVisible(expanded);
    return;
    }
  int end = 0;
  if (expanded)
    {
    widget->setMaximumHeight(QWIDGETSIZE_MAX);
    end = widget->sizeHint().height();
    widget->setMaximumHeight(start);
    widget->setVisible(true);
    }
  else if (!wasShown)
    {
    return;
    }
  QPropertyAnimation* animation = new QPropertyAnimation(widget, "maximumHeight", widget);
  animation->setObjectName(ExpandAnimationName);
  animation->setDuration(milliseconds);
  // opening: a little overshoot (a lively panel); closing: eased
  animation->setEasingCurve(expanded ? QEasingCurve::OutBack : QEasingCurve::InCubic);
  animation->setStartValue(start);
  animation->setEndValue(end);
  QPointer<QWidget> guarded(widget);
  QObject::connect(animation, &QPropertyAnimation::finished, widget, [guarded, expanded]()
    {
    if (!guarded)
      {
      return;
      }
    guarded->setMaximumHeight(QWIDGETSIZE_MAX);
    if (!expanded)
      {
      guarded->setVisible(false);
      }
    });
  animation->start(QAbstractAnimation::DeleteWhenStopped);
}

//-----------------------------------------------------------------------------
bool qSlicerAstroAnimation::isExpanded(QWidget* widget)
{
  return widget && widget->property(ExpandedProperty).toBool();
}

//-----------------------------------------------------------------------------
void qSlicerAstroAnimation::fadeIn(QWidget* widget, int milliseconds)
{
  if (!widget || milliseconds <= 0 || !qSlicerAstroAnimation::enabled())
    {
    return;
    }
  StopAnimation(widget, FadeAnimationName);
  // (another effect of the widget, e.g. a shadow, is kept: no fade)
  QGraphicsOpacityEffect* effect = qobject_cast<QGraphicsOpacityEffect*>(widget->graphicsEffect());
  if (widget->graphicsEffect() && !effect)
    {
    return;
    }
  if (!effect)
    {
    effect = new QGraphicsOpacityEffect(widget);
    widget->setGraphicsEffect(effect);
    }
  QPropertyAnimation* animation = new QPropertyAnimation(effect, "opacity", widget);
  animation->setObjectName(FadeAnimationName);
  animation->setDuration(milliseconds);
  animation->setEasingCurve(QEasingCurve::OutCubic);
  animation->setStartValue(0.);
  animation->setEndValue(1.);
  QPointer<QWidget> guarded(widget);
  QObject::connect(animation, &QPropertyAnimation::finished, widget, [guarded]()
    {
    // the effect off when done (it renders the widget offscreen)
    if (guarded)
      {
      guarded->setGraphicsEffect(nullptr);
      }
    });
  animation->start(QAbstractAnimation::DeleteWhenStopped);
}

//-----------------------------------------------------------------------------
void qSlicerAstroAnimation::fadePages(QStackedWidget* stack, int milliseconds)
{
  if (!stack)
    {
    return;
    }
  QObject::connect(stack, &QStackedWidget::currentChanged, stack, [stack, milliseconds](int index)
    {
    qSlicerAstroAnimation::fadeIn(stack->widget(index), milliseconds);
    });
}
