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

#ifndef __qSlicerAstroPVDiagramModule_h
#define __qSlicerAstroPVDiagramModule_h

// SlicerQt includes
#include "qSlicerLoadableModule.h"

#include "qSlicerAstroPVDiagramModuleExport.h"

class qSlicerAstroPVDiagramModulePrivate;

/// \ingroup SlicerAstro_QtModules_AstroPVDiagram
class Q_SLICERASTRO_QTMODULES_ASTROPVDIAGRAM_EXPORT qSlicerAstroPVDiagramModule :
  public qSlicerLoadableModule
{
  Q_OBJECT
  Q_PLUGIN_METADATA(IID "org.slicer.modules.loadable.qSlicerLoadableModule/1.0");
  Q_INTERFACES(qSlicerLoadableModule);

public:

  typedef qSlicerLoadableModule Superclass;
  explicit qSlicerAstroPVDiagramModule(QObject *parent=0);
  ~qSlicerAstroPVDiagramModule() override;

  qSlicerGetTitleMacro(QTMODULE_TITLE);

  /// Help to use the module
  QString helpText() const override;

  /// Return acknowledgments
  QString acknowledgementText() const override;

  /// Return the authors of the module
  QStringList contributors() const override;

  /// Return module dependencies
  QStringList dependencies() const override;

  /// Return a custom icon for the module
  QIcon icon() const override;

  /// Return the categories for the module
  QStringList categories() const override;

  /// Define associated node types
  QStringList associatedNodeTypes() const override;

protected:
  /// Initialize the module. Register the volumes reader/writer
  void setup() override;

  /// Create and return the widget representation associated to this module
  qSlicerAbstractModuleRepresentation * createWidgetRepresentation() override;

  /// Create and return the logic associated to this module
  vtkMRMLAbstractLogic* createLogic() override;

protected:
  QScopedPointer<qSlicerAstroPVDiagramModulePrivate> d_ptr;

private:
  Q_DECLARE_PRIVATE(qSlicerAstroPVDiagramModule);
  Q_DISABLE_COPY(qSlicerAstroPVDiagramModule);

};

#endif
