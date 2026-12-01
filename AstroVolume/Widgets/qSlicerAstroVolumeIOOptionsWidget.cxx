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
#include <QFileInfo>
#include <QRegularExpression>

// CTK includes
#include <ctkFlowLayout.h>
#include <ctkUtils.h>

// VTK includes
#include <vtkNew.h>

// AstroVolume includes
#include <qSlicerIOOptions_p.h>
#include <qSlicerAstroVolumeIOOptionsWidget.h>
#include <ui_qSlicerAstroVolumeIOOptionsWidget.h>

// Slicer includes
#include <qSlicerCoreApplication.h>
#include <vtkMRMLColorLogic.h>
#include <vtkMRMLColorTableNode.h>
#include <vtkMRMLScene.h>
#include <vtkMRMLVolumeArchetypeStorageNode.h>
#include <vtkSlicerApplicationLogic.h>
#include <vtkSlicerAstroVolumeLogic.h>

//-----------------------------------------------------------------------------
/// \ingroup SlicerAstro_QtModules_AstroVolume
class qSlicerAstroVolumeIOOptionsWidgetPrivate
  : public qSlicerIOOptionsPrivate
  , public Ui_qSlicerAstroVolumeIOOptionsWidget
{
public:
};

//-----------------------------------------------------------------------------
qSlicerAstroVolumeIOOptionsWidget::qSlicerAstroVolumeIOOptionsWidget(QWidget* parentWidget)
  : qSlicerIOOptionsWidget(new qSlicerAstroVolumeIOOptionsWidgetPrivate, parentWidget)
{
  Q_D(qSlicerAstroVolumeIOOptionsWidget);
  d->setupUi(this);

  ctkFlowLayout::replaceLayout(this);
  /*
  // Replace the horizontal layout with a flow layout
  ctkFlowLayout* flowLayout = new ctkFlowLayout;
  flowLayout->setPreferredExpandingDirections(Qt::Horizontal);
  flowLayout->setAlignItems(false);
  QLayout* oldLayout = this->layout();
  int margins[4];
  oldLayout->getContentsMargins(&margins[0],&margins[1],&margins[2],&margins[3]);
  QLayoutItem* item = 0;
  while((item = oldLayout->takeAt(0)))
    {
    if (item->widget())
      {
      flowLayout->addWidget(item->widget());
      }
    }
  // setLayout() will take care or reparenting layouts and widgets
  delete oldLayout;
  flowLayout->setContentsMargins(0,0,0,0);
  this->setLayout(flowLayout);
  */

  connect(d->NameLineEdit, SIGNAL(textChanged(QString)),
          this, SLOT(updateProperties()));
  connect(d->SingleFileCheckBox, SIGNAL(toggled(bool)),
          this, SLOT(updateProperties()));
  connect(d->ColorTableComboBox, SIGNAL(currentNodeChanged(vtkMRMLNode*)),
          this, SLOT(updateProperties()));


  // Single file by default
  d->SingleFileCheckBox->setChecked(true);
}

//-----------------------------------------------------------------------------
qSlicerAstroVolumeIOOptionsWidget::~qSlicerAstroVolumeIOOptionsWidget()
{
}

