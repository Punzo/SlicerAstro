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
#include <QPainter>
#include <QPainterPath>
#include <QStyleOptionButton>
#include <QVariantAnimation>

#include "qSlicerAstroSwitch.h"
#include "qSlicerAstroTheme.h"

namespace
{
const double TrackWidth = 34.;
const double TrackHeight = 18.;
const double TextGap = 8.;
}

//-----------------------------------------------------------------------------
qSlicerAstroSwitch::qSlicerAstroSwitch(QWidget* parent)
  : QCheckBox(parent)
  , Animation(new QVariantAnimation(this))
{
  this->init();
}

//-----------------------------------------------------------------------------
qSlicerAstroSwitch::qSlicerAstroSwitch(const QString& text, QWidget* parent)
  : QCheckBox(text, parent)
  , Animation(new QVariantAnimation(this))
{
  this->init();
}

//-----------------------------------------------------------------------------
qSlicerAstroSwitch::~qSlicerAstroSwitch() = default;

//-----------------------------------------------------------------------------
void qSlicerAstroSwitch::init()
{
  this->setProperty("astroRole", "switch");
  this->setCursor(Qt::PointingHandCursor);
  this->Animation->setDuration(120);
  this->Animation->setEasingCurve(QEasingCurve::OutCubic);
  QObject::connect(this->Animation, &QVariantAnimation::valueChanged, this, [this](const QVariant& value)
    {
    this->Position = value.toDouble();
    this->update();
    });
  this->Position = this->isChecked() ? 1. : 0.;
  QObject::connect(qSlicerAstroTheme::instance(), &qSlicerAstroTheme::themeChanged, this,
                   [this]() { this->update(); });
}

//-----------------------------------------------------------------------------
QSize qSlicerAstroSwitch::sizeHint() const
{
  const QFontMetrics metrics(this->font());
  const int text = this->text().isEmpty() ? 0 : static_cast<int>(TextGap) + metrics.horizontalAdvance(this->text());
  return QSize(static_cast<int>(TrackWidth) + text + 4, std::max(static_cast<int>(TrackHeight) + 6, metrics.height() + 6));
}

//-----------------------------------------------------------------------------
QSize qSlicerAstroSwitch::minimumSizeHint() const
{
  return this->sizeHint();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSwitch::paintSwitch(QPainter* painter, const QRectF& rect, double position, bool enabled, bool focus)
{
  qSlicerAstroTheme* theme = qSlicerAstroTheme::instance();
  const double height = std::min(TrackHeight, rect.height());
  const double width = std::min(TrackWidth, rect.width());
  const QRectF track(rect.left(), rect.center().y() - height / 2., width, height);
  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);
  painter->setOpacity(enabled ? 1. : 0.45);
  // the track: from the line colour (off) to the accent (on)
  const QColor off = theme->color("line-strong");
  const QColor on = theme->color("accent");
  const QColor trackColor = QColor::fromRgbF(off.redF() + (on.redF() - off.redF()) * position,
                                             off.greenF() + (on.greenF() - off.greenF()) * position,
                                             off.blueF() + (on.blueF() - off.blueF()) * position);
  QPainterPath path;
  path.addRoundedRect(track, height / 2., height / 2.);
  painter->fillPath(path, trackColor);
  if (focus)
    {
    painter->setPen(QPen(theme->color("accent-hover"), 1.5));
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(track.adjusted(-2., -2., 2., 2.), height / 2. + 2., height / 2. + 2.);
    }
  // the knob
  const double margin = 2.;
  const double knob = height - 2. * margin;
  const double x = track.left() + margin + (track.width() - knob - 2. * margin) * position;
  painter->setPen(Qt::NoPen);
  painter->setBrush(position > 0.5 ? theme->color("on-accent") : theme->color("text"));
  painter->drawEllipse(QRectF(x, track.top() + margin, knob, knob));
  painter->restore();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSwitch::paintEvent(QPaintEvent*)
{
  QPainter painter(this);
  const QRectF track(2., (this->height() - TrackHeight) / 2., TrackWidth, TrackHeight);
  qSlicerAstroSwitch::paintSwitch(&painter, track, this->Position, this->isEnabled(), this->hasFocus());
  if (!this->text().isEmpty())
    {
    painter.setPen(qSlicerAstroTheme::instance()->color(this->isEnabled() ? "text" : "subtle"));
    painter.setFont(this->font());
    const QRectF text(track.right() + TextGap, 0., this->width() - track.right() - TextGap, this->height());
    painter.drawText(text, Qt::AlignLeft | Qt::AlignVCenter,
                     this->fontMetrics().elidedText(this->text(), Qt::ElideRight, static_cast<int>(text.width())));
    }
}

//-----------------------------------------------------------------------------
bool qSlicerAstroSwitch::hitButton(const QPoint& position) const
{
  return this->rect().contains(position);
}

//-----------------------------------------------------------------------------
void qSlicerAstroSwitch::checkStateSet()
{
  QCheckBox::checkStateSet();
  // set from code: no animation
  this->Animation->stop();
  this->Position = this->isChecked() ? 1. : 0.;
  this->update();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSwitch::nextCheckState()
{
  // a click: the knob slides from where it is (checkStateSet moved it)
  const double from = this->Position;
  QCheckBox::nextCheckState();
  this->Position = from;
  this->animateTo(this->isChecked());
}

//-----------------------------------------------------------------------------
void qSlicerAstroSwitch::animateTo(bool checked)
{
  this->Animation->stop();
  this->Animation->setStartValue(this->Position);
  this->Animation->setEndValue(checked ? 1. : 0.);
  this->Animation->start();
}
