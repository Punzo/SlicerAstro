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
#include <QAbstractScrollArea>
#include <QCoreApplication>
#include <QEasingCurve>
#include <QLayout>
#include <QEvent>
#include <QResizeEvent>
#include <QVariantAnimation>

// STD includes
#include <algorithm>
#include <cmath>

#include "qSlicerAstroAnimation.h"
#include "qSlicerAstroExpander.h"

namespace
{
const int ExpandDuration = 220;
}

//-----------------------------------------------------------------------------
qSlicerAstroExpander::qSlicerAstroExpander(QWidget* parent)
  : QWidget(parent)
  , Animation(new QVariantAnimation(this))
{
  this->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
  QObject::connect(this->Animation, &QVariantAnimation::valueChanged, this, [this](const QVariant& value)
    {
    this->setOpening(value.toDouble());
    });
  QObject::connect(this->Animation, &QVariantAnimation::finished, this, [this]()
    {
    this->setOpening(this->Expanded ? 1. : 0.);
    if (!this->Expanded)
      {
      this->hide();
      this->syncAncestors();
      }
    });
  this->hide();
}

//-----------------------------------------------------------------------------
qSlicerAstroExpander::~qSlicerAstroExpander() = default;

//-----------------------------------------------------------------------------
void qSlicerAstroExpander::setWidget(QWidget* widget)
{
  if (this->Widget)
    {
    this->Widget->removeEventFilter(this);
    }
  this->Widget = widget;
  if (!widget)
    {
    return;
    }
  widget->setParent(this);
  widget->installEventFilter(this);
  widget->show();
  QSizePolicy policy = this->sizePolicy();
  policy.setHeightForWidth(widget->hasHeightForWidth());
  this->setSizePolicy(policy);
  this->placeWidget();
  this->updateGeometry();
}

//-----------------------------------------------------------------------------
QWidget* qSlicerAstroExpander::widget() const
{
  return this->Widget;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroExpander::isExpanded() const
{
  return this->Expanded;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroExpander::isMoving() const
{
  return this->Animation->state() == QAbstractAnimation::Running;
}

//-----------------------------------------------------------------------------
void qSlicerAstroExpander::setExpanded(bool expanded)
{
  this->setExpanded(expanded, true);
}

//-----------------------------------------------------------------------------
void qSlicerAstroExpander::setExpanded(bool expanded, bool animate)
{
  if (expanded == this->Expanded && !this->isMoving())
    {
    this->setVisible(expanded);
    return;
    }
  this->Expanded = expanded;
  this->Animation->stop();
  const int duration = qSlicerAstroAnimation::duration(ExpandDuration);
  const bool shown = this->parentWidget() ? this->parentWidget()->isVisible() : this->isVisible();
  if (!animate || duration <= 0 || !shown || !this->Widget)
    {
    this->setOpening(expanded ? 1. : 0.);
    this->setVisible(expanded);
    this->syncAncestors();
    return;
    }
  this->show();
  this->syncAncestors();
  this->Animation->setDuration(duration);
  this->Animation->setEasingCurve(expanded ? QEasingCurve::OutCubic : QEasingCurve::InOutCubic);
  this->Animation->setStartValue(this->Opening);
  this->Animation->setEndValue(expanded ? 1. : 0.);
  this->Animation->start();
}

//-----------------------------------------------------------------------------
int qSlicerAstroExpander::fullHeight(int width) const
{
  if (!this->Widget)
    {
    return 0;
    }
  int height = this->Widget->hasHeightForWidth() && width > 0 ? this->Widget->heightForWidth(width)
                                                               : this->Widget->sizeHint().height();
  return std::max(height, this->Widget->minimumSizeHint().height());
}

//-----------------------------------------------------------------------------
QSize qSlicerAstroExpander::sizeHint() const
{
  if (!this->Widget)
    {
    return QSize(0, 0);
    }
  const int width = this->Widget->sizeHint().width();
  return QSize(width, qRound(this->Opening * this->fullHeight(this->width() > 0 ? this->width() : width)));
}

//-----------------------------------------------------------------------------
QSize qSlicerAstroExpander::minimumSizeHint() const
{
  if (!this->Widget)
    {
    return QSize(0, 0);
    }
  return QSize(this->Widget->minimumSizeHint().width(), this->sizeHint().height());
}

//-----------------------------------------------------------------------------
bool qSlicerAstroExpander::hasHeightForWidth() const
{
  return this->Widget && this->Widget->hasHeightForWidth();
}

//-----------------------------------------------------------------------------
int qSlicerAstroExpander::heightForWidth(int width) const
{
  return qRound(this->Opening * this->fullHeight(width));
}

//-----------------------------------------------------------------------------
void qSlicerAstroExpander::setOpening(double opening)
{
  this->Opening = opening;
  this->placeWidget();
  this->updateGeometry();
  this->syncAncestors();
}

//-----------------------------------------------------------------------------
void qSlicerAstroExpander::syncAncestors()
{
  // the widgets from the expander up to the page of the scroll area (the
  // page first)
  QList<QWidget*> chain;
  QAbstractScrollArea* area = nullptr;
  for (QWidget* widget = this; widget && !widget->isWindow(); widget = widget->parentWidget())
    {
    chain.prepend(widget);
    QWidget* viewport = widget->parentWidget();
    QAbstractScrollArea* parentArea = viewport ? qobject_cast<QAbstractScrollArea*>(viewport->parentWidget()) : nullptr;
    if (parentArea && parentArea->viewport() == viewport)
      {
      area = parentArea;
      break;
      }
    }
  if (!area || !area->isVisible())
    {
    return;
    }
  // the size hints of the widgets above are computed again (each one
  // invalidates the layout of its parent)
  for (int index = chain.size() - 1; index > 0; --index)
    {
    chain[index]->updateGeometry();
    }
  // the page: its minimum size, then the size the scroll area gives it
  QWidget* page = chain.first();
  if (page->layout())
    {
    page->layout()->activate();
    }
  QEvent request(QEvent::LayoutRequest);
  QCoreApplication::sendEvent(area, &request);
  // the layouts from the page down to the expander
  for (QWidget* widget : chain)
    {
    if (widget->layout())
      {
      widget->layout()->activate();
      }
    if (qSlicerAstroExpander* expander = qobject_cast<qSlicerAstroExpander*>(widget))
      {
      expander->placeWidget();
      }
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroExpander::placeWidget()
{
  if (this->Widget)
    {
    // the full height: the container clips it
    this->Widget->setGeometry(0, 0, this->width(), this->fullHeight(this->width()));
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroExpander::resizeEvent(QResizeEvent* event)
{
  QWidget::resizeEvent(event);
  this->placeWidget();
}

//-----------------------------------------------------------------------------
bool qSlicerAstroExpander::eventFilter(QObject* object, QEvent* event)
{
  if (object == this->Widget && event->type() == QEvent::LayoutRequest)
    {
    // the widget changed (e.g. rows added): its new height
    this->placeWidget();
    this->updateGeometry();
    if (this->isVisible())
      {
      this->syncAncestors();
      }
    }
  return QWidget::eventFilter(object, event);
}
