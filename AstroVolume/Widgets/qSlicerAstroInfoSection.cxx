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
#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QVariantList>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMap>
#include <QPixmap>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>

// VTK includes
#include <vtkCommand.h>
#include <vtkImageData.h>
#include <vtkWeakPointer.h>

// MRML includes
#include <vtkMRMLAstroVolumeNode.h>
#include <vtkMRMLAstroVolumeDisplayNode.h>
#include <vtkAstroFrames.h>
#include <vtkMRMLStorageNode.h>

// Logic includes
#include <vtkSlicerAstroVolumeLogic.h>

#include <algorithm>
#include <utility>
#include <cmath>
#include <vector>

#include "qSlicerAstroInfoSection.h"
#include "qSlicerAstroSubCubePage.h"
#include <qSlicerCoreIOManager.h>
#include <qSlicerCoreApplication.h>
#include <vtkSlicerApplicationLogic.h>
#include <vtkMRMLSelectionNode.h>
#include <vtkMRMLAstroVolumeStorageNode.h>
#include <vtkNew.h>
#include <vtkCollection.h>
#include "qSlicerAstroSegmentedButton.h"
#include "qSlicerAstroTheme.h"
#include "qSlicerAstroValueField.h"

namespace
{
const char* const FactNames[] = {"Object", "Telescope", "Dimensions", "Unit", "Beam", "Channel width",
                                 "Noise (σ)", "Spectral axis", "File"};
const char* const AttributePrefix = "SlicerAstro.";

//----------------------------------------------------------------------------
QString Attribute(vtkMRMLNode* node, const char* key)
{
  const char* value = node ? node->GetAttribute((std::string(AttributePrefix) + key).c_str()) : nullptr;
  const QString text = value ? QString::fromUtf8(value).trimmed() : QString();
  return text == "UNDEFINED" ? QString() : text;
}

//----------------------------------------------------------------------------
QString FormatAngle(double degrees)
{
  const double arcsec = degrees * 3600.;
  return arcsec >= 120. ? QString::fromUtf8("%1′").arg(arcsec / 60., 0, 'g', 3) :
    QString::fromUtf8("%1″").arg(arcsec, 0, 'g', 3);
}

//----------------------------------------------------------------------------
QLabel* RowLabel(const QString& text, const QString& toolTip, QWidget* parent)
{
  QLabel* label = new QLabel(text, parent);
  label->setProperty("astroRole", "label");
  label->setToolTip(toolTip);
  return label;
}
//-----------------------------------------------------------------------------
/// The name of a spectral axis type (FITS paper III code, e.g. FREQ) as the
/// choices of the spectral axis name it; the code if unknown
QString SpectralTypeName(const QString& type)
{
  const QString code = type.section('-', 0, 0).trimmed().toUpper();
  if (code == "FREQ")
    {
    return qSlicerAstroInfoSection::tr("Frequency");
    }
  if (code == "VRAD")
    {
    return qSlicerAstroInfoSection::tr("Radio velocity");
    }
  if (code == "VOPT")
    {
    return qSlicerAstroInfoSection::tr("Optical velocity");
    }
  if (code == "VELO" || code == "VELOCITY" || code == "FELO")
    {
    return qSlicerAstroInfoSection::tr("Velocity");
    }
  if (code == "WAVE")
    {
    return qSlicerAstroInfoSection::tr("Wavelength");
    }
  if (code == "AWAV")
    {
    return qSlicerAstroInfoSection::tr("Air wavelength");
    }
  if (code == "ZOPT")
    {
    return qSlicerAstroInfoSection::tr("Redshift");
    }
  if (code == "ENER")
    {
    return qSlicerAstroInfoSection::tr("Energy");
    }
  return code;
}

//-----------------------------------------------------------------------------
QToolButton* ConventionLabel(const QString& text, const QString& iconName, const QString& toolTip, QWidget* parent)
{
  // a tool button only to draw the themed icon beside the text (not
  // clickable: no hover style, see astro.qss)
  QToolButton* label = new QToolButton(parent);
  label->setText(text);
  label->setIcon(qSlicerAstroTheme::instance()->icon(iconName, "muted"));
  label->setIconSize(QSize(16, 16));
  label->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  label->setAutoRaise(true);
  label->setFocusPolicy(Qt::NoFocus);
  label->setProperty("astroRole", "conventionLabel");
  label->setToolTip(toolTip);
  return label;
}

//-----------------------------------------------------------------------------
// a row of a list of lines and its Apply button; with "Other …" the field of
// the value and the Apply button go on a line below the list (on one line
// the three do not fit the panel)
void PlaceLineRow(QWidget* row, QComboBox* list, QWidget* field, QWidget* apply)
{
  QGridLayout* grid = qobject_cast<QGridLayout*>(row->layout());
  const bool other = list->currentData().toDouble() <= 0.;
  grid->removeWidget(list);
  grid->removeWidget(field);
  grid->removeWidget(apply);
  grid->addWidget(list, 0, 0, 1, other ? 2 : 1);
  grid->addWidget(field, 1, 0);
  grid->addWidget(apply, other ? 1 : 0, 1);
  field->setVisible(other);
}
} // end of anonymous namespace

//-----------------------------------------------------------------------------
class qSlicerAstroInfoSectionPrivate
{
public:
  vtkWeakPointer<vtkMRMLAstroVolumeNode> Volume;
  QMap<QString, QLabel*> Facts;
  // display options of the coordinates (all the volumes)
  QComboBox* SkyFrame{nullptr};
  QToolButton* SkyFrameLabel{nullptr};
  qSlicerAstroSegmentedButton* CoordinateFormat{nullptr};
  QComboBox* SpectralAxis{nullptr};
  QToolButton* SpectralAxisLabel{nullptr};
  QComboBox* SpectralFrame{nullptr};
  // the item of each list that is the frame (or the axis) of the file: no
  // conversion, with the file icon; 0 (the "As in the file" item, hidden
  // otherwise) if the list does not have it (e.g. FK4, wavelengths)
  int FileSkyItem{0};
  int FileAxisItem{0};
  int FileFrameItem{0};
  QLabel* CoordinatesStatus{nullptr};
  // the coordinates of the centre of the data with these options
  QFrame* Preview{nullptr};
  QLabel* PreviewLongitudeName{nullptr};
  QLabel* PreviewLongitude{nullptr};
  QLabel* PreviewLatitudeName{nullptr};
  QLabel* PreviewLatitude{nullptr};
  QLabel* PreviewSpectralName{nullptr};
  QLabel* PreviewSpectral{nullptr};
  // the rest frequency of radio data (frequency axis in the file)
  QToolButton* RestFrequencyLabel{nullptr};
  QWidget* RestFrequencyRow{nullptr};
  QComboBox* RestFrequency{nullptr};
  QDoubleSpinBox* RestFrequencyValue{nullptr};
  QPushButton* RestFrequencyApply{nullptr};
  // the line of optical data in wavelengths
  QToolButton* LineLabel{nullptr};
  QWidget* LineRow{nullptr};
  QComboBox* Line{nullptr};
  QDoubleSpinBox* LineWavelength{nullptr};
  QPushButton* LineApply{nullptr};
  qSlicerAstroValueField* Beam[3] = {nullptr, nullptr, nullptr};
  QPushButton* EstimateButton{nullptr};
  QString EstimateToolTip;
  QPushButton* ApplyButton{nullptr};
  QLabel* BeamStatus{nullptr};
  QLineEdit* Filter{nullptr};
  QTableWidget* Table{nullptr};
  QWidget* FileRow{nullptr};
  QLabel* ExtensionLabel{nullptr};
  QComboBox* Extension{nullptr};
};

