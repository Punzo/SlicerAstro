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
#include <QSignalBlocker>

#include "qSlicerAstroColorBarButton.h"
#include "qSlicerAstroTheme.h"

// MRML includes
#include <vtkMRMLAbstractViewNode.h>

// VTK includes
#include <vtkCommand.h>

namespace
{
/// (vtkMRMLAstroColorBarDisplayableManager::GetVisibleAttributeName())
const char* VisibleAttribute = "SlicerAstro.ColorBar";
}

//-----------------------------------------------------------------------------
qSlicerAstroColorBarButton::qSlicerAstroColorBarButton(QWidget* parent)
  : QToolButton(parent)
{
  this->setObjectName("ColorBarButton");
  this->setAutoRaise(true);
  this->setCheckable(true);
  this->setToolTip(tr("Show or hide the colour bar: the colours of the data with their values"));
  this->updateIcon();
  QObject::connect(this, SIGNAL(toggled(bool)), this, SLOT(onToggled(bool)));
  QObject::connect(qSlicerAstroTheme::instance(), SIGNAL(themeChanged()), this, SLOT(updateIcon()));
  this->updateFromMRML();
}

//-----------------------------------------------------------------------------
qSlicerAstroColorBarButton::~qSlicerAstroColorBarButton() = default;

//-----------------------------------------------------------------------------
vtkMRMLAbstractViewNode* qSlicerAstroColorBarButton::mrmlViewNode() const
{
  return this->ViewNode;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroColorBarButton::iconColorToken() const
{
  return this->IconColorToken;
}

//-----------------------------------------------------------------------------
void qSlicerAstroColorBarButton::setIconColorToken(const QString& token)
{
  this->IconColorToken = token;
  this->updateIcon();
}

//-----------------------------------------------------------------------------
void qSlicerAstroColorBarButton::setMRMLViewNode(vtkMRMLNode* viewNode)
{
  vtkMRMLAbstractViewNode* node = vtkMRMLAbstractViewNode::SafeDownCast(viewNode);
  this->qvtkReconnect(this->ViewNode, node, vtkCommand::ModifiedEvent, this, SLOT(updateFromMRML()));
  this->ViewNode = node;
  this->updateFromMRML();
}

//-----------------------------------------------------------------------------
void qSlicerAstroColorBarButton::updateFromMRML()
{
  const char* visible = this->ViewNode ? this->ViewNode->GetAttribute(VisibleAttribute) : nullptr;
  const QSignalBlocker blocker(this);
  this->setEnabled(this->ViewNode != nullptr);
  this->setChecked(visible && !strcmp(visible, "on"));
}

//-----------------------------------------------------------------------------
void qSlicerAstroColorBarButton::onToggled(bool checked)
{
  if (this->ViewNode)
    {
    MRMLNodeModifyBlocker blocker(this->ViewNode);
    this->ViewNode->SetAttribute(VisibleAttribute, checked ? "on" : "off");
    this->ViewNode->Modified();
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroColorBarButton::updateIcon()
{
  this->setIcon(qSlicerAstroTheme::instance()->icon("colorBar", this->IconColorToken));
}
