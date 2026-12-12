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
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

// AstroVolume includes
#include <qSlicerAstroPanelHeader.h>
#include <qSlicerAstroSettingsPage.h>
#include <qSlicerAstroTheme.h>

#include "qSlicerAstroVOBrowser.h"
#include "qSlicerAstroVOModuleWidget.h"
#include "qSlicerAstroVOSampPanel.h"

//-----------------------------------------------------------------------------
qSlicerAstroVOModuleWidget::qSlicerAstroVOModuleWidget(QWidget* parent)
  : Superclass(parent)
{
}

//-----------------------------------------------------------------------------
qSlicerAstroVOModuleWidget::~qSlicerAstroVOModuleWidget() = default;

//-----------------------------------------------------------------------------
void qSlicerAstroVOModuleWidget::setup()
{
  this->Superclass::setup();
  QVBoxLayout* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(12);
  qSlicerAstroPanelHeader* header = new qSlicerAstroPanelHeader(this);
  header->setTitle(tr("Sky search"));
  header->setIconName("module-sky-search-vo");
  layout->addWidget(header);
  QLabel* text = new QLabel(tr(
    "Search the Virtual Observatory archives (CADC, CASDA, ALMA, ESO and more) for cubes, images and spectra "
    "around an object or a position; download the data or a cutout and import them into the scene. The sky "
    "browser is a window of its own: the searches go on while you work in the views."), this);
  text->setProperty("astroRole", "label");
  text->setWordWrap(true);
  layout->addWidget(text);
  QPushButton* open = new QPushButton(qSlicerAstroTheme::instance()->icon("search", "on-accent"),
                                      tr("Open the sky browser"), this);
  open->setObjectName("AstroVOOpenBrowserButton");
  open->setToolTip(tr("Open the sky browser: search the archives of the Virtual Observatory around a target "
                      "and load images, cubes and catalogues."));
  open->setProperty("astroRole", "primary");
  layout->addWidget(open);
  this->FolderLabel = new QLabel(this);
  this->FolderLabel->setProperty("astroRole", "label");
  this->FolderLabel->setWordWrap(true);
  layout->addWidget(this->FolderLabel);
  // SAMP: the other applications of the Virtual Observatory
  QFrame* sampCard = new QFrame(this);
  sampCard->setObjectName("AstroVOSampCard");
  sampCard->setProperty("astroRole", "card");
  QVBoxLayout* sampLayout = new QVBoxLayout(sampCard);
  sampLayout->setContentsMargins(12, 10, 12, 12);
  sampLayout->addWidget(new qSlicerAstroVOSampPanel(sampCard));
  layout->addWidget(sampCard);
  layout->addStretch(1);
  QObject::connect(open, &QPushButton::clicked, this, []() { qSlicerAstroVOBrowser::instance()->showBrowser(); });
  qSlicerAstroTheme::instance()->applyTo(this);
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOModuleWidget::enter()
{
  this->Superclass::enter();
  this->FolderLabel->setText(tr("VO folder: %1 (settings of SlicerAstro)")
                               .arg(QDir::toNativeSeparators(qSlicerAstroSettingsPage::voDirectory())));
}
