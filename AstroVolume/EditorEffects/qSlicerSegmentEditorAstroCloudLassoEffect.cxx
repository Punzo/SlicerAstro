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

// Segmentations includes
#include "qSlicerSegmentEditorAstroCloudLassoEffect.h"
#include "vtkSlicerSegmentationsModuleLogic.h"

// Slicer includes
#include <qSlicerApplication.h>
#include <qSlicerCoreApplication.h>
#include <vtkSlicerApplicationLogic.h>

// MRML includes
#include <qMRMLSliceWidget.h>
#include <vtkMRMLAstroVolumeNode.h>
#include <vtkMRMLSliceLayerLogic.h>
#include <vtkMRMLSliceLogic.h>
#include <vtkMRMLSliceNode.h>
#include <vtkMRMLScalarVolumeNode.h>
#include <vtkMRMLSegmentEditorNode.h>
#include <vtkMRMLSegmentationNode.h>
#include <vtkMRMLSelectionNode.h>
#include <vtkMRMLUnitNode.h>

// SegmentationCore includes
#include <vtkOrientedImageData.h>
#include <vtkOrientedImageDataResample.h>
#include <vtkSegment.h>
#include <vtkSegmentation.h>
#include <vtkSegmentationConverter.h>

// VTK includes
#include <vtkImageThreshold.h>

// Qt includes
#include <QButtonGroup>
#include <QCheckBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QToolButton>
#include <QDebug>
#include <QKeySequence>
#include <QLabel>
#include <QList>
#include <QMainWindow>
#include <QPointer>
#include <QShortcut>
#include <QRadioButton>
#include <QStringList>

// CTK includes
#include <ctkRangeWidget.h>

// VTK includes
#include <vtkActor2D.h>
#include <vtkActor2DCollection.h>
#include <vtkCellArray.h>
#include <vtkCommand.h>
#include <vtkCoordinate.h>
#include <vtkContourTriangulator.h>
#include <vtkIdList.h>
#include <vtkDataArray.h>
#include <vtkImageData.h>
#include <vtkImageMapper.h>
#include <vtkImageReslice.h>
#include <vtkMath.h>
#include <vtkUnsignedCharArray.h>
#include <vtkPointData.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper2D.h>
#include <vtkProperty2D.h>
#include <vtkRenderer.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkMatrix4x4.h>
#include <vtkNew.h>
#include <vtkSmartPointer.h>
#include <vtkWeakPointer.h>

// STD includes
#include <algorithm>
#include <vector>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <utility>

namespace
{
//----------------------------------------------------------------------------
double AttributeToDouble(vtkMRMLNode* node, const char* name, double defaultValue)
{
  const char* value = node ? node->GetAttribute(name) : nullptr;
  return value && *value ? std::atof(value) : defaultValue;
}
}

//-----------------------------------------------------------------------------
/// Decoration of the lasso of the Scissors effect in a view: a dark halo
/// under the outline (readable on bright emission), a light tint of the
/// area, a ring at the first point (where the lasso closes), a dashed
/// closing segment and, in a slice view, the emission the lasso selects
/// (the voxels of the slice in the editable intensity range) while drawing
struct LassoDecoration
{
  vtkWeakPointer<vtkRenderer> Renderer;
  vtkWeakPointer<vtkActor2D> Outline;  // drawn path (Scissors)
  vtkWeakPointer<vtkActor2D> Closing;  // segment back to the first point (Scissors)
  vtkSmartPointer<vtkActor2D> Halo;
  vtkSmartPointer<vtkActor2D> Fill;
  vtkSmartPointer<vtkPolyData> FillPolyData;
  vtkSmartPointer<vtkActor2D> Start;
  vtkSmartPointer<vtkPolyData> StartPolyData;
  vtkSmartPointer<vtkActor2D> Dashes;
  vtkSmartPointer<vtkPolyData> DashesPolyData;
  vtkSmartPointer<vtkActor2D> Preview;
  vtkSmartPointer<vtkImageData> PreviewImage;
};

//-----------------------------------------------------------------------------
namespace
{
//-----------------------------------------------------------------------------
/// A row of exclusive choices (styled as a segmented control by the theme of
/// SlicerAstro: frame role "segmented")
QFrame* SegmentedChoices(const QStringList& texts, const QStringList& toolTips, QButtonGroup* group)
{
  QFrame* frame = new QFrame();
  frame->setProperty("astroRole", "segmented");
  QHBoxLayout* layout = new QHBoxLayout(frame);
  layout->setContentsMargins(2, 2, 2, 2);
  layout->setSpacing(2);
  for (int index = 0; index < texts.size(); index++)
    {
    QToolButton* button = new QToolButton(frame);
    button->setText(texts[index]);
    button->setToolTip(toolTips.value(index));
    button->setCheckable(true);
    button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    group->addButton(button, index);
    layout->addWidget(button);
    }
  group->setExclusive(true);
  return frame;
}

//-----------------------------------------------------------------------------
/// The pixels of an image inside a polygon (even-odd rule, as the lasso is
/// rasterized), row by row: spans [first, last] of each row
void PolygonSpans(vtkPoints* polygon, int width, int height,
                  std::vector<std::vector<std::pair<int, int>>>& spans)
{
  spans.assign(height, std::vector<std::pair<int, int>>());
  const vtkIdType count = polygon ? polygon->GetNumberOfPoints() : 0;
  if (count < 3)
    {
    return;
    }
  double bounds[6];
  polygon->GetBounds(bounds);
  const int firstRow = std::max(0, static_cast<int>(std::floor(bounds[2])));
  const int lastRow = std::min(height - 1, static_cast<int>(std::ceil(bounds[3])));
  std::vector<double> crossings;
  for (int row = firstRow; row <= lastRow; ++row)
    {
    const double y = row;
    crossings.clear();
    for (vtkIdType index = 0; index < count; ++index)
      {
      const double* a = polygon->GetPoint(index);
      const double ax = a[0];
      const double ay = a[1];
      const double* b = polygon->GetPoint((index + 1) % count);
      const double bx = b[0];
      const double by = b[1];
      if ((ay <= y && by > y) || (by <= y && ay > y))
        {
        crossings.push_back(ax + (y - ay) * (bx - ax) / (by - ay));
        }
      }
    std::sort(crossings.begin(), crossings.end());
    for (size_t index = 0; index + 1 < crossings.size(); index += 2)
      {
      const int first = std::max(0, static_cast<int>(std::ceil(crossings[index])));
      const int last = std::min(width - 1, static_cast<int>(std::floor(crossings[index + 1])));
      if (first <= last)
        {
        spans[row].push_back(std::make_pair(first, last));
        }
      }
    }
}

//-----------------------------------------------------------------------------
/// An actor of a decoration: a 2D path in the coordinates of the lasso
vtkSmartPointer<vtkActor2D> NewActor2D(vtkCoordinate* coordinate, vtkPolyData* polyData)
{
  vtkSmartPointer<vtkActor2D> actor = vtkSmartPointer<vtkActor2D>::New();
  vtkNew<vtkPolyDataMapper2D> mapper;
  mapper->SetInputData(polyData);
  mapper->SetTransformCoordinate(coordinate);
  actor->SetMapper(mapper);
  return actor;
}

//-----------------------------------------------------------------------------
/// The layer of a slice view that shows a volume (nullptr: none)
vtkMRMLSliceLayerLogic* LayerShowing(qMRMLWidget* viewWidget, vtkMRMLNode* volume)
{
  qMRMLSliceWidget* sliceWidget = qobject_cast<qMRMLSliceWidget*>(viewWidget);
  vtkMRMLSliceLogic* sliceLogic = sliceWidget ? sliceWidget->sliceLogic() : nullptr;
  vtkMRMLSliceNode* sliceNode = sliceLogic ? sliceLogic->GetSliceNode() : nullptr;
  if (!sliceNode || !volume || sliceNode->GetLayoutGridRows() != 1 || sliceNode->GetLayoutGridColumns() != 1)
    {
    // (light box: several slices in the view)
    return nullptr;
    }
  for (vtkMRMLSliceLayerLogic* layer : {sliceLogic->GetBackgroundLayer(), sliceLogic->GetForegroundLayer()})
    {
    if (layer && layer->GetVolumeNode() == volume && layer->GetReslice())
      {
      return layer;
      }
    }
  return nullptr;
}
} // end of anonymous namespace

