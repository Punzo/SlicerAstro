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
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPushButton>
#include <QStackedWidget>
#include <QVariant>

#include "qSlicerAstroRunButton.h"
#include "qSlicerAstroTheme.h"

namespace
{
QPointer<qSlicerAstroRunButton> ActiveRunButton;
}

//-----------------------------------------------------------------------------
/// Progress drawn as the button: amber fill, text and time left
class qSlicerAstroRunProgress : public QWidget
{
public:
  explicit qSlicerAstroRunProgress(QWidget* parent)
    : QWidget(parent)
    {
    this->setMinimumHeight(36);
    this->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

  QSize sizeHint() const override
    {
    return QSize(200, 36);
    }

  int Percent{-1};
  QString Text;
  QString Detail;

  /// The whole text and time left (the button may show them shortened)
  void updateToolTip()
    {
    this->setToolTip(this->Detail.isEmpty() ? this->Text : this->Text + QString::fromUtf8(" · ") + this->Detail);
    this->update();
    }

protected:
  void paintEvent(QPaintEvent* event) override
    {
    Q_UNUSED(event);
    qSlicerAstroTheme* theme = qSlicerAstroTheme::instance();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF box = QRectF(this->rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath path;
    path.addRoundedRect(box, 7., 7.);
    painter.fillPath(path, theme->color("accent-soft"));
    if (this->Percent > 0)
      {
      painter.save();
      painter.setClipPath(path);
      painter.fillRect(QRectF(box.left(), box.top(), box.width() * qMin(this->Percent, 100) / 100., box.height()),
                       theme->color("accent-soft-strong"));
      painter.restore();
      }
    painter.setPen(QPen(theme->color("accent"), 1.));
    painter.drawPath(path);
    QFont font = theme->font("body");
    font.setWeight(QFont::DemiBold);
    painter.setFont(font);
    painter.setPen(theme->color("text"));
    const QFont detailFont = theme->font("monoSmall");
    const QFontMetrics textMetrics(font);
    const QFontMetrics detailMetrics(detailFont);
    const QRect textRect = this->rect().adjusted(12, 0, -12, 0);
    const int gap = 12;
    // the time left at the right, the text in the rest of the width: when
    // both do not fit, the time left becomes the percent only (or nothing),
    // then the text is elided (the whole of both in the tooltip)
    QStringList details;
    details << this->Detail;
    if (this->Percent >= 0)
      {
      details << QString("%1 %").arg(this->Percent);
      }
    details << QString();
    QString detail;
    int textWidth = textRect.width();
    for (const QString& candidate : details)
      {
      detail = candidate;
      textWidth = textRect.width() - (detail.isEmpty() ? 0 : detailMetrics.horizontalAdvance(detail) + gap);
      if (textMetrics.horizontalAdvance(this->Text) <= textWidth)
        {
        break;
        }
      }
    if (textMetrics.horizontalAdvance(this->Text) > textWidth && details.size() > 2)
      {
      // the text elided anyway: keep the percent if the text keeps some room
      const QString percent = details.at(1);
      const int withPercent = textRect.width() - detailMetrics.horizontalAdvance(percent) - gap;
      if (withPercent >= textMetrics.horizontalAdvance(QString("M") + QChar(0x2026)) * 3)
        {
        detail = percent;
        textWidth = withPercent;
        }
      }
    painter.drawText(QRect(textRect.left(), textRect.top(), qMax(textWidth, 0), textRect.height()),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     textMetrics.elidedText(this->Text, Qt::ElideRight, qMax(textWidth, 0)));
    painter.setFont(detailFont);
    painter.setPen(theme->color("muted"));
    painter.drawText(textRect, Qt::AlignRight | Qt::AlignVCenter, detail);
    }

};

//-----------------------------------------------------------------------------
qSlicerAstroRunButton::qSlicerAstroRunButton(QWidget* parent)
  : QWidget(parent)
  , PushButton(new QPushButton(this))
  , CancelButton(new QPushButton(tr("Cancel"), this))
  , Stack(new QStackedWidget(this))
  , Progress(new qSlicerAstroRunProgress(this))
{
  qSlicerAstroTheme* theme = qSlicerAstroTheme::instance();
  QHBoxLayout* layout = new QHBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->addWidget(this->Stack);
  this->PushButton->setProperty("astroRole", "primary");
  this->PushButton->setIcon(theme->icon("run", "on-accent"));
  this->PushButton->setIconSize(QSize(15, 15));
  this->PushButton->setMinimumHeight(36);
  this->PushButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  this->Stack->addWidget(this->PushButton);
  QWidget* running = new QWidget(this->Stack);
  QHBoxLayout* runningLayout = new QHBoxLayout(running);
  runningLayout->setContentsMargins(0, 0, 0, 0);
  runningLayout->setSpacing(8);
  runningLayout->addWidget(this->Progress, 1);
  this->CancelButton->setMinimumHeight(36);
  this->CancelButton->setObjectName("CancelButton");
  runningLayout->addWidget(this->CancelButton);
  this->Stack->addWidget(running);
  this->Stack->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  this->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  QObject::connect(this->PushButton, SIGNAL(clicked()), this, SLOT(onClicked()));
  QObject::connect(this->CancelButton, SIGNAL(clicked()), this, SLOT(onCancel()));
}

//-----------------------------------------------------------------------------
qSlicerAstroRunButton::~qSlicerAstroRunButton() = default;

//-----------------------------------------------------------------------------
QString qSlicerAstroRunButton::text() const
{
  return this->PushButton->text();
}

//-----------------------------------------------------------------------------
void qSlicerAstroRunButton::setText(const QString& text)
{
  this->PushButton->setText(text);
}

//-----------------------------------------------------------------------------
QPushButton* qSlicerAstroRunButton::pushButton() const
{
  return this->PushButton;
}

//-----------------------------------------------------------------------------
QPushButton* qSlicerAstroRunButton::cancelButton() const
{
  return this->CancelButton;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroRunButton::isRunning() const
{
  return this->Stack->currentIndex() == 1;
}

//-----------------------------------------------------------------------------
qSlicerAstroRunButton* qSlicerAstroRunButton::activeButton()
{
  return ActiveRunButton;
}

//-----------------------------------------------------------------------------
void qSlicerAstroRunButton::onClicked()
{
  QPointer<qSlicerAstroRunButton> previous = ActiveRunButton;
  ActiveRunButton = this;
  emit this->clicked();
  ActiveRunButton = previous;
}

//-----------------------------------------------------------------------------
void qSlicerAstroRunButton::runAsActive(const std::function<void()>& action)
{
  QPointer<qSlicerAstroRunButton> previous = ActiveRunButton;
  ActiveRunButton = this;
  if (action)
    {
    action();
    }
  ActiveRunButton = previous;
}

//-----------------------------------------------------------------------------
void qSlicerAstroRunButton::setActive(bool active)
{
  static QList<QPointer<qSlicerAstroRunButton> > previous;
  if (active)
    {
    previous.append(ActiveRunButton);
    ActiveRunButton = this;
    }
  else if (ActiveRunButton == this)
    {
    ActiveRunButton = previous.isEmpty() ? nullptr : previous.takeLast();
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroRunButton::onCancel()
{
  this->Progress->Text = tr("Cancelling...");
  this->Progress->updateToolTip();
  this->CancelButton->setEnabled(false);
  emit this->cancelRequested();
}

//-----------------------------------------------------------------------------
void qSlicerAstroRunButton::setRunning(bool running)
{
  if (running == this->isRunning())
    {
    return;
    }
  if (running)
    {
    this->Elapsed.start();
    this->Progress->Percent = -1;
    this->Progress->Detail.clear();
    if (this->Progress->Text.isEmpty())
      {
      this->Progress->Text = tr("Working...");
      }
    this->CancelButton->setEnabled(true);
    }
  else
    {
    this->Progress->Text.clear();
    }
  this->Progress->updateToolTip();
  this->Stack->setCurrentIndex(running ? 1 : 0);
}

//-----------------------------------------------------------------------------
void qSlicerAstroRunButton::setProgress(int percent)
{
  this->Progress->Percent = percent;
  if (percent > 2 && percent < 100 && this->Elapsed.isValid())
    {
    const double elapsed = this->Elapsed.elapsed() / 1000.;
    const int left = qRound(elapsed * (100. - percent) / percent);
    this->Progress->Detail = left >= 60 ?
      tr("%1 % · %2 min left").arg(percent).arg((left + 30) / 60) :
      tr("%1 % · %2 s left").arg(percent).arg(qMax(left, 1));
    }
  else
    {
    this->Progress->Detail = percent >= 0 ? QString("%1 %").arg(percent) : QString();
    }
  this->Progress->updateToolTip();
}

//-----------------------------------------------------------------------------
void qSlicerAstroRunButton::setProgressText(const QString& text)
{
  this->Progress->Text = text;
  this->Progress->updateToolTip();
}
