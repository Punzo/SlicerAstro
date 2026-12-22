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

  This file was originally developed by Davide Punzo, punzodavide@hotmail.it,
  Kapteyn Astronomical Institute, and was supported through the European
  Research Council grant nr. 291531.
  
==============================================================================*/

// Qt includes
#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QProgressBar>
#include <QToolButton>
#include <QVariantMap>

// SlicerAstro includes
#include "qSlicerAstroFileLoader.h"
#include "qSlicerAstroFileLoaderBar.h"

//---------------------------------------------------------------------------
class qSlicerAstroFileLoaderBarPrivate
{
public:
  QPointer<qSlicerAstroFileLoader> Loader;
  QWidget* Running{nullptr};
  QLabel* Text{nullptr};
  QProgressBar* Progress{nullptr};
  QToolButton* Cancel{nullptr};
  QWidget* Failed{nullptr};
  QLabel* Error{nullptr};
  int RunningId{0};
  int FailedId{0};
};

//---------------------------------------------------------------------------
qSlicerAstroFileLoaderBar::qSlicerAstroFileLoaderBar(qSlicerAstroFileLoader* loader, QWidget* parent)
  : Superclass(parent)
  , d_ptr(new qSlicerAstroFileLoaderBarPrivate)
{
  Q_D(qSlicerAstroFileLoaderBar);
  this->setObjectName("SlicerAstroFileLoaderBar");
  d->Loader = loader;
  QHBoxLayout* layout = new QHBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(16);

  d->Failed = new QWidget(this);
  QHBoxLayout* failedLayout = new QHBoxLayout(d->Failed);
  failedLayout->setContentsMargins(0, 0, 0, 0);
  d->Error = new QLabel(d->Failed);
  d->Error->setObjectName("FileLoaderError");
  failedLayout->addWidget(d->Error);
  QToolButton* close = new QToolButton(d->Failed);
  close->setObjectName("FileLoaderCloseButton");
  close->setText(tr("Close"));
  close->setToolTip(tr("Remove this message"));
  failedLayout->addWidget(close);
  layout->addWidget(d->Failed);

  d->Running = new QWidget(this);
  QHBoxLayout* runningLayout = new QHBoxLayout(d->Running);
  runningLayout->setContentsMargins(0, 0, 0, 0);
  d->Text = new QLabel(d->Running);
  d->Text->setObjectName("FileLoaderText");
  runningLayout->addWidget(d->Text);
  d->Progress = new QProgressBar(d->Running);
  d->Progress->setObjectName("FileLoaderProgress");
  d->Progress->setRange(0, 100);
  d->Progress->setFixedWidth(140);
  runningLayout->addWidget(d->Progress);
  d->Cancel = new QToolButton(d->Running);
  d->Cancel->setObjectName("FileLoaderCancelButton");
  d->Cancel->setText(tr("Cancel"));
  runningLayout->addWidget(d->Cancel);
  layout->addWidget(d->Running);

  QObject::connect(close, &QToolButton::clicked, this, [d]()
    {
    if (d->Loader)
      {
      d->Loader->cancel(d->FailedId);
      }
    });
  QObject::connect(d->Cancel, &QToolButton::clicked, this, [d]()
    {
    if (d->Loader)
      {
      d->Loader->cancel(d->RunningId);
      }
    });
  if (loader)
    {
    QObject::connect(loader, &qSlicerAstroFileLoader::jobsChanged, this, &qSlicerAstroFileLoaderBar::updateJobs);
    QObject::connect(loader, &qSlicerAstroFileLoader::progressChanged, this,
                     &qSlicerAstroFileLoaderBar::updateProgress);
    }
  this->updateJobs();
}

//---------------------------------------------------------------------------
qSlicerAstroFileLoaderBar::~qSlicerAstroFileLoaderBar() = default;

//---------------------------------------------------------------------------
void qSlicerAstroFileLoaderBar::updateJobs()
{
  Q_D(qSlicerAstroFileLoaderBar);
  QVariantMap running;
  QVariantMap failed;
  int waiting = 0;
  const QVariantList jobs = d->Loader ? d->Loader->jobs() : QVariantList();
  for (const QVariant& item : jobs)
    {
    const QVariantMap job = item.toMap();
    const QString state = job.value("state").toString();
    if (state == "failed")
      {
      failed = job;
      }
    else
      {
      waiting += state == "waiting" ? 1 : 0;
      if (running.isEmpty() || (running.value("state").toString() == "waiting" && state != "waiting"))
        {
        running = job;
        }
      }
    }
  const QFontMetrics metrics(this->font());

  d->FailedId = failed.value("id").toInt();
  const QString error = failed.value("error").toString();
  d->Error->setText(metrics.elidedText(error, Qt::ElideMiddle, 90 * metrics.averageCharWidth()));
  d->Error->setToolTip(error);
  d->Failed->setVisible(!failed.isEmpty());

  d->RunningId = running.value("id").toInt();
  const QString state = running.value("state").toString();
  const bool save = running.value("save").toBool();
  const QString name = metrics.elidedText(running.value("name").toString(), Qt::ElideMiddle, 40 * metrics.averageCharWidth());
  QString text;
  if (state == "cancelling")
    {
    text = tr("Cancelling %1").arg(name);
    }
  else if (state == "adding")
    {
    text = tr("Adding %1 to the scene").arg(name);
    }
  else
    {
    text = (save ? tr("Saving %1") : tr("Loading %1")).arg(name);
    }
  waiting -= state == "waiting" ? 1 : 0;
  if (waiting > 0)
    {
    text += tr(" (%1 waiting)").arg(waiting);
    }
  d->Text->setText(text);
  d->Text->setToolTip(running.value("fileName").toString());
  d->Progress->setValue(static_cast<int>(100. * running.value("progress").toDouble()));
  d->Cancel->setEnabled(state != "cancelling" && state != "adding");
  d->Cancel->setToolTip(save ? tr("Stop saving this file: an existing file is not changed") :
                               tr("Stop loading this file"));
  d->Running->setVisible(!running.isEmpty());
  this->setVisible(!jobs.isEmpty());
}

//---------------------------------------------------------------------------
void qSlicerAstroFileLoaderBar::updateProgress(int id, double progress)
{
  Q_D(qSlicerAstroFileLoaderBar);
  if (id == d->RunningId)
    {
    d->Progress->setValue(static_cast<int>(100. * progress));
    }
}