class qSlicerSegmentEditorAstroCloudLassoEffectPrivate
{
public:
  std::map<vtkRenderer*, LassoDecoration> LassoDecorations;

  QIcon CloudLassoIcon{ QIcon(":Icons/AstroCloudLasso.png") };
  QCheckBox* AutomaticThresholdCheckBox{ nullptr };
  /// options of SlicerAstro (aligned rows, segmented choices) writing the
  /// parameters of the Scissors effect, whose own widgets are hidden
  QButtonGroup* FillGroup{ nullptr };
  QButtonGroup* SideGroup{ nullptr };
  QButtonGroup* ShapeGroup{ nullptr };
  QCheckBox* CenteredCheckBox{ nullptr };
  QCheckBox* ApplyToAllCheckBox{ nullptr };

  /// Editable intensity range of the Segment Editor when the effect was activated
  bool IntensityMaskEnabledBeforeActivation{ false };
  /// Last intensity range seen (automatic threshold updating)
  double LastIntensityRange[2]{ 0., 0. };
  bool LastIntensityRangeValid{ false };
  bool UpdatingIntensityRange{ false };
  vtkWeakPointer<vtkMRMLSegmentEditorNode> ObservedSegmentEditorNode;

  /// Last lasso (modifier labelmap), its segment, and the segmentation before
  /// it: used to apply the lasso again when the intensity range changes.
  /// Only the box of the lasso is kept (the rest does not change): a mask can
  /// be as large as the data.
  /// The segments share labelmaps (layers, e.g. the segments of a SoFiA
  /// mask): the layers before the lasso are kept, with their segments, so
  /// that the voxels the lasso took from the other segments come back too.
  /// If the lasso moved the segment to a layer of its own, only this segment
  /// is set back as it was.
  vtkSmartPointer<vtkOrientedImageData> LastLasso;
  std::vector<vtkSmartPointer<vtkOrientedImageData>> LayersBeforeLastLasso;
  std::vector<std::vector<std::string>> LayerSegmentsBeforeLastLasso;
  vtkSmartPointer<vtkOrientedImageData> SegmentBeforeLastLasso;
  /// The voxels of the layers as the last lasso left them: if they changed
  /// since (Undo, another effect), the lasso is not applied again
  std::vector<std::pair<vtkWeakPointer<vtkDataArray>, vtkMTimeType>> LayersAfterLastLasso;
  std::string LastSegmentID;
  qSlicerSegmentEditorAbstractEffect::ModificationMode LastModificationMode{
    qSlicerSegmentEditorAbstractEffect::ModificationModeAdd };
  bool Reapplying{ false };

  void clearLastLasso()
  {
    this->LastLasso = nullptr;
    this->LayersBeforeLastLasso.clear();
    this->LayerSegmentsBeforeLastLasso.clear();
    this->SegmentBeforeLastLasso = nullptr;
    this->LayersAfterLastLasso.clear();
    this->LastSegmentID.clear();
  }

  /// The voxels of the layers of a segmentation, with their modification time
  static std::vector<std::pair<vtkWeakPointer<vtkDataArray>, vtkMTimeType>> LayerStates(vtkSegmentation* segmentation)
  {
    std::vector<std::pair<vtkWeakPointer<vtkDataArray>, vtkMTimeType>> states;
    for (int layer = 0; segmentation && layer < segmentation->GetNumberOfLayers(); ++layer)
      {
      vtkOrientedImageData* image = vtkOrientedImageData::SafeDownCast(segmentation->GetLayerDataObject(layer));
      vtkDataArray* voxels = image && image->GetPointData() ? image->GetPointData()->GetScalars() : nullptr;
      states.emplace_back(voxels, image ? image->GetMTime() : 0);
      }
    return states;
  }

  /// Copy of the part of an image in the box (empty image: no voxel in the
  /// box); nullptr if the image is not on the grid of the box
  static vtkSmartPointer<vtkOrientedImageData> CopyBox(vtkOrientedImageData* image, vtkOrientedImageData* box)
  {
    vtkSmartPointer<vtkOrientedImageData> copy = vtkSmartPointer<vtkOrientedImageData>::New();
    if (!image || image->IsEmpty())
      {
      return copy;
      }
    if (!vtkOrientedImageDataResample::DoGeometriesMatch(image, box))
      {
      return nullptr;
      }
    int extent[6] = { 0, -1, 0, -1, 0, -1 };
    if (Intersection(image->GetExtent(), box->GetExtent(), extent))
      {
      vtkOrientedImageDataResample::CopyImage(image, copy, extent);
      }
    return copy;
  }

  /// Common part of two extents; false if they have none
  static bool Intersection(const int a[6], const int b[6], int common[6])
  {
    for (int axis = 0; axis < 3; ++axis)
      {
      common[2 * axis] = std::max(a[2 * axis], b[2 * axis]);
      common[2 * axis + 1] = std::min(a[2 * axis + 1], b[2 * axis + 1]);
      if (common[2 * axis] > common[2 * axis + 1])
        {
        return false;
        }
      }
    return true;
  }

  /// Set the voxels of a layer in the box back to the ones of the copy
  static void RestoreBox(vtkOrientedImageData* layer, vtkOrientedImageData* copy, vtkOrientedImageData* box)
  {
    int extent[6] = { 0, -1, 0, -1, 0, -1 };
    if (!layer->IsEmpty() && Intersection(layer->GetExtent(), box->GetExtent(), extent))
      {
      vtkOrientedImageDataResample::FillImage(layer, 0., extent);
      }
    if (!copy->IsEmpty())
      {
      if (layer->IsEmpty())
        {
        layer->DeepCopy(copy);
        }
      else
        {
        // (the layer may have been cropped since: it is enlarged if needed)
        vtkOrientedImageDataResample::MergeImage(
          layer, copy, layer, vtkOrientedImageDataResample::OPERATION_MAXIMUM);
        }
      }
    // (the segmentation observes its layers: their segments are updated)
    if (layer->GetPointData() && layer->GetPointData()->GetScalars())
      {
      layer->GetPointData()->GetScalars()->Modified();
      }
    layer->Modified();
  }

  /// The voxels of a segment (1 inside, 0 outside). In a shared labelmap the
  /// segment is its label value (Slicer gives the whole shared labelmap for
  /// an empty segment: the voxels of the other segments). Only the ones in the
  /// box, if the segment is on its grid.
  static vtkSmartPointer<vtkOrientedImageData> SegmentVoxels(vtkMRMLSegmentationNode* segmentationNode,
                                                             const std::string& segmentID, vtkOrientedImageData* box)
  {
    vtkSegmentation* segmentation = segmentationNode ? segmentationNode->GetSegmentation() : nullptr;
    vtkSegment* segment = segmentation ? segmentation->GetSegment(segmentID) : nullptr;
    vtkOrientedImageData* layer = segment ? vtkOrientedImageData::SafeDownCast(
      segment->GetRepresentation(vtkSegmentationConverter::GetBinaryLabelmapRepresentationName())) : nullptr;
    if (!layer || !layer->GetPointData() || !layer->GetPointData()->GetScalars())
      {
      return nullptr;
      }
    vtkNew<vtkImageThreshold> threshold;
    threshold->SetInputData(layer);
    threshold->ThresholdBetween(segment->GetLabelValue(), segment->GetLabelValue());
    threshold->SetInValue(1);
    threshold->SetOutValue(0);
    threshold->SetOutputScalarTypeToUnsignedChar();
    vtkSmartPointer<vtkOrientedImageData> voxels = vtkSmartPointer<vtkOrientedImageData>::New();
    if (vtkOrientedImageDataResample::DoGeometriesMatch(layer, box))
      {
      int extent[6] = { 0, -1, 0, -1, 0, -1 };
      if (!Intersection(layer->GetExtent(), box->GetExtent(), extent))
        {
        return voxels;
        }
      threshold->UpdateExtent(extent);
      }
    else
      {
      threshold->Update();
      }
    voxels->ShallowCopy(threshold->GetOutput());
    vtkNew<vtkMatrix4x4> imageToWorld;
    layer->GetImageToWorldMatrix(imageToWorld);
    voxels->SetImageToWorldMatrix(imageToWorld);
    return voxels;
  }
};

