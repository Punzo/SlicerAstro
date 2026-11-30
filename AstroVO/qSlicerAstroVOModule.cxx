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
#include <qSlicerApplication.h>
#include <qSlicerCoreApplication.h>

// AstroVolume includes
#include <qSlicerAstroTheme.h>

#include "qSlicerAstroVOBrowser.h"
#include "qSlicerAstroVOModule.h"
#include "qSlicerAstroVOSamp.h"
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
            "provenance. The searches and the retrieved data are kept in the VO folder (settings of SlicerAstro). "
            "SAMP connects SlicerAstro with TOPCAT, Aladin, DS9, CARTA and the other applications of the Virtual "
            "Observatory: they send cubes, images, tables of sources and positions to the scene, and the scene "
            "sends its data, tables, points and the crosshair position to them.");
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVOModule::acknowledgementText() const
{
  return tr("The protocols of the International Virtual Observatory Alliance (IVOA) are spoken with pyvo and "
            "astropy (also SAMP, pyvo.samp). Pictures of the sky at the positions of the results: hips2fits of the CDS (Strasbourg) with "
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
  // SAMP: connected when a hub runs (TOPCAT, Aladin...), with the window of
  // the application only
  qSlicerApplication* app = qSlicerApplication::application();
  if (app)
    {
    QObject::connect(app, &qSlicerApplication::startupCompleted, this, []()
      {
      qSlicerApplication* application = qSlicerApplication::application();
      if (application && application->mainWindow())
        {
        qSlicerAstroVOSamp::instance();
        }
      });
    }
}

//-----------------------------------------------------------------------------
qSlicerAstroVOBrowser* qSlicerAstroVOModule::browser() const
{
  return qSlicerAstroVOBrowser::instance();
}

//-----------------------------------------------------------------------------
qSlicerAstroVOSamp* qSlicerAstroVOModule::samp() const
{
  return qSlicerAstroVOSamp::instance();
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
