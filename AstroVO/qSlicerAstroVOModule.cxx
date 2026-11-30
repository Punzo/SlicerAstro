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
#include <QFileInfo>
#include <QIcon>

// Slicer includes
#include <qSlicerCoreApplication.h>

// AstroVolume includes
#include <qSlicerAstroTheme.h>

#include "qSlicerAstroVOBrowser.h"
#include "qSlicerAstroVOModule.h"
#include "qSlicerAstroVOModuleWidget.h"

//-----------------------------------------------------------------------------
qSlicerAstroVOModule::qSlicerAstroVOModule(QObject* parent)
  : Superclass(parent)
{
}

//-----------------------------------------------------------------------------
qSlicerAstroVOModule::~qSlicerAstroVOModule() = default;

//-----------------------------------------------------------------------------
QString qSlicerAstroVOModule::helpText() const
{
  return tr("Sky search: data of the Virtual Observatory archives (IVOA ObsCore tables of TAP services: CADC, "
            "CASDA, ALMA, ESO and more) around an object or a position, with filters on the type of data and on the "
            "spectral range (e.g. the HI line at a range of velocities). The products of the results (DataLink) are "
            "downloaded, whole or as cutouts (SODA), into the VO folder and imported into the scene with their "
            "provenance. The searches and the retrieved data are kept in the VO folder (settings of SlicerAstro).");
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVOModule::acknowledgementText() const
{
  return tr("The protocols of the International Virtual Observatory Alliance (IVOA) are spoken with pyvo and "
            "astropy. Pictures of the sky at the positions of the results: hips2fits of the CDS (Strasbourg) with "
            "the DSS2 colour survey; names resolved by Sesame (CDS) and NED.");
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroVOModule::contributors() const
{
  return QStringList() << QString("Davide Punzo (Kapteyn Astronomical Institute)");
}

//-----------------------------------------------------------------------------
QIcon qSlicerAstroVOModule::icon() const
{
  return QIcon(":/Icons/AstroVO.png");
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroVOModule::categories() const
{
  return QStringList() << "Astronomy";
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroVOModule::dependencies() const
{
  return QStringList() << "AstroVolume";
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVOModule::pythonPath() const
{
  // AstroVOLib is installed with the scripted modules, next to the folder of
  // the loadable modules (lib/Slicer-X.Y/qt-loadable-modules[/<config>])
  const QDir modules = QFileInfo(this->path()).absoluteDir();
  const QStringList candidates = {"../qt-scripted-modules", "../../qt-scripted-modules"};
  for (const QString& candidate : candidates)
    {
    const QString folder = QDir::cleanPath(modules.absoluteFilePath(candidate));
    if (QFileInfo::exists(QDir(folder).absoluteFilePath("AstroVOLib/worker.py")) ||
        QFileInfo::exists(QDir(folder).absoluteFilePath("AstroVOLib/worker.pyc")))
      {
      return folder;
      }
    }
  return QDir::cleanPath(modules.absoluteFilePath("../qt-scripted-modules"));
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOModule::setup()
{
  this->Superclass::setup();
  qSlicerAstroVOBrowser::setPythonPath(this->pythonPath());
}

//-----------------------------------------------------------------------------
qSlicerAstroVOBrowser* qSlicerAstroVOModule::browser() const
{
  return qSlicerAstroVOBrowser::instance();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOModule::showBrowser()
{
  qSlicerAstroVOBrowser::instance()->showBrowser();
}

//-----------------------------------------------------------------------------
qSlicerAbstractModuleRepresentation* qSlicerAstroVOModule::createWidgetRepresentation()
{
  return new qSlicerAstroVOModuleWidget;
}

//-----------------------------------------------------------------------------
vtkMRMLAbstractLogic* qSlicerAstroVOModule::createLogic()
{
  return nullptr;
}