//-----------------------------------------------------------------------------
qSlicerSegmentEditorAstroCloudLassoEffect::qSlicerSegmentEditorAstroCloudLassoEffect(QObject* parent)
  : Superclass(parent)
  , d_ptr(new qSlicerSegmentEditorAstroCloudLassoEffectPrivate)
{
  this->m_Name = QString("AstroCloudLasso");
  this->m_Title = QString("Cloud Lasso");
  this->m_ShowEffectCursorInThreeDView = true;
}

//-----------------------------------------------------------------------------
qSlicerSegmentEditorAstroCloudLassoEffect::~qSlicerSegmentEditorAstroCloudLassoEffect()
{
  // (the shortcuts shared with the other effects active)
  this->removeKeyboardShortcuts();
}

//-----------------------------------------------------------------------------
QIcon qSlicerSegmentEditorAstroCloudLassoEffect::icon()
{
  Q_D(qSlicerSegmentEditorAstroCloudLassoEffect);
  return d->CloudLassoIcon;
}

//-----------------------------------------------------------------------------
const QString qSlicerSegmentEditorAstroCloudLassoEffect::helpText() const
{
  return QString("<html>Select the emission inside a lasso.<p>"
                 "Drag in a slice view (current slice) or in the 3D view (whole cube). "
                 "<b>Fill</b> keeps only the voxels in the <i>Editable intensity range</i> "
                 "(Masking; default: 3 times the noise to the maximum). <b>Erase</b> clears the lasso.<p>"
                 "Keys: <b>n</b>/<b>m</b> minimum -/+, <b>k</b>/<b>l</b> maximum -/+, "
                 "<b>c</b> update the last lasso with the range, <b>x</b> fill/erase.</html>");
}

//-----------------------------------------------------------------------------
qSlicerSegmentEditorAbstractEffect* qSlicerSegmentEditorAstroCloudLassoEffect::clone()
{
  return new qSlicerSegmentEditorAstroCloudLassoEffect();
}

//-----------------------------------------------------------------------------
void qSlicerSegmentEditorAstroCloudLassoEffect::activate()
{
  Q_D(qSlicerSegmentEditorAstroCloudLassoEffect);
  Superclass::activate();
  this->installKeyboardShortcuts();
  d->clearLastLasso();
  // in a slice view: only the current slice (the slice cut options are hidden)
  this->setParameter("SliceCutMode", "Symmetric");
  this->setParameter("SliceCutDepthMm", 0.);
  vtkMRMLSegmentEditorNode* parameterSetNode = this->parameterSetNode();
  d->IntensityMaskEnabledBeforeActivation = parameterSetNode && parameterSetNode->GetSourceVolumeIntensityMask();
  this->sourceVolumeNodeChanged();
  // the Segment Editor notifies the effects only of changes of their parameters
  d->ObservedSegmentEditorNode = parameterSetNode;
  this->qvtkConnect(parameterSetNode, vtkCommand::ModifiedEvent, this, SLOT(onSegmentEditorNodeModified()));
}

//-----------------------------------------------------------------------------
void qSlicerSegmentEditorAstroCloudLassoEffect::deactivate()
{
  Q_D(qSlicerSegmentEditorAstroCloudLassoEffect);
  this->removeKeyboardShortcuts();
  this->removeLassoDecorations();
  this->qvtkDisconnect(d->ObservedSegmentEditorNode, vtkCommand::ModifiedEvent, this, SLOT(onSegmentEditorNodeModified()));
  d->ObservedSegmentEditorNode = nullptr;
  Superclass::deactivate();
  d->clearLastLasso();
  d->LastIntensityRangeValid = false;
  // the editable intensity range is enabled as it was (its values are kept)
  if (this->parameterSetNode())
    {
    this->parameterSetNode()->SetSourceVolumeIntensityMask(d->IntensityMaskEnabledBeforeActivation);
    }
}

//-----------------------------------------------------------------------------
void qSlicerSegmentEditorAstroCloudLassoEffect::setupOptionsFrame()
{
  Q_D(qSlicerSegmentEditorAstroCloudLassoEffect);

  // operation and shape options of the Scissors effect
  Superclass::setupOptionsFrame();

  // No slice cut options: in a slice view the lasso selects the voxels of the
  // current slice, in the 3D view through the whole cube (the widgets of the
  // Scissors effect have no object names: they are found by their text).
  const QStringList sliceCutTexts = { Superclass::tr("Slice cut:"), Superclass::tr("Unlimited"),
                                      Superclass::tr("Positive"), Superclass::tr("Negative"),
                                      Superclass::tr("Symmetric") };
  for (QRadioButton* button : this->optionsFrame()->findChildren<QRadioButton*>())
    {
    if (sliceCutTexts.contains(button->text()))
      {
      button->hide();
      }
    }
  for (QLabel* label : this->optionsFrame()->findChildren<QLabel*>())
    {
    if (sliceCutTexts.contains(label->text()))
      {
      label->hide();
      }
    else if (label->text() == Superclass::tr("Apply to visible segments:"))
      {
      label->setText(tr("Apply to all visible segments:"));
      }
    }
  for (QWidget* widget : this->optionsFrame()->findChildren<QWidget*>())
    {
    // depth of the slice cut: the only length spin box of the Scissors options
    if (widget->inherits("qMRMLSpinBox") && widget->property("quantity").toString() == "length")
      {
      widget->hide();
      }
    }

  // the options of the Scissors effect are replaced by aligned rows
  for (QWidget* widget : this->optionsFrame()->findChildren<QWidget*>())
    {
    widget->hide();
    }
  QWidget* options = new QWidget();
  options->setObjectName("CloudLassoOptions");
  QGridLayout* grid = new QGridLayout(options);
  grid->setContentsMargins(0, 0, 0, 0);
  grid->setHorizontalSpacing(10);
  grid->setVerticalSpacing(8);
  grid->setColumnStretch(1, 1);
  QLabel* operationLabel = new QLabel(tr("Operation"), options);
  operationLabel->setToolTip(tr("Fill or erase the voxels inside or outside the lasso"));
  d->FillGroup = new QButtonGroup(options);
  d->SideGroup = new QButtonGroup(options);
  QHBoxLayout* operationRow = new QHBoxLayout();
  operationRow->setSpacing(6);
  operationRow->addWidget(SegmentedChoices(QStringList() << tr("Fill") << tr("Erase"),
    QStringList() << tr("Add the voxels to the segment") << tr("Remove the voxels from the segment"),
    d->FillGroup), 1);
  operationRow->addWidget(SegmentedChoices(QStringList() << tr("Inside") << tr("Outside"),
    QStringList() << tr("The voxels inside the lasso") << tr("The voxels outside the lasso"), d->SideGroup), 1);
  grid->addWidget(operationLabel, 0, 0);
  grid->addLayout(operationRow, 0, 1);
  QLabel* shapeLabel = new QLabel(tr("Shape"), options);
  shapeLabel->setToolTip(tr("Shape of the lasso"));
  d->ShapeGroup = new QButtonGroup(options);
  grid->addWidget(shapeLabel, 1, 0);
  grid->addWidget(SegmentedChoices(QStringList() << tr("Free-form") << tr("Circle") << tr("Rectangle"),
    QStringList() << tr("Draw the outline freely") << tr("A circle (drag its radius)")
                  << tr("A rectangle (drag its corner)"), d->ShapeGroup), 1, 1);
  d->CenteredCheckBox = new QCheckBox(tr("Drawn from the centre"), options);
  d->CenteredCheckBox->setToolTip(tr("Circles and rectangles are drawn from their centre"));
  grid->addWidget(d->CenteredCheckBox, 2, 1);
  d->ApplyToAllCheckBox = new QCheckBox(tr("Apply to all visible segments"), options);
  d->ApplyToAllCheckBox->setToolTip(tr("The lasso changes all the visible segments, not only the selected one"));
  grid->addWidget(d->ApplyToAllCheckBox, 3, 0, 1, 2);

  // The intensity range of the lasso is the editable intensity range of the
  // Masking section of the Segment Editor (no duplicated threshold widget)
  d->AutomaticThresholdCheckBox = new QCheckBox(tr("Update the last lasso with the intensity range"), options);
  d->AutomaticThresholdCheckBox->setToolTip(
    tr("Draw a lasso, then tune the selection: when the Editable intensity range of the Masking "
       "section changes (slider or keys n/m/k/l), the last lasso is applied again with the new "
       "range, replacing its previous result. Only for Fill. Shortcut key: c."));
  grid->addWidget(d->AutomaticThresholdCheckBox, 4, 0, 1, 2);
  this->addOptionsWidget(options);
  QObject::connect(d->AutomaticThresholdCheckBox, SIGNAL(toggled(bool)),
                   this, SLOT(onAutomaticThresholdModeChanged(bool)));
  // the choices write the parameters of the Scissors effect
  for (QButtonGroup* group : {d->FillGroup, d->SideGroup, d->ShapeGroup})
    {
    QObject::connect(group, &QButtonGroup::idClicked, this, [this](int) { this->onOptionsChanged(); });
    }
  for (QCheckBox* checkBox : {d->CenteredCheckBox, d->ApplyToAllCheckBox})
    {
    QObject::connect(checkBox, &QCheckBox::toggled, this, [this](bool) { this->onOptionsChanged(); });
    }
}

