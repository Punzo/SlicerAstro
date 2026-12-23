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

#ifndef __qSlicerAstroVolumeModuleWidgetsPythonQtDecorators_h
#define __qSlicerAstroVolumeModuleWidgetsPythonQtDecorators_h

// PythonQt includes
#include <PythonQt.h>

// AstroVolume includes
#include "qSlicerAstroSettingsPage.h"

class vtkSlicerAstroVolumeLogic;

// The static functions of the classes of the library for Python. PythonQt
// calls the slots and the Q_INVOKABLE functions of a QObject with an
// instance only (the meta-object of Qt does not say which ones are static);
// it calls a slot static_<class>_<function> of a decorator as a function of
// the class: slicer.qSlicerAstroSettingsPage.gpuMemoryMegabytes().
// CTK (ctkMacroBuildLibWrapper) finds this header by its name and calls
// initqSlicerAstroVolumeModuleWidgetsPythonQtDecorators when the Python
// module of the library is loaded.
class qSlicerAstroVolumeModuleWidgetsPythonQtDecorators : public QObject
{
  Q_OBJECT

public slots:

  //----------------------------------------------------------------------------
  // qSlicerAstroSettingsPage: static methods

  void static_qSlicerAstroSettingsPage_applySettings(vtkSlicerAstroVolumeLogic* logic = nullptr)
  {
    qSlicerAstroSettingsPage::applySettings(logic);
  }

  qSlicerAstroSettingsPage* static_qSlicerAstroSettingsPage_showSettings(QWidget* parent = nullptr)
  {
    return qSlicerAstroSettingsPage::showSettings(parent);
  }

  bool static_qSlicerAstroSettingsPage_wcsAxes2D()
    {
    return qSlicerAstroSettingsPage::wcsAxes2D();
    }
  bool static_qSlicerAstroSettingsPage_wcsAxes3D()
    {
    return qSlicerAstroSettingsPage::wcsAxes3D();
    }
  bool static_qSlicerAstroSettingsPage_saveCompressed()
  {
    return qSlicerAstroSettingsPage::saveCompressed();
  }

  int static_qSlicerAstroSettingsPage_volumeRenderingQuality()
  {
    return qSlicerAstroSettingsPage::volumeRenderingQuality();
  }

  QString static_qSlicerAstroSettingsPage_volumeRenderingMethod()
  {
    return qSlicerAstroSettingsPage::volumeRenderingMethod();
  }

  QString static_qSlicerAstroSettingsPage_openGLRenderer()
  {
    return qSlicerAstroSettingsPage::openGLRenderer();
  }

  bool static_qSlicerAstroSettingsPage_interpretsShaders(const QString& renderer)
  {
    return qSlicerAstroSettingsPage::interpretsShaders(renderer);
  }

  double static_qSlicerAstroSettingsPage_autoShow3DMaximumMegabytes()
  {
    return qSlicerAstroSettingsPage::autoShow3DMaximumMegabytes();
  }

  double static_qSlicerAstroSettingsPage_gpuMemoryMegabytes()
  {
    return qSlicerAstroSettingsPage::gpuMemoryMegabytes();
  }

  double static_qSlicerAstroSettingsPage_reportedGPUMemoryMegabytes()
  {
    return qSlicerAstroSettingsPage::reportedGPUMemoryMegabytes();
  }

  QString static_qSlicerAstroSettingsPage_automaticGPUMemoryText()
  {
    return qSlicerAstroSettingsPage::automaticGPUMemoryText();
  }

  double static_qSlicerAstroSettingsPage_largeDataPercent()
  {
    return qSlicerAstroSettingsPage::largeDataPercent();
  }

  QString static_qSlicerAstroSettingsPage_scenesDirectory()
  {
    return qSlicerAstroSettingsPage::scenesDirectory();
  }

  QString static_qSlicerAstroSettingsPage_voDirectory()
  {
    return qSlicerAstroSettingsPage::voDirectory();
  }

  double static_qSlicerAstroSettingsPage_voMaximumGigabytes()
  {
    return qSlicerAstroSettingsPage::voMaximumGigabytes();
  }

  int static_qSlicerAstroSettingsPage_voWorkers()
  {
    return qSlicerAstroSettingsPage::voWorkers();
  }

  QString static_qSlicerAstroSettingsPage_virtualRealityBackend()
  {
    return qSlicerAstroSettingsPage::virtualRealityBackend();
  }

  bool static_qSlicerAstroSettingsPage_virtualRealityHandGestures()
  {
    return qSlicerAstroSettingsPage::virtualRealityHandGestures();
  }

  bool static_qSlicerAstroSettingsPage_virtualRealityPassthrough()
  {
    return qSlicerAstroSettingsPage::virtualRealityPassthrough();
  }

  bool static_qSlicerAstroSettingsPage_virtualRealityHints()
  {
    return qSlicerAstroSettingsPage::virtualRealityHints();
  }

  bool static_qSlicerAstroSettingsPage_virtualRealityMusic()
  {
    return qSlicerAstroSettingsPage::virtualRealityMusic();
  }
};

//-----------------------------------------------------------------------------
void initqSlicerAstroVolumeModuleWidgetsPythonQtDecorators()
{
  PythonQt::self()->addDecorators(new qSlicerAstroVolumeModuleWidgetsPythonQtDecorators);
}

#endif
