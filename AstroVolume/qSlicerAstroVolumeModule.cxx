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
#include <QActionGroup>
#include <QApplication>
#include <QGuiApplication>

// VTK includes
#include <vtkRenderingOpenGLConfigure.h>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLayout>
#include <QtPlugin>
#include <QSettings>
#include <QThread>
#include <QStringList>
#include <QMainWindow>
#include <QMenu>
#include <QMessageBox>

//VTK includes
#include <vtkCallbackCommand.h>
#include <vtkCollection.h>
#include <vtkNew.h>
#include <vtkObjectFactory.h>
#include <vtkLookupTable.h>
#include <vtkMRMLMarkupsDisplayNode.h>
#include <vtkMRMLScene.h>
#include <vtkSmartPointer.h>

//CTK includes
#include <ctkCollapsibleButton.h>
#include <ctkSettingsDialog.h>

// Slicer includes
#include <vtkSlicerConfigure.h>
#include <vtkSlicerVolumesLogic.h>
#include <vtkSlicerUnitsLogic.h>
#include <vtkSlicerTerminologiesModuleLogic.h>
#include <vtkSlicerVolumeRenderingLogic.h>

// SlicerQt includes
#include <qMRMLLayoutManager.h>
#include <qMRMLThreeDViewControllerWidget.h>
#include <qMRMLThreeDView.h>
#include <qMRMLThreeDWidget.h>
#include <qMRMLLayoutManager_p.h>
#include <qMRMLVolumePropertyNodeWidget.h>
#include <qMRMLSliceWidget.h>
#include <qMRMLSliceView.h>
#include <qMRMLVolumeThresholdWidget.h>
#include <qSlicerAbstractModuleFactoryManager.h>
#include <qSlicerApplication.h>
#include <qSlicerCoreApplication.h>
#include <qSlicerIOManager.h>
#include <qSlicerLayoutManager.h>
#include <qSlicerModuleFactoryManager.h>
#include <qSlicerModuleManager.h>
#include <qSlicerNodeWriter.h>
#include <qSlicerPresetComboBox.h>
#include <qSlicerScriptedLoadableModuleWidget.h>
#include <qSlicerUtils.h>
#include <qSlicerAbstractModuleWidget.h>
#include <qSlicerVolumeRenderingPresetComboBox.h>
#include <vtkSlicerVersionConfigure.h> // For Slicer_VERSION_MAJOR, Slicer_VERSION_MINOR

// AstroVolume Logic includes
#include <vtkSlicerAstroVolumeLogic.h>
#include <vtkMRMLAstroFileWrite.h>
#include <vtkMRMLAstroTerminology.h>

// AstroVolume QtModule includes
#include <qSlicerAstroVolumeLayoutSliceViewFactory.h>
#include <qSlicerAstroVolumeModule.h>
#include "qSlicerAstroMouseMoveCompressor.h"
#include <qSlicerAstroSettingsPage.h>
#include <qSlicerAstroTheme.h>
#include <qSlicerAstroBackgroundRunner.h>
#include <qSlicerAstroFileLoader.h>
#include <qSlicerAstroSubCubePage.h>
#include <qSlicerAstroVolumeModuleWidget.h>
#include <qSlicerAstroPackageReader.h>
#include <qSlicerAstroSegmentationReader.h>
#include <qSlicerAstroVolumeReader.h>

// AstroVolume MRMLDM includes
#include <vtkMRMLAstroTwoDAxesDisplayableManager.h>
#include <vtkMRMLAstroBeam3DDisplayableManager.h>
#include <vtkMRMLAstroThreeDAxesDisplayableManager.h>
#include <vtkMRMLAstroColorBarDisplayableManager.h>
#include <vtkMRMLAstroBeamDisplayableManager.h>
#include "qSlicerAstroAxes3DButton.h"
#include "qSlicerAstroColorBarButton.h"
#include "qSlicerAstroBeam3DButton.h"
#include "qSlicerAstroFigureButton.h"

// Segment editor effects includes
#include "qMRMLSegmentEditorWidget.h"
#include "qSlicerSegmentEditorEffectFactory.h"
#include "qSlicerSegmentEditorAstroCloudLassoEffect.h"

// MRML includes
#include <vtkMRMLApplicationLogic.h>
#include <vtkMRMLCameraNode.h>
#include <vtkMRMLColorTableNode.h>
#include <vtkMRMLPlotChartNode.h>
#include <vtkMRMLProceduralColorNode.h>
#include <vtkMRMLLayoutLogic.h>
#include <vtkMRMLLayoutNode.h>
#include <vtkMRMLScene.h>
#include <vtkMRMLSelectionNode.h>
#include <vtkMRMLSliceLogic.h>
#include <vtkMRMLSliceNode.h>
#include <vtkMRMLSliceViewDisplayableManagerFactory.h>
#include <vtkMRMLThreeDViewDisplayableManagerFactory.h>
#include <vtkMRMLUnitNode.h>
#include <vtkMRMLViewNode.h>

// DisplayableManager initialization
#include <vtkAutoInit.h>
#include <functional>
VTK_MODULE_INIT(vtkSlicerAstroVolumeModuleMRMLDisplayableManager)


#include <QDebug>

#if defined(SLICERASTRO_HAS_X11)
#include <X11/Xlib.h>
#include <cstdlib>
// Xlib macros that clash with Qt and VTK names
#undef None
#undef Bool
#undef Status
#undef Success
#undef CursorShape
#undef KeyPress
#undef KeyRelease
#undef FocusIn
#undef FocusOut
#undef FontChange
#undef Expose
#undef Unsorted
#endif