//-----------------------------------------------------------------------------
void qSlicerSegmentEditorAstroCloudLassoEffect::onOptionsChanged()
{
  Q_D(qSlicerSegmentEditorAstroCloudLassoEffect);
  if (!this->parameterSetNode() || !d->FillGroup)
    {
    return;
    }
  const bool fill = d->FillGroup->checkedId() != 1;
  const bool inside = d->SideGroup->checkedId() != 1;
  this->setParameter("Operation", QString(fill ? "Fill" : "Erase") + (inside ? "Inside" : "Outside"));
  const char* shapes[3] = {"FreeForm", "Circle", "Rectangle"};
  const int shape = d->ShapeGroup->checkedId();
  this->setParameter("Shape", QString(shapes[shape >= 0 && shape < 3 ? shape : 0]));
  this->setParameter("ShapeDrawCentered", d->CenteredCheckBox->isChecked() ? 1 : 0);
  this->setParameter("ApplyToAllVisibleSegments", d->ApplyToAllCheckBox->isChecked() ? 1 : 0);
}

//-----------------------------------------------------------------------------
void qSlicerSegmentEditorAstroCloudLassoEffect::setMRMLDefaults()
{
  // before the defaults of Scissors (erase inside, unlimited slice cut):
  // the lasso fills, in a slice view only the current slice
  this->setParameterDefault("Operation", "FillInside");
  this->setParameterDefault("SliceCutMode", "Symmetric");
  this->setParameterDefault("SliceCutDepthMm", 0.);
  Superclass::setMRMLDefaults();
  this->setParameterDefault("AutomaticThresholdUpdating", 0);
}

//-----------------------------------------------------------------------------
ctkRangeWidget* qSlicerSegmentEditorAstroCloudLassoEffect::intensityRangeWidget()
{
  // editable intensity range widget of the Segment Editor that contains the options of the effect
  for (QWidget* widget = this->optionsFrame(); widget; widget = widget->parentWidget())
    {
    if (widget->inherits("qMRMLSegmentEditorWidget"))
      {
      return widget->findChild<ctkRangeWidget*>("SourceVolumeIntensityMaskRangeWidget");
      }
    }
  return nullptr;
}

//-----------------------------------------------------------------------------
void qSlicerSegmentEditorAstroCloudLassoEffect::sourceVolumeNodeChanged()
{
  Q_D(qSlicerSegmentEditorAstroCloudLassoEffect);
  Superclass::sourceVolumeNodeChanged();

  vtkMRMLSegmentEditorNode* parameterSetNode = this->parameterSetNode();
  vtkMRMLScalarVolumeNode* sourceVolume = parameterSetNode ? parameterSetNode->GetSourceVolumeNode() : nullptr;
  if (!this->active() || !sourceVolume || !sourceVolume->GetImageData())
    {
    return;
    }

  double range[2] = { 0., 1. };
  sourceVolume->GetImageData()->GetScalarRange(range);
  const double minimum = AttributeToDouble(sourceVolume, "SlicerAstro.DATAMIN", range[0]);
  const double maximum = AttributeToDouble(sourceVolume, "SlicerAstro.DATAMAX", range[1]);
  // the emission: from 3 times the noise
  const double noise3 = 3. * AttributeToDouble(sourceVolume, "SlicerAstro.DisplayThreshold", 0.);
  const double step = (maximum - minimum) / 100.;

  // Editable intensity range of the Masking section: decimals, unit and step
  // suited to the data (astronomical intensities are small, e.g. 0.001 Jy/beam)
  ctkRangeWidget* rangeWidget = this->intensityRangeWidget();
  if (rangeWidget && sourceVolume->IsA("vtkMRMLAstroVolumeNode") && step > 0.)
    {
    int decimals = 0;
    vtkSlicerApplicationLogic* appLogic = qSlicerCoreApplication::application() ?
      qSlicerCoreApplication::application()->applicationLogic() : nullptr;
    vtkMRMLSelectionNode* selectionNode = appLogic ? appLogic->GetSelectionNode() : nullptr;
    vtkMRMLUnitNode* intensityUnit = selectionNode ? selectionNode->GetUnitNode("intensity") : nullptr;
    if (intensityUnit)
      {
      decimals = intensityUnit->GetPrecision();
      }
    // at least the precision of the step
    decimals = std::max(decimals, static_cast<int>(std::ceil(-std::log10(step))) + 1);
    const char* unit = sourceVolume->GetAttribute("SlicerAstro.BUNIT");
    const bool wasBlocked = rangeWidget->blockSignals(true);
    rangeWidget->setDecimals(std::min(decimals, 10));
    rangeWidget->setSingleStep(step);
    rangeWidget->setSuffix(unit && *unit ? QString(" ") + unit : QString());
    rangeWidget->blockSignals(wasBlocked);
    }

  // the lasso selects the emission: editable intensity range from 3 times the noise
  d->UpdatingIntensityRange = true;
  const bool wasModifying = parameterSetNode->StartModify();
  parameterSetNode->SetSourceVolumeIntensityMask(true);
  parameterSetNode->SetSourceVolumeIntensityMaskRange(noise3 > minimum && noise3 < maximum ? noise3 : minimum,
                                                      maximum);
  parameterSetNode->EndModify(wasModifying);
  d->UpdatingIntensityRange = false;
  // reference for the automatic threshold updating
  d->LastIntensityRange[0] = parameterSetNode->GetSourceVolumeIntensityMaskRange()[0];
  d->LastIntensityRange[1] = parameterSetNode->GetSourceVolumeIntensityMaskRange()[1];
  d->LastIntensityRangeValid = true;
}

