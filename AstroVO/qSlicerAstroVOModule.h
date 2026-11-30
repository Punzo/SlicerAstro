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

#ifndef __qSlicerAstroVOModule_h
#define __qSlicerAstroVOModule_h

// Slicer includes
#include "qSlicerLoadableModule.h"

#include "qSlicerAstroVOModuleExport.h"

class qSlicerAstroVOBrowser;
class qSlicerAstroVOSamp;

/// \ingroup SlicerAstro_QtModules_AstroVO
/// Sky search (Virtual Observatory): the module opens the sky browser
/// (qSlicerAstroVOBrowser), a window of its own. From Python:
/// slicer.modules.astrovo.showBrowser() or .browser(); SAMP with the other
/// applications of the Virtual Observatory: .samp().
class Q_SLICERASTRO_QTMODULES_ASTROVO_EXPORT qSlicerAstroVOModule : public qSlicerLoadableModule
{
  Q_OBJECT
  Q_PLUGIN_METADATA(IID "org.slicer.modules.loadable.qSlicerLoadableModule/1.0");
  Q_INTERFACES(qSlicerLoadableModule);

public:
  typedef qSlicerLoadableModule Superclass;
  explicit qSlicerAstroVOModule(QObject* parent = nullptr);
  ~qSlicerAstroVOModule() override;

  qSlicerGetTitleMacro(QTMODULE_TITLE);

  QString helpText() const override;
  QString acknowledgementText() const override;
  QStringList contributors() const override;
  QStringList dependencies() const override;
  QIcon icon() const override;
  QStringList categories() const override;

  /// The sky browser (created on first use)
  Q_INVOKABLE qSlicerAstroVOBrowser* browser() const;
  /// The SAMP client (TOPCAT, Aladin, DS9...: connection, messages)
  Q_INVOKABLE qSlicerAstroVOSamp* samp() const;
  /// Folder of the AstroVOLib package (the worker processes)
  Q_INVOKABLE QString pythonPath() const;

public slots:
  /// Show the sky browser
  void showBrowser();

protected:
  void setup() override;
  qSlicerAbstractModuleRepresentation* createWidgetRepresentation() override;
  vtkMRMLAbstractLogic* createLogic() override;

private:
  Q_DISABLE_COPY(qSlicerAstroVOModule);
};

#endif