#if defined(SLICERASTRO_HAS_X11)
//-----------------------------------------------------------------------------
namespace
{
/// X error handler: VTK 9.6 creates a render window with
/// vtkOpenGLRenderWindow::New() (e.g. for every plot view, vtkContextView),
/// which probes GLX with an offscreen X window. On some X servers (Xvfb,
/// XWayland with the NVIDIA driver) glXMakeCurrent of the probe fails with
/// BadAccess and the default handler of Xlib exits Slicer. This error is
/// ignored. VTK may still accept the probe window when another context is
/// current (its OpenGL calls then reach that context): the OpenGL smoothing
/// filters therefore create their own EGL window when they can
/// (vtkAstroOpenGLImageAlgorithmHelper). The other errors go to the
/// previous handler.
XErrorHandler PreviousXErrorHandler = nullptr;
int GLXMajorOpcode = -1;
const int X_GLXMakeCurrentRequest = 5;

int SlicerAstroXErrorHandler(Display* display, XErrorEvent* event)
{
  if (event && GLXMajorOpcode > 0 && event->error_code == BadAccess &&
      event->request_code == GLXMajorOpcode && event->minor_code == X_GLXMakeCurrentRequest)
    {
    static bool reported = false;
    if (!reported)
      {
      reported = true;
      qWarning() << "SlicerAstro: glXMakeCurrent failed (BadAccess) in the OpenGL probe of VTK;"
                    " the error is ignored.";
      }
    return 0;
    }
  return PreviousXErrorHandler ? PreviousXErrorHandler(display, event) : 0;
}

void InstallXErrorHandler()
{
  static bool installed = false;
  if (installed || !std::getenv("DISPLAY"))
    {
    return;
    }
  installed = true;
  // the GLX opcode is the same for all the connections to the X server
  Display* display = XOpenDisplay(nullptr);
  if (!display)
    {
    return;
    }
  int firstEvent = 0, firstError = 0;
  if (!XQueryExtension(display, "GLX", &GLXMajorOpcode, &firstEvent, &firstError))
    {
    GLXMajorOpcode = -1;
    }
  XCloseDisplay(display);
  if (GLXMajorOpcode > 0)
    {
    PreviousXErrorHandler = XSetErrorHandler(SlicerAstroXErrorHandler);
    }
}
} // end of anonymous namespace
#endif

//-----------------------------------------------------------------------------
namespace
{
/// Hide the Scissors effect in the Segment Editor widgets (the Cloud Lasso
/// effect is a Scissors effect for astronomical data). The other effects are
/// shown in their order, including the ones registered later.
// The toggles of the coordinate axes, of the 3D resolution element and of the
// colour bar and the camera button in the bar of the 3D view controllers of Slicer (also of the 3D views created later
// by a change of layout); the AstroWorkbench adds the same widgets to its 3D
// view bars
void AddThreeDViewButtons(qMRMLLayoutManager* layoutManager)
{
  if (!layoutManager)
    {
    return;
    }
  for (int index = 0; index < layoutManager->threeDViewCount(); index++)
    {
    qMRMLThreeDWidget* widget = layoutManager->threeDWidget(index);
    qMRMLThreeDViewControllerWidget* controller = widget ? widget->threeDController() : nullptr;
    if (!controller || !controller->barLayout() || controller->findChild<qSlicerAstroBeam3DButton*>())
      {
      continue;
      }
    qSlicerAstroBeam3DButton* button = new qSlicerAstroBeam3DButton(controller->barWidget());
    button->setMRMLViewNode(widget->mrmlViewNode());
    qSlicerAstroAxes3DButton* axesButton = new qSlicerAstroAxes3DButton(controller->barWidget());
    axesButton->setMRMLViewNode(widget->mrmlViewNode());
    qSlicerAstroColorBarButton* colorBarButton = new qSlicerAstroColorBarButton(controller->barWidget());
    colorBarButton->setMRMLViewNode(widget->mrmlViewNode());
    qSlicerAstroFigureButton* figureButton = new qSlicerAstroFigureButton(controller->barWidget());
    figureButton->setView(widget->threeDView());
    controller->barLayout()->addWidget(axesButton);
    controller->barLayout()->addWidget(button);
    controller->barLayout()->addWidget(colorBarButton);
    controller->barLayout()->addWidget(figureButton);
    }
}

void HideScissorsEffect()
{
  for (QWidget* widget : QApplication::allWidgets())
    {
    qMRMLSegmentEditorWidget* editor = qobject_cast<qMRMLSegmentEditorWidget*>(widget);
    if (!editor)
      {
      continue;
      }
    const QStringList available = editor->availableEffectNames();
    // an editor of SlicerAstro may hide more effects (property
    // astroHiddenEffects, e.g. the editor of the Masks section)
    QStringList hidden = editor->property("astroHiddenEffects").toStringList();
    hidden << "Scissors";
    QStringList order;
    for (const QString& name : editor->effectNameOrder())
      {
      if (available.contains(name) && !hidden.contains(name))
        {
        order << name;
        }
      }
    for (const QString& name : available)
      {
      if (!order.contains(name) && !hidden.contains(name))
        {
        order << name;
        }
      }
    if (order != editor->effectNameOrder() || editor->unorderedEffectsVisible())
      {
      editor->setEffectNameOrder(order);
      editor->setUnorderedEffectsVisible(false);
      }
    }
}
}

//-----------------------------------------------------------------------------
/// \ingroup SlicerAstro_QtModules_AstroVolume
class qSlicerAstroVolumeModulePrivate
{
  Q_DECLARE_PUBLIC(qSlicerAstroVolumeModule);
protected:
  qSlicerAstroVolumeModule* const q_ptr;

public:
  qSlicerApplication* app;
  qSlicerAbstractCoreModule *volumeRendering;
  qSlicerAstroMouseMoveCompressor* mouseMoveCompressor{nullptr};

  qSlicerAstroVolumeModulePrivate(qSlicerAstroVolumeModule& object);
  virtual ~qSlicerAstroVolumeModulePrivate();
};