//-----------------------------------------------------------------------------
void qSlicerSegmentEditorAstroCloudLassoEffect::updateGUIFromMRML()
{
  Q_D(qSlicerSegmentEditorAstroCloudLassoEffect);

  Superclass::updateGUIFromMRML();
  vtkMRMLSegmentEditorNode* parameterSetNode = this->parameterSetNode();
  if (!this->active() || !parameterSetNode || !d->AutomaticThresholdCheckBox)
    {
    return;
    }

  // the options of SlicerAstro from the parameters
  if (d->FillGroup)
    {
    const QString operation = this->parameter("Operation");
    const QString shape = this->parameter("Shape");
    const QList<QObject*> blocked = {d->FillGroup, d->SideGroup, d->ShapeGroup, d->CenteredCheckBox,
                                     d->ApplyToAllCheckBox};
    for (QObject* object : blocked)
      {
      object->blockSignals(true);
      }
    d->FillGroup->button(operation.startsWith("Erase") ? 1 : 0)->setChecked(true);
    d->SideGroup->button(operation.endsWith("Outside") ? 1 : 0)->setChecked(true);
    d->ShapeGroup->button(shape == "Circle" ? 1 : (shape == "Rectangle" ? 2 : 0))->setChecked(true);
    d->CenteredCheckBox->setChecked(this->integerParameter("ShapeDrawCentered") != 0);
    d->CenteredCheckBox->setEnabled(shape == "Circle" || shape == "Rectangle");
    d->ApplyToAllCheckBox->setChecked(this->integerParameter("ApplyToAllVisibleSegments") != 0);
    for (QObject* object : blocked)
      {
      object->blockSignals(false);
      }
    }
  const bool fill = this->fillOperation();
  const bool wasBlocked = d->AutomaticThresholdCheckBox->blockSignals(true);
  d->AutomaticThresholdCheckBox->setChecked(this->integerParameter("AutomaticThresholdUpdating") != 0);
  d->AutomaticThresholdCheckBox->setEnabled(fill);
  d->AutomaticThresholdCheckBox->blockSignals(wasBlocked);
}

//-----------------------------------------------------------------------------
void qSlicerSegmentEditorAstroCloudLassoEffect::onSegmentEditorNodeModified()
{
  Q_D(qSlicerSegmentEditorAstroCloudLassoEffect);
  vtkMRMLSegmentEditorNode* parameterSetNode = this->parameterSetNode();
  if (!this->active() || !parameterSetNode)
    {
    return;
    }
  const bool fill = this->fillOperation();
  // automatic threshold updating: the last lasso again when the range changes
  const double* range = parameterSetNode->GetSourceVolumeIntensityMaskRange();
  const bool rangeChanged = d->LastIntensityRangeValid &&
    (range[0] != d->LastIntensityRange[0] || range[1] != d->LastIntensityRange[1]);
  d->LastIntensityRange[0] = range[0];
  d->LastIntensityRange[1] = range[1];
  d->LastIntensityRangeValid = true;
  if (rangeChanged && !d->UpdatingIntensityRange && !d->Reapplying && fill &&
      parameterSetNode->GetSourceVolumeIntensityMask() &&
      this->integerParameter("AutomaticThresholdUpdating"))
    {
    this->reapplyLastLasso();
    }
}

//-----------------------------------------------------------------------------
bool qSlicerSegmentEditorAstroCloudLassoEffect::fillOperation()
{
  return this->parameter("Operation").startsWith("Fill");
}

//-----------------------------------------------------------------------------
void qSlicerSegmentEditorAstroCloudLassoEffect::onAutomaticThresholdModeChanged(bool automatic)
{
  this->setParameter("AutomaticThresholdUpdating", automatic ? 1 : 0);
}

//-----------------------------------------------------------------------------
bool qSlicerSegmentEditorAstroCloudLassoEffect::processInteractionEvents(
  vtkRenderWindowInteractor* callerInteractor, unsigned long eid, qMRMLWidget* viewWidget)
{
  const bool abortEvent = Superclass::processInteractionEvents(callerInteractor, eid, viewWidget);
  this->updateLassoDecoration(viewWidget);
  return abortEvent;
}

//-----------------------------------------------------------------------------
void qSlicerSegmentEditorAstroCloudLassoEffect::updateLassoDecoration(qMRMLWidget* viewWidget)
{
  Q_D(qSlicerSegmentEditorAstroCloudLassoEffect);

  vtkRenderer* renderer = qSlicerSegmentEditorAbstractEffect::renderer(viewWidget);
  if (!renderer)
    {
    return;
    }
  LassoDecoration& decoration = d->LassoDecorations[renderer];
  decoration.Renderer = renderer;

  if (!decoration.Outline)
    {
    // the actors of the Scissors effect, recognized by their default style
    vtkActor2DCollection* actors = renderer->GetActors2D();
    actors->InitTraversal();
    for (vtkActor2D* actor = actors->GetNextActor2D(); actor; actor = actors->GetNextActor2D())
      {
      if (!vtkPolyDataMapper2D::SafeDownCast(actor->GetMapper()) || actor == decoration.Halo ||
          actor == decoration.Fill || actor == decoration.Start || actor == decoration.Dashes)
        {
        continue;
        }
      const double* color = actor->GetProperty()->GetColor();
      const double width = actor->GetProperty()->GetLineWidth();
      if (color[0] == 1. && color[1] == 1. && color[2] == 0. && width == 2.)
        {
        decoration.Outline = actor;
        }
      else if (color[0] == 0.7 && color[1] == 0.7 && color[2] == 0. && width == 1.)
        {
        decoration.Closing = actor;
        }
      }
    if (!decoration.Outline)
      {
      return;
      }
    vtkPolyDataMapper2D* outlineMapper = vtkPolyDataMapper2D::SafeDownCast(decoration.Outline->GetMapper());
    vtkCoordinate* coordinate = outlineMapper->GetTransformCoordinate();

    // dark halo under the outline (same path)
    decoration.Halo = vtkSmartPointer<vtkActor2D>::New();
    vtkNew<vtkPolyDataMapper2D> haloMapper;
    haloMapper->SetInputConnection(outlineMapper->GetInputConnection(0, 0));
    if (!outlineMapper->GetInputConnection(0, 0))
      {
      haloMapper->SetInputData(vtkPolyData::SafeDownCast(outlineMapper->GetInputDataObject(0, 0)));
      }
    haloMapper->SetTransformCoordinate(coordinate);
    decoration.Halo->SetMapper(haloMapper);
    decoration.Halo->GetProperty()->SetColor(0.02, 0.03, 0.06);
    decoration.Halo->GetProperty()->SetLineWidth(5.);
    decoration.Halo->GetProperty()->SetOpacity(0.55);

    // light tint of the area of the lasso
    decoration.FillPolyData = vtkSmartPointer<vtkPolyData>::New();
    decoration.Fill = NewActor2D(coordinate, decoration.FillPolyData);
    // the emission selected in a slice view
    decoration.PreviewImage = vtkSmartPointer<vtkImageData>::New();
    decoration.Preview = vtkSmartPointer<vtkActor2D>::New();
    vtkNew<vtkImageMapper> previewMapper;
    previewMapper->SetInputData(decoration.PreviewImage);
    previewMapper->SetColorWindow(255.);
    previewMapper->SetColorLevel(127.5);
    decoration.Preview->SetMapper(previewMapper);
    decoration.Preview->SetPosition(0., 0.);
    decoration.Preview->SetVisibility(false);
    // ring at the first point, dashed closing segment
    decoration.StartPolyData = vtkSmartPointer<vtkPolyData>::New();
    decoration.Start = NewActor2D(coordinate, decoration.StartPolyData);
    decoration.Start->GetProperty()->SetLineWidth(2.);
    decoration.DashesPolyData = vtkSmartPointer<vtkPolyData>::New();
    decoration.Dashes = NewActor2D(coordinate, decoration.DashesPolyData);
    decoration.Dashes->GetProperty()->SetLineWidth(1.5);
    decoration.Dashes->GetProperty()->SetOpacity(0.85);

    // drawing order: preview, tint, halo, outline, closing segment, ring
    renderer->RemoveViewProp(decoration.Outline);
    if (decoration.Closing)
      {
      renderer->RemoveViewProp(decoration.Closing);
      }
    renderer->AddViewProp(decoration.Preview);
    renderer->AddViewProp(decoration.Fill);
    renderer->AddViewProp(decoration.Halo);
    renderer->AddViewProp(decoration.Outline);
    if (decoration.Closing)
      {
      renderer->AddViewProp(decoration.Closing);
      }
    renderer->AddViewProp(decoration.Dashes);
    renderer->AddViewProp(decoration.Start);
    }

  // colors: amber when filling, red when erasing
  const bool fill = this->fillOperation();
  const double amber[3] = { 1.0, 0.73, 0.08 };
  const double red[3] = { 1.0, 0.32, 0.32 };
  const double* color = fill ? amber : red;
  decoration.Outline->GetProperty()->SetColor(color[0], color[1], color[2]);
  decoration.Outline->GetProperty()->SetLineWidth(2.);
  decoration.Fill->GetProperty()->SetColor(color[0], color[1], color[2]);
  decoration.Start->GetProperty()->SetColor(color[0], color[1], color[2]);
  decoration.Dashes->GetProperty()->SetColor(color[0], color[1], color[2]);
  if (decoration.Closing)
    {
    // replaced by the dashes
    decoration.Closing->GetProperty()->SetOpacity(0.);
    }

  // the decoration follows the lasso
  const bool visible = decoration.Outline->GetVisibility() != 0;
  vtkPolyData* path = vtkPolyData::SafeDownCast(decoration.Outline->GetMapper()->GetInputDataObject(0, 0));
  vtkPoints* points = visible && path ? path->GetPoints() : nullptr;
  const vtkIdType count = points ? points->GetNumberOfPoints() : 0;
  for (vtkActor2D* actor : {decoration.Halo.GetPointer(), decoration.Fill.GetPointer(), decoration.Start.GetPointer(),
                            decoration.Dashes.GetPointer()})
    {
    actor->SetVisibility(count > 0);
    }

  vtkNew<vtkCellArray> triangles;
  if (count >= 3)
    {
    vtkNew<vtkIdList> polygon;
    for (vtkIdType pointIndex = 0; pointIndex < count; ++pointIndex)
      {
      polygon->InsertNextId(pointIndex);
      }
    // concave polygons are triangulated correctly; self-intersecting lassos are partly filled
    vtkContourTriangulator::TriangulatePolygon(polygon, points, triangles);
    }
  decoration.FillPolyData->SetPoints(points);
  decoration.FillPolyData->SetPolys(triangles);
  decoration.FillPolyData->Modified();

  // ring at the first point, dashes from the last point back to it
  vtkNew<vtkPoints> ringPoints;
  vtkNew<vtkCellArray> ringLines;
  vtkNew<vtkPoints> dashPoints;
  vtkNew<vtkCellArray> dashLines;
  if (count > 0)
    {
    double first[3];
    double last[3];
    points->GetPoint(0, first);
    points->GetPoint(count - 1, last);
    const int segments = 20;
    const double radius = 4.5;
    for (int index = 0; index <= segments; ++index)
      {
      const double angle = 2. * vtkMath::Pi() * index / segments;
      ringPoints->InsertNextPoint(first[0] + radius * std::cos(angle), first[1] + radius * std::sin(angle), 0.);
      }
    ringLines->InsertNextCell(segments + 1);
    for (int index = 0; index <= segments; ++index)
      {
      ringLines->InsertCellPoint(index);
      }
    const double length = std::sqrt(vtkMath::Distance2BetweenPoints(first, last));
    const double dash = 6.;
    const double gap = 5.;
    for (double position = radius; position + 1. < length; position += dash + gap)
      {
      const double end = std::min(position + dash, length);
      const vtkIdType a = dashPoints->InsertNextPoint(last[0] + (first[0] - last[0]) * position / length,
                                                      last[1] + (first[1] - last[1]) * position / length, 0.);
      const vtkIdType b = dashPoints->InsertNextPoint(last[0] + (first[0] - last[0]) * end / length,
                                                      last[1] + (first[1] - last[1]) * end / length, 0.);
      dashLines->InsertNextCell(2);
      dashLines->InsertCellPoint(a);
      dashLines->InsertCellPoint(b);
      }
    }
  decoration.StartPolyData->SetPoints(ringPoints);
  decoration.StartPolyData->SetLines(ringLines);
  decoration.StartPolyData->Modified();
  decoration.DashesPolyData->SetPoints(dashPoints);
  decoration.DashesPolyData->SetLines(dashLines);
  decoration.DashesPolyData->Modified();

  // the emission the lasso selects (slice views, filling with the
  // editable intensity range): the voxels of the slice in the range
  const bool previewShown = count >= 3 && fill && this->updateSelectionPreview(viewWidget, points);
  decoration.Preview->SetVisibility(previewShown);
  // with the preview, the tint only outlines the area
  decoration.Fill->GetProperty()->SetOpacity(previewShown ? 0.06 : 0.14);
}

