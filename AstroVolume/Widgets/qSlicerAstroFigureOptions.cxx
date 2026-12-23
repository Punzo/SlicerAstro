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
#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStringList>
#include <QWidget>

// STD includes
#include <algorithm>
#include <cmath>

#include "qSlicerAstroFigureMaker.h"
#include "qSlicerAstroFigureOptions.h"
#include "qSlicerAstroSegmentedButton.h"
#include "qSlicerAstroSwitch.h"
#include "qSlicerAstroTheme.h"
#include "qSlicerAstroValueField.h"

namespace
{
const QStringList Formats = {"png", "jpg", "tif", "pdf", "eps"};
/// Widths of the figures of the journals (Nature, Elsevier; A&A: 88 and 180) in mm;
/// 0: the size on the screen
const double Widths[3] = {88., 180., 0.};
}

//-----------------------------------------------------------------------------
qSlicerAstroFigureOptions::qSlicerAstroFigureOptions(QWidget* parent)
  : QObject(parent)
  , Maker(new qSlicerAstroFigureMaker(this))
{
  this->FolderControl = new QWidget(parent);
  QHBoxLayout* folderLayout = new QHBoxLayout(this->FolderControl);
  folderLayout->setContentsMargins(0, 0, 0, 0);
  folderLayout->setSpacing(6);
  this->FolderEdit = new QLineEdit(this->FolderControl);
  this->FolderEdit->setObjectName("FigureFolderEdit");
  QPushButton* browse = new QPushButton(qSlicerAstroTheme::instance()->icon("folder", "text"), tr("Choose"),
                                        this->FolderControl);
  browse->setObjectName("FigureFolderBrowse");
  folderLayout->addWidget(this->FolderEdit, 1);
  folderLayout->addWidget(browse);

  this->FormatButton = new qSlicerAstroSegmentedButton(parent);
  this->FormatButton->setObjectName("FigureFormatButton");
  this->FormatButton->addButton("PNG", tr("Exact pixels: for articles, web pages and slides (default)."));
  this->FormatButton->addButton("JPEG", tr("Smaller files, the fine lines slightly blurred: for messages and web pages."));
  this->FormatButton->addButton("TIFF", tr("Exact pixels, without a loss."));
  this->FormatButton->addButton("PDF", tr("A page of the size of the figure with its exact pixels, ready for pdfLaTeX."));
  this->FormatButton->addButton("EPS", tr("As PDF, in PostScript: for LaTeX styles that need it."));

  this->WidthButton = new qSlicerAstroSegmentedButton(parent);
  this->WidthButton->setObjectName("FigureWidthButton");
  this->WidthButton->addButton(tr("1 column"), tr("88 mm: one column of a journal."));
  this->WidthButton->addButton(tr("2 columns"), tr("180 mm: the full width of a page of a journal (default)."));
  this->WidthButton->addButton(tr("Screen"), tr("The pixels of the view on the screen."));

  this->ResolutionField = new qSlicerAstroValueField(parent);
  this->ResolutionField->setObjectName("FigureResolutionField");
  this->ResolutionField->setUnit("dpi");
  this->ResolutionField->setDecimals(0);
  this->ResolutionField->setRange(72., 1200.);
  this->ResolutionField->setSingleStep(50.);
  this->ResolutionField->setFixedWidth(150);

  this->QualityField = new qSlicerAstroValueField(parent);
  this->QualityField->setObjectName("FigureQualityField");
  this->QualityField->setUnit("%");
  this->QualityField->setDecimals(0);
  this->QualityField->setRange(1., 100.);
  this->QualityField->setSingleStep(5.);
  this->QualityField->setFixedWidth(150);

  this->WhiteCheckBox = new qSlicerAstroSwitch(tr("White"), parent);
  this->WhiteCheckBox->setObjectName("FigureWhiteCheckBox");

  for (const char* name : {"Folder", "Format", "Width", "Resolution", "Quality", "Background"})
    {
    QWidget* control = this->control(name);
    if (control->toolTip().isEmpty())
      {
      control->setToolTip(this->description(name));
      }
    }

  QObject::connect(this->FolderEdit, &QLineEdit::editingFinished, this, [this]()
    {
    this->Maker->setDirectory(QDir::fromNativeSeparators(this->FolderEdit->text()));
    });
  QObject::connect(browse, &QPushButton::clicked, this, [this]()
    {
    const QString directory = QFileDialog::getExistingDirectory(this->FolderControl, tr("Folder of the figures"),
                                                                this->Maker->directory());
    if (!directory.isEmpty())
      {
      this->Maker->setDirectory(directory);
      }
    });
  QObject::connect(this->FormatButton, &qSlicerAstroSegmentedButton::currentIndexChanged, this, [this](int index)
    {
    this->Maker->setFormat(Formats.value(index, "png"));
    });
  QObject::connect(this->WidthButton, &qSlicerAstroSegmentedButton::currentIndexChanged, this, [this](int index)
    {
    this->Maker->setWidthMillimeters(Widths[std::max(0, std::min(2, index))]);
    });
  QObject::connect(this->ResolutionField, &qSlicerAstroValueField::valueChanged, this, [this](double value)
    {
    this->Maker->setResolution(static_cast<int>(std::lround(value)));
    });
  QObject::connect(this->QualityField, &qSlicerAstroValueField::valueChanged, this, [this](double value)
    {
    this->Maker->setQuality(static_cast<int>(std::lround(value)));
    });
  QObject::connect(this->WhiteCheckBox, &QCheckBox::toggled, this->Maker, &qSlicerAstroFigureMaker::setWhiteBackground);
  QObject::connect(this->Maker, &qSlicerAstroFigureMaker::optionsChanged, this, &qSlicerAstroFigureOptions::updateFromOptions);
  // the controls are in the pages of others: no update once one is deleted
  // with its page
  for (const char* name : {"Folder", "Format", "Width", "Resolution", "Quality", "Background"})
    {
    QObject::connect(this->control(name), &QObject::destroyed, this->Maker, [this]()
      {
      this->Maker->disconnect(this);
      });
    }
  this->updateFromOptions();
}

