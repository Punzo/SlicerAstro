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
#include <QDateTime>
#include <QEventLoop>
#include <QFileInfo>
#include <QHash>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

// VTK includes
#include <vtkCollection.h>
#include <vtkIntArray.h>
#include <vtkNew.h>
#include <vtkStringArray.h>
#include <vtksys/SystemInformation.hxx>

// Logic includes
#include <vtkSlicerAstroVolumeLogic.h>
#include <vtkFITSReader.h>

// Slicer includes
#include <qSlicerCoreApplication.h>
#include <qSlicerCoreIOManager.h>
#include <qSlicerIO.h>
#include <vtkMRMLNode.h>
#include <vtkMRMLSelectionNode.h>
#include <vtkSlicerApplicationLogic.h>

#include <string>

#include "qSlicerAstroSubCubePage.h"
#include "qSlicerAstroSubCubeWidget.h"
#include "qSlicerAstroTheme.h"

//-----------------------------------------------------------------------------
class qSlicerAstroSubCubePagePrivate
{
public:
  QString FileName;
  QLabel* Title{nullptr};
  qSlicerAstroSubCubeWidget* Part{nullptr};
  int Choice{qSlicerAstroSubCubePage::Cancelled};
  bool Decided{false};
};

//-----------------------------------------------------------------------------
qSlicerAstroSubCubePage::qSlicerAstroSubCubePage(QWidget* parent)
  : qSlicerAstroPage(parent)
  , d_ptr(new qSlicerAstroSubCubePagePrivate)
{
  Q_D(qSlicerAstroSubCubePage);
  this->setObjectName("AstroSubCubePage");
  this->setTitle(tr("Load a part of the data"));
  this->setBackText(tr("Cancel"));
  this->setContentWidth(680);

  // the file, its extension and the part: pixels on the sky and channels
  QWidget* card = this->addCard(tr("A part"), "crop", tr("Only these pixels and channels are read from the file."));
  QVBoxLayout* cardLayout = this->cardLayout(card);
  d->Title = new QLabel(card);
  d->Title->setWordWrap(true);
  d->Title->setObjectName("SubCubeTitle");
  cardLayout->addWidget(d->Title);
  d->Part = new qSlicerAstroSubCubeWidget(card);
  cardLayout->addWidget(d->Part);

  // the choice
  QHBoxLayout* buttons = new QHBoxLayout();
  buttons->setSpacing(8);
  buttons->addStretch(1);
  QPushButton* whole = new QPushButton(tr("Load the whole data"), this);
  whole->setObjectName("SubCubeLoadWhole");
  whole->setIcon(qSlicerAstroTheme::instance()->icon("cube3d", "text"));
  whole->setToolTip(tr("Load all the data of the file"));
  QPushButton* load = new QPushButton(tr("Load the part"), this);
  load->setObjectName("SubCubeLoadPart");
  load->setProperty("astroRole", "primary");
  load->setIcon(qSlicerAstroTheme::instance()->icon("crop", "on-accent"));
  load->setToolTip(tr("Load only the chosen part (only these voxels are read from the file)"));
  QObject::connect(whole, SIGNAL(clicked()), this, SLOT(onWholeClicked()));
  QObject::connect(load, SIGNAL(clicked()), this, SLOT(onPartClicked()));
  buttons->addWidget(whole);
  buttons->addWidget(load);
  this->contentLayout()->addLayout(buttons);
  this->contentLayout()->addStretch(1);
  // closed without a choice (Cancel): cancelled
  QObject::connect(this, &qSlicerAstroPage::closed, this, [this]()
    {
    Q_D(qSlicerAstroSubCubePage);
    if (!d->Decided)
      {
      d->Choice = Cancelled;
      d->Decided = true;
      emit this->chosen(Cancelled);
      }
    });
}

//-----------------------------------------------------------------------------
qSlicerAstroSubCubePage::~qSlicerAstroSubCubePage() = default;

//-----------------------------------------------------------------------------
bool qSlicerAstroSubCubePage::setFile(const QString& fileName, int hduNumber)
{
  Q_D(qSlicerAstroSubCubePage);
  d->FileName = fileName;
  d->Decided = false;
  d->Choice = Cancelled;
  d->Title->setText(tr("Which part of %1 to load?").arg(QFileInfo(fileName).fileName()));
  this->setSubtitle(QFileInfo(fileName).fileName());
  return d->Part->setFile(fileName, hduNumber);
}