//-----------------------------------------------------------------------------
bool qSlicerSegmentEditorAstroCloudLassoEffect::updateSelectionPreview(qMRMLWidget* viewWidget, vtkPoints* polygon)
{
  Q_D(qSlicerSegmentEditorAstroCloudLassoEffect);
  vtkMRMLSegmentEditorNode* parameterSetNode = this->parameterSetNode();
  vtkRenderer* renderer = qSlicerSegmentEditorAbstractEffect::renderer(viewWidget);
  if (!parameterSetNode || !parameterSetNode->GetSourceVolumeIntensityMask() || !renderer ||
      d->LassoDecorations.find(renderer) == d->LassoDecorations.end())
    {
    return false;
    }
  vtkMRMLSliceLayerLogic* layer = LayerShowing(viewWidget, parameterSetNode->GetSourceVolumeNode());
  vtkImageData* slice = layer ? layer->GetReslice()->GetOutput() : nullptr;
  vtkDataArray* values = slice && slice->GetPointData() ? slice->GetPointData()->GetScalars() : nullptr;
  int dimensions[3] = { 0, 0, 0 };
  if (slice)
    {
    slice->GetDimensions(dimensions);
    }
  if (!values || dimensions[0] < 1 || dimensions[1] < 1 ||
      values->GetNumberOfTuples() < static_cast<vtkIdType>(dimensions[0]) * dimensions[1])
    {
    return false;
    }
  const double lower = parameterSetNode->GetSourceVolumeIntensityMaskRange()[0];
  const double upper = parameterSetNode->GetSourceVolumeIntensityMaskRange()[1];

  vtkImageData* image = d->LassoDecorations[renderer].PreviewImage;
  int imageDimensions[3] = { 0, 0, 0 };
  image->GetDimensions(imageDimensions);
  if (imageDimensions[0] != dimensions[0] || imageDimensions[1] != dimensions[1] ||
      image->GetNumberOfScalarComponents() != 4)
    {
    image->SetDimensions(dimensions[0], dimensions[1], 1);
    image->AllocateScalars(VTK_UNSIGNED_CHAR, 4);
    }
  // the colour of the segment (the preview of the result), its edge lighter
  double color[3] = { 1.0, 0.73, 0.08 };
  vtkMRMLSegmentationNode* segmentationNode = parameterSetNode->GetSegmentationNode();
  vtkSegment* segment = segmentationNode && parameterSetNode->GetSelectedSegmentID() ?
    segmentationNode->GetSegmentation()->GetSegment(parameterSetNode->GetSelectedSegmentID()) : nullptr;
  if (segment)
    {
    segment->GetColor(color);
    }
  const size_t pixels = static_cast<size_t>(dimensions[0]) * dimensions[1];
  std::vector<unsigned char> selected(pixels, 0);
  std::vector<std::vector<std::pair<int, int>>> spans;
  PolygonSpans(polygon, dimensions[0], dimensions[1], spans);
  for (int row = 0; row < dimensions[1]; ++row)
    {
    for (const std::pair<int, int>& span : spans[row])
      {
      for (int column = span.first; column <= span.second; ++column)
        {
        const vtkIdType index = static_cast<vtkIdType>(row) * dimensions[0] + column;
        const double value = values->GetComponent(index, 0);
        selected[index] = value >= lower && value <= upper ? 1 : 0;
        }
      }
    }
  unsigned char* rgba = static_cast<unsigned char*>(image->GetScalarPointer());
  std::fill(rgba, rgba + 4 * pixels, static_cast<unsigned char>(0));
  // (only the pixels in the bounds of the lasso)
  double bounds[6];
  polygon->GetBounds(bounds);
  const int firstRow = std::max(0, static_cast<int>(std::floor(bounds[2])));
  const int lastRow = std::min(dimensions[1] - 1, static_cast<int>(std::ceil(bounds[3])));
  const int firstColumn = std::max(0, static_cast<int>(std::floor(bounds[0])));
  const int lastColumn = std::min(dimensions[0] - 1, static_cast<int>(std::ceil(bounds[1])));
  for (int row = firstRow; row <= lastRow; ++row)
    {
    for (int column = firstColumn; column <= lastColumn; ++column)
      {
      const size_t index = static_cast<size_t>(row) * dimensions[0] + column;
      if (!selected[index])
        {
        continue;
        }
      const bool edge = column == 0 || row == 0 || column == dimensions[0] - 1 || row == dimensions[1] - 1 ||
                        !selected[index - 1] || !selected[index + 1] || !selected[index - dimensions[0]] ||
                        !selected[index + dimensions[0]];
      unsigned char* pixel = rgba + 4 * index;
      for (int component = 0; component < 3; ++component)
        {
        const double value = edge ? 0.35 + 0.65 * color[component] : color[component];
        pixel[component] = static_cast<unsigned char>(std::min(255., 255. * value));
        }
      pixel[3] = edge ? 255 : 165;
      }
    }
  image->Modified();
  return true;
}

