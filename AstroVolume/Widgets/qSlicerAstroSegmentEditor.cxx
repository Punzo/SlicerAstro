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
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

// VTK includes
#include <vtkWeakPointer.h>

// MRML includes
#include <vtkCodedEntry.h>
#include <vtkMRMLColorTableNode.h>
#include <vtkMRMLScene.h>
#include <vtkMRMLSegmentationNode.h>
#include <vtkSegment.h>
#include <vtkSegmentation.h>

#include "qSlicerAstroColorPicker.h"
#include "qSlicerAstroSegmentEditor.h"
#include "qSlicerAstroTheme.h"

namespace
{
const int IndexRole = Qt::UserRole + 1;

QLabel* FieldTitle(const QString& text, QWidget* parent)
{
  QLabel* label = new QLabel(text, parent);
  qSlicerAstroTheme::setLabelRole(label, "overline");
  return label;
}
}

//-----------------------------------------------------------------------------
class qSlicerAstroSegmentEditorPrivate
{
public:
  vtkWeakPointer<vtkMRMLSegmentationNode> SegmentationNode;
  vtkWeakPointer<vtkMRMLColorTableNode> Types;
  QString SegmentID;
  QColor Color;
  QLabel* Title{nullptr};
  QLineEdit* Name{nullptr};
  QListWidget* TypeList{nullptr};
  qSlicerAstroColorPicker* ColorPicker{nullptr};
};

//-----------------------------------------------------------------------------
qSlicerAstroSegmentEditor::qSlicerAstroSegmentEditor(QWidget* parent)
  : QFrame(parent)
  , d_ptr(new qSlicerAstroSegmentEditorPrivate)
{
  Q_D(qSlicerAstroSegmentEditor);
  this->setObjectName("AstroSegmentEditor");
  this->setProperty("astroRole", "card");
  QVBoxLayout* layout = new QVBoxLayout(this);
  layout->setContentsMargins(14, 12, 14, 14);
  layout->setSpacing(8);

  // title and close
  QHBoxLayout* header = new QHBoxLayout();
  d->Title = new QLabel(tr("Segment"), this);
  qSlicerAstroTheme::setLabelRole(d->Title, "section");
  header->addWidget(d->Title, 1);
  QToolButton* close = new QToolButton(this);
  close->setObjectName("SegmentClose");
  close->setAutoRaise(true);
  close->setIcon(qSlicerAstroTheme::instance()->icon("close", "muted"));
  close->setToolTip(tr("Close without changes"));
  header->addWidget(close);
  layout->addLayout(header);

  layout->addWidget(FieldTitle(tr("Name"), this));
  d->Name = new QLineEdit(this);
  d->Name->setObjectName("SegmentName");
  d->Name->setToolTip(tr("Name of the segment (e.g. the name of the source)"));
  layout->addWidget(d->Name);

  layout->addWidget(FieldTitle(tr("Type"), this));
  d->TypeList = new QListWidget(this);
  d->TypeList->setObjectName("SegmentType");
  d->TypeList->setToolTip(tr("Astronomical type of the segment (SlicerAstro terminology); its colour becomes the "
                             "colour of the segment"));
  d->TypeList->setIconSize(QSize(14, 14));
  d->TypeList->setFixedHeight(150);
  d->TypeList->setProperty("astroRole", "segments");
  QObject::connect(d->TypeList, SIGNAL(itemSelectionChanged()), this, SLOT(onTypeChanged()));
  layout->addWidget(d->TypeList);

  layout->addWidget(FieldTitle(tr("Colour"), this));
  d->ColorPicker = new qSlicerAstroColorPicker(this);
  d->ColorPicker->setObjectName("SegmentColor");
  QObject::connect(d->ColorPicker, &qSlicerAstroColorPicker::colorChanged, this,
                   [this](const QColor& color)
                   {
                   Q_D(qSlicerAstroSegmentEditor);
                   d->Color = color;
                   });
  layout->addWidget(d->ColorPicker);

  QHBoxLayout* buttons = new QHBoxLayout();
  buttons->setSpacing(8);
  buttons->addStretch(1);
  QPushButton* cancel = new QPushButton(tr("Cancel"), this);
  cancel->setObjectName("SegmentCancel");
  cancel->setProperty("astroRole", "ghost");
  QPushButton* apply = new QPushButton(tr("Apply"), this);
  apply->setObjectName("SegmentApply");
  apply->setProperty("astroRole", "primary");
  buttons->addWidget(cancel);
  buttons->addWidget(apply);
  layout->addLayout(buttons);
  QObject::connect(close, &QToolButton::clicked, this, &qSlicerAstroSegmentEditor::cancel);
  QObject::connect(cancel, &QPushButton::clicked, this, &qSlicerAstroSegmentEditor::cancel);
  QObject::connect(apply, &QPushButton::clicked, this, &qSlicerAstroSegmentEditor::apply);
  QObject::connect(d->Name, &QLineEdit::returnPressed, this, &qSlicerAstroSegmentEditor::apply);
  this->setColor(QColor("#F2B24C"));
}