//-----------------------------------------------------------------------------
int qSlicerAstroSubCubePage::hduNumber() const
{
  Q_D(const qSlicerAstroSubCubePage);
  return d->Part->hduNumber();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSubCubePage::setSubExtent(int i0, int i1, int j0, int j1, int k0, int k1)
{
  Q_D(qSlicerAstroSubCubePage);
  d->Part->setSubExtent(i0, i1, j0, j1, k0, k1);
}

//-----------------------------------------------------------------------------
QList<int> qSlicerAstroSubCubePage::subExtent() const
{
  Q_D(const qSlicerAstroSubCubePage);
  return d->Part->subExtent();
}

//-----------------------------------------------------------------------------
double qSlicerAstroSubCubePage::wholeBytes() const
{
  Q_D(const qSlicerAstroSubCubePage);
  return d->Part->wholeBytes();
}

//-----------------------------------------------------------------------------
double qSlicerAstroSubCubePage::subCubeBytes() const
{
  Q_D(const qSlicerAstroSubCubePage);
  return d->Part->subCubeBytes();
}

//-----------------------------------------------------------------------------
int qSlicerAstroSubCubePage::choice() const
{
  Q_D(const qSlicerAstroSubCubePage);
  return d->Choice;
}

//-----------------------------------------------------------------------------
void qSlicerAstroSubCubePage::onWholeClicked()
{
  Q_D(qSlicerAstroSubCubePage);
  d->Choice = WholeData;
  d->Decided = true;
  this->closePage();
  emit this->chosen(WholeData);
}

//-----------------------------------------------------------------------------
void qSlicerAstroSubCubePage::onPartClicked()
{
  Q_D(qSlicerAstroSubCubePage);
  d->Choice = SubCube;
  d->Decided = true;
  this->closePage();
  emit this->chosen(SubCube);
}

//-----------------------------------------------------------------------------
double qSlicerAstroSubCubePage::physicalMemory()
{
  vtksys::SystemInformation information;
  information.RunMemoryCheck();
  // MiB
  return static_cast<double>(information.GetTotalPhysicalMemory()) * 1024. * 1024.;
}

//-----------------------------------------------------------------------------
double qSlicerAstroSubCubePage::dataBytes(const QString& fileName, int hduNumber)
{
  int dimensions[3] = {1, 1, 1};
  int bytesPerVoxel = 4;
  if (!vtkSlicerAstroVolumeLogic::GetFITSDataDescription(fileName.toUtf8().constData(), hduNumber, dimensions,
                                                         &bytesPerVoxel, nullptr, nullptr))
    {
    return 0.;
    }
  return static_cast<double>(dimensions[0]) * dimensions[1] * dimensions[2] * bytesPerVoxel;
}

//-----------------------------------------------------------------------------
int qSlicerAstroSubCubePage::ask(const QString& fileName, int* hduNumber, QWidget* parent, int subExtent[6])
{
  // the page in place of the views (no dialog), waiting for the choice
  QScopedPointer<qSlicerAstroSubCubePage> page(new qSlicerAstroSubCubePage());
  if (!page->setFile(fileName, hduNumber ? *hduNumber : 0))
    {
    return WholeData;
    }
  QEventLoop loop;
  QObject::connect(page.data(), &qSlicerAstroSubCubePage::chosen, &loop, &QEventLoop::quit);
  page->showIn(parent);
  loop.exec();
  const int choice = page->choice();
  if (choice != Cancelled)
    {
    const QList<int> extent = page->subExtent();
    for (int index = 0; index < 6 && subExtent; index++)
      {
      subExtent[index] = extent[index];
      }
    if (hduNumber)
      {
      *hduNumber = page->hduNumber();
      }
    }
  return choice;
}

//-----------------------------------------------------------------------------
vtkMRMLNode* qSlicerAstroSubCubePage::load()
{
  Q_D(qSlicerAstroSubCubePage);
  qSlicerCoreApplication* app = qSlicerCoreApplication::application();
  if (d->FileName.isEmpty() || d->Choice == Cancelled || !app || !app->coreIOManager())
    {
    return nullptr;
    }
  // (the part even when it covers the whole data: chosen here)
  qSlicerIO::IOProperties properties = d->Part->loadProperties(d->Choice == WholeData);
  if (d->Choice == SubCube && !properties.contains("subExtent"))
    {
    QVariantList extent;
    for (int value : d->Part->subExtent())
      {
      extent << value;
      }
    properties["subExtent"] = extent;
    properties.remove("askLargeData");
    }
  vtkNew<vtkCollection> loaded;
  if (!app->coreIOManager()->loadNodes("AstroVolumeFile", properties, loaded))
    {
    return nullptr;
    }
  vtkMRMLNode* node = vtkMRMLNode::SafeDownCast(loaded->GetItemAsObject(0));
  vtkMRMLSelectionNode* selection = app->applicationLogic() ? app->applicationLogic()->GetSelectionNode() : nullptr;
  if (node && selection)
    {
    selection->SetActiveVolumeID(node->GetID());
    }
  return node;
}

//-----------------------------------------------------------------------------
void qSlicerAstroSubCubePage::imageExtensions(const QString& fileName, QList<int>& numbers, QStringList& texts)
{
  struct CachedExtensions
    {
    QDateTime Modified;
    QList<int> Numbers;
    QStringList Texts;
    };
  static QHash<QString, CachedExtensions> cache;
  const QDateTime modified = QFileInfo(fileName).lastModified();
  if (!cache.contains(fileName) || cache[fileName].Modified != modified)
    {
    vtkNew<vtkIntArray> hdus;
    vtkNew<vtkStringArray> names;
    vtkNew<vtkStringArray> descriptions;
    vtkFITSReader::GetImageHDUs(fileName.toUtf8().constData(), hdus, names, descriptions);
    CachedExtensions entry;
    entry.Modified = modified;
    for (vtkIdType index = 0; index < hdus->GetNumberOfValues(); index++)
      {
      entry.Numbers << hdus->GetValue(index);
      // "134 x 70 x 83 · JY/BEAM" written as the facts: "134×70×83 · Jy/beam"
      QStringList parts = QString::fromStdString(descriptions->GetValue(index)).split(" · ");
      parts[0].replace(" x ", QString::fromUtf8("×"));
      if (parts.size() > 1)
        {
        parts[1] = qSlicerAstroTheme::displayUnit(parts[1]);
        }
      parts.prepend(QString::fromStdString(names->GetValue(index)));
      entry.Texts << parts.join(" · ");
      }
    cache.insert(fileName, entry);
    }
  numbers = cache[fileName].Numbers;
  texts = cache[fileName].Texts;
}