//-----------------------------------------------------------------------------
void qSlicerSegmentEditorAstroCloudLassoEffect::removeLassoDecorations()
{
  Q_D(qSlicerSegmentEditorAstroCloudLassoEffect);
  for (std::pair<vtkRenderer* const, LassoDecoration>& rendererDecoration : d->LassoDecorations)
    {
    LassoDecoration& decoration = rendererDecoration.second;
    if (decoration.Renderer)
      {
      for (vtkActor2D* actor : {decoration.Halo.GetPointer(), decoration.Fill.GetPointer(),
                                decoration.Start.GetPointer(), decoration.Dashes.GetPointer(),
                                decoration.Preview.GetPointer()})
        {
        decoration.Renderer->RemoveViewProp(actor);
        }
      }
    }
  d->LassoDecorations.clear();
}

//-----------------------------------------------------------------------------
namespace
{
// One set of shortcuts in the main window for all the Cloud Lasso effects
// active: segment editors on the same editor node (e.g. the Mask tab of the
// Workbench and a Masks section of a panel) activate the effect together,
// and a set each would make every key ambiguous (Qt then triggers none). A
// key goes to the effect whose options are shown, else to the last one
// activated.
// The lists are never destroyed: the effects are deleted at exit by the
// cleanup of the effect factory of Slicer (a static object, created before
// these lists and so destroyed after them), and their destructor removes
// them from the lists.
QList<QPointer<qSlicerSegmentEditorAstroCloudLassoEffect>>& activeCloudLassoEffects()
{
  static auto* effects = new QList<QPointer<qSlicerSegmentEditorAstroCloudLassoEffect>>;
  return *effects;
}

QList<QPointer<QShortcut>>& cloudLassoShortcuts()
{
  static auto* shortcuts = new QList<QPointer<QShortcut>>;
  return *shortcuts;
}

qSlicerSegmentEditorAstroCloudLassoEffect* cloudLassoShortcutTarget()
{
  QList<QPointer<qSlicerSegmentEditorAstroCloudLassoEffect>>& effects = activeCloudLassoEffects();
  effects.removeAll(nullptr);
  for (int index = effects.size() - 1; index >= 0; --index)
    {
    QWidget* options = effects[index]->optionsFrame();
    if (options && options->isVisible())
      {
      return effects[index];
      }
    }
  return effects.isEmpty() ? nullptr : effects.last().data();
}
}

//-----------------------------------------------------------------------------
void qSlicerSegmentEditorAstroCloudLassoEffect::installKeyboardShortcuts()
{
  QList<QPointer<qSlicerSegmentEditorAstroCloudLassoEffect>>& effects = activeCloudLassoEffects();
  effects.removeAll(this);
  effects.append(this);
  QList<QPointer<QShortcut>>& shortcuts = cloudLassoShortcuts();
  shortcuts.removeAll(nullptr);
  if (!shortcuts.isEmpty())
    {
    return;
    }

  QWidget* parent = qSlicerApplication::application() ? qSlicerApplication::application()->mainWindow() : nullptr;
  if (!parent && this->optionsFrame())
    {
    parent = this->optionsFrame()->window();
    }
  if (!parent)
    {
    return;
    }
  const char* keys[] = { "n", "m", "k", "l", "c", "x" };
  const char* slotNames[] = { "decreaseThresholdMinimum", "increaseThresholdMinimum",
                              "decreaseThresholdMaximum", "increaseThresholdMaximum",
                              "toggleAutomaticThresholdMode", "toggleFillErase" };
  for (int index = 0; index < 6; ++index)
    {
    // the text fields (e.g. renaming a segment) keep the keys typed in them
    QShortcut* shortcut = new QShortcut(QKeySequence(keys[index]), parent);
    shortcut->setObjectName(QString("AstroCloudLassoShortcut_") + keys[index]);
    const char* slotName = slotNames[index];
    QObject::connect(shortcut, &QShortcut::activated, shortcut, [slotName]()
      {
      if (qSlicerSegmentEditorAstroCloudLassoEffect* target = cloudLassoShortcutTarget())
        {
        QMetaObject::invokeMethod(target, slotName);
        }
      });
    shortcuts.push_back(shortcut);
    }
}

//-----------------------------------------------------------------------------
void qSlicerSegmentEditorAstroCloudLassoEffect::removeKeyboardShortcuts()
{
  QList<QPointer<qSlicerSegmentEditorAstroCloudLassoEffect>>& effects = activeCloudLassoEffects();
  effects.removeAll(this);
  effects.removeAll(nullptr);
  if (!effects.isEmpty())
    {
    return;
    }
  for (QPointer<QShortcut>& shortcut : cloudLassoShortcuts())
    {
    if (shortcut)
      {
      shortcut->setEnabled(false);
      shortcut->deleteLater();
      }
    }
  cloudLassoShortcuts().clear();
}

//-----------------------------------------------------------------------------
void qSlicerSegmentEditorAstroCloudLassoEffect::stepThreshold(bool minimum, double direction)
{
  vtkMRMLSegmentEditorNode* parameterSetNode = this->parameterSetNode();
  vtkMRMLScalarVolumeNode* sourceVolume = parameterSetNode ? parameterSetNode->GetSourceVolumeNode() : nullptr;
  if (!this->active() || !sourceVolume || !sourceVolume->GetImageData() || !this->fillOperation())
    {
    return;
    }
  double dataRange[2] = { 0., 1. };
  sourceVolume->GetImageData()->GetScalarRange(dataRange);
  const double step = (AttributeToDouble(sourceVolume, "SlicerAstro.DATAMAX", dataRange[1]) -
                       AttributeToDouble(sourceVolume, "SlicerAstro.DATAMIN", dataRange[0])) / 100.;
  double lower = parameterSetNode->GetSourceVolumeIntensityMaskRange()[0];
  double upper = parameterSetNode->GetSourceVolumeIntensityMaskRange()[1];
  if (minimum)
    {
    lower = std::min(lower + direction * step, upper);
    }
  else
    {
    upper = std::max(upper + direction * step, lower);
    }
  // the Masking section shows the range; the automatic updating follows it
  parameterSetNode->SetSourceVolumeIntensityMask(true);
  parameterSetNode->SetSourceVolumeIntensityMaskRange(lower, upper);
}

//-----------------------------------------------------------------------------
void qSlicerSegmentEditorAstroCloudLassoEffect::decreaseThresholdMinimum()
{
  this->stepThreshold(true, -1.);
}

//-----------------------------------------------------------------------------
void qSlicerSegmentEditorAstroCloudLassoEffect::increaseThresholdMinimum()
{
  this->stepThreshold(true, 1.);
}

//-----------------------------------------------------------------------------
void qSlicerSegmentEditorAstroCloudLassoEffect::decreaseThresholdMaximum()
{
  this->stepThreshold(false, -1.);
}

