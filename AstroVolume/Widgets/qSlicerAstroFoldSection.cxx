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
#include <QHBoxLayout>
#include <QEasingCurve>
#include <QLabel>
#include <QPainter>
#include <QSettings>
#include <QToolButton>
#include <QVariantAnimation>
#include <QVBoxLayout>

#include "qSlicerAstroAnimation.h"
#include "qSlicerAstroExpander.h"
#include "qSlicerAstroFoldSection.h"
#include "qSlicerAstroTheme.h"

//-----------------------------------------------------------------------------
qSlicerAstroFoldSection::qSlicerAstroFoldSection(QWidget* parent)
  : QWidget(parent)
  , Header(new QToolButton(this))
  , SummaryLabel(new QLabel(this))
  , Content(new QWidget(this))
  , ContentLayout(new QVBoxLayout(this->Content))
{
  QVBoxLayout* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(8);
  // header: chevron, title (overline) and summary, all in the button
  this->Header->setProperty("astroRole", "fold");
  this->Header->setCursor(Qt::PointingHandCursor);
  this->Header->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  this->Header->setMinimumHeight(30);
  QHBoxLayout* headerLayout = new QHBoxLayout(this->Header);
  // a small inset: the hover background does not touch the chevron
  headerLayout->setContentsMargins(4, 6, 4, 4);
  headerLayout->setSpacing(6);
  this->IconLabel = new QLabel(this->Header);
  this->IconLabel->setFixedSize(14, 14);
  this->TitleLabel = new QLabel(this->Header);
  qSlicerAstroTheme::setLabelRole(this->TitleLabel, "overline");
  this->SummaryLabel->setParent(this->Header);
  this->SummaryLabel->setProperty("astroRole", "label");
  for (QLabel* label : {this->IconLabel, this->TitleLabel, this->SummaryLabel})
    {
    label->setAttribute(Qt::WA_TransparentForMouseEvents);
    }
  headerLayout->addWidget(this->IconLabel);
  headerLayout->addWidget(this->TitleLabel);
  headerLayout->addSpacing(4);
  headerLayout->addWidget(this->SummaryLabel, 1);
  layout->addWidget(this->Header);
  this->ContentLayout->setContentsMargins(0, 2, 0, 0);
  this->ContentLayout->setSpacing(10);
  this->Expander = new qSlicerAstroExpander(this);
  this->Expander->setWidget(this->Content);
  layout->addWidget(this->Expander);
  this->setTitle(tr("Advanced"));
  QObject::connect(this->Header, SIGNAL(clicked()), this, SLOT(toggle()));
  QObject::connect(qSlicerAstroTheme::instance(), SIGNAL(themeChanged()), this, SLOT(updateIcon()));
  this->updateIcon();
}

//-----------------------------------------------------------------------------
qSlicerAstroFoldSection::~qSlicerAstroFoldSection() = default;

//-----------------------------------------------------------------------------
QString qSlicerAstroFoldSection::title() const
{
  return this->Title;
}

//-----------------------------------------------------------------------------
void qSlicerAstroFoldSection::setTitle(const QString& title)
{
  this->Title = title;
  this->TitleLabel->setText(title.toUpper());
  this->Header->setToolTip(tr("Show or hide: %1").arg(title));
}

//-----------------------------------------------------------------------------
QString qSlicerAstroFoldSection::summary() const
{
  return this->SummaryLabel->text();
}

//-----------------------------------------------------------------------------
void qSlicerAstroFoldSection::setSummary(const QString& summary)
{
  this->SummaryLabel->setText(summary);
}

//-----------------------------------------------------------------------------
bool qSlicerAstroFoldSection::isCollapsed() const
{
  return this->Collapsed;
}

//-----------------------------------------------------------------------------
void qSlicerAstroFoldSection::setCollapsed(bool collapsed)
{
  if (collapsed == this->isCollapsed())
    {
    return;
    }
  this->Collapsed = collapsed;
  // the content slides open or closed, the chevron turns
  this->Expander->setExpanded(!collapsed);
  const double angle = collapsed ? 0. : 90.;
  const int duration = this->isVisible() ? qSlicerAstroAnimation::duration(200) : 0;
  if (duration > 0)
    {
    if (!this->IconAnimation)
      {
      this->IconAnimation = new QVariantAnimation(this);
      this->IconAnimation->setEasingCurve(QEasingCurve::OutBack);
      QObject::connect(this->IconAnimation, &QVariantAnimation::valueChanged, this, [this](const QVariant& value)
        {
        this->IconAngle = value.toDouble();
        this->updateIcon();
        });
      }
    this->IconAnimation->stop();
    this->IconAnimation->setDuration(duration);
    this->IconAnimation->setStartValue(this->IconAngle);
    this->IconAnimation->setEndValue(angle);
    this->IconAnimation->start();
    }
  else
    {
    if (this->IconAnimation)
      {
      this->IconAnimation->stop();
      }
    this->IconAngle = angle;
    this->updateIcon();
    }
  if (!this->SettingsKey.isEmpty())
    {
    QSettings settings;
    settings.setValue(this->SettingsKey, collapsed);
    }
  emit this->collapsedChanged(collapsed);
}

//-----------------------------------------------------------------------------
void qSlicerAstroFoldSection::toggle()
{
  this->setCollapsed(!this->isCollapsed());
}

//-----------------------------------------------------------------------------
QString qSlicerAstroFoldSection::settingsKey() const
{
  return this->SettingsKey;
}

//-----------------------------------------------------------------------------
void qSlicerAstroFoldSection::setSettingsKey(const QString& key)
{
  this->SettingsKey = key;
  if (!key.isEmpty())
    {
    QSettings settings;
    this->setCollapsed(settings.value(key, true).toBool());
    }
}

//-----------------------------------------------------------------------------
QWidget* qSlicerAstroFoldSection::contentWidget() const
{
  return this->Content;
}

//-----------------------------------------------------------------------------
QVBoxLayout* qSlicerAstroFoldSection::contentLayout() const
{
  return this->ContentLayout;
}

//-----------------------------------------------------------------------------
void qSlicerAstroFoldSection::updateIcon()
{
  const qreal ratio = this->devicePixelRatioF();
  const int size = qRound(14 * ratio);
  QPixmap chevron = qSlicerAstroTheme::instance()->icon("chevronRight", "subtle").pixmap(QSize(size, size));
  chevron.setDevicePixelRatio(1.);
  // the chevron turned (0: right, 90: down)
  QPixmap pixmap(size, size);
  pixmap.fill(Qt::transparent);
  QPainter painter(&pixmap);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setRenderHint(QPainter::SmoothPixmapTransform);
  painter.translate(size / 2., size / 2.);
  painter.rotate(this->IconAngle);
  painter.translate(-size / 2., -size / 2.);
  painter.drawPixmap(QRectF(0., 0., size, size), chevron, QRectF(chevron.rect()));
  painter.end();
  pixmap.setDevicePixelRatio(ratio);
  this->IconLabel->setPixmap(pixmap);
}