//-----------------------------------------------------------------------------
qSlicerAstroFigureOptions::~qSlicerAstroFigureOptions() = default;

//-----------------------------------------------------------------------------
QWidget* qSlicerAstroFigureOptions::control(const QString& name) const
{
  return name == "Folder" ? this->FolderControl :
    name == "Format" ? static_cast<QWidget*>(this->FormatButton) :
    name == "Width" ? static_cast<QWidget*>(this->WidthButton) :
    name == "Resolution" ? static_cast<QWidget*>(this->ResolutionField) :
    name == "Quality" ? static_cast<QWidget*>(this->QualityField) :
    name == "Background" ? static_cast<QWidget*>(this->WhiteCheckBox) : nullptr;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroFigureOptions::title(const QString& name) const
{
  return name == "Folder" ? tr("Folder") : name == "Format" ? tr("Format") : name == "Width" ? tr("Width") :
    name == "Resolution" ? tr("Resolution") : name == "Quality" ? tr("JPEG quality") :
    name == "Background" ? tr("White background") : QString();
}

//-----------------------------------------------------------------------------
QString qSlicerAstroFigureOptions::description(const QString& name) const
{
  return name == "Folder" ? tr("Where the figures and the movies are saved, each with a new name (data, view and time).") :
    name == "Format" ? tr("All but JPEG keep the exact pixels.") :
    name == "Width" ? tr("The view is drawn at this size, with labels of 8 points in print.") :
    name == "Resolution" ? tr("Pixels per inch at this width (300 for print).") :
    name == "Quality" ? tr("Higher: larger files, sharper lines and labels.") :
    name == "Background" ? tr("The 3D views on white, with black axes, for print; otherwise as on the screen.") : QString();
}

//-----------------------------------------------------------------------------
qSlicerAstroFigureMaker* qSlicerAstroFigureOptions::figureMaker() const
{
  return this->Maker;
}

//-----------------------------------------------------------------------------
void qSlicerAstroFigureOptions::updateFromOptions()
{
  const QSignalBlocker folderBlocker(this->FolderEdit);
  this->FolderEdit->setText(QDir::toNativeSeparators(this->Maker->directory()));
  const QSignalBlocker formatBlocker(this->FormatButton);
  this->FormatButton->setCurrentIndex(std::max(0, static_cast<int>(Formats.indexOf(this->Maker->format()))));
  const double width = this->Maker->widthMillimeters();
  const QSignalBlocker widthBlocker(this->WidthButton);
  this->WidthButton->setCurrentIndex(width <= 0. ? 2 : (width < 134. ? 0 : 1));
  const QSignalBlocker resolutionBlocker(this->ResolutionField);
  this->ResolutionField->setValue(this->Maker->resolution());
  // (the pixels of the screen have no size in print)
  this->ResolutionField->setEnabled(width > 0.);
  const QSignalBlocker qualityBlocker(this->QualityField);
  this->QualityField->setValue(this->Maker->quality());
  this->QualityField->setEnabled(this->Maker->format() == "jpg");
  const QSignalBlocker whiteBlocker(this->WhiteCheckBox);
  this->WhiteCheckBox->setChecked(this->Maker->whiteBackground());
}