//-----------------------------------------------------------------------------
qSlicerAstroSegmentEditor::~qSlicerAstroSegmentEditor() = default;

//-----------------------------------------------------------------------------
bool qSlicerAstroSegmentEditor::setSegment(vtkMRMLNode* node, const QString& segmentID)
{
  Q_D(qSlicerAstroSegmentEditor);
  vtkMRMLSegmentationNode* segmentationNode = vtkMRMLSegmentationNode::SafeDownCast(node);
  vtkSegment* segment = segmentationNode && segmentationNode->GetSegmentation() ?
    segmentationNode->GetSegmentation()->GetSegment(segmentID.toStdString()) : nullptr;
  if (!segment)
    {
    return false;
    }
  d->SegmentationNode = segmentationNode;
  d->SegmentID = segmentID;
  d->Name->setText(QString::fromUtf8(segment->GetName()));
  double rgb[3] = {0., 0., 0.};
  segment->GetColor(rgb);
  const QColor segmentColor = QColor::fromRgbF(rgb[0], rgb[1], rgb[2]);

  // the types of the SlicerAstro terminology (its colour table), by category
  vtkMRMLScene* scene = segmentationNode->GetScene();
  d->Types = scene ? vtkMRMLColorTableNode::SafeDownCast(
    scene->GetSingletonNode("SlicerAstro.Terminology", "vtkMRMLColorTableNode")) : nullptr;
  const QSignalBlocker blocker(d->TypeList);
  d->TypeList->clear();
  const std::string terminology = segment->GetTerminology();
  QListWidgetItem* current = nullptr;
  QString category;
  for (int index = 1; d->Types && index < d->Types->GetNumberOfColors(); index++)
    {
    vtkCodedEntry* type = d->Types->GetTerminologyType(index);
    if (!type || !type->GetCodeValue())
      {
      continue;
      }
    vtkCodedEntry* typeCategory = d->Types->GetTerminologyCategory(index);
    const QString categoryName = typeCategory && typeCategory->GetCodeMeaning() ?
      QString::fromUtf8(typeCategory->GetCodeMeaning()) : QString();
    if (categoryName != category)
      {
      // a header of the category (not selectable)
      category = categoryName;
      QListWidgetItem* header = new QListWidgetItem(category.toUpper(), d->TypeList);
      header->setFlags(Qt::NoItemFlags);
      QFont font = header->font();
      font.setBold(true);
      font.setPointSizeF(font.pointSizeF() * 0.85);
      header->setFont(font);
      }
    double color[4] = {0., 0., 0., 1.};
    d->Types->GetColor(index, color);
    QListWidgetItem* item = new QListWidgetItem(
      qSlicerAstroColorPicker::swatchIcon(QColor::fromRgbF(color[0], color[1], color[2]), 14),
      QString::fromUtf8(d->Types->GetColorName(index)), d->TypeList);
    item->setData(IndexRole, index);
    if (!current && !terminology.empty() && terminology.find(type->GetCodeValue()) != std::string::npos)
      {
      current = item;
      }
    }
  if (current)
    {
    d->TypeList->setCurrentItem(current);
    d->TypeList->scrollToItem(current);
    }
  // the palette: the colours of the types first
  QList<QColor> palette;
  for (int index = 1; d->Types && index < d->Types->GetNumberOfColors(); index++)
    {
    double color[4] = {0., 0., 0., 1.};
    d->Types->GetColor(index, color);
    const QColor typeColor = QColor::fromRgbF(color[0], color[1], color[2]);
    if (!palette.contains(typeColor))
      {
      palette << typeColor;
      }
    }
  for (const QColor& color : qSlicerAstroColorPicker::defaultPalette())
    {
    if (!palette.contains(color))
      {
      palette << color;
      }
    }
  d->ColorPicker->setPalette(palette);
  d->Title->setText(tr("Segment · %1").arg(QString::fromUtf8(segment->GetName())));
  this->setColor(segmentColor);
  return true;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroSegmentEditor::segmentID() const
{
  Q_D(const qSlicerAstroSegmentEditor);
  return d->SegmentID;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroSegmentEditor::segmentName() const
{
  Q_D(const qSlicerAstroSegmentEditor);
  return d->Name->text().trimmed();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSegmentEditor::setSegmentName(const QString& name)
{
  Q_D(qSlicerAstroSegmentEditor);
  d->Name->setText(name);
}

//-----------------------------------------------------------------------------
QColor qSlicerAstroSegmentEditor::color() const
{
  Q_D(const qSlicerAstroSegmentEditor);
  return d->Color;
}

//-----------------------------------------------------------------------------
void qSlicerAstroSegmentEditor::setColor(const QColor& color)
{
  Q_D(qSlicerAstroSegmentEditor);
  if (!color.isValid())
    {
    return;
    }
  d->Color = color;
  d->ColorPicker->setColor(color);
}

//-----------------------------------------------------------------------------
int qSlicerAstroSegmentEditor::typeIndex() const
{
  Q_D(const qSlicerAstroSegmentEditor);
  QListWidgetItem* item = d->TypeList->currentItem();
  return item && item->data(IndexRole).isValid() ? item->data(IndexRole).toInt() : -1;
}

//-----------------------------------------------------------------------------
void qSlicerAstroSegmentEditor::setTypeIndex(int index)
{
  Q_D(qSlicerAstroSegmentEditor);
  for (int row = 0; row < d->TypeList->count(); row++)
    {
    QListWidgetItem* item = d->TypeList->item(row);
    if (item->data(IndexRole).isValid() && item->data(IndexRole).toInt() == index)
      {
      d->TypeList->setCurrentItem(item);
      return;
      }
    }
}

//-----------------------------------------------------------------------------
QString qSlicerAstroSegmentEditor::terminology() const
{
  Q_D(const qSlicerAstroSegmentEditor);
  const int index = this->typeIndex();
  return (d->Types && index > 0) ? QString::fromStdString(d->Types->GetTerminologyAsString(index)) : QString();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSegmentEditor::onTypeChanged()
{
  Q_D(qSlicerAstroSegmentEditor);
  const int index = this->typeIndex();
  if (d->Types && index > 0)
    {
    // the recommended colour of the type
    double color[4] = {0., 0., 0., 1.};
    d->Types->GetColor(index, color);
    this->setColor(QColor::fromRgbF(color[0], color[1], color[2]));
    }
}

//-----------------------------------------------------------------------------
bool qSlicerAstroSegmentEditor::apply()
{
  Q_D(qSlicerAstroSegmentEditor);
  vtkSegment* segment = d->SegmentationNode && d->SegmentationNode->GetSegmentation() ?
    d->SegmentationNode->GetSegmentation()->GetSegment(d->SegmentID.toStdString()) : nullptr;
  if (!segment)
    {
    return false;
    }
  {
  MRMLNodeModifyBlocker blocker(d->SegmentationNode);
  if (!this->segmentName().isEmpty())
    {
    segment->SetName(this->segmentName().toUtf8().constData());
    segment->SetNameAutoGenerated(false);
    }
  // the type first (only a new one): a change of the terminology gives the
  // segment the colour of its type
  const QString terminology = this->terminology();
  if (!terminology.isEmpty() && terminology.toStdString() != segment->GetTerminology())
    {
    segment->SetTerminology(terminology.toStdString());
    }
  segment->SetColor(d->Color.redF(), d->Color.greenF(), d->Color.blueF());
  segment->SetColorAutoGenerated(false);
  }
  // the colour chosen once more, after the observers of the modified segment
  // (they may give it the colour of its type)
  segment->SetColor(d->Color.redF(), d->Color.greenF(), d->Color.blueF());
  segment->SetColorAutoGenerated(false);
  this->setVisible(false);
  emit this->applied(d->SegmentID);
  return true;
}

//-----------------------------------------------------------------------------
void qSlicerAstroSegmentEditor::cancel()
{
  this->setVisible(false);
  emit this->cancelled();
}