//-----------------------------------------------------------------------------
qSlicerAstroInfoSection::qSlicerAstroInfoSection(QWidget* parent)
  : QWidget(parent)
  , d_ptr(new qSlicerAstroInfoSectionPrivate)
{
  Q_D(qSlicerAstroInfoSection);
  this->setObjectName("InfoSection");
  this->setToolTip(tr("Information about the data: facts, coordinate conventions, beam and FITS header."));
  QVBoxLayout* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(8);

  // facts
  QFrame* factsCard = new QFrame(this);
  factsCard->setObjectName("InfoFacts");
  factsCard->setProperty("astroRole", "card");
  QGridLayout* facts = new QGridLayout(factsCard);
  facts->setContentsMargins(12, 10, 12, 10);
  facts->setHorizontalSpacing(12);
  facts->setVerticalSpacing(4);
  const QMap<QString, QString> factToolTips = {
    {"Object", tr("Name of the object (OBJECT keyword, or the name of the data).")},
    {"Telescope", tr("Telescope (TELESCOP keyword).")},
    {"Dimensions", tr("Number of pixels along each axis (channels last).")},
    {"Unit", tr("Unit of the data values (BUNIT keyword).")},
    {"Beam", tr("Beam of the data: FWHM of the major and minor axes.")},
    {"Channel width", tr("Width of a channel at the centre of the field.")},
    {"Noise (σ)", tr("Noise of the data: used for the color functions, contours and thresholds.")},
    {"Spectral axis", tr("Type of the spectral axis and its reference frame (CTYPE3, SPECSYS).")},
    {"File", tr("File of the data.")}};
  int row = 0;
  for (const char* name : FactNames)
    {
    const QString key = QString::fromUtf8(name);
    QLabel* value = new QLabel(this);
    value->setProperty("astroRole", "mono");
    value->setObjectName(QString("Fact_%1").arg(key));
    value->setTextInteractionFlags(Qt::TextSelectableByMouse);
    value->setToolTip(factToolTips.value(key));
    value->setMinimumWidth(40);
    facts->addWidget(RowLabel(key, factToolTips.value(key), this), row, 0);
    facts->addWidget(value, row, 1);
    d->Facts.insert(key, value);
    row++;
    }
  facts->setColumnStretch(1, 1);
  layout->addWidget(factsCard);

  // the file: its image extensions (HDUs), a part of the data
  d->FileRow = new QWidget(this);
  QHBoxLayout* fileRow = new QHBoxLayout(d->FileRow);
  fileRow->setContentsMargins(0, 0, 0, 0);
  fileRow->setSpacing(8);
  const QString extensionToolTip = tr("Image extensions (HDUs) of the file. Choosing another one loads its data "
                                      "as a new dataset (or shows it if it is loaded), e.g. the variance of a "
                                      "MUSE cube.");
  d->ExtensionLabel = RowLabel(tr("Extension"), extensionToolTip, this);
  d->Extension = new QComboBox(this);
  d->Extension->setObjectName("InfoExtension");
  d->Extension->setToolTip(extensionToolTip);
  d->Extension->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  d->Extension->setMinimumContentsLength(8);
  QObject::connect(d->Extension, SIGNAL(activated(int)), this, SLOT(onExtensionActivated(int)));
  fileRow->addWidget(d->ExtensionLabel);
  fileRow->addWidget(d->Extension, 1);
  layout->addWidget(d->FileRow);

  // coordinates shown (readouts, axes of the views, channel scrubber): a
  // heading, two rows (sky: frame and format; spectrum: axis and frame),
  // the coordinates of the centre of the data with these options
  QLabel* coordinatesTitle = new QLabel(tr("Coordinates"), this);
  qSlicerAstroTheme::setLabelRole(coordinatesTitle, "overline");
  coordinatesTitle->setToolTip(tr("How the coordinates of this dataset are shown (saved with the scene; by "
                                  "default as in the file). To see datasets in the same frame, reproject "
                                  "them."));
  layout->addSpacing(qSlicerAstroTheme::SectionGap);
  layout->addWidget(coordinatesTitle);
  QGridLayout* conventions = new QGridLayout();
  conventions->setHorizontalSpacing(6);
  conventions->setVerticalSpacing(6);
  // sky frame, format, spectral axis and spectral frame of this volume (its
  // display node): the data keep their WCS
  const QString optionsNote = tr(" For this dataset; the data and the file keep their coordinates.");
  d->SkyFrame = new QComboBox(this);
  d->SkyFrame->setObjectName("InfoSkyFrame");
  d->SkyFrame->setToolTip(tr("Sky frame of the readouts and of the axes of the views.") + optionsNote);
  d->SkyFrame->addItem(tr("As in the file"), static_cast<int>(vtkMRMLAstroVolumeDisplayNode::AsInFile));
  d->SkyFrame->addItem(tr("ICRS"), static_cast<int>(vtkAstroFrames::ICRS));
  d->SkyFrame->addItem(tr("FK5 (J2000)"), static_cast<int>(vtkAstroFrames::FK5));
  d->SkyFrame->addItem(tr("FK4 (B1950)"), static_cast<int>(vtkAstroFrames::FK4));
  d->SkyFrame->addItem(tr("Galactic"), static_cast<int>(vtkAstroFrames::Galactic));
  d->SkyFrame->addItem(tr("Ecliptic (J2000)"), static_cast<int>(vtkAstroFrames::Ecliptic));
  d->SkyFrame->addItem(tr("Supergalactic"), static_cast<int>(vtkAstroFrames::Supergalactic));
  QObject::connect(d->SkyFrame, SIGNAL(currentIndexChanged(int)), this, SLOT(onSkyFrameChanged(int)));

  d->CoordinateFormat = new qSlicerAstroSegmentedButton(this);
  d->CoordinateFormat->setObjectName("InfoCoordinateFormat");
  d->CoordinateFormat->setToolTip(tr("Format of the sky coordinates in the readouts and on the axes.") + optionsNote);
  d->CoordinateFormat->setProperty("compact", true);
  d->CoordinateFormat->addButton(tr("hms"),
    tr("Sexagesimal: right ascension in hours, minutes and seconds; the other coordinates in degrees, arc "
       "minutes and arc seconds."));
  d->CoordinateFormat->addButton(tr("deg"), tr("Decimal: all the sky coordinates in decimal degrees."));
  QObject::connect(d->CoordinateFormat, SIGNAL(currentIndexChanged(int)), this, SLOT(onCoordinateFormatChanged(int)));
  // an icon on each choice: sexagesimal time (clock) or degrees
  const char* formatIcons[2] = {"clock", "degree"};
  for (int i = 0; i < 2; i++)
    {
    QToolButton* choice = d->CoordinateFormat->button(i);
    if (choice)
      {
      choice->setIcon(qSlicerAstroTheme::instance()->icon(formatIcons[i], "text"));
      choice->setIconSize(QSize(14, 14));
      choice->setMinimumWidth(40);
      }
    }
  d->CoordinateFormat->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

  d->SpectralAxis = new QComboBox(this);
  d->SpectralAxis->setObjectName("InfoSpectralAxis");
  d->SpectralAxis->setToolTip(tr("Spectral axis of the readouts and of the axes of the views. A radio or "
                                 "optical velocity is also the velocity definition of the modules (e.g. "
                                 "moment maps, 3DBarolo); with the other choices they use the one of the "
                                 "file.") + optionsNote);
  d->SpectralAxis->addItem(tr("As in the file"), static_cast<int>(vtkMRMLAstroVolumeDisplayNode::SpectralAxisAsInFile));
  d->SpectralAxis->addItem(tr("Frequency"), static_cast<int>(vtkMRMLAstroVolumeDisplayNode::SpectralAxisFrequency));
  d->SpectralAxis->addItem(tr("Radio velocity"),
                           static_cast<int>(vtkMRMLAstroVolumeDisplayNode::SpectralAxisRadioVelocity));
  d->SpectralAxis->addItem(tr("Optical velocity"),
                           static_cast<int>(vtkMRMLAstroVolumeDisplayNode::SpectralAxisOpticalVelocity));
  d->SpectralAxis->setItemData(2, tr("Radio velocities: v = c (f0 − f) / f0."), Qt::ToolTipRole);
  d->SpectralAxis->setItemData(3, tr("Optical velocities: v = c (f0 − f) / f."), Qt::ToolTipRole);
  QObject::connect(d->SpectralAxis, SIGNAL(currentIndexChanged(int)), this, SLOT(onSpectralAxisChanged(int)));

  d->SpectralFrame = new QComboBox(this);
  d->SpectralFrame->setObjectName("InfoSpectralFrame");
  d->SpectralFrame->setToolTip(tr("Spectral reference frame of the readouts and of the axes of the views "
                                  "(the velocity or frequency measured by an observer at rest in the frame).") +
                               optionsNote);
  d->SpectralFrame->addItem(tr("As in the file"), static_cast<int>(vtkMRMLAstroVolumeDisplayNode::AsInFile));
  d->SpectralFrame->addItem(tr("Barycentric"), static_cast<int>(vtkAstroFrames::Barycentric));
  d->SpectralFrame->addItem(tr("LSRK"), static_cast<int>(vtkAstroFrames::LSRK));
  d->SpectralFrame->addItem(tr("LSRD"), static_cast<int>(vtkAstroFrames::LSRD));
  d->SpectralFrame->addItem(tr("Geocentric"), static_cast<int>(vtkAstroFrames::Geocentric));
  d->SpectralFrame->addItem(tr("Topocentric"), static_cast<int>(vtkAstroFrames::Topocentric));
  d->SpectralFrame->addItem(tr("Galactocentric"), static_cast<int>(vtkAstroFrames::Galactocentric));
  QObject::connect(d->SpectralFrame, SIGNAL(currentIndexChanged(int)), this, SLOT(onSpectralFrameChanged(int)));
  for (QComboBox* combo : {d->SkyFrame, d->SpectralAxis, d->SpectralFrame})
    {
    combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    combo->setMinimumContentsLength(6);
    combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

  d->SkyFrameLabel = ConventionLabel(tr("Sky"), "globe",
    tr("Sky frame and format of the celestial coordinates.") + optionsNote, this);
  d->SpectralAxisLabel = ConventionLabel(tr("Spectrum"), "spectrum",
    tr("Spectral axis (frequency, radio or optical velocity) and its reference frame.") + optionsNote, this);
  conventions->addWidget(d->SkyFrameLabel, 0, 0);
  conventions->addWidget(d->SkyFrame, 0, 1);
  conventions->addWidget(d->CoordinateFormat, 0, 2);
  conventions->addWidget(d->SpectralAxisLabel, 1, 0);
  conventions->addWidget(d->SpectralAxis, 1, 1);
  conventions->addWidget(d->SpectralFrame, 1, 2);

  // the rest frequency of data with a frequency axis (e.g. a CO cube read
  // as HI without RESTFRQ in the file): the velocities follow it
  const QString restToolTip = tr("Rest frequency of the line: the velocities are computed from the frequencies "
                                 "of the file with it (views, readouts, modules); it is saved in the file "
                                 "(RESTFRQ).");
  d->RestFrequencyLabel = ConventionLabel(tr("Line"), "spectrum", restToolTip, this);
  d->RestFrequencyRow = new QWidget(this);
  QGridLayout* restLayout = new QGridLayout(d->RestFrequencyRow);
  restLayout->setContentsMargins(0, 0, 0, 0);
  restLayout->setSpacing(6);
  restLayout->setColumnStretch(0, 1);
  d->RestFrequency = new QComboBox(d->RestFrequencyRow);
  d->RestFrequency->setObjectName("InfoRestFrequency");
  d->RestFrequency->setToolTip(restToolTip);
  for (int index = 0; index < vtkSlicerAstroVolumeLogic::GetNumberOfRadioLines(); index++)
    {
    const double frequency = vtkSlicerAstroVolumeLogic::GetRadioLineFrequency(index);
    // MHz up to 10 GHz (HI 1420.406 MHz), then GHz (CO 115.271 GHz)
    const QString shown = frequency < 1.e10 ? QString("%1 MHz").arg(frequency * 1.e-6, 0, 'f', 3) :
      QString("%1 GHz").arg(frequency * 1.e-9, 0, 'f', 3);
    d->RestFrequency->addItem(QString::fromUtf8("%1 · %2")
                                .arg(QString::fromStdString(vtkSlicerAstroVolumeLogic::GetRadioLineName(index)))
                                .arg(shown), frequency);
    }
  d->RestFrequency->addItem(tr("Other frequency…"), 0.);
  d->RestFrequency->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  d->RestFrequency->setMinimumContentsLength(8);
  QObject::connect(d->RestFrequency, SIGNAL(currentIndexChanged(int)), this, SLOT(onRestFrequencyChanged(int)));
  d->RestFrequencyValue = new QDoubleSpinBox(d->RestFrequencyRow);
  d->RestFrequencyValue->setObjectName("InfoRestFrequencyValue");
  d->RestFrequencyValue->setToolTip(tr("Rest frequency of the line, MHz."));
  d->RestFrequencyValue->setRange(1., 1.e7);
  d->RestFrequencyValue->setDecimals(6);
  d->RestFrequencyValue->setSuffix(" MHz");
  d->RestFrequencyValue->setValue(1420.405752);
  d->RestFrequencyValue->hide();
  d->RestFrequencyApply = new QPushButton(tr("Apply"), d->RestFrequencyRow);
  d->RestFrequencyApply->setObjectName("InfoApplyRestFrequency");
  d->RestFrequencyApply->setIcon(qSlicerAstroTheme::instance()->icon("check", "text"));
  d->RestFrequencyApply->setToolTip(tr("Set this rest frequency: the velocities are computed again."));
  QObject::connect(d->RestFrequencyApply, SIGNAL(clicked()), this, SLOT(applyRestFrequency()));
  PlaceLineRow(d->RestFrequencyRow, d->RestFrequency, d->RestFrequencyValue, d->RestFrequencyApply);
  conventions->addWidget(d->RestFrequencyLabel, 2, 0);
  conventions->addWidget(d->RestFrequencyRow, 2, 1, 1, 2);

  // the line of optical data whose spectral axis is in wavelengths (no rest
  // wavelength in the file): its velocities once the line is set
  const QString lineToolTip = tr("Line of the data: the spectral axis is in wavelengths because the file has no "
                                 "rest wavelength. Set the line to see velocities (views, readouts, modules); it "
                                 "is saved in the file (RESTFRQ).");
  d->LineLabel = ConventionLabel(tr("Line"), "spectrum", lineToolTip, this);
  d->LineRow = new QWidget(this);
  QGridLayout* lineLayout = new QGridLayout(d->LineRow);
  lineLayout->setContentsMargins(0, 0, 0, 0);
  lineLayout->setSpacing(6);
  lineLayout->setColumnStretch(0, 1);
  d->Line = new QComboBox(d->LineRow);
  d->Line->setObjectName("InfoLine");
  d->Line->setToolTip(tr("Emission line (rest wavelength in vacuum)."));
  for (int index = 0; index < vtkSlicerAstroVolumeLogic::GetNumberOfOpticalLines(); index++)
    {
    const double wavelength = vtkSlicerAstroVolumeLogic::GetOpticalLineWavelength(index);
    d->Line->addItem(QString("%1 · %2 %3").arg(QString::fromStdString(vtkSlicerAstroVolumeLogic::GetOpticalLineName(index)))
                       .arg(wavelength * 1.e10, 0, 'f', 2).arg(QString::fromUtf8("Å")), wavelength);
    }
  d->Line->addItem(tr("Other wavelength…"), 0.);
  d->Line->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  d->Line->setMinimumContentsLength(8);
  d->LineWavelength = new QDoubleSpinBox(d->LineRow);
  d->LineWavelength->setObjectName("InfoLineWavelength");
  d->LineWavelength->setToolTip(tr("Rest wavelength of the line in vacuum, Angstrom."));
  d->LineWavelength->setRange(100., 1.e6);
  d->LineWavelength->setDecimals(2);
  d->LineWavelength->setSuffix(QString::fromUtf8(" Å"));
  d->LineWavelength->setValue(6564.61);
  d->LineWavelength->hide();
  QObject::connect(d->Line, SIGNAL(currentIndexChanged(int)), this, SLOT(onLineChanged(int)));
  d->LineApply = new QPushButton(tr("Apply"), d->LineRow);
  d->LineApply->setObjectName("InfoApplyLine");
  d->LineApply->setIcon(qSlicerAstroTheme::instance()->icon("check", "text"));
  d->LineApply->setToolTip(tr("Set this line: the spectral axis becomes an optical velocity."));
  QObject::connect(d->LineApply, SIGNAL(clicked()), this, SLOT(applyLine()));
  PlaceLineRow(d->LineRow, d->Line, d->LineWavelength, d->LineApply);
  conventions->addWidget(d->LineLabel, 3, 0);
  conventions->addWidget(d->LineRow, 3, 1, 1, 2);
  conventions->setColumnStretch(1, 1);
  conventions->setColumnStretch(2, 1);
  layout->addLayout(conventions);
  // the lists of the choices: rows with room, hover, the choices not
  // possible greyed (astro.qss, QComboBox[astroRole="options"])
  for (QComboBox* combo : {d->SkyFrame, d->SpectralAxis, d->SpectralFrame, d->RestFrequency, d->Line})
    {
    combo->setItemDelegate(new QStyledItemDelegate(combo));
    combo->setProperty("astroRole", "options");
    }
  // "As in the file": the file icon (the other choices aligned with it)
  this->updateCoordinateIcons();
  QObject::connect(qSlicerAstroTheme::instance(), SIGNAL(themeChanged()), this, SLOT(updateCoordinateIcons()));
  // the coordinates of the centre of the data with these options (as the
  // readouts show them)
  d->Preview = new QFrame(this);
  d->Preview->setObjectName("InfoCoordinatesPreview");
  d->Preview->setProperty("astroRole", "card");
  d->Preview->setToolTip(tr("The centre of the data with these options, as the readouts and the axes show it."));
  QGridLayout* preview = new QGridLayout(d->Preview);
  preview->setContentsMargins(12, 8, 12, 8);
  preview->setHorizontalSpacing(12);
  preview->setVerticalSpacing(2);
  QLabel* previewTitle = new QLabel(tr("Centre of the data"), d->Preview);
  qSlicerAstroTheme::setLabelRole(previewTitle, "unit");
  preview->addWidget(previewTitle, 0, 0, 1, 2);
  QLabel** names[3] = {&d->PreviewLongitudeName, &d->PreviewLatitudeName, &d->PreviewSpectralName};
  QLabel** values[3] = {&d->PreviewLongitude, &d->PreviewLatitude, &d->PreviewSpectral};
  const char* previewKeys[3] = {"Longitude", "Latitude", "Spectral"};
  for (int row = 0; row < 3; row++)
    {
    *names[row] = new QLabel(d->Preview);
    (*names[row])->setObjectName(QString("InfoPreview%1Name").arg(previewKeys[row]));
    qSlicerAstroTheme::setLabelRole(*names[row], "label");
    *values[row] = new QLabel(d->Preview);
    (*values[row])->setObjectName(QString("InfoPreview%1").arg(previewKeys[row]));
    (*values[row])->setProperty("astroRole", "mono");
    (*values[row])->setTextInteractionFlags(Qt::TextSelectableByMouse);
    preview->addWidget(*names[row], row + 1, 0);
    preview->addWidget(*values[row], row + 1, 1);
    }
  preview->setColumnStretch(1, 1);
  layout->addWidget(d->Preview);
  // the display options not possible for this dataset (e.g. no SPECSYS)
  d->CoordinatesStatus = new QLabel(this);
  d->CoordinatesStatus->setObjectName("InfoCoordinatesStatus");
  d->CoordinatesStatus->setWordWrap(true);
  qSlicerAstroTheme::setLabelRole(d->CoordinatesStatus, "note");
  d->CoordinatesStatus->hide();
  layout->addWidget(d->CoordinatesStatus);

  // beam
  QHBoxLayout* beamRow = new QHBoxLayout();
  beamRow->setSpacing(4);
  const QString beamToolTip = tr("Beam of the data (needed for fluxes in Jy and column densities; drawn in the "
                                 "slice views; saved in the FITS header).");
  QLabel* beamTitle = new QLabel(tr("Beam"), this);
  qSlicerAstroTheme::setLabelRole(beamTitle, "overline");
  beamTitle->setToolTip(beamToolTip);
  layout->addSpacing(qSlicerAstroTheme::SectionGap);
  layout->addWidget(beamTitle);
  const char* beamNames[3] = {"BMAJ", "BMIN", "BPA"};
  const QString beamUnits[3] = {QString::fromUtf8("″"), QString::fromUtf8("″"), QString::fromUtf8("°")};
  const QString beamTips[3] = {tr("Major axis (FWHM) of the beam, arc seconds."),
                               tr("Minor axis (FWHM) of the beam, arc seconds."),
                               tr("Position angle of the major axis, degrees from North to East.")};
  for (int i = 0; i < 3; i++)
    {
    d->Beam[i] = new qSlicerAstroValueField(this);
    d->Beam[i]->setObjectName(QString("InfoBeam_%1").arg(beamNames[i]));
    d->Beam[i]->setDecimals(2);
    d->Beam[i]->setRange(i == 2 ? -180. : 0., i == 2 ? 180. : 36000.);
    d->Beam[i]->setUnit(beamUnits[i]);
    d->Beam[i]->setToolTip(beamTips[i]);
    d->Beam[i]->setMinimumWidth(50);
    QObject::connect(d->Beam[i], SIGNAL(valueChanged(double)), this, SLOT(onBeamEdited()));
    beamRow->addWidget(d->Beam[i], 1);
    }
  layout->addLayout(beamRow);
  QHBoxLayout* beamButtons = new QHBoxLayout();
  beamButtons->setSpacing(6);
  d->EstimateButton = new QPushButton(qSlicerAstroTheme::instance()->icon("beam", "text"), tr("Estimate from noise"),
                                      this);
  d->EstimateButton->setObjectName("InfoEstimateBeam");
  d->EstimateButton->setToolTip(tr("Estimate the beam from the noise (spatial autocorrelation of the first and last "
                                   "channels) into the fields; then apply it."));
  d->EstimateToolTip = d->EstimateButton->toolTip();
  QObject::connect(d->EstimateButton, &QPushButton::clicked, this, [this]() { this->estimateBeam(); });
  d->ApplyButton = new QPushButton(qSlicerAstroTheme::instance()->icon("check", "text"), tr("Apply"), this);
  d->ApplyButton->setObjectName("InfoApplyBeam");
  d->ApplyButton->setToolTip(tr("Apply the beam of the fields to the data (saved in the FITS header)."));
  QObject::connect(d->ApplyButton, &QPushButton::clicked, this, [this]() { this->applyBeam(); });
  beamButtons->addWidget(d->EstimateButton, 1);
  beamButtons->addWidget(d->ApplyButton, 1);
  layout->addLayout(beamButtons);
  d->BeamStatus = new QLabel(this);
  d->BeamStatus->setObjectName("InfoBeamStatus");
  d->BeamStatus->setProperty("astroRole", "monoLabel");
  d->BeamStatus->setWordWrap(true);
  d->BeamStatus->setToolTip(tr("State of the beam."));
  layout->addWidget(d->BeamStatus);

  // FITS header
  QLabel* headerTitle = new QLabel(tr("Header"), this);
  qSlicerAstroTheme::setLabelRole(headerTitle, "overline");
  headerTitle->setObjectName("InfoHeaderTitle");
  headerTitle->setToolTip(tr("FITS keywords of the data."));
  layout->addSpacing(qSlicerAstroTheme::SectionGap);
  layout->addWidget(headerTitle);
  d->Filter = new QLineEdit(this);
  d->Filter->setObjectName("InfoHeaderFilter");
  d->Filter->setPlaceholderText(tr("Filter keywords"));
  d->Filter->setClearButtonEnabled(true);
  d->Filter->setToolTip(tr("Show only the keywords (or values) containing this text."));
  d->Filter->addAction(qSlicerAstroTheme::instance()->icon("search", "subtle"), QLineEdit::LeadingPosition);
  QObject::connect(d->Filter, SIGNAL(textChanged(QString)), this, SLOT(setKeywordFilter(QString)));
  layout->addWidget(d->Filter);
  d->Table = new QTableWidget(this);
  d->Table->setObjectName("InfoHeaderTable");
  d->Table->setColumnCount(2);
  d->Table->setHorizontalHeaderLabels(QStringList() << tr("Keyword") << tr("Value"));
  d->Table->horizontalHeader()->setStretchLastSection(true);
  d->Table->verticalHeader()->setVisible(false);
  d->Table->setEditTriggers(QAbstractItemView::NoEditTriggers);
  d->Table->setSelectionBehavior(QAbstractItemView::SelectRows);
  d->Table->setMinimumHeight(180);
  d->Table->setMaximumHeight(260);
  d->Table->setMinimumWidth(80);
  d->Table->setToolTip(tr("FITS keywords of the data (as read, with the values used by SlicerAstro)."));
  layout->addWidget(d->Table);
  layout->addStretch(1);
  this->setEnabled(false);
}

//-----------------------------------------------------------------------------
QString qSlicerAstroInfoSection::fileName() const
{
  Q_D(const qSlicerAstroInfoSection);
  vtkMRMLStorageNode* storage = d->Volume ? d->Volume->GetStorageNode() : nullptr;
  const char* file = storage ? storage->GetFileName() : nullptr;
  return file && *file ? QString::fromUtf8(file) : QString();
}

//-----------------------------------------------------------------------------
int qSlicerAstroInfoSection::hduNumber() const
{
  Q_D(const qSlicerAstroInfoSection);
  vtkMRMLAstroVolumeStorageNode* storage = d->Volume ?
    vtkMRMLAstroVolumeStorageNode::SafeDownCast(d->Volume->GetStorageNode()) : nullptr;
  return storage ? storage->GetHDUNumber() : 0;
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroInfoSection::extensionNames() const
{
  Q_D(const qSlicerAstroInfoSection);
  QStringList names;
  for (int index = 0; index < d->Extension->count(); index++)
    {
    names << d->Extension->itemText(index);
    }
  return names;
}

//-----------------------------------------------------------------------------
void qSlicerAstroInfoSection::updateExtensions()
{
  Q_D(qSlicerAstroInfoSection);
  const QString file = this->fileName();
  d->FileRow->setVisible(!file.isEmpty());
  // the image HDUs of the file (headers only; those of a compressed file that
  // was not read in this session are searched in the background)
  QList<int> numbers;
  QStringList texts;
  if (!file.isEmpty())
    {
    qSlicerAstroSubCubePage::findImageExtensions(file, numbers, texts, this,
      [this, file](const QList<int>& allNumbers, const QStringList& allTexts)
        {
        if (this->fileName() == file)
          {
          this->setExtensions(allNumbers, allTexts);
          }
        });
    }
  this->setExtensions(numbers, texts);
}

//-----------------------------------------------------------------------------
void qSlicerAstroInfoSection::setExtensions(const QList<int>& numbers, const QStringList& texts)
{
  Q_D(qSlicerAstroInfoSection);
  const QSignalBlocker blocker(d->Extension);
  d->Extension->clear();
  const int current = this->hduNumber();
  for (int index = 0; index < numbers.size(); index++)
    {
    d->Extension->addItem(texts[index], numbers[index]);
    if (numbers[index] == current || (current <= 0 && index == 0))
      {
      d->Extension->setCurrentIndex(index);
      }
    }
  // the list shows the whole descriptions, also when the box is narrower
  QAbstractItemView* view = d->Extension->view();
  view->setTextElideMode(Qt::ElideNone);
  view->setMinimumWidth(view->sizeHintForColumn(0) + 2 * view->frameWidth() + 16);
  // the choice of the extension only for files with several images
  const bool several = numbers.size() > 1;
  d->Extension->setVisible(several);
  d->ExtensionLabel->setVisible(several);
}

//-----------------------------------------------------------------------------
vtkMRMLNode* qSlicerAstroInfoSection::loadedData(const QString& file, int hdu) const
{
  Q_D(const qSlicerAstroInfoSection);
  vtkMRMLScene* scene = d->Volume ? d->Volume->GetScene() : nullptr;
  if (!scene)
    {
    return nullptr;
    }
  std::vector<vtkMRMLNode*> volumes;
  scene->GetNodesByClass("vtkMRMLAstroVolumeNode", volumes);
  const int firstHDU = d->Extension->count() > 0 ? d->Extension->itemData(0).toInt() : 1;
  for (vtkMRMLNode* node : volumes)
    {
    vtkMRMLAstroVolumeStorageNode* storage = vtkMRMLAstroVolumeStorageNode::SafeDownCast(
      vtkMRMLStorableNode::SafeDownCast(node)->GetStorageNode());
    if (!storage || !storage->GetFileName() || storage->GetUseSubExtent() ||
        QString::fromUtf8(storage->GetFileName()) != file)
      {
      continue;
      }
    const int nodeHDU = storage->GetHDUNumber() > 0 ? storage->GetHDUNumber() : firstHDU;
    if (nodeHDU == (hdu > 0 ? hdu : firstHDU))
      {
      return node;
      }
    }
  return nullptr;
}

//-----------------------------------------------------------------------------
vtkMRMLNode* qSlicerAstroInfoSection::loadExtension(int hdu)
{
  const QString file = this->fileName();
  if (file.isEmpty())
    {
    return nullptr;
    }
  vtkMRMLNode* node = this->loadedData(file, hdu);
  if (!node)
    {
    qSlicerCoreApplication* app = qSlicerCoreApplication::application();
    vtkNew<vtkCollection> loaded;
    qSlicerIO::IOProperties properties;
    properties["fileName"] = file;
    properties["hdu"] = hdu;
    if (app && app->coreIOManager() &&
        app->coreIOManager()->loadNodes("AstroVolumeFile", properties, loaded))
      {
      node = vtkMRMLNode::SafeDownCast(loaded->GetItemAsObject(0));
      }
    }
  this->activate(node);
  return node;
}

//-----------------------------------------------------------------------------
void qSlicerAstroInfoSection::onExtensionActivated(int index)
{
  Q_D(qSlicerAstroInfoSection);
  const int hdu = d->Extension->itemData(index).toInt();
  const int current = this->hduNumber() > 0 ? this->hduNumber() :
    (d->Extension->count() > 0 ? d->Extension->itemData(0).toInt() : 0);
  if (hdu != current)
    {
    this->loadExtension(hdu);
    }
  // the section shows its data: the choice back on its extension
  this->updateExtensions();
}

//-----------------------------------------------------------------------------
void qSlicerAstroInfoSection::activate(vtkMRMLNode* node)
{
  qSlicerCoreApplication* app = qSlicerCoreApplication::application();
  vtkMRMLSelectionNode* selection = app && app->applicationLogic() ? app->applicationLogic()->GetSelectionNode() :
                                                                      nullptr;
  if (node && selection)
    {
    selection->SetActiveVolumeID(node->GetID());
    }
}

//-----------------------------------------------------------------------------
qSlicerAstroInfoSection::~qSlicerAstroInfoSection() = default;

//-----------------------------------------------------------------------------
QString qSlicerAstroInfoSection::fact(const QString& name) const
{
  Q_D(const qSlicerAstroInfoSection);
  QLabel* label = d->Facts.value(name);
  return label ? label->text() : QString();
}

//-----------------------------------------------------------------------------
QString qSlicerAstroInfoSection::beamStatus() const
{
  Q_D(const qSlicerAstroInfoSection);
  return d->BeamStatus->text();
}

//-----------------------------------------------------------------------------
int qSlicerAstroInfoSection::keywordRowCount() const
{
  Q_D(const qSlicerAstroInfoSection);
  return d->Table->rowCount();
}

//-----------------------------------------------------------------------------
void qSlicerAstroInfoSection::setVolumeNode(vtkMRMLNode* node)
{
  Q_D(qSlicerAstroInfoSection);
  vtkMRMLAstroVolumeNode* volume = vtkMRMLAstroVolumeNode::SafeDownCast(node);
  if (volume && !volume->GetScene())
    {
    // removed from the scene (e.g. while the scene is closed)
    volume = nullptr;
    }
  this->qvtkReconnect(d->Volume, volume, vtkCommand::ModifiedEvent, this, SLOT(updateFromVolume()));
  this->qvtkReconnect(d->Volume, volume, vtkMRMLAstroVolumeNode::DisplayThresholdModifiedEvent,
                      this, SLOT(updateFromVolume()));
  const bool changed = volume != d->Volume.GetPointer();
  d->Volume = volume;
  if (changed)
    {
    d->BeamStatus->clear();
    }
  this->updateFromVolume();
}

//-----------------------------------------------------------------------------
void qSlicerAstroInfoSection::updateFromVolume()
{
  Q_D(qSlicerAstroInfoSection);
  vtkMRMLAstroVolumeNode* volume = d->Volume;
  this->setEnabled(volume != nullptr);
  QMap<QString, QString> values;
  if (volume)
    {
    const QString object = Attribute(volume, "OBJECT");
    values["Object"] = object.isEmpty() ? QString::fromUtf8(volume->GetName()) : object;
    values["Telescope"] = Attribute(volume, "TELESCOP");
    QStringList dims;
    const int naxis = Attribute(volume, "NAXIS").toInt();
    for (int axis = 1; axis <= std::max(naxis, 1); axis++)
      {
      const QString size = Attribute(volume, QString("NAXIS%1").arg(axis).toUtf8().constData());
      if (!size.isEmpty())
        {
        dims << size;
        }
      }
    values["Dimensions"] = dims.join(QString::fromUtf8("×"));
    const QString unit = Attribute(volume, "BUNIT");
    values["Unit"] = qSlicerAstroTheme::displayUnit(unit);
    double beam[3] = {0., 0., 0.};
    if (vtkSlicerAstroVolumeLogic::GetBeam(volume, beam))
      {
      values["Beam"] = std::fabs(beam[0] - beam[1]) > 0.01 * beam[0] ?
        QString::fromUtf8("%1 × %2, PA %3°").arg(FormatAngle(beam[0]), FormatAngle(beam[1])).arg(beam[2], 0, 'g', 3) :
        FormatAngle(beam[0]);
      }
    const double width = vtkSlicerAstroVolumeLogic::GetChannelWidth(volume);
    if (width > 0.)
      {
      const QString spectralUnit = Attribute(volume, "CUNIT3");
      if (spectralUnit == "m")
        {
        // wavelengths (optical data without a line): Angstrom
        values["Channel width"] = QString("%1 %2").arg(width * 1.e10, 0, 'g', 3).arg(QString::fromUtf8("Å"));
        }
      else
        {
        const QString shown = spectralUnit.isEmpty() || spectralUnit.compare("m/s", Qt::CaseInsensitive) == 0 ||
          spectralUnit.compare("km/s", Qt::CaseInsensitive) == 0 ? QString("km/s") : spectralUnit;
        values["Channel width"] = QString("%1 %2").arg(width, 0, 'g', 3).arg(shown);
        }
      }
    // maps of velocities (moment 1 and 2): no noise of the sky
    const double noise = vtkSlicerAstroVolumeLogic::HasNoise(volume) ? volume->GetDisplayThreshold() : 0.;
    values["Noise (σ)"] = noise > 0. ? qSlicerAstroTheme::formatFlux(noise, unit) : QString();
    if (naxis >= 3)
      {
      // the axis of the file (e.g. FREQ, read as radio velocities)
      vtkMRMLAstroVolumeDisplayNode* display = volume->GetAstroVolumeDisplayNode();
      const QString fileType = display ? QString::fromStdString(display->GetFileSpectralType()) : QString();
      const QString ctype = fileType.isEmpty() ? Attribute(volume, "CTYPE3") : fileType;
      // (the frame of the WCS: also from the axis type, e.g. VELO-LSR)
      QString specsys = Attribute(volume, "SPECSYS");
      if (specsys.isEmpty() && display && display->GetWCSStruct())
        {
        specsys = QString::fromLatin1(display->GetWCSStruct()->specsys).trimmed();
        }
      QStringList parts;
      if (!ctype.isEmpty())
        {
        parts << SpectralTypeName(ctype);
        }
      if (!specsys.isEmpty())
        {
        // the name of the spectral frames list (Barycentric, not BARYCENT)
        const int item = d->SpectralFrame->findData(vtkAstroFrames::GetSpectralFrame(specsys.toLatin1().constData()));
        parts << (item > 0 ? d->SpectralFrame->itemText(item) : specsys);
        }
      values["Spectral axis"] = parts.join(QString::fromUtf8(" · "));
      }
    const QString file = this->fileName();
    if (!file.isEmpty())
      {
      values["File"] = QFileInfo(file).fileName();
      d->Facts["File"]->setToolTip(file);
      }
    }
  this->updateExtensions();
  for (QMap<QString, QLabel*>::const_iterator it = d->Facts.constBegin(); it != d->Facts.constEnd(); ++it)
    {
    const QString value = values.value(it.key());
    it.value()->setText(volume ? (value.isEmpty() ? QString::fromUtf8("—") : value) : QString());
    }

  // display options of the coordinates; data in wavelengths (no line): the
  // line; data with a frequency axis: the rest frequency
  const bool cube = volume && Attribute(volume, "NAXIS").toInt() >= 3;
  this->updateCoordinateOptions();
  const bool wavelengths = cube && vtkSlicerAstroVolumeLogic::IsWavelengthAxis(volume);
  d->LineLabel->setVisible(wavelengths);
  d->LineRow->setVisible(wavelengths);
  if (wavelengths)
    {
    this->preselectLine();
    }
  const bool restFrequency = cube && vtkSlicerAstroVolumeLogic::CanSetRestFrequency(volume);
  d->RestFrequencyLabel->setVisible(restFrequency);
  d->RestFrequencyRow->setVisible(restFrequency);
  if (restFrequency)
    {
    this->preselectRestFrequency();
    }

  // beam: the fields keep an edit (or an estimate) not applied yet. A
  // moment map has the beam of its cube: no estimate from its pixels (they
  // are not noise of the sky)
  const QString datamodel = Attribute(volume, "DATAMODEL");
  const bool momentMap = volume && datamodel.endsWith("MOMENTMAP");
  d->EstimateButton->setEnabled(volume && !momentMap);
  d->EstimateButton->setToolTip(momentMap ?
    tr("A moment map has the beam of its cube: estimate the beam on the cube.") : d->EstimateToolTip);
  const QString status = d->BeamStatus->text();
  const bool pending = status.startsWith(tr("Beam ESTIMATED")) || status.startsWith(tr("Beam edited"));
  double beam[3] = {0., 0., 0.};
  const bool defined = vtkSlicerAstroVolumeLogic::GetBeam(volume, beam);
  if (!pending)
    {
    for (int i = 0; i < 3; i++)
      {
      const QSignalBlocker blocker(d->Beam[i]);
      d->Beam[i]->setValue(i < 2 ? beam[i] * 3600. : beam[i]);
      }
    if (volume && !defined)
      {
      d->BeamStatus->setText(momentMap ?
        tr("No beam: estimate or enter it on the cube of this map (the maps of the cube take it)") :
        tr("No beam: estimate it or enter it, then apply"));
      }
    else if (status.startsWith(tr("No beam")))
      {
      d->BeamStatus->clear();
      }
    }
  this->fillKeywords();
}

namespace
{
/// The item of a combo box with this data (-1 if none)
int IndexOfData(QComboBox* combo, int value)
{
  return combo->findData(value);
}

/// Enables an item of a combo box, with the reason in its tool tip if not
void SetItemAvailable(QComboBox* combo, int index, const QString& reason, const QString& toolTip = QString())
{
  QStandardItemModel* model = qobject_cast<QStandardItemModel*>(combo->model());
  QStandardItem* item = model ? model->item(index) : nullptr;
  if (!item)
    {
    return;
    }
  item->setEnabled(reason.isEmpty());
  item->setToolTip(reason.isEmpty() ? toolTip : reason);
}
} // end of anonymous namespace

//-----------------------------------------------------------------------------
void qSlicerAstroInfoSection::updateCoordinateOptions()
{
  Q_D(qSlicerAstroInfoSection);
  vtkMRMLAstroVolumeNode* volume = vtkMRMLAstroVolumeNode::SafeDownCast(d->Volume);
  vtkMRMLAstroVolumeDisplayNode* display = volume ? volume->GetAstroVolumeDisplayNode() : nullptr;
  struct wcsprm* wcs = display ? display->GetWCSStruct() : nullptr;
  const bool cube = volume && Attribute(volume, "NAXIS").toInt() >= 3;
  const QSignalBlocker skyBlocker(d->SkyFrame);
  const QSignalBlocker formatBlocker(d->CoordinateFormat);
  const QSignalBlocker axisBlocker(d->SpectralAxis);
  const QSignalBlocker frameBlocker(d->SpectralFrame);

  // the frame and the axis of the file: their item in the lists (one item
  // each, with the file icon), or the first item if the lists do not have
  // them (e.g. FK4 (B1950), wavelengths, a SPECSYS not known)
  QString fileSky, fileAxis, fileFrame;
  d->FileSkyItem = 0;
  d->FileAxisItem = 0;
  d->FileFrameItem = 0;
  if (wcs && wcs->lng >= 0)
    {
    double equinox = 0.;
    const double headerEquinox = (wcs->equinox != UNDEFINED && wcs->equinox > 0.) ? wcs->equinox : 0.;
    const int frame = vtkAstroFrames::GetCelestialFrame(wcs->ctype[wcs->lng], wcs->radesys, headerEquinox, equinox);
    fileSky = frame == vtkAstroFrames::CelestialUnknown ? QString() :
      QString::fromLatin1(vtkAstroFrames::GetCelestialFrameName(frame));
    if (frame == vtkAstroFrames::FK5 || frame == vtkAstroFrames::Ecliptic)
      {
      fileSky += QString(" (J%1)").arg(equinox, 0, 'g', 6);
      }
    else if (frame == vtkAstroFrames::FK4 || frame == vtkAstroFrames::FK4NoETerms)
      {
      fileSky += QString(" (B%1)").arg(equinox, 0, 'g', 6);
      }
    // (FK5 and ecliptic of the list: J2000; FK4: B1950)
    const bool listed = frame == vtkAstroFrames::ICRS || frame == vtkAstroFrames::Galactic ||
      frame == vtkAstroFrames::Supergalactic ||
      ((frame == vtkAstroFrames::FK5 || frame == vtkAstroFrames::Ecliptic) && std::fabs(equinox - 2000.) < 1.e-6) ||
      (frame == vtkAstroFrames::FK4 && std::fabs(equinox - 1950.) < 1.e-6);
    d->FileSkyItem = listed ? std::max(0, IndexOfData(d->SkyFrame, frame)) : 0;
    }
  if (display && cube)
    {
    const QString type = QString::fromStdString(display->GetFileSpectralType()).section('-', 0, 0);
    fileAxis = SpectralTypeName(type);
    const int option = type == "FREQ" ? vtkMRMLAstroVolumeDisplayNode::SpectralAxisFrequency :
      (type == "VRAD" ? vtkMRMLAstroVolumeDisplayNode::SpectralAxisRadioVelocity :
      (type == "VOPT" ? vtkMRMLAstroVolumeDisplayNode::SpectralAxisOpticalVelocity : -1));
    d->FileAxisItem = option < 0 ? 0 : std::max(0, IndexOfData(d->SpectralAxis, option));
    const QString specsys = QString::fromLatin1(wcs ? wcs->specsys : "").trimmed();
    const int frame = vtkAstroFrames::GetSpectralFrame(specsys.toLatin1().constData());
    d->FileFrameItem = frame == vtkAstroFrames::SpectralUnknown ? 0 : std::max(0, IndexOfData(d->SpectralFrame, frame));
    fileFrame = frame == vtkAstroFrames::SpectralUnknown ? specsys :
      QString::fromLatin1(vtkAstroFrames::GetSpectralFrameName(frame));
    }
  d->SkyFrame->setItemText(0, fileSky.isEmpty() ? tr("As in the file") : fileSky);
  d->SpectralAxis->setItemText(0, fileAxis.isEmpty() ? tr("As in the file") : fileAxis);
  d->SpectralFrame->setItemText(0, fileFrame.isEmpty() ? tr("No frame") : fileFrame);
  const QString asInFile = tr("As in the file: the coordinates of the file, not converted.");
  // the choices of this volume (as in the file: the item of the file)
  struct List
  {
    QComboBox* Combo;
    int FileItem;
    int Option;
  };
  const List lists[3] = {
    {d->SkyFrame, d->FileSkyItem, display ? display->GetDisplaySkyFrame() : -1},
    {d->SpectralAxis, d->FileAxisItem,
     display ? display->GetDisplaySpectralAxis() : static_cast<int>(vtkMRMLAstroVolumeDisplayNode::SpectralAxisAsInFile)},
    {d->SpectralFrame, d->FileFrameItem, display ? display->GetDisplaySpectralFrame() : -1}};
  for (const List& list : lists)
    {
    const bool asFile = list.Option == list.Combo->itemData(0).toInt();
    list.Combo->setCurrentIndex(asFile ? list.FileItem : std::max(0, IndexOfData(list.Combo, list.Option)));
    // the first item only if the list does not have the file one
    if (QListView* view = qobject_cast<QListView*>(list.Combo->view()))
      {
      view->setRowHidden(0, list.FileItem > 0);
      }
    }
  d->CoordinateFormat->setCurrentIndex(!display || display->GetDisplaySexagesimal() ? 0 : 1);

  // the choices not possible for this volume, with why (the item of the
  // file is always possible)
  QStringList notApplied;
  SetItemAvailable(d->SkyFrame, 0, d->FileSkyItem > 0 ? tr("listed below") : QString(), asInFile);
  for (int index = 1; index < d->SkyFrame->count(); index++)
    {
    const QString reason = display && index != d->FileSkyItem ?
      QString::fromStdString(display->GetSkyFrameUnavailableReason(d->SkyFrame->itemData(index).toInt())) : QString();
    SetItemAvailable(d->SkyFrame, index, reason, index == d->FileSkyItem ? asInFile : QString());
    if (!reason.isEmpty() && index == d->SkyFrame->currentIndex())
      {
      notApplied << tr("sky frame: %1").arg(reason);
      }
    }
  SetItemAvailable(d->SpectralAxis, 0, d->FileAxisItem > 0 ? tr("listed below") : QString(), asInFile);
  for (int index = 1; index < d->SpectralAxis->count(); index++)
    {
    const QString formula = index == 2 ? tr("Radio velocities: v = c (f0 − f) / f0.") :
      (index == 3 ? tr("Optical velocities: v = c (f0 − f) / f.") : QString());
    const QString toolTip = index == d->FileAxisItem ? asInFile + " " + formula : formula;
    const QString reason = display && cube && index != d->FileAxisItem ? QString::fromStdString(
      display->GetSpectralAxisUnavailableReason(d->SpectralAxis->itemData(index).toInt())) : QString();
    SetItemAvailable(d->SpectralAxis, index, reason, toolTip.trimmed());
    if (!reason.isEmpty() && index == d->SpectralAxis->currentIndex())
      {
      notApplied << tr("spectral axis: %1").arg(reason);
      }
    }
  SetItemAvailable(d->SpectralFrame, 0, d->FileFrameItem > 0 ? tr("listed below") : QString(), asInFile);
  for (int index = 1; index < d->SpectralFrame->count(); index++)
    {
    const QString reason = display && cube && index != d->FileFrameItem ? QString::fromStdString(
      display->GetSpectralFrameUnavailableReason(d->SpectralFrame->itemData(index).toInt())) : QString();
    SetItemAvailable(d->SpectralFrame, index, reason, index == d->FileFrameItem ? asInFile : QString());
    if (!reason.isEmpty() && index == d->SpectralFrame->currentIndex())
      {
      notApplied << tr("spectral frame: %1").arg(reason);
      }
    }
  this->updateCoordinateIcons();
  // the spectral rows only for cubes
  for (QWidget* widget : {static_cast<QWidget*>(d->SpectralAxis), static_cast<QWidget*>(d->SpectralAxisLabel),
                          static_cast<QWidget*>(d->SpectralFrame)})
    {
    widget->setVisible(cube);
    }
  // the format with the longitude shown: hours (RA) or degrees (l, λ, SGL)
  if (QToolButton* sexagesimal = d->CoordinateFormat->button(0))
    {
    sexagesimal->setText(!display || display->IsLongitudeRightAscension() ? tr("hms") : tr("dms"));
    }
  this->updateCoordinatePreview();
  d->CoordinatesStatus->setText(notApplied.isEmpty() ? QString() :
    tr("Not applied to this dataset (shown as in the file): %1.").arg(notApplied.join("; ")));
  d->CoordinatesStatus->setVisible(volume && !notApplied.isEmpty());
}

//-----------------------------------------------------------------------------
void qSlicerAstroInfoSection::updateCoordinateIcons()
{
  Q_D(qSlicerAstroInfoSection);
  QPixmap blank(16, 16);
  blank.fill(Qt::transparent);
  const QIcon file = qSlicerAstroTheme::instance()->icon("file", "muted");
  const std::pair<QComboBox*, int> lists[3] = {
    {d->SkyFrame, d->FileSkyItem}, {d->SpectralAxis, d->FileAxisItem}, {d->SpectralFrame, d->FileFrameItem}};
  for (const auto& list : lists)
    {
    list.first->setIconSize(QSize(14, 14));
    for (int index = 0; index < list.first->count(); index++)
      {
      list.first->setItemIcon(index, index == list.second ? file : QIcon(blank));
      }
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroInfoSection::updateCoordinatePreview()
{
  Q_D(qSlicerAstroInfoSection);
  vtkMRMLAstroVolumeNode* volume = vtkMRMLAstroVolumeNode::SafeDownCast(d->Volume);
  vtkMRMLAstroVolumeDisplayNode* display = volume ? volume->GetAstroVolumeDisplayNode() : nullptr;
  vtkImageData* image = volume ? volume->GetImageData() : nullptr;
  double world[3] = {0., 0., 0.};
  bool shown = display && image && display->GetWCSStatus() == 0 && display->GetSpace() &&
               !strcmp(display->GetSpace(), "WCS");
  if (shown)
    {
    int dims[3] = {0, 0, 0};
    image->GetDimensions(dims);
    const double centre[3] = {(dims[0] - 1) / 2., (dims[1] - 1) / 2., (dims[2] - 1) / 2.};
    shown = display->GetDisplaySpace(centre, world);
    }
  d->Preview->setVisible(shown);
  if (!shown)
    {
    return;
    }
  double noPrevious[3] = {-1., -1., -1.}, output[3] = {0., 0., 0.};
  d->PreviewLongitudeName->setText(QString::fromStdString(display->GetLongitudeName()));
  d->PreviewLongitude->setText(
    QString::fromStdString(display->GetDisplayStringFromValueX(world[0], noPrevious, output, 2)).trimmed());
  d->PreviewLatitudeName->setText(QString::fromStdString(display->GetLatitudeName()));
  d->PreviewLatitude->setText(
    QString::fromStdString(display->GetDisplayStringFromValueY(world[1], noPrevious, output, 1)).trimmed());
  const bool cube = Attribute(volume, "NAXIS").toInt() >= 3 && display->GetWCSStruct() &&
                    display->GetWCSStruct()->spec >= 0;
  d->PreviewSpectralName->setVisible(cube);
  d->PreviewSpectral->setVisible(cube);
  if (cube)
    {
    const QString type = QString::fromStdString(display->GetDisplaySpectralType()).section('-', 0, 0);
    QString frame = QString::fromStdString(display->GetDisplaySpectralFrameName());
    const int item = frame.isEmpty() ? -1 : d->SpectralFrame->findData(
      vtkAstroFrames::GetSpectralFrame(frame.toLatin1().constData()));
    if (item > 0)
      {
      frame = d->SpectralFrame->itemText(item);
      }
    d->PreviewSpectralName->setText(type.isEmpty() ? tr("Spectral") : SpectralTypeName(type));
    d->PreviewSpectralName->setToolTip(type);
    QString value = QString::fromStdString(display->GetDisplayStringFromValueZ(world[2], noPrevious, output, 3))
                      .trimmed();
    if (!frame.isEmpty())
      {
      value += QString::fromUtf8(" · ") + frame;
      }
    d->PreviewSpectral->setText(value);
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroInfoSection::onSkyFrameChanged(int index)
{
  Q_D(qSlicerAstroInfoSection);
  vtkSlicerAstroVolumeLogic::SetDisplaySkyFrame(vtkMRMLAstroVolumeNode::SafeDownCast(d->Volume),
    d->SkyFrame->itemData(index == d->FileSkyItem ? 0 : index).toInt());
  this->updateFromVolume();
  emit this->spectralAxisChanged();
}

//-----------------------------------------------------------------------------
void qSlicerAstroInfoSection::onCoordinateFormatChanged(int index)
{
  Q_D(qSlicerAstroInfoSection);
  vtkSlicerAstroVolumeLogic::SetDisplaySexagesimal(vtkMRMLAstroVolumeNode::SafeDownCast(d->Volume), index == 0);
  this->updateFromVolume();
  emit this->spectralAxisChanged();
}

//-----------------------------------------------------------------------------
void qSlicerAstroInfoSection::onSpectralAxisChanged(int index)
{
  Q_D(qSlicerAstroInfoSection);
  // radio or optical velocities: also the definition of the data (modules)
  vtkSlicerAstroVolumeLogic::SetDisplaySpectralAxis(vtkMRMLAstroVolumeNode::SafeDownCast(d->Volume),
    d->SpectralAxis->itemData(index == d->FileAxisItem ? 0 : index).toInt());
  this->updateFromVolume();
  // the spectral values change: the channel scrubber, the view bars and the
  // chips show them again, not only the axes of the views
  emit this->spectralAxisChanged();
}

//-----------------------------------------------------------------------------
void qSlicerAstroInfoSection::onSpectralFrameChanged(int index)
{
  Q_D(qSlicerAstroInfoSection);
  vtkSlicerAstroVolumeLogic::SetDisplaySpectralFrame(vtkMRMLAstroVolumeNode::SafeDownCast(d->Volume),
    d->SpectralFrame->itemData(index == d->FileFrameItem ? 0 : index).toInt());
  this->updateFromVolume();
  emit this->spectralAxisChanged();
}

//-----------------------------------------------------------------------------
void qSlicerAstroInfoSection::preselectRestFrequency()
{
  Q_D(qSlicerAstroInfoSection);
  vtkMRMLAstroVolumeNode* volume = vtkMRMLAstroVolumeNode::SafeDownCast(d->Volume);
  const double restFrequency = vtkSlicerAstroVolumeLogic::GetRestFrequency(volume);
  const QSignalBlocker blocker(d->RestFrequency);
  int choice = d->RestFrequency->count() - 1;
  for (int index = 0; index < vtkSlicerAstroVolumeLogic::GetNumberOfRadioLines(); index++)
    {
    const double frequency = vtkSlicerAstroVolumeLogic::GetRadioLineFrequency(index);
    // the HI default of the reader (1.420405752 GHz) is the HI line
    if (restFrequency > 0. && std::fabs(frequency - restFrequency) < 1.e-6 * frequency)
      {
      choice = index;
      break;
      }
    }
  d->RestFrequency->setCurrentIndex(choice);
  PlaceLineRow(d->RestFrequencyRow, d->RestFrequency, d->RestFrequencyValue, d->RestFrequencyApply);
  if (restFrequency > 0.)
    {
    d->RestFrequencyValue->setValue(restFrequency * 1.e-6);
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroInfoSection::onRestFrequencyChanged(int index)
{
  Q_D(qSlicerAstroInfoSection);
  Q_UNUSED(index);
  // "Other frequency…": a field for the frequency
  PlaceLineRow(d->RestFrequencyRow, d->RestFrequency, d->RestFrequencyValue, d->RestFrequencyApply);
}

//-----------------------------------------------------------------------------
double qSlicerAstroInfoSection::selectedRestFrequency() const
{
  Q_D(const qSlicerAstroInfoSection);
  const double frequency = d->RestFrequency->currentData().toDouble();
  return frequency > 0. ? frequency : d->RestFrequencyValue->value() * 1.e6;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroInfoSection::applyRestFrequency()
{
  Q_D(qSlicerAstroInfoSection);
  vtkMRMLAstroVolumeNode* volume = vtkMRMLAstroVolumeNode::SafeDownCast(d->Volume);
  const bool applied = vtkSlicerAstroVolumeLogic::SetRestFrequency(volume, this->selectedRestFrequency());
  this->updateFromVolume();
  if (applied)
    {
    emit this->spectralAxisChanged();
    }
  return applied;
}

//-----------------------------------------------------------------------------
void qSlicerAstroInfoSection::onBeamEdited()
{
  Q_D(qSlicerAstroInfoSection);
  d->BeamStatus->setText(tr("Beam edited, not applied: apply it to set it as the beam of the data"));
}

//-----------------------------------------------------------------------------
bool qSlicerAstroInfoSection::estimateBeam()
{
  Q_D(qSlicerAstroInfoSection);
  double beam[3] = {0., 0., 0.};
  QApplication::setOverrideCursor(Qt::WaitCursor);
  const bool estimated = d->Volume && vtkSlicerAstroVolumeLogic::EstimateBeamFromNoise(d->Volume, beam);
  QApplication::restoreOverrideCursor();
  if (!estimated)
    {
    d->BeamStatus->setText(tr("The beam can not be estimated: the noise is not correlated (e.g. single dish or "
                              "optical data) or the image is too small; enter it"));
    return false;
    }
  const double values[3] = {beam[0] * 3600., beam[1] * 3600., beam[2] > 90. ? beam[2] - 180. : beam[2]};
  for (int i = 0; i < 3; i++)
    {
    const QSignalBlocker blocker(d->Beam[i]);
    d->Beam[i]->setValue(values[i]);
    }
  d->BeamStatus->setText(tr("Beam ESTIMATED from the noise: check it, then apply it"));
  return true;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroInfoSection::applyBeam()
{
  Q_D(qSlicerAstroInfoSection);
  if (!d->Volume)
    {
    return false;
    }
  // a value of the header not changed is kept exactly: the fields hold the
  // values set from it (they show 2 decimals), and converted back (arcsec to
  // degrees) they could differ in the last digits (e.g. BMAJ when only BPA
  // is edited)
  double current[3] = {0., 0., 0.};
  const bool hasBeam = vtkSlicerAstroVolumeLogic::GetBeam(d->Volume, current);
  double beam[3] = {0., 0., 0.};
  bool unchanged = hasBeam;
  for (int i = 0; i < 3; i++)
    {
    const double scale = i < 2 ? 3600. : 1.;
    const double value = d->Beam[i]->value();
    const bool kept = hasBeam && value == current[i] * scale;
    beam[i] = kept ? current[i] : value / scale;
    unchanged = unchanged && kept;
    }
  if (!unchanged && !vtkSlicerAstroVolumeLogic::SetBeam(d->Volume, beam))
    {
    d->BeamStatus->setText(tr("Enter positive major and minor axes"));
    return false;
    }
  d->BeamStatus->setText(tr("Beam applied (saved in the FITS header)"));
  this->updateFromVolume();
  return true;
}

//-----------------------------------------------------------------------------
void qSlicerAstroInfoSection::setKeywordFilter(const QString& text)
{
  Q_D(qSlicerAstroInfoSection);
  if (d->Filter->text() != text)
    {
    d->Filter->setText(text);
    return;
    }
  this->fillKeywords();
}

//-----------------------------------------------------------------------------
void qSlicerAstroInfoSection::fillKeywords()
{
  Q_D(qSlicerAstroInfoSection);
  QList<QPair<QString, QString> > keywords;
  if (d->Volume)
    {
    const QString prefix = QString::fromUtf8(AttributePrefix);
    for (const std::string& name : d->Volume->GetAttributeNames())
      {
      const QString key = QString::fromStdString(name);
      if (key.startsWith(prefix))
        {
        const char* value = d->Volume->GetAttribute(name.c_str());
        keywords.append(qMakePair(key.mid(prefix.size()), value ? QString::fromUtf8(value) : QString()));
        }
      }
    }
  std::sort(keywords.begin(), keywords.end());
  d->Filter->setPlaceholderText(tr("Filter the %n keywords", nullptr, keywords.size()));
  const QString filter = d->Filter->text().trimmed();
  QList<QPair<QString, QString> > shown;
  for (const QPair<QString, QString>& keyword : keywords)
    {
    if (filter.isEmpty() || keyword.first.contains(filter, Qt::CaseInsensitive) ||
        keyword.second.contains(filter, Qt::CaseInsensitive))
      {
      shown.append(keyword);
      }
    }
  d->Table->setRowCount(shown.size());
  for (int row = 0; row < shown.size(); row++)
    {
    QTableWidgetItem* keyItem = new QTableWidgetItem(shown[row].first);
    QTableWidgetItem* valueItem = new QTableWidgetItem(shown[row].second);
    valueItem->setToolTip(QString("%1 = %2").arg(shown[row].first, shown[row].second));
    d->Table->setItem(row, 0, keyItem);
    d->Table->setItem(row, 1, valueItem);
    }
  d->Table->resizeColumnToContents(0);
}

//-----------------------------------------------------------------------------
void qSlicerAstroInfoSection::preselectLine()
{
  Q_D(qSlicerAstroInfoSection);
  vtkMRMLAstroVolumeNode* volume = vtkMRMLAstroVolumeNode::SafeDownCast(d->Volume);
  vtkMRMLAstroVolumeDisplayNode* displayNode = volume ? volume->GetAstroVolumeDisplayNode() : nullptr;
  if (!displayNode)
    {
    return;
    }
  // wavelengths of the first and last channels (m)
  const int channels = Attribute(volume, "NAXIS3").toInt();
  double ijk[3] = {0., 0., 0.};
  double first[3] = {0., 0., 0.};
  double last[3] = {0., 0., 0.};
  displayNode->GetReferenceSpace(ijk, first);
  ijk[2] = std::max(0, channels - 1);
  displayNode->GetReferenceSpace(ijk, last);
  const double minimum = std::min(first[2], last[2]);
  const double maximum = std::max(first[2], last[2]);
  // the line seen in the data at a redshift up to 0.2: Halpha first, then
  // the first of the list
  int choice = -1;
  for (int index = 0; index < vtkSlicerAstroVolumeLogic::GetNumberOfOpticalLines(); index++)
    {
    const double wavelength = vtkSlicerAstroVolumeLogic::GetOpticalLineWavelength(index);
    if (wavelength <= maximum && wavelength * 1.2 >= minimum)
      {
      const bool halpha = std::fabs(wavelength - 6564.61e-10) < 1.e-12;
      if (choice < 0 || halpha)
        {
        choice = index;
        }
      }
    }
  if (choice >= 0)
    {
    const QSignalBlocker blocker(d->Line);
    d->Line->setCurrentIndex(choice);
    PlaceLineRow(d->LineRow, d->Line, d->LineWavelength, d->LineApply);
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroInfoSection::onLineChanged(int index)
{
  Q_D(qSlicerAstroInfoSection);
  Q_UNUSED(index);
  // "Other wavelength…": a field for the wavelength
  PlaceLineRow(d->LineRow, d->Line, d->LineWavelength, d->LineApply);
}

//-----------------------------------------------------------------------------
double qSlicerAstroInfoSection::selectedLineWavelength() const
{
  Q_D(const qSlicerAstroInfoSection);
  const double wavelength = d->Line->currentData().toDouble();
  return wavelength > 0. ? wavelength : d->LineWavelength->value() * 1.e-10;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroInfoSection::applyLine()
{
  Q_D(qSlicerAstroInfoSection);
  vtkMRMLAstroVolumeNode* volume = vtkMRMLAstroVolumeNode::SafeDownCast(d->Volume);
  const bool applied = vtkSlicerAstroVolumeLogic::SetRestWavelength(volume, this->selectedLineWavelength());
  this->updateFromVolume();
  if (applied)
    {
    emit this->spectralAxisChanged();
    }
  return applied;
}