//-----------------------------------------------------------------------------
void qSlicerAstroVolumeIOOptionsWidget::updateProperties()
{
  Q_D(qSlicerAstroVolumeIOOptionsWidget);
  if (!d->NameLineEdit->text().isEmpty())
    {
    QStringList names = d->NameLineEdit->text().split(';');
    for (int i = 0; i < names.count(); ++i)
      {
      names[i] = names[i].trimmed();
      }
    d->Properties["name"] = names;
    }
  else
    {
    d->Properties.remove("name");
    }
  d->Properties["singleFile"] = d->SingleFileCheckBox->isChecked();
  d->Properties["colorNodeID"] = d->ColorTableComboBox->currentNodeID();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVolumeIOOptionsWidget::setFileName(const QString& fileName)
{
  this->setFileNames(QStringList(fileName));
}

//-----------------------------------------------------------------------------
void qSlicerAstroVolumeIOOptionsWidget::setFileNames(const QStringList& fileNames)
{
  Q_D(qSlicerAstroVolumeIOOptionsWidget);
  QStringList names;
  bool onlyNumberInName = false;
  bool onlyNumberInExtension = false;

  vtkNew<vtkMRMLVolumeArchetypeStorageNode> snode;
  for (const QString& fileName : fileNames)
    {
    QFileInfo fileInfo(fileName);
    QString fileBaseName = fileInfo.baseName();
    if (fileInfo.isFile())
      {
      std::string fileNameStd = fileInfo.fileName().toStdString();
      std::string filenameWithoutExtension = snode->GetFileNameWithoutExtension(fileNameStd.c_str());
      fileBaseName = QString(filenameWithoutExtension.c_str());
      names << fileBaseName;
      // Single file
      // If the name (or the extension) is just a number, then it must be a 2D
      // slice from a 3D volume, so uncheck Single File.
      onlyNumberInName = QRegularExpression(QRegularExpression::anchoredPattern("[0-9\\.\\-\\_\\@\\(\\)\\~]+")).match(fileBaseName).hasMatch();
      fileInfo.suffix().toInt(&onlyNumberInExtension);
      }
    }
  d->NameLineEdit->setText( names.join("; ") );
  d->SingleFileCheckBox->setChecked(!onlyNumberInName && !onlyNumberInExtension);
  this->qSlicerIOOptionsWidget::setFileNames(fileNames);

  // color table from the name (e.g. moment maps)
  this->updateColorSelector();
}


//-----------------------------------------------------------------------------
void qSlicerAstroVolumeIOOptionsWidget::updateColorSelector()
{
  Q_D(qSlicerAstroVolumeIOOptionsWidget);

  if (qSlicerCoreApplication::application() == NULL)
    {
    return;
    }

  // access the color logic which has information about default color nodes
  vtkSlicerApplicationLogic* appLogic = qSlicerCoreApplication::application()->applicationLogic();
  if (appLogic && appLogic->GetColorLogic())
    {
    QString Name = d->Properties["name"].toString();
    QRegularExpression firstMomentMapName("(\\b|_)([Mm]om1(st)?)(\\b|_)");
    QRegularExpression secondMomentMapName("(\\b|_)([Mm]om2(nd)?)(\\b|_)");

    if (Name.contains(firstMomentMapName))
      {
      vtkSmartPointer<vtkCollection> colorNodes = vtkSmartPointer<vtkCollection>::Take
        (this->mrmlScene()->GetNodesByClassByName("vtkMRMLColorTableNode", vtkSlicerAstroVolumeLogic::GetMomentMapColorTableName(1)));
      vtkMRMLColorTableNode *velocityFieldColorNode = vtkMRMLColorTableNode::SafeDownCast(colorNodes->GetItemAsObject(0));
      if (velocityFieldColorNode)
        {
        d->ColorTableComboBox->setCurrentNodeID(velocityFieldColorNode->GetID());
        }
      else
        {
        d->ColorTableComboBox->setCurrentNodeID(appLogic->GetColorLogic()->GetDefaultVolumeColorNodeID());
        }
      }
    else if (Name.contains(secondMomentMapName))
      {
      vtkSmartPointer<vtkCollection> colorNodes = vtkSmartPointer<vtkCollection>::Take
        (this->mrmlScene()->GetNodesByClassByName("vtkMRMLColorTableNode", vtkSlicerAstroVolumeLogic::GetMomentMapColorTableName(2)));
      vtkMRMLColorTableNode *rainbowColorNode = vtkMRMLColorTableNode::SafeDownCast(colorNodes->GetItemAsObject(0));
      if (rainbowColorNode)
        {
        d->ColorTableComboBox->setCurrentNodeID(rainbowColorNode->GetID());
        }
      else
        {
        d->ColorTableComboBox->setCurrentNodeID(appLogic->GetColorLogic()->GetDefaultVolumeColorNodeID());
        }
      }
    else
      {
      // the SlicerAstro default colours (Observatory)
      vtkMRMLNode* observatory = this->mrmlScene()->GetFirstNodeByName("Observatory");
      d->ColorTableComboBox->setCurrentNodeID(observatory ? QString::fromUtf8(observatory->GetID()) :
        QString::fromUtf8(appLogic->GetColorLogic()->GetDefaultVolumeColorNodeID()));
      }
    }
}
