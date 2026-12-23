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
#include <QDir>
#include <QMainWindow>
#include <QStatusBar>
#include <QTimer>

// Slicer includes
#include <qMRMLSliceView.h>
#include <qMRMLThreeDView.h>
#include <qSlicerApplication.h>

#include "qSlicerAstroFigureButton.h"
#include "qSlicerAstroFigureMaker.h"
#include "qSlicerAstroTheme.h"

namespace
{
/// Time the result of a click is shown in the button (ms)
const int ResultTime = 2500;
}

//-----------------------------------------------------------------------------
qSlicerAstroFigureButton::qSlicerAstroFigureButton(QWidget* parent)
  : QToolButton(parent)
  , Maker(new qSlicerAstroFigureMaker(this))
{
  this->setObjectName("FigureButton");
  this->setAutoRaise(true);
  this->setToolTip(tr("Save this view as a figure (folder and format: settings of SlicerAstro)"));

  this->updateIcon();
  QObject::connect(qSlicerAstroTheme::instance(), SIGNAL(themeChanged()), this, SLOT(updateIcon()));
  QObject::connect(this, SIGNAL(clicked()), this, SLOT(save()));
  QObject::connect(this->Maker, SIGNAL(saved(QString)), this, SLOT(onSaved(QString)));
  QObject::connect(this->Maker, SIGNAL(failed(QString, QString)), this, SLOT(onFailed(QString, QString)));
}

//-----------------------------------------------------------------------------
qSlicerAstroFigureButton::~qSlicerAstroFigureButton() = default;

//-----------------------------------------------------------------------------
QWidget* qSlicerAstroFigureButton::view() const
{
  if (this->View)
    {
    return this->View;
    }
  for (QWidget* parent = this->parentWidget(); parent; parent = parent->parentWidget())
    {
    if (qMRMLSliceView* sliceView = parent->findChild<qMRMLSliceView*>())
      {
      return sliceView;
      }
    if (qMRMLThreeDView* threeDView = parent->findChild<qMRMLThreeDView*>())
      {
      return threeDView;
      }
    }
  return nullptr;
}

//-----------------------------------------------------------------------------
void qSlicerAstroFigureButton::setView(QWidget* view)
{
  this->View = view;
}

//-----------------------------------------------------------------------------
qSlicerAstroFigureMaker* qSlicerAstroFigureButton::figureMaker() const
{
  return this->Maker;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroFigureButton::iconColorToken() const
{
  return this->IconColorToken;
}

//-----------------------------------------------------------------------------
void qSlicerAstroFigureButton::setIconColorToken(const QString& token)
{
  this->IconColorToken = token;
  this->updateIcon();
}

//-----------------------------------------------------------------------------
void qSlicerAstroFigureButton::save()
{
  // seen at once: a large figure takes a moment
  this->ResultIcon = "clock";
  this->ResultToken = "accent";
  this->Results++;
  this->updateIcon();
  this->repaint();
  this->Maker->saveView(this->view());
  this->Complete = this->Maker->isComplete();
}

//-----------------------------------------------------------------------------
void qSlicerAstroFigureButton::onSaved(const QString& path)
{
  const QString name = QDir::toNativeSeparators(path);
  if (this->Complete)
    {
    this->showResult("check", "ok", tr("Figure saved: %1").arg(name));
    }
  else
    {
    this->showResult("warning", "warn", tr("Figure saved, without the finest detail of the data (it was not ready "
                                           "in time): %1").arg(name));
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroFigureButton::onFailed(const QString& path, const QString& reason)
{
  Q_UNUSED(path);
  this->showResult("warning", "err", reason);
}

//-----------------------------------------------------------------------------
void qSlicerAstroFigureButton::showResult(const QString& icon, const QString& token, const QString& text)
{
  this->ResultIcon = icon;
  this->ResultToken = token;
  this->updateIcon();
  this->setToolTip(tr("Save this view as a figure (folder and format: settings of SlicerAstro)") + "\n" + text);
  const int result = ++this->Results;
  QTimer::singleShot(ResultTime, this, [this, result]()
    {
    // (the result of a later figure has its own time)
    if (result == this->Results)
      {
      this->ResultIcon.clear();
      this->updateIcon();
      }
    });
  QMainWindow* mainWindow = qSlicerApplication::application() ?
    qobject_cast<QMainWindow*>(qSlicerApplication::application()->mainWindow()) : nullptr;
  if (mainWindow && mainWindow->statusBar())
    {
    mainWindow->statusBar()->showMessage(text, 10000);
    }
  emit this->message(text);
}

//-----------------------------------------------------------------------------
void qSlicerAstroFigureButton::updateIcon()
{
  const bool result = !this->ResultIcon.isEmpty();
  this->setIcon(qSlicerAstroTheme::instance()->icon(result ? this->ResultIcon : QString("camera"),
                                                    result ? this->ResultToken : this->IconColorToken));
}
