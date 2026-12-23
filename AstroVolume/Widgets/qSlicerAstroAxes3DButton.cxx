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
#include <QEvent>
#include <QSignalBlocker>

// SlicerAstro includes
#include "qSlicerAstroAxes3DButton.h"
#include "qSlicerAstroTheme.h"

// MRML includes
#include <vtkMRMLAbstractViewNode.h>
#include <vtkMRMLAstroVolumeNode.h>
#include <vtkMRMLDisplayableNode.h>
#include <vtkMRMLScene.h>

// VTK includes
#include <vtkCommand.h>

//-----------------------------------------------------------------------------
qSlicerAstroAxes3DButton::qSlicerAstroAxes3DButton(QWidget* parent)
  : QToolButton(parent)
{
  this->setObjectName("Axes3DButton");
  this->setAutoRaise(true);
  this->setCheckable(true);
  this->updateIcon();
  QObject::connect(this, SIGNAL(toggled(bool)), this, SLOT(onToggled(bool)));
  QObject::connect(qSlicerAstroTheme::instance(), SIGNAL(themeChanged()), this, SLOT(updateIcon()));
  this->updateFromMRML();
}

//-----------------------------------------------------------------------------
qSlicerAstroAxes3DButton::~qSlicerAstroAxes3DButton() = default;

//-----------------------------------------------------------------------------
vtkMRMLAbstractViewNode* qSlicerAstroAxes3DButton::mrmlViewNode() const
{
  return this->ViewNode;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroAxes3DButton::iconColorToken() const
{
  return this->IconColorToken;
}

//-----------------------------------------------------------------------------
void qSlicerAstroAxes3DButton::setIconColorToken(const QString& token)
{
  this->IconColorToken = token;
  this->updateIcon();
}

//-----------------------------------------------------------------------------
void qSlicerAstroAxes3DButton::setMRMLViewNode(vtkMRMLNode* viewNode)
{
  vtkMRMLAbstractViewNode* node = vtkMRMLAbstractViewNode::SafeDownCast(viewNode);
  this->qvtkReconnect(this->ViewNode, node, vtkCommand::ModifiedEvent, this, SLOT(updateFromMRML()));
  this->ViewNode = node;
  this->updateObservations();
  this->updateFromMRML();
}

//-----------------------------------------------------------------------------
void qSlicerAstroAxes3DButton::updateObservations()
{
  vtkMRMLScene* scene = this->ViewNode ? this->ViewNode->GetScene() : nullptr;
  if (this->ObservedScene != scene)
    {
    for (unsigned long event : {vtkMRMLScene::NodeAddedEvent, vtkMRMLScene::NodeRemovedEvent,
                                vtkMRMLScene::EndBatchProcessEvent})
      {
      this->qvtkReconnect(this->ObservedScene, scene, event, this, SLOT(onSceneChanged()));
      }
    this->ObservedScene = scene;
    }

  // the cubes (their coordinates and renderings) and the masks
  for (vtkMRMLDisplayableNode* node : this->ObservedNodes)
    {
    if (node)
      {
      this->qvtkDisconnect(node, vtkCommand::ModifiedEvent, this, SLOT(updateFromMRML()));
      this->qvtkDisconnect(node, vtkMRMLDisplayableNode::DisplayModifiedEvent, this, SLOT(updateFromMRML()));
      }
    }
  this->ObservedNodes.clear();
  if (!scene)
    {
    return;
    }
  for (const char* className : {"vtkMRMLAstroVolumeNode", "vtkMRMLSegmentationNode"})
    {
    std::vector<vtkMRMLNode*> nodes;
    scene->GetNodesByClass(className, nodes);
    for (vtkMRMLNode* sceneNode : nodes)
      {
      vtkMRMLDisplayableNode* node = vtkMRMLDisplayableNode::SafeDownCast(sceneNode);
      if (node)
        {
        this->qvtkConnect(node, vtkCommand::ModifiedEvent, this, SLOT(updateFromMRML()));
        this->qvtkConnect(node, vtkMRMLDisplayableNode::DisplayModifiedEvent, this, SLOT(updateFromMRML()));
        this->ObservedNodes.emplace_back(node);
        }
      }
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroAxes3DButton::onSceneChanged()
{
  // a scene loaded or closed: once at the end
  if (this->ObservedScene && this->ObservedScene->IsBatchProcessing())
    {
    return;
    }
  this->updateObservations();
  this->updateFromMRML();
}

//-----------------------------------------------------------------------------
void qSlicerAstroAxes3DButton::updateFromMRML()
{
  const QSignalBlocker blocker(this);
  this->setChecked(this->ViewNode &&
                   this->ViewNode->GetRulerType() != vtkMRMLAbstractViewNode::RulerTypeNone);
  const QString reason = QString::fromStdString(vtkMRMLAstroVolumeNode::GetAxes3DUnavailableReason(this->ViewNode));
  this->setEnabled(this->ViewNode && reason.isEmpty());
  const QString help = tr("Show or hide the coordinate axes (WCS) around the data: grid, ticks and labels in "
                          "the coordinates chosen for the slice views");
  this->setToolTip(reason.isEmpty() ? help : help + "\n\n" + reason);
}

//-----------------------------------------------------------------------------
void qSlicerAstroAxes3DButton::onToggled(bool checked)
{
  if (!this->ViewNode)
    {
    return;
    }
  MRMLNodeModifyBlocker blocker(this->ViewNode);
  if (checked)
    {
    // the colour of the axes of the slice views
    this->ViewNode->SetRulerColor(vtkMRMLAbstractViewNode::RulerColorYellow);
    }
  this->ViewNode->SetRulerType(checked ? vtkMRMLAbstractViewNode::RulerTypeThin :
                                         vtkMRMLAbstractViewNode::RulerTypeNone);
}

//-----------------------------------------------------------------------------
void qSlicerAstroAxes3DButton::updateIcon()
{
  this->setIcon(qSlicerAstroTheme::instance()->icon("wcsAxes", this->IconColorToken));
}

//-----------------------------------------------------------------------------
bool qSlicerAstroAxes3DButton::event(QEvent* event)
{
  if (event->type() == QEvent::ToolTip)
    {
    this->updateFromMRML();
    }
  return QToolButton::event(event);
}