//-----------------------------------------------------------------------------
qSlicerAstroVolumeModulePrivate::qSlicerAstroVolumeModulePrivate(
  qSlicerAstroVolumeModule& object)
  : q_ptr(&object)
{
  this->app = 0;
  this->volumeRendering = 0;
}

//-----------------------------------------------------------------------------
qSlicerAstroVolumeModulePrivate::~qSlicerAstroVolumeModulePrivate()
{
}

//-----------------------------------------------------------------------------
qSlicerAstroVolumeModule::qSlicerAstroVolumeModule(QObject* _parent)
  : Superclass(_parent)
  , d_ptr(new qSlicerAstroVolumeModulePrivate(*this))
{
}

//-----------------------------------------------------------------------------
qSlicerAstroVolumeModule::~qSlicerAstroVolumeModule()
{
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVolumeModule::helpText()const
{
  return "The AstroVolume Module loads and adjusts display parameters of astronomical datasets (FITS file).";
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVolumeModule::acknowledgementText()const
{
  QString acknowledgement = QString(
    "This module was developed by Davide Punzo. <br>"
    "This work was supported by ERC grant nr. 291531 and the Slicer "
    "Community. See <a href=\"http://www.slicer.org\">http://www.slicer.org"
    "</a> for details.<br>"
    "Special thanks to Steve Pieper (Isomics) and Andras Lasso (PerkLab, Queen's).<br>"
    "This module uses the following C libraries: <br>"
    "cfitsio: https://heasarc.gsfc.nasa.gov/fitsio/fitsio.html <br>"
    "wcslib: http://www.atnf.csiro.au/people/mcalabre/WCS/");
  return acknowledgement;
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroVolumeModule::contributors()const
{
  QStringList moduleContributors;
  moduleContributors << QString("Davide Punzo (Kapteyn Astronomical Institute)");
  moduleContributors << QString("Thijs van der Hulst (Kapteyn Astronomical Institute)");
  moduleContributors << QString("Jos Roerdink (Johann Bernoulli Institute)");
  moduleContributors << QString("Jean-Christophe Fillion-Robin (Kitware).");
  return moduleContributors;
}

//-----------------------------------------------------------------------------
QIcon qSlicerAstroVolumeModule::icon()const
{
  return QIcon(":/Icons/AstroVolume.png");
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroVolumeModule::categories() const
{
  return QStringList() << "Astronomy" << "";
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroVolumeModule::dependencies() const
{
  // Markups first: its scene setup reads the markups defaults of the
  // settings, then applyMarkupsColors sets the SlicerAstro colours
  return QStringList() << "Data" << "Volumes" << "VolumeRendering" << "Segmentations" << "SegmentEditor"
                       << "Terminologies" << "Markups";
}

//-----------------------------------------------------------------------------
void qSlicerAstroVolumeModule::setMouseMoveCompression(bool enabled)
{
  Q_D(qSlicerAstroVolumeModule);
  if (d->mouseMoveCompressor)
    {
    d->mouseMoveCompressor->setCompressMoves(enabled);
    }
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVolumeModule::mouseMoveCompression()const
{
  Q_D(const qSlicerAstroVolumeModule);
  return d->mouseMoveCompressor && d->mouseMoveCompressor->compressMoves();
}

//-----------------------------------------------------------------------------
int qSlicerAstroVolumeModule::compressedMouseMoves()const
{
  Q_D(const qSlicerAstroVolumeModule);
  return d->mouseMoveCompressor ? d->mouseMoveCompressor->compressedMoves() : 0;
}

//-----------------------------------------------------------------------------
int qSlicerAstroVolumeModule::droppedHoverMoves()const
{
  Q_D(const qSlicerAstroVolumeModule);
  return d->mouseMoveCompressor ? d->mouseMoveCompressor->droppedHoverMoves() : 0;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVolumeModule::setup()
{
  Q_D(qSlicerAstroVolumeModule);
  this->Superclass::setup();

#if defined(SLICERASTRO_HAS_X11)
  // plot views must not exit Slicer (see SlicerAstroXErrorHandler)
  InstallXErrorHandler();
#endif
#if defined(VTK_OPENGL_HAS_EGL)
  // On Wayland the views of Qt use EGL, not GLX: the render window that VTK
  // 9.6 probes at every vtkRenderWindow::New() (e.g. each new plot view) is
  // made with EGL instead of an offscreen GLX window, whose glXMakeCurrent
  // fails there and whose initialization then reads the OpenGL state of
  // another context ("Error in cache state" warnings). A choice of the user
  // (VTK_DEFAULT_OPENGL_WINDOW) is kept.
  if (QGuiApplication::platformName().startsWith("wayland") &&
      qEnvironmentVariableIsEmpty("VTK_DEFAULT_OPENGL_WINDOW"))
    {
    qputenv("VTK_DEFAULT_OPENGL_WINDOW", "vtkEGLRenderWindow");
    }
#endif

  d->app = qSlicerApplication::application();

  if(!d->app)
    {
    qCritical() << "qSlicerAstroVolumeModule::setup() : qSlicerApplication not found!";
    return;
    }

  // theme of the SlicerAstro panels (dark "Observatory", light "Daylight"):
  // created here (fonts registered, Python access through the application
  // property "SlicerAstroTheme"); the mode is chosen in View > SlicerAstro theme
  qSlicerAstroTheme* theme = qSlicerAstroTheme::instance();
  // default colours of new markups follow the theme (dark or light)
  QObject::connect(theme, &qSlicerAstroTheme::themeChanged, this, &qSlicerAstroVolumeModule::applyMarkupsColors);
  QMenu* viewMenu = d->app->mainWindow() ? d->app->mainWindow()->findChild<QMenu*>("ViewMenu") : nullptr;
  if (viewMenu && !viewMenu->findChild<QMenu*>("SlicerAstroThemeMenu"))
    {
    QMenu* themeMenu = viewMenu->addMenu(tr("SlicerAstro theme"));
    themeMenu->setObjectName("SlicerAstroThemeMenu");
    themeMenu->setToolTip(tr("Colours of the SlicerAstro panels and of the Workbench"));
    QActionGroup* group = new QActionGroup(themeMenu);
    const QStringList modes = QStringList() << "dark" << "light" << "system";
    const QStringList names = QStringList() << tr("Dark (Observatory)") << tr("Light (Daylight)")
                                            << tr("Follow Slicer");
    for (int i = 0; i < modes.size(); i++)
      {
      QAction* action = themeMenu->addAction(names[i]);
      action->setCheckable(true);
      action->setData(modes[i]);
      action->setChecked(theme->mode() == modes[i]);
      group->addAction(action);
      const QString mode = modes[i];
      QObject::connect(action, &QAction::triggered, theme, [theme, mode]() { theme->setMode(mode); });
      }
    QObject::connect(theme, &qSlicerAstroTheme::themeChanged, themeMenu, [theme, group]()
      {
      for (QAction* action : group->actions())
        {
        action->setChecked(action->data().toString() == theme->mode());
        }
      });
    }

  // smoothed surfaces in the 3D views by default (no wood-grain artifacts on
  // the surfaces of the presets): the setting of Slicer's Volume rendering
  // panel (applied by the panel to the views), switched on once; the choice
  // of the user afterwards is kept. The setting is saved here: the panel
  // already saved its default (off) when it was added to the settings dialog
  // (ctkSettingsPanel::reloadSettings: a check of a saved choice is always
  // true), and its change handler saves the value only when the panel has a
  // scene: without this, the later sessions could read off. (The flag of the first
  // version, saved without the setting, is not used: the default is applied
  // once more where it was lost.)
  const QString smoothingApplied = "SlicerAstro/DefaultSurfaceSmoothingSaved";
  QSettings* userSettings = d->app->userSettings();
  if (userSettings && d->app->settingsDialog() && !userSettings->value(smoothingApplied, false).toBool())
    {
    for (QWidget* panel : d->app->settingsDialog()->findChildren<QWidget*>())
      {
      if (panel->inherits("qSlicerVolumeRenderingSettingsPanel"))
        {
        panel->setProperty("defaultSurfaceSmoothing", true);
        userSettings->setValue("VolumeRendering/DefaultSurfaceSmoothing", true);
        userSettings->setValue(smoothingApplied, true);
        break;
        }
      }
    }

  // mouse moves of the views: no duplicated hover moves (Qt 6), compressed
  // where Qt does not compress them (Wayland)
  if (qApp && !d->mouseMoveCompressor)
    {
    d->mouseMoveCompressor = new qSlicerAstroMouseMoveCompressor(this);
    d->mouseMoveCompressor->setCompressMoves(qSlicerAstroMouseMoveCompressor::isNeeded());
    qApp->installEventFilter(d->mouseMoveCompressor);
    }

  // Register the IO module for loading AstroVolumes as a variant of fits files
  if(!d->app->mrmlScene())
    {
    qCritical() << "qSlicerAstroVolumeModule::setup() : mrmlScene not preset.";
    return;
    }

  this->setMRMLScene(d->app->mrmlScene());

  // Get Volumes logic
  qSlicerAbstractCoreModule* volumes = d->app->moduleManager()->module("Volumes");
  if (!volumes)
    {
    qCritical() << "qSlicerAstroVolumeModule::setup() : Volumes module not found!";
    return;
    }

  vtkSlicerVolumesLogic* volumesLogic =
    vtkSlicerVolumesLogic::SafeDownCast(volumes->logic());
  vtkSlicerAstroVolumeLogic* logic =
    vtkSlicerAstroVolumeLogic::SafeDownCast(this->logic());
  if (!volumesLogic || !logic)
    {
    qCritical() << "qSlicerAstroVolumeModule::setup() : logics not found!";
    return;
    }

  // Scenes of SlicerAstro < 2.0 are not compatible: the user is told (the
  // message is also in the error log)
  vtkNew<vtkCallbackCommand> incompatibleSceneCallback;
  incompatibleSceneCallback->SetCallback([](vtkObject*, unsigned long, void*, void*)
    {
    qSlicerApplication* application = qSlicerApplication::application();
    if (!application || !application->mainWindow() ||
        application->testAttribute(qSlicerCoreApplication::AA_EnableTesting))
      {
      return;
      }
    QMessageBox::warning(application->mainWindow(), QObject::tr("Scene of an older SlicerAstro"),
                         QObject::tr(vtkSlicerAstroVolumeLogic::GetIncompatibleSceneMessage()));
    });
  logic->AddObserver(vtkSlicerAstroVolumeLogic::IncompatibleSceneEvent, incompatibleSceneCallback);

  // Long computations of the SlicerAstro modules (reprojection, smoothing,
  // moment maps, ...): in a worker thread, the GUI responsive with a
  // progress dialog
  // running background jobs are cancelled and waited for before the scene
  // is closed and before the modules are unloaded (their results go to the
  // scene, their logics must exist)
  // (created now: the Workbench shows the files it loads)
  qSlicerAstroFileLoader::instance();
  if (d->app->mrmlScene())
    {
    vtkNew<vtkCallbackCommand> closeCallback;
    closeCallback->SetCallback([](vtkObject*, unsigned long, void*, void*)
      {
      qSlicerAstroBackgroundRunner::cancelAndWaitAll();
      // (the files being loaded: not added to the next scene)
      qSlicerAstroFileLoader::instance()->cancelAll();
      });
    d->app->mrmlScene()->AddObserver(vtkMRMLScene::StartCloseEvent, closeCallback, 10.);
    }
  if (d->app->moduleManager() && d->app->moduleManager()->factoryManager())
    {
    QObject::connect(d->app->moduleManager()->factoryManager(), &qSlicerModuleFactoryManager::modulesAboutToBeUnloaded,
                     this, [](const QStringList&)
      {
      qSlicerAstroBackgroundRunner::cancelAndWaitAll();
      qSlicerAstroFileLoader::instance()->cancelAll(true);
      vtkMRMLAstroFileWrite::SetRunner(nullptr);
      qSlicerAstroSubCubePage::stopFindingExtensions();
      });
    }
  logic->SetBackgroundStarter([](const std::string& label, const std::function<void()>& work,
                                  const std::function<int()>& progress, const std::function<void()>& cancel,
                                  const std::function<void()>& finished)
    {
    qSlicerApplication* application = qSlicerApplication::application();
    qSlicerAstroBackgroundRunner::start(application ? application->mainWindow() : nullptr,
                                        QObject::tr(label.c_str()), work, progress, cancel, finished);
    });
  logic->SetBackgroundRunner([](const std::string& label, const std::function<void()>& work,
                                 const std::function<int()>& progress, const std::function<void()>& cancel)
    {
    qSlicerApplication* application = qSlicerApplication::application();
    qSlicerAstroBackgroundRunner::run(
      application ? application->mainWindow() : nullptr,
      QObject::tr(label.c_str()), work, progress, cancel);
    });

  // Large cubes and masks saved by the storage nodes (the Save data dialog of
  // 3D Slicer, scenes, bundles): written in a worker thread. The dialog waits
  // for the file, but the window is not frozen.
  vtkMRMLAstroFileWrite::SetRunner([](const std::string& label, const std::function<void()>& work,
                                      const std::function<int()>& progress, const std::function<void()>& cancel)
    {
    qSlicerApplication* application = qSlicerApplication::application();
    if (!application || QThread::currentThread() != application->thread() ||
        !qSlicerAstroFileLoader::instance()->isEnabled() || qSlicerAstroBackgroundRunner::isBlocking())
      {
      return false;
      }
    // over the dialog that saves, if any
    QWidget* modal = QApplication::activeModalWidget();
    qSlicerAstroBackgroundRunner::run(modal ? modal : application->mainWindow(), QString::fromStdString(label), work,
                                      progress, cancel);
    return true;
    });

  // Astronomical terminology of the segments (instead of the medical ones as
  // default of the astronomical segmentations) and its color table. The
  // Terminologies module loads contexts from files: the one of the module
  // resources is copied to the temporary folder.
  vtkSlicerTerminologiesModuleLogic* terminologiesLogic =
    vtkSlicerTerminologiesModuleLogic::SafeDownCast(d->app->moduleLogic("Terminologies"));
  if (terminologiesLogic &&
      !terminologiesLogic->IsTerminologyContextLoaded(vtkMRMLAstroTerminology::GetContextName()))
    {
    QFile resource(":/Terminologies/SegmentationCategoryType-SlicerAstro.json");
    const QString path = QDir(d->app->temporaryPath()).filePath("SegmentationCategoryType-SlicerAstro.json");
    QFile file(path);
    if (!resource.open(QIODevice::ReadOnly) || !file.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
        file.write(resource.readAll()) < 0)
      {
      qCritical() << Q_FUNC_INFO << ": the astronomical terminology could not be written to" << path;
      }
    file.close();
    if (terminologiesLogic->LoadTerminologyFromFile(path.toStdString()).empty())
      {
      qCritical() << Q_FUNC_INFO << ": the astronomical terminology could not be loaded from" << path;
      }
    }
  logic->SetTerminologiesLogic(terminologiesLogic);
  logic->AddAstroTerminologyColorTable();

  // Register I/O manager
  logic->RegisterArchetypeVolumeNodeSetFactory( volumesLogic );
  qSlicerCoreIOManager* ioManager = d->app->coreIOManager();
  ioManager->registerIO(new qSlicerAstroVolumeReader(volumesLogic,this));
  // FITS masks (e.g. SoFiA) are loaded as segmentations and saved as FITS masks.
  // The Segmentations writer accepts only its own storage node: this writer
  // saves the segmentations stored as FITS masks (vtkMRMLAstroSegmentationStorageNode).
  ioManager->registerIO(new qSlicerAstroSegmentationReader(this));
  // packages (tar, zip): the user chooses the files to load
  ioManager->registerIO(new qSlicerAstroPackageReader(this));
  ioManager->registerIO(new qSlicerNodeWriter(
    "FITS mask", QString("SegmentationFile"),
    QStringList() << "vtkMRMLSegmentationNode", false, this));
  // No compression option: .fits.gz files are compressed (by CFITSIO).
  // Preferred to the writers of the Volumes module, that accept any volume: 3D
  // Slicer tries all the writers of a type of file until one succeeds, and a
  // save that the user cancels would start again with the next one.
  qSlicerNodeWriter* cubeWriter = new qSlicerNodeWriter(
    "AstroVolume", QString("AstroVolumeFile"),
    QStringList() << "vtkMRMLAstroVolumeNode", false, this);
  cubeWriter->nodeWriter()->SetConfidenceForMatchingClass(0.7);
  ioManager->registerIO(cubeWriter);

  // Set Module GUI (dockWidgetContents) size policy
  if (d->app->mainWindow())
    {
    ctkCollapsibleButton *DataProbeCollapsibleWidget =
      d->app->mainWindow()->findChild<ctkCollapsibleButton*>
        (QString("DataProbeCollapsibleWidget"));
    QSizePolicy sizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::Preferred);
    sizePolicy.setHorizontalStretch(0);
    sizePolicy.setVerticalStretch(0);
    DataProbeCollapsibleWidget->setSizePolicy(sizePolicy);
    DataProbeCollapsibleWidget->setMinimumWidth(620);
    }

  // Removing Volumes action from mainWindow interface:
  // this disable the creration of teh widget for the volumes module.
  volumes->setWidgetRepresentationCreationEnabled(false);

  // Modify VolumeRenderingWidgets
  d->volumeRendering = d->app->moduleManager()->module("VolumeRendering");
  if(!d->volumeRendering)
    {
    qCritical() << "qSlicerAstroVolumeModule::setup() : volumeRendering module not found!";
    return;
    }
  logic->SetVolumeRenderingLogic(vtkSlicerVolumeRenderingLogic::SafeDownCast(d->volumeRendering->logic()));
  // the settings of SlicerAstro (Settings of the Welcome page and of the
  // AstroWorkbench)
  qSlicerAstroSettingsPage::applySettings(logic);
  // the owner of the pages of SlicerAstro (Python: the property
  // SlicerAstroPageHost of the application)
  qSlicerAstroPageHost::instance();

  qSlicerAbstractModuleWidget*  volumeRenderingWidget =
      dynamic_cast<qSlicerAbstractModuleWidget*>
         (d->volumeRendering->widgetRepresentation());

  if(!volumeRenderingWidget)
    {
    qCritical() << "qSlicerAstroVolumeModule::setup() : VolumeReneringWidget not found!";
    return;
    }

  qSlicerVolumeRenderingPresetComboBox *PresetComboBox =
    volumeRenderingWidget->findChild<qSlicerVolumeRenderingPresetComboBox*>
      (QString("PresetComboBox"));
  if (!PresetComboBox)
    {
    qCritical() << "qSlicerAstroVolumeModule::setup() : PresetComboBox not found!";
    return;
    }

  QLabel* PresetsNodeLabel =
    PresetComboBox->findChild<QLabel*>
      (QString("PresetsLabel"));
  if (!PresetsNodeLabel)
    {
    qCritical() << "qSlicerAstroVolumeModule::setup() : PresetsNodeLabel not found!";
    return;
    }
  PresetsNodeLabel->hide();

  qSlicerPresetComboBox* PresetsNodeComboBox =
    PresetComboBox->findChild<qSlicerPresetComboBox*>
      (QString("PresetComboBox"));
  if (!PresetsNodeComboBox)
    {
    qCritical() << "qSlicerAstroVolumeModule::setup() : PresetsNodeComboBox not found!";
    return;
    }
  PresetsNodeComboBox->hide();

  vtkMRMLSelectionNode* selectionNode =  vtkMRMLSelectionNode::SafeDownCast(
    this->mrmlScene()->GetNodeByID("vtkMRMLSelectionNodeSingleton"));
  if(!selectionNode)
    {
    qCritical() << "qSlicerAstroVolumeModule::setup() : selectionNode not found!";
    return;
    }

  // Modify units nodes
  vtkMRMLUnitNode* unitNodeLength = selectionNode->GetUnitNode("length");
  unitNodeLength->SetMaximumValue(180.);
  unitNodeLength->SetMinimumValue(-180.);
  unitNodeLength->SetDisplayCoefficient(1.);
  unitNodeLength->SetPrefix("");
  unitNodeLength->SetSuffix("\u00B0");
  unitNodeLength->SetAttribute("DisplayHint","DegreeAsArcMinutesArcSeconds");
  unitNodeLength->SetPrecision(3);
  selectionNode->SetUnitNodeID("length", unitNodeLength->GetID());

  vtkMRMLUnitNode* unitNodeTime = selectionNode->GetUnitNode("time");
  unitNodeTime->SetMaximumValue(360);
  unitNodeTime->SetMinimumValue(0);
  unitNodeTime->SetDisplayCoefficient(0.066666666666667);
  unitNodeTime->SetPrefix("");
  unitNodeTime->SetSuffix("h");
  unitNodeTime->SetAttribute("DisplayHint","hoursAsMinutesSeconds");
  unitNodeTime->SetPrecision(3);
  selectionNode->SetUnitNodeID("time", unitNodeTime->GetID());

  vtkMRMLUnitNode* unitNodeVelocity = selectionNode->GetUnitNode("velocity");
  unitNodeVelocity->SetDisplayCoefficient(0.001);
  unitNodeVelocity->SetSuffix("km/s");
  unitNodeVelocity->SetPrefix("");
  unitNodeVelocity->SetPrecision(1);
  unitNodeVelocity->SetAttribute("DisplayHint","");
  selectionNode->SetUnitNodeID("velocity", unitNodeVelocity->GetID());

  vtkMRMLUnitNode* unitNodeFrequency = selectionNode->GetUnitNode("frequency");
  unitNodeFrequency->SetDisplayCoefficient(0.000001);
  unitNodeFrequency->SetPrefix("");
  // 1 kHz (HI channels of a few kHz; readouts and axes of frequency axes)
  unitNodeFrequency->SetPrecision(3);
  unitNodeFrequency->SetSuffix("MHz");
  unitNodeFrequency->SetAttribute("DisplayHint","");
  selectionNode->SetUnitNodeID("frequency", unitNodeFrequency->GetID());

  // Astronomical slice orientations (XY, XZ, ZY) instead of the anatomical ones
  vtkSlicerAstroVolumeLogic* astroVolumeLogic = vtkSlicerAstroVolumeLogic::SafeDownCast(this->logic());
  if (astroVolumeLogic)
    {
    // WCS axes (drawn by vtkMRMLAstroTwoDAxesDisplayableManager when the ruler
    // of the slice view is enabled), in yellow, as in the settings.
    // The Slicer core modules may add the anatomical presets again and read
    // the ruler settings during startup: apply again when startup is completed.
    vtkMRMLScene* scene = this->mrmlScene();
    std::function<void()> applySliceViewDefaults = [astroVolumeLogic, scene]()
      {
      astroVolumeLogic->UpdateSliceOrientationPresets();
      vtkMRMLSliceNode* defaultSliceNode = vtkMRMLSliceNode::SafeDownCast(
        scene->GetDefaultNodeByClass("vtkMRMLSliceNode"));
      if (defaultSliceNode)
        {
        defaultSliceNode->SetRulerColor(vtkMRMLAbstractViewNode::RulerColorYellow);
        }
      vtkSmartPointer<vtkCollection> sliceNodes = vtkSmartPointer<vtkCollection>::Take(
        scene->GetNodesByClass("vtkMRMLSliceNode"));
      for (int i = 0; i < sliceNodes->GetNumberOfItems(); i++)
        {
        vtkMRMLSliceNode* sliceNode = vtkMRMLSliceNode::SafeDownCast(sliceNodes->GetItemAsObject(i));
        sliceNode->SetRulerColor(vtkMRMLAbstractViewNode::RulerColorYellow);
        }
      qSlicerAstroSettingsPage::applyWCSAxes2D();
      // (off: as the settings of 3D Slicer for the 3D views)
      if (qSlicerAstroSettingsPage::wcsAxes3D())
        {
        qSlicerAstroSettingsPage::applyWCSAxes3D();
        }
      };
    applySliceViewDefaults();
    QObject::connect(d->app, &qSlicerApplication::startupCompleted, this, applySliceViewDefaults);
    }

  // Set the Slice Factory
  // No layout manager when running without main window (e.g. tests, batch mode)
  if (d->app->layoutManager())
    {
    qMRMLLayoutManager* layoutManager = d->app->layoutManager();

    // The slice views are created only by the SlicerAstro factory: the core
    // factory stays registered, but it is detached from the scene (its views
    // are deleted and it does not create views anymore). Otherwise each slice
    // node has two slice widgets and two slice logics.
    foreach (qMRMLLayoutViewFactory* viewFactory, layoutManager->mrmlViewFactories())
      {
      if (viewFactory->viewClassName() == "vtkMRMLSliceNode")
        {
        viewFactory->setMRMLScene(nullptr);
        }
      }

    qSlicerAstroVolumeLayoutSliceViewFactory* astroSliceViewFactory =
      new qSlicerAstroVolumeLayoutSliceViewFactory(layoutManager);

    // The application logic uses the slice logics of the slice view factory.
    // The collection must be set before the factory creates the views:
    // the displayable managers (e.g. the slice intersection widget, which
    // handles the mouse interactions in the slice views) look up their slice
    // logic in this collection and observe it.
    d->app->applicationLogic()->SetSliceLogics(astroSliceViewFactory->sliceLogics());

    layoutManager->registerViewFactory(astroSliceViewFactory);
    layoutManager->refresh();
    }

  // Modify orietation in default Layouts
  vtkMRMLLayoutNode* layoutNode =  vtkMRMLLayoutNode::SafeDownCast(
    this->mrmlScene()->GetSingletonNode("vtkMRMLLayoutNode","vtkMRMLLayoutNode"));
  if(!layoutNode)
    {
    qCritical() << "qSlicerAstroVolumeModule::setup() : layoutNode not found!";
    return;
    }

  std::vector<std::string> oldOrietation;
  // red (axial) views: sky plane; yellow (sagittal) views: RA-velocity;
  // green (coronal) views: velocity-Dec
  oldOrietation.push_back("Axial");
  oldOrietation.push_back("Sagittal");
  oldOrietation.push_back("Coronal");
  std::vector<std::string> newOrietation;
  newOrietation.push_back("XY");
  newOrietation.push_back("XZ");
  newOrietation.push_back("ZY");
  for (int i : layoutNode->GetLayoutIndices())
    {
    // Rename slice orientations (no-op for layouts without slice views)

    std::string layoutDescription = layoutNode->GetLayoutDescription(i);
    std::vector<std::string>::const_iterator it;
    std::vector<std::string>::const_iterator jt;
    for(it = oldOrietation.begin(), jt = newOrietation.begin(); it != oldOrietation.end() && jt != newOrietation.end(); ++it, ++jt)
      {
      size_t found = layoutDescription.find(*it);
      while (found!=std::string::npos)
        {
        layoutDescription.replace(found, it->size(), *jt);
        found = layoutDescription.find(*it);
        }
      }
    layoutNode->SetLayoutDescription(i, layoutDescription.c_str());
    }


  // Unregister RulerDisplayableManager (if registered in the 3D views)
  vtkMRMLThreeDViewDisplayableManagerFactory* threeDViewFactory =
    vtkMRMLThreeDViewDisplayableManagerFactory::GetInstance();
  if (threeDViewFactory->IsDisplayableManagerRegistered("vtkMRMLRulerDisplayableManager"))
    {
    threeDViewFactory->UnRegisterDisplayableManager("vtkMRMLRulerDisplayableManager");
    }
  // in the slice views the ruler is replaced by the WCS axes
  qSlicerAstroVolumeLayoutSliceViewFactory::removeSlicerRulers(d->app->layoutManager());

  // Register AstroTwoDAxesDisplayableManager
  vtkMRMLSliceViewDisplayableManagerFactory::GetInstance()->
    RegisterDisplayableManager("vtkMRMLAstroTwoDAxesDisplayableManager");

  // Register AstroTwoDAxesDisplayableManager
  vtkMRMLSliceViewDisplayableManagerFactory::GetInstance()->
    RegisterDisplayableManager("vtkMRMLAstroBeamDisplayableManager");

  // Register the 3D resolution element (beam x spectral FWHM) of the 3D views
  vtkMRMLThreeDViewDisplayableManagerFactory::GetInstance()->
    RegisterDisplayableManager("vtkMRMLAstroBeam3DDisplayableManager");

  // Register the coordinate axes (WCS) of the 3D views
  vtkMRMLThreeDViewDisplayableManagerFactory::GetInstance()->
    RegisterDisplayableManager("vtkMRMLAstroThreeDAxesDisplayableManager");

  // Register the colour bar of the slice and 3D views
  vtkMRMLSliceViewDisplayableManagerFactory::GetInstance()->
    RegisterDisplayableManager("vtkMRMLAstroColorBarDisplayableManager");
  threeDViewFactory->RegisterDisplayableManager("vtkMRMLAstroColorBarDisplayableManager");
  if (d->app->layoutManager())
    {
    qMRMLLayoutManager* layoutManager = d->app->layoutManager();
    AddThreeDViewButtons(layoutManager);
    QObject::connect(layoutManager, &qMRMLLayoutManager::layoutChanged, this,
                     [layoutManager](int) { AddThreeDViewButtons(layoutManager); });
    }

  // Register Astro Editor Effects in the Segmentation Editor
  qSlicerSegmentEditorEffectFactory::instance()->registerEffect(new qSlicerSegmentEditorAstroCloudLassoEffect());

  // Cloud Lasso is a Scissors effect for astronomical data: Scissors is not
  // shown in the Segment Editor widgets. Applied when the startup is completed
  // (the Segment Editor widget is created) and when effects are registered.
  QObject::connect(qSlicerSegmentEditorEffectFactory::instance(), &qSlicerSegmentEditorEffectFactory::effectRegistered,
                   this, [](QString) { HideScissorsEffect(); }, Qt::QueuedConnection);
  if (d->app)
    {
    qSlicerApplication* app = d->app;
    QObject::connect(d->app, &qSlicerApplication::startupCompleted, this, [app]()
      {
      qSlicerAbstractCoreModule* segmentEditor = app->moduleManager() ?
        app->moduleManager()->module("SegmentEditor") : nullptr;
      if (segmentEditor)
        {
        segmentEditor->widgetRepresentation();
        }
      HideScissorsEffect();
      });
    }

  // Set Default ColorNodeTable
  vtkSmartPointer<vtkMRMLNode> defaultNode =
    this->mrmlScene()->GetDefaultNodeByClass("vtkMRMLColorTableNode");
  if (!defaultNode)
    {
    vtkMRMLNode *foo = this->mrmlScene()->CreateNodeByClass("vtkMRMLColorTableNode");
    defaultNode.TakeReference(foo);
    this->mrmlScene()->AddDefaultNode(defaultNode);
    }
  vtkMRMLColorTableNode *colorTableDefaultNode = vtkMRMLColorTableNode::SafeDownCast(defaultNode);
  // the options of the 2D colour functions; "on" means the lookup table is
  // reversed, inverted or logarithmic (vtkSlicerAstroVolumeLogic::SetColorFunctionOption)
  colorTableDefaultNode->SetAttribute("SlicerAstro.AddFunctions", "on");
  colorTableDefaultNode->SetAttribute("SlicerAstro.Reverse", "off");
  colorTableDefaultNode->SetAttribute("SlicerAstro.Inverse", "off");
  colorTableDefaultNode->SetAttribute("SlicerAstro.Log", "off");

  // Modify ColorNodeTable already allocated
  vtkSmartPointer<vtkCollection> ColorTableNodeCol = vtkSmartPointer<vtkCollection>::Take(
      this->mrmlScene()->GetNodesByClass("vtkMRMLColorTableNode"));
  for (int ii = 0; ii < ColorTableNodeCol->GetNumberOfItems(); ii++)
    {
    vtkMRMLColorTableNode* tempColorTableNode = vtkMRMLColorTableNode::SafeDownCast
            (ColorTableNodeCol->GetItemAsObject(ii));
    if (!tempColorTableNode)
      {
      continue;
      }

    tempColorTableNode->SetAttribute("SlicerAstro.AddFunctions", "on");
    tempColorTableNode->SetAttribute("SlicerAstro.Reverse", "off");
    tempColorTableNode->SetAttribute("SlicerAstro.Inverse", "off");
    tempColorTableNode->SetAttribute("SlicerAstro.Log", "off");
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVolumeModule::setMRMLScene(vtkMRMLScene* scene)
{
  this->Superclass::setMRMLScene(scene);
  this->applyMarkupsColors();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVolumeModule::applyMarkupsColors()
{
  vtkMRMLScene* scene = this->mrmlScene();
  if (!scene)
    {
    return;
    }
  // the node whose properties new markups display nodes copy (the Markups
  // logic uses the same one, GetDefaultMarkupsDisplayNode)
  vtkSmartPointer<vtkMRMLMarkupsDisplayNode> defaults =
    vtkMRMLMarkupsDisplayNode::SafeDownCast(scene->GetDefaultNodeByClass("vtkMRMLMarkupsDisplayNode"));
  if (!defaults)
    {
    defaults = vtkSmartPointer<vtkMRMLMarkupsDisplayNode>::New();
    scene->AddDefaultNode(defaults);
    }
  const qSlicerAstroTheme* theme = qSlicerAstroTheme::instance();
  const QColor selected = theme->color("accent-ink");
  const QColor unselected = theme->color("data");
  const QColor active = theme->color("ok");
  defaults->SetSelectedColor(selected.redF(), selected.greenF(), selected.blueF());
  defaults->SetColor(unselected.redF(), unselected.greenF(), unselected.blueF());
  defaults->SetActiveColor(active.redF(), active.greenF(), active.blueF());
}

//-----------------------------------------------------------------------------
qSlicerAbstractModuleRepresentation* qSlicerAstroVolumeModule::createWidgetRepresentation()
{
  return new qSlicerAstroVolumeModuleWidget;
}

//-----------------------------------------------------------------------------
vtkMRMLAbstractLogic* qSlicerAstroVolumeModule::createLogic()
{
  return vtkSlicerAstroVolumeLogic::New();
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroVolumeModule::associatedNodeTypes() const
{
  return QStringList()
    << "vtkMRMLAstroVolumeNode"
    << "vtkMRMLAstroVolumeDisplayNode";
}