//-----------------------------------------------------------------------------
void qSlicerSegmentEditorAstroCloudLassoEffect::increaseThresholdMaximum()
{
  this->stepThreshold(false, 1.);
}

//-----------------------------------------------------------------------------
void qSlicerSegmentEditorAstroCloudLassoEffect::toggleAutomaticThresholdMode()
{
  if (!this->active() || !this->parameterSetNode())
    {
    return;
    }
  this->onAutomaticThresholdModeChanged(this->integerParameter("AutomaticThresholdUpdating") == 0);
}

//-----------------------------------------------------------------------------
void qSlicerSegmentEditorAstroCloudLassoEffect::toggleFillErase()
{
  if (!this->active() || !this->parameterSetNode())
    {
    return;
    }
  this->setParameter("Operation", this->fillOperation() ? "EraseInside" : "FillInside");
}

//-----------------------------------------------------------------------------
void qSlicerSegmentEditorAstroCloudLassoEffect::modifySelectedSegmentByLabelmap(
  vtkOrientedImageData* modifierLabelmap, ModificationMode modificationMode, bool bypassMasking)
{
  Q_D(qSlicerSegmentEditorAstroCloudLassoEffect);

  vtkMRMLSegmentEditorNode* parameterSetNode = this->parameterSetNode();
  vtkMRMLSegmentationNode* segmentationNode = parameterSetNode ? parameterSetNode->GetSegmentationNode() : nullptr;
  // Filled: the lasso and the voxels under it are kept (automatic threshold
  // updating). An erased lasso does not depend on the intensity range.
  if (!d->Reapplying)
    {
    d->clearLastLasso();
    }
  int box[6] = { 0, -1, 0, -1, 0, -1 };
  if (!d->Reapplying && modificationMode == ModificationModeAdd && modifierLabelmap && segmentationNode &&
      parameterSetNode->GetSelectedSegmentID() &&
      vtkOrientedImageDataResample::CalculateEffectiveExtent(modifierLabelmap, box))
    {
    d->LastLasso = vtkSmartPointer<vtkOrientedImageData>::New();
    vtkOrientedImageDataResample::CopyImage(modifierLabelmap, d->LastLasso, box);
    d->LastModificationMode = modificationMode;
    d->LastSegmentID = parameterSetNode->GetSelectedSegmentID();
    vtkSegmentation* segmentation = segmentationNode->GetSegmentation();
    for (int layer = 0; layer < segmentation->GetNumberOfLayers(); ++layer)
      {
      vtkOrientedImageData* layerImage = vtkOrientedImageData::SafeDownCast(segmentation->GetLayerDataObject(layer));
      vtkSmartPointer<vtkOrientedImageData> copy = layerImage ? d->CopyBox(layerImage, d->LastLasso) : nullptr;
      if (!copy)
        {
        d->LayersBeforeLastLasso.clear();
        d->LayerSegmentsBeforeLastLasso.clear();
        break;
        }
      d->LayersBeforeLastLasso.push_back(copy);
      d->LayerSegmentsBeforeLastLasso.push_back(segmentation->GetSegmentIDsForLayer(layer));
      }
    d->SegmentBeforeLastLasso = d->SegmentVoxels(segmentationNode, d->LastSegmentID, d->LastLasso);
    }

  // erasing removes all the voxels inside the lasso (not only the ones in the intensity range)
  const bool restoreIntensityMask = modificationMode == ModificationModeRemove && parameterSetNode &&
                                    parameterSetNode->GetSourceVolumeIntensityMask();
  if (restoreIntensityMask)
    {
    parameterSetNode->SetSourceVolumeIntensityMask(false);
    }
  Superclass::modifySelectedSegmentByLabelmap(modifierLabelmap, modificationMode, bypassMasking);
  if (restoreIntensityMask)
    {
    parameterSetNode->SetSourceVolumeIntensityMask(true);
    }
  if (d->LastLasso && segmentationNode)
    {
    d->LayersAfterLastLasso = d->LayerStates(segmentationNode->GetSegmentation());
    }
}

//-----------------------------------------------------------------------------
void qSlicerSegmentEditorAstroCloudLassoEffect::reapplyLastLasso()
{
  Q_D(qSlicerSegmentEditorAstroCloudLassoEffect);

  vtkMRMLSegmentEditorNode* parameterSetNode = this->parameterSetNode();
  vtkMRMLSegmentationNode* segmentationNode = parameterSetNode ? parameterSetNode->GetSegmentationNode() : nullptr;
  if (!d->LastLasso || !segmentationNode || d->LastModificationMode != ModificationModeAdd ||
      !segmentationNode->GetSegmentation()->GetSegment(d->LastSegmentID))
    {
    return;
    }
  if (d->LayersAfterLastLasso != d->LayerStates(segmentationNode->GetSegmentation()))
    {
    // changed since the lasso (e.g. the lasso was undone)
    d->clearLastLasso();
    return;
    }
  const std::string selectedSegmentID = parameterSetNode->GetSelectedSegmentID() ?
    parameterSetNode->GetSelectedSegmentID() : "";
  parameterSetNode->SetSelectedSegmentID(d->LastSegmentID.c_str());

  // the segmentation as it was before the lasso, then the lasso with the
  // current range
  vtkSegmentation* segmentation = segmentationNode->GetSegmentation();
  bool sameLayers = !d->LayersBeforeLastLasso.empty() &&
    static_cast<int>(d->LayersBeforeLastLasso.size()) == segmentation->GetNumberOfLayers();
  for (int layer = 0; sameLayers && layer < segmentation->GetNumberOfLayers(); ++layer)
    {
    sameLayers = vtkOrientedImageData::SafeDownCast(segmentation->GetLayerDataObject(layer)) != nullptr &&
                 segmentation->GetSegmentIDsForLayer(layer) == d->LayerSegmentsBeforeLastLasso[layer];
    }
  if (sameLayers)
    {
    for (int layer = 0; layer < segmentation->GetNumberOfLayers(); ++layer)
      {
      d->RestoreBox(vtkOrientedImageData::SafeDownCast(segmentation->GetLayerDataObject(layer)),
                    d->LayersBeforeLastLasso[layer], d->LastLasso);
      }
    }
  else if (!d->LayersBeforeLastLasso.empty())
    {
    // the segment has a layer of its own now: its voxels in the box as they were
    vtkNew<vtkOrientedImageData> empty;
    empty->CopyStructure(d->LastLasso);
    empty->CopyDirections(d->LastLasso);
    empty->AllocateScalars(VTK_UNSIGNED_CHAR, 1);
    vtkOrientedImageDataResample::FillImage(empty, 0.);
    vtkSlicerSegmentationsModuleLogic::SetBinaryLabelmapToSegment(
      empty, segmentationNode, d->LastSegmentID, vtkSlicerSegmentationsModuleLogic::MODE_MERGE_MIN);
    if (d->SegmentBeforeLastLasso && !d->SegmentBeforeLastLasso->IsEmpty())
      {
      vtkSlicerSegmentationsModuleLogic::SetBinaryLabelmapToSegment(
        d->SegmentBeforeLastLasso, segmentationNode, d->LastSegmentID, vtkSlicerSegmentationsModuleLogic::MODE_MERGE_MASK);
      }
    }
  else
    {
    // a layer on another grid: the whole segment as it was
    vtkSlicerSegmentationsModuleLogic::ClearSegment(segmentationNode, d->LastSegmentID);
    if (d->SegmentBeforeLastLasso && d->SegmentBeforeLastLasso->GetNumberOfPoints() > 0)
      {
      vtkSlicerSegmentationsModuleLogic::SetBinaryLabelmapToSegment(
        d->SegmentBeforeLastLasso, segmentationNode, d->LastSegmentID, vtkSlicerSegmentationsModuleLogic::MODE_REPLACE);
      }
    }
  d->Reapplying = true;
  this->modifySelectedSegmentByLabelmap(d->LastLasso, d->LastModificationMode);
  d->Reapplying = false;

  parameterSetNode->SetSelectedSegmentID(selectedSegmentID.empty() ? nullptr : selectedSegmentID.c_str());
}
