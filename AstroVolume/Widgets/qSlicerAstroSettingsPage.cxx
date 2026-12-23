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
#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QVBoxLayout>

// Slicer includes
#include <qSlicerAbstractCoreModule.h>
#include <qSlicerApplication.h>
#include <qSlicerModuleManager.h>
#include <vtkSlicerConfigure.h> // Slicer_BUILD_MULTIMEDIA_SUPPORT
#ifdef Slicer_USE_PYTHONQT
#include <qSlicerPythonManager.h>
#endif

// MRML includes
#include <vtkMRMLAbstractViewNode.h>
#include <vtkMRMLScene.h>
#include <vtkMRMLViewNode.h>

// VTK includes
#include <vtkOpenGLRenderWindow.h>
#include <vtkRenderWindow.h>
#include <vtkSmartPointer.h>
#include <vtkNew.h>

// STD includes
#include <algorithm>
#include <cmath>
#include <cstring>

// AstroVolume includes
#include "qSlicerAstroFFmpeg.h"
#include "qSlicerAstroFFmpegMessage.h"
#include "qSlicerAstroFigureOptions.h"
#include "qSlicerAstroMessageWidget.h"
#include "qSlicerAstroSegmentedButton.h"
#include "qSlicerAstroSwitch.h"
#include "qSlicerAstroSettingsPage.h"
#include "qSlicerAstroTheme.h"
#include "qSlicerAstroValueField.h"
#include "vtkSlicerAstroVolumeLogic.h"

namespace
{
// The GPU memory the driver reports: vtkOpenGLRenderWindow::
// GetGPUMemoryInBytes() of the VTK of SlicerAstroApp (Punzo/VTK); -1 with a
// VTK without it (3D Slicer: its default, 256 MB, is used)
template <typename TWindow>
auto ReportedGPUMemory(TWindow* window, int) -> decltype(window->GetGPUMemoryInBytes(), double())
{
  return static_cast<double>(window->GetGPUMemoryInBytes());
}
template <typename TWindow>
double ReportedGPUMemory(TWindow*, long)
{
  return -1.;
}

const char* SaveCompressedKey = "SlicerAstro/SaveCompressed";
const char* WCSAxes2DKey = "SlicerAstro/WCSAxes2D";
const char* WCSAxes3DKey = "SlicerAstro/WCSAxes3D";
const char* QualityKey = "SlicerAstro/VolumeRenderingQuality";
const char* MethodKey = "SlicerAstro/VolumeRenderingMethod";
const char* AutoShow3DKey = "SlicerAstro/AutoShow3DMaximumMegabytes";
// MB, 0: the memory the graphics driver reports; the last value set, kept
// while the setting is automatic; Slicer's own setting (its Volume rendering
// settings, applied by Slicer to the views at startup)
const char* GPUMemoryKey = "SlicerAstro/GPUMemoryMegabytes";
const char* GPUMemorySetKey = "SlicerAstro/GPUMemorySetMegabytes";
// the least that can be set in the page: that of the 3D views of Slicer
// (vtkMRMLVolumeRenderingDisplayableManager)
const double MinimumGPUMemoryMegabytes = 128.;
const char* SlicerGPUMemoryKey = "VolumeRendering/GPUMemorySize";
const char* LargeDataKey = "SlicerAstro/LargeDataFraction";
const char* ScenesKey = "SlicerAstro/ScenesDirectory";
const char* VODirectoryKey = "SlicerAstro/VODirectory";
const char* VOMaximumSizeKey = "SlicerAstro/VOMaximumSize";
const char* VOWorkersKey = "SlicerAstro/VOWorkers";
// the same key as AstroWorkbenchLib.VRSetup
const char* VRBackendKey = "SlicerAstro/VR/Backend";
const char* VRHandGesturesKey = "SlicerAstro/VR/HandGestures";
const char* VRPassthroughKey = "SlicerAstro/VR/Passthrough";
const char* VRHintsKey = "SlicerAstro/VR/Hints";
const char* VRMusicKey = "SlicerAstro/VR/Music";

//-----------------------------------------------------------------------------
QString Tr(const char* text)
{
  return qSlicerAstroSettingsPage::tr(text);
}

//-----------------------------------------------------------------------------
vtkSlicerAstroVolumeLogic* AstroVolumeLogic()
{
  qSlicerApplication* app = qSlicerApplication::application();
  qSlicerAbstractCoreModule* module = app && app->moduleManager() ? app->moduleManager()->module("AstroVolume") :
                                                                    nullptr;
  return module ? vtkSlicerAstroVolumeLogic::SafeDownCast(module->logic()) : nullptr;
}

//-----------------------------------------------------------------------------
/// The WCS axes are drawn if the ruler of the view is enabled: in the views of
/// a class, and in the default node, from which the new views are made
void ApplyWCSAxes(const char* viewClass, bool visible)
{
  qSlicerApplication* app = qSlicerApplication::application();
  vtkMRMLScene* scene = app ? app->mrmlScene() : nullptr;
  if (!scene)
    {
    return;
    }
  std::vector<vtkMRMLNode*> nodes;
  scene->GetNodesByClass(viewClass, nodes);
  if (!scene->GetDefaultNodeByClass(viewClass))
    {
    vtkSmartPointer<vtkMRMLNode> defaultNode =
      vtkSmartPointer<vtkMRMLNode>::Take(scene->CreateNodeByClass(viewClass));
    scene->AddDefaultNode(defaultNode);
    }
  nodes.push_back(scene->GetDefaultNodeByClass(viewClass));
  for (vtkMRMLNode* node : nodes)
    {
    vtkMRMLAbstractViewNode* viewNode = vtkMRMLAbstractViewNode::SafeDownCast(node);
    // (not the view of the headset, a class derived from the 3D views)
    // (axes already shown keep their style, chosen in the view)
    if (viewNode && !strcmp(viewNode->GetClassName(), viewClass) &&
        visible != (viewNode->GetRulerType() != vtkMRMLAbstractViewNode::RulerTypeNone))
      {
      MRMLNodeModifyBlocker blocker(viewNode);
      if (visible)
        {
        // one colour in the 2D and 3D views, as with the button of a view
        viewNode->SetRulerColor(vtkMRMLAbstractViewNode::RulerColorYellow);
        }
      viewNode->SetRulerType(visible ? vtkMRMLAbstractViewNode::RulerTypeThin :
                                       vtkMRMLAbstractViewNode::RulerTypeNone);
      }
    }
}

//-----------------------------------------------------------------------------
/// The switch of a row, whose title and description say what it does (the name
/// for the screen readers)
QCheckBox* NewSwitch(const QString& name, QWidget* parent)
{
  QCheckBox* field = new qSlicerAstroSwitch(parent);
  field->setAccessibleName(name);
  return field;
}

//-----------------------------------------------------------------------------
/// A field of a folder: the path and a button to choose it
QWidget* FolderField(QLineEdit*& edit, QPushButton*& choose, const QString& name, QWidget* parent)
{
  QWidget* field = new QWidget(parent);
  field->setMinimumWidth(380);
  QHBoxLayout* layout = new QHBoxLayout(field);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(6);
  edit = new QLineEdit(field);
  edit->setObjectName(name + "Edit");
  choose = new QPushButton(qSlicerAstroTheme::instance()->icon("folder", "text"), Tr("Choose"), field);
  choose->setObjectName(name + "Browse");
  layout->addWidget(edit, 1);
  layout->addWidget(choose);
  return field;
}
} // end of anonymous namespace

//-----------------------------------------------------------------------------
class qSlicerAstroSettingsPagePrivate
{
public:
  qSlicerAstroSegmentedButton* ThemeButton{nullptr};
  qSlicerAstroSegmentedButton* MethodButton{nullptr};
  qSlicerAstroSegmentedButton* QualityButton{nullptr};
  qSlicerAstroValueField* AutoShowField{nullptr};
  qSlicerAstroSegmentedButton* GPUMemoryButton{nullptr};
  qSlicerAstroValueField* GPUMemoryField{nullptr};
  QCheckBox* CompressedCheckBox{nullptr};
  QCheckBox* WCSAxes2DCheckBox{nullptr};
  QCheckBox* WCSAxes3DCheckBox{nullptr};
  QLineEdit* ScenesEdit{nullptr};
  QLineEdit* FFmpegEdit{nullptr};
  qSlicerAstroValueField* LargeDataField{nullptr};
  QLineEdit* VOEdit{nullptr};
  qSlicerAstroValueField* VOSizeField{nullptr};
  qSlicerAstroValueField* VOWorkersField{nullptr};
  qSlicerAstroSegmentedButton* VRBackendButton{nullptr};
  QCheckBox* VRHandsCheckBox{nullptr};
  QCheckBox* VRPassthroughCheckBox{nullptr};
  QCheckBox* VRHintsCheckBox{nullptr};
  QCheckBox* VRMusicCheckBox{nullptr};
  QPushButton* VRTestButton{nullptr};
  qSlicerAstroMessageWidget* VRMessage{nullptr};
};

//-----------------------------------------------------------------------------
qSlicerAstroSettingsPage::qSlicerAstroSettingsPage(QWidget* parent)
  : qSlicerAstroPage(parent)
  , d_ptr(new qSlicerAstroSettingsPagePrivate)
{
  Q_D(qSlicerAstroSettingsPage);
  qSlicerAstroTheme* theme = qSlicerAstroTheme::instance();
  this->setObjectName("SlicerAstroSettings");
  this->setTitle(Tr("Settings"));
  this->setSubtitle(Tr("Changes apply at once and are kept for the next sessions."));
  this->setContentWidth(760);

  // appearance
  QWidget* appearance = this->addCard(Tr("Appearance"), "sun");
  d->ThemeButton = new qSlicerAstroSegmentedButton(this);
  d->ThemeButton->setObjectName("SettingsThemeButton");
  // the default: dark in SlicerAstroApp, as 3D Slicer in the extension
  const bool darkByDefault = qSlicerAstroTheme::defaultMode() == "dark";
  d->ThemeButton->addButton(Tr("Dark"), darkByDefault ? Tr("Observatory: dark, for long sessions with the data (default).")
                                             : Tr("Observatory: dark, for long sessions with the data."));
  d->ThemeButton->addButton(Tr("Light"), Tr("Daylight: light."));
  d->ThemeButton->addButton(Tr("System"), darkByDefault ? Tr("Dark or light as the operating system.")
                                               : Tr("Dark or light as 3D Slicer (its style: Edit > Application "
                                                    "Settings > Appearance) (default)."));
  this->addRow(appearance, Tr("Theme"), Tr("Colours of the panels and of the AstroWorkbench."), d->ThemeButton);

  // WCS axes
  QWidget* axes = this->addCard(Tr("WCS axes"), "wcsAxes", Tr("The button of the axes in the bar of a view changes "
                                                             "that view only."));
  d->WCSAxes2DCheckBox = NewSwitch(Tr("Show the axes"), this);
  d->WCSAxes2DCheckBox->setObjectName("SettingsWCSAxes2DCheckBox");
  this->addRow(axes, Tr("2D views"), Tr("Show the coordinates along the borders of the slices, and the compass."),
               d->WCSAxes2DCheckBox);
  d->WCSAxes3DCheckBox = NewSwitch(Tr("Show the axes"), this);
  d->WCSAxes3DCheckBox->setObjectName("SettingsWCSAxes3DCheckBox");
  this->addRow(axes, Tr("3D views"), Tr("Show the coordinates and a grid on the box of the cube."), d->WCSAxes3DCheckBox);

  // 3D views
  QWidget* views = this->addCard(Tr("3D views"), "cube3d");
  d->MethodButton = new qSlicerAstroSegmentedButton(this);
  d->MethodButton->setObjectName("SettingsRendererButton");
  d->MethodButton->addButton(Tr("GPU"), Tr("Ray casting on the graphics card: fast (default with a "
                                          "graphics card)."));
  d->MethodButton->addButton(Tr("CPU"), Tr("Ray casting on the processor: for a graphics card with little "
                                          "memory or a driver that fails (default without a graphics card, "
                                          "e.g. a Mac in a virtual machine)."));
  this->addRow(views, Tr("Renderer"), Tr("Where the cubes are rendered in 3D: the renderings of the scene "
                                         "change at once."), d->MethodButton);
  d->QualityButton = new qSlicerAstroSegmentedButton(this);
  d->QualityButton->setObjectName("SettingsQualityButton");
  d->QualityButton->addButton(Tr("Adaptive"), Tr("Lower quality while the view moves, full quality at rest (fast)."));
  d->QualityButton->addButton(Tr("Normal"), Tr("The same quality while the view moves and at rest."));
  d->QualityButton->addButton(Tr("Maximum"), Tr("Finest sampling of the data (slow with large cubes)."));
  this->addRow(views, Tr("Quality"), Tr("Sampling of the data while the view moves and at rest."),
               d->QualityButton);
  // GPU memory: automatic (the driver) or set (GB)
  QWidget* memory = new QWidget(this);
  memory->setObjectName("SettingsGPUMemory");
  QHBoxLayout* memoryLayout = new QHBoxLayout(memory);
  memoryLayout->setContentsMargins(0, 0, 0, 0);
  memoryLayout->setSpacing(8);
  d->GPUMemoryButton = new qSlicerAstroSegmentedButton(memory);
  d->GPUMemoryButton->setObjectName("SettingsGPUMemoryButton");
  d->GPUMemoryButton->addButton(Tr("Automatic"), automaticGPUMemoryText());
  d->GPUMemoryButton->addButton(Tr("Set"), Tr("The memory given on the right, e.g. less than the graphics "
                                               "card has when other programs use it too."));
  d->GPUMemoryField = new qSlicerAstroValueField(memory);
  d->GPUMemoryField->setObjectName("SettingsGPUMemoryField");
  d->GPUMemoryField->setUnit("GB");
  d->GPUMemoryField->setDecimals(3);
  d->GPUMemoryField->setRange(MinimumGPUMemoryMegabytes / 1024., 1024.);
  // 0.125, 0.25, 0.5, 1, 2, 4... GB up to the memory of the card (10 GB: 4, 8, 10);
  // other values typed
  d->GPUMemoryField->setPowerOfTwoSteps(true, std::max(0., reportedGPUMemoryMegabytes()) / 1024.);
  d->GPUMemoryField->setFixedWidth(110);
  memoryLayout->addWidget(d->GPUMemoryButton);
  memoryLayout->addWidget(d->GPUMemoryField);
  // the rendering from bricks is in the VTK of SlicerAstroApp, with the memory
  // reported by the driver (negative: a VTK without them)
  const QString memoryText = reportedGPUMemoryMegabytes() < 0. ?
    Tr("Memory of the graphics card for the 3D views. The rendering of the cubes larger than it, from bricks kept "
       "in memory, is only in the SlicerAstro application. %1") :
    Tr("Memory of the graphics card for the 3D views: the cubes larger than three quarters of it are "
       "rendered from bricks kept in memory, at the resolution of the screen. %1");
  this->addRow(views, Tr("Graphics card memory"), memoryText.arg(automaticGPUMemoryText()), memory);
  d->AutoShowField = new qSlicerAstroValueField(this);
  d->AutoShowField->setObjectName("SettingsAutoShowField");
  d->AutoShowField->setUnit("MB");
  d->AutoShowField->setDecimals(0);
  d->AutoShowField->setRange(0., 1.e6);
  d->AutoShowField->setSingleStep(256.);
  d->AutoShowField->setFixedWidth(150);
  this->addRow(views, Tr("Show in 3D up to"), Tr("Larger cubes are shown in 3D only on request (0: never "
                                                  "automatically)."), d->AutoShowField);

  // virtual reality (SlicerVirtualReality)
  QWidget* vr = this->addCard(Tr("Virtual reality"), "headset");
  d->VRBackendButton = new qSlicerAstroSegmentedButton(this);
  d->VRBackendButton->setObjectName("SettingsVRBackendButton");
  d->VRBackendButton->addButton("OpenXR", Tr("The open standard (default): Meta Horizon Link, SteamVR, Windows "
                                             "Mixed Reality; on Linux WiVRn (Meta Quest) and Monado."));
  d->VRBackendButton->addButton("SteamVR", Tr("OpenVR through SteamVR (HTC Vive, Valve Index)."));
  this->addRow(vr, Tr("Backend"), Tr("How the headset is reached. Used the next time virtual reality starts."),
               d->VRBackendButton);
  d->VRHandsCheckBox = NewSwitch(Tr("Use the hands"), this);
  d->VRHandsCheckBox->setObjectName("SettingsVRHandsCheckBox");
  this->addRow(vr, Tr("Hand gestures"), Tr("With the controllers put down: the left palm towards you shows the "
                                            "panel, the right index finger presses it, a right pinch paints or "
                                            "measures; fists take, move, turn and zoom the data."),
               d->VRHandsCheckBox);
  d->VRHintsCheckBox = NewSwitch(Tr("Show the hints"), this);
  d->VRHintsCheckBox->setObjectName("SettingsVRHintsCheckBox");
  this->addRow(vr, Tr("Hints"), Tr("Cards beside the controllers or the hands in the headset: what each button "
                                    "or gesture does. Turn them off once the controls are learnt."),
               d->VRHintsCheckBox);
  d->VRMusicCheckBox = NewSwitch(Tr("Play music"), this);
  d->VRMusicCheckBox->setObjectName("SettingsVRMusicCheckBox");
#if defined(Slicer_BUILD_MULTIMEDIA_SUPPORT) && QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
  this->addRow(vr, Tr("Music"), Tr("Holst's \"Venus, the Bringer of Peace\" (The Planets) while in the "
                                    "headset."),
               d->VRMusicCheckBox);
#else
  d->VRMusicCheckBox->setEnabled(false);
  this->addRow(vr, Tr("Music"), Tr("Not in this build: 3D Slicer was built without Qt 6 Multimedia."),
               d->VRMusicCheckBox);
#endif
  d->VRPassthroughCheckBox = NewSwitch(Tr("Show the room"), this);
  d->VRPassthroughCheckBox->setObjectName("SettingsVRPassthroughCheckBox");
  this->addRow(vr, Tr("Passthrough"), Tr("The cameras of the headset show the room around the data in place of "
                                          "the Milky Way (OpenXR headsets with passthrough, such as the Meta "
                                          "Quest)."), d->VRPassthroughCheckBox);
  d->VRTestButton = new QPushButton(Tr("Test the setup"), this);
  d->VRTestButton->setObjectName("SettingsVRTestButton");
  this->addRow(vr, Tr("Check the headset"), Tr("Finds the runtime of the headset and shows the 3D view in it for "
                                                "a moment."), d->VRTestButton);
  d->VRMessage = new qSlicerAstroMessageWidget(this);
  d->VRMessage->setObjectName("SettingsVRMessage");
  vr->layout()->addWidget(d->VRMessage);

  // files
  QWidget* files = this->addCard(Tr("Files"), "folder");
  d->CompressedCheckBox = NewSwitch(Tr("Compressed"), this);
  d->CompressedCheckBox->setObjectName("SettingsCompressedCheckBox");
  this->addRow(files, Tr("Save new data as .fits.gz"), Tr("Smaller files, slower to save and load. Loaded files "
                                                          "keep their own format."), d->CompressedCheckBox);
  QPushButton* browse = nullptr;
  QWidget* scenes = FolderField(d->ScenesEdit, browse, "SettingsScenes", this);
  this->addRow(files, Tr("Scenes folder"), Tr("The saved scenes of the AstroWorkbench, with a picture of the "
                                              "views."), scenes);
  // loading
  d->LargeDataField = new qSlicerAstroValueField(this);
  d->LargeDataField->setObjectName("SettingsLargeDataField");
  d->LargeDataField->setUnit(Tr("% of memory"));
  d->LargeDataField->setDecimals(0);
  d->LargeDataField->setRange(1., 100.);
  d->LargeDataField->setSingleStep(5.);
  d->LargeDataField->setFixedWidth(150);
  this->addRow(files, Tr("Offer a part of large files"), Tr("Above this size the loading offers a part of the "
                                                            "file: a box on the sky and a range of channels."),
               d->LargeDataField);

  // figures: the options of the camera buttons of the views and of the
  // Export panel
  QWidget* figures = this->addCard(Tr("Figures"), "camera", Tr("The camera button of a view saves it as a figure; "
                                                               "the Export panel uses the same options."));
  qSlicerAstroFigureOptions* figureOptions = new qSlicerAstroFigureOptions(this);
  figureOptions->control("Folder")->setMinimumWidth(380);
  for (const char* name : {"Folder", "Format", "Width", "Resolution", "Quality", "Background"})
    {
    this->addRow(figures, figureOptions->title(name), figureOptions->description(name), figureOptions->control(name));
    }
  // (the title says it here, as in the other rows with a switch)
  QCheckBox* white = qobject_cast<QCheckBox*>(figureOptions->control("Background"));
  white->setText(QString());
  white->setAccessibleName(figureOptions->title("Background"));

  // movies: the program that writes the files. Empty: the one found, written
  // in the field
  QWidget* movies = this->addCard(Tr("Movies"), "film", Tr("Movies of the views, in the Export panel."));
  QPushButton* ffmpegBrowse = nullptr;
  QWidget* ffmpegField = FolderField(d->FFmpegEdit, ffmpegBrowse, "SettingsFFmpeg", this);
  d->FFmpegEdit->setClearButtonEnabled(true);
  this->addRow(movies, Tr("FFmpeg"), Tr("The program that writes the MP4 and GIF files. Leave it empty to use the "
                                        "one of SlicerAstro, or the one found on this computer."), ffmpegField);
  movies->layout()->addWidget(new qSlicerAstroFFmpegMessage(this));

  // sky search
  QWidget* sky = this->addCard(Tr("Sky search"), "globe");
  QPushButton* voBrowse = nullptr;
  QWidget* voFolder = FolderField(d->VOEdit, voBrowse, "SettingsVO", this);
  this->addRow(sky, Tr("VO folder"), Tr("The searches, their pictures and the retrieved data."), voFolder);
  d->VOSizeField = new qSlicerAstroValueField(this);
  d->VOSizeField->setObjectName("SettingsVOSizeField");
  d->VOSizeField->setUnit("GB");
  d->VOSizeField->setDecimals(0);
  d->VOSizeField->setRange(1., 100000.);
  d->VOSizeField->setSingleStep(5.);
  d->VOSizeField->setFixedWidth(150);
  this->addRow(sky, Tr("Keep at most"), Tr("Above it the retrieved data used least recently are removed (never "
                                           "the data of the scene)."), d->VOSizeField);
  d->VOWorkersField = new qSlicerAstroValueField(this);
  d->VOWorkersField->setObjectName("SettingsVOWorkersField");
  d->VOWorkersField->setUnit(Tr("at a time"));
  d->VOWorkersField->setDecimals(0);
  d->VOWorkersField->setRange(1., 8.);
  d->VOWorkersField->setSingleStep(1.);
  d->VOWorkersField->setFixedWidth(150);
  this->addRow(sky, Tr("Archives asked in parallel"), Tr("Worker processes of the searches."), d->VOWorkersField);
  this->contentLayout()->addStretch(1);

  this->updateFromSettings();
  QObject::connect(d->ThemeButton, &qSlicerAstroSegmentedButton::currentIndexChanged, this, [](int index)
    {
    const char* modes[3] = {"dark", "light", "system"};
    if (index >= 0 && index < 3)
      {
      qSlicerAstroTheme::instance()->switchMode(modes[index]);
      }
    });
  QObject::connect(theme, &qSlicerAstroTheme::themeChanged, this, [this]() { this->updateFromSettings(); });
  QObject::connect(d->MethodButton, &qSlicerAstroSegmentedButton::currentIndexChanged, this, [this](int index)
    {
    this->setVolumeRenderingMethod(index == 1 ? "CPU" : "GPU");
    });
  QObject::connect(d->WCSAxes2DCheckBox, &QCheckBox::toggled, this, &qSlicerAstroSettingsPage::setWCSAxes2D);
  QObject::connect(d->WCSAxes3DCheckBox, &QCheckBox::toggled, this, &qSlicerAstroSettingsPage::setWCSAxes3D);
  QObject::connect(d->CompressedCheckBox, &QCheckBox::toggled, this, &qSlicerAstroSettingsPage::setSaveCompressed);
  QObject::connect(d->VRBackendButton, &qSlicerAstroSegmentedButton::currentIndexChanged, this, [this](int index)
    {
    this->setVirtualRealityBackend(index == 1 ? "SteamVR" : "OpenXR");
    });
  QObject::connect(d->VRHandsCheckBox, &QCheckBox::toggled, this, &qSlicerAstroSettingsPage::setVirtualRealityHandGestures);
  QObject::connect(d->VRPassthroughCheckBox, &QCheckBox::toggled, this, &qSlicerAstroSettingsPage::setVirtualRealityPassthrough);
  QObject::connect(d->VRHintsCheckBox, &QCheckBox::toggled, this, &qSlicerAstroSettingsPage::setVirtualRealityHints);
  QObject::connect(d->VRMusicCheckBox, &QCheckBox::toggled, this, &qSlicerAstroSettingsPage::setVirtualRealityMusic);
  QObject::connect(d->VRTestButton, &QPushButton::clicked, this, &qSlicerAstroSettingsPage::testVirtualReality);
  QObject::connect(d->QualityButton, &qSlicerAstroSegmentedButton::currentIndexChanged, this,
                   &qSlicerAstroSettingsPage::setVolumeRenderingQuality);
  QObject::connect(d->AutoShowField, &qSlicerAstroValueField::valueChanged, this,
                   &qSlicerAstroSettingsPage::setAutoShow3DMaximumMegabytes);
  QObject::connect(d->GPUMemoryButton, &qSlicerAstroSegmentedButton::currentIndexChanged, this, [this](int index)
    {
    if (index == 0)
      {
      this->setGPUMemoryMegabytes(0.);
      return;
      }
    // Set: the last value set, otherwise the memory reported (4 GB unknown)
    const double reported = reportedGPUMemoryMegabytes();
    const double set = QSettings().value(GPUMemorySetKey, reported > 0. ? reported : 4096.).toDouble();
    this->setGPUMemoryMegabytes(std::max(MinimumGPUMemoryMegabytes, set));
    });
  QObject::connect(d->GPUMemoryField, &qSlicerAstroValueField::valueChanged, this, [this](double gigabytes)
    {
    this->setGPUMemoryMegabytes(gigabytes * 1024.);
    });
  QObject::connect(d->LargeDataField, &qSlicerAstroValueField::valueChanged, this,
                   &qSlicerAstroSettingsPage::setLargeDataPercent);
  QObject::connect(d->ScenesEdit, &QLineEdit::editingFinished, this, [this, d]()
    {
    this->setScenesDirectory(d->ScenesEdit->text());
    });
  QObject::connect(browse, &QPushButton::clicked, this, [this, d]()
    {
    const QString directory = QFileDialog::getExistingDirectory(this, Tr("Folder of the saved scenes"),
                                                                d->ScenesEdit->text());
    if (!directory.isEmpty())
      {
      this->setScenesDirectory(directory);
      }
    });
  QObject::connect(d->FFmpegEdit, &QLineEdit::editingFinished, this, [this, d]()
    {
    qSlicerAstroFFmpeg::instance()->setChosenProgram(QDir::fromNativeSeparators(d->FFmpegEdit->text().trimmed()));
    });
  QObject::connect(ffmpegBrowse, &QPushButton::clicked, this, [this]()
    {
    // (the window of the system)
    const QString program = QFileDialog::getOpenFileName(this, Tr("FFmpeg program"),
                                                         qSlicerAstroFFmpeg::instance()->program());
    if (!program.isEmpty())
      {
      qSlicerAstroFFmpeg::instance()->setChosenProgram(program);
      }
    });
  QObject::connect(qSlicerAstroFFmpeg::instance(), &qSlicerAstroFFmpeg::changed, this,
                   [this]() { this->updateFromSettings(); });
  QObject::connect(d->VOEdit, &QLineEdit::editingFinished, this, [this, d]()
    {
    this->setVODirectory(d->VOEdit->text());
    });
  QObject::connect(voBrowse, &QPushButton::clicked, this, [this, d]()
    {
    const QString directory = QFileDialog::getExistingDirectory(this, Tr("VO folder"), d->VOEdit->text());
    if (!directory.isEmpty())
      {
      this->setVODirectory(directory);
      }
    });
  QObject::connect(d->VOSizeField, &qSlicerAstroValueField::valueChanged, this,
                   &qSlicerAstroSettingsPage::setVOMaximumGigabytes);
  QObject::connect(d->VOWorkersField, &qSlicerAstroValueField::valueChanged, this,
                   &qSlicerAstroSettingsPage::setVOWorkers);
}

//-----------------------------------------------------------------------------
qSlicerAstroSettingsPage::~qSlicerAstroSettingsPage() = default;

//-----------------------------------------------------------------------------
bool qSlicerAstroSettingsPage::saveCompressed()
{
  return QSettings().value(SaveCompressedKey, false).toBool();
}

//-----------------------------------------------------------------------------
bool qSlicerAstroSettingsPage::wcsAxes2D()
{
  return QSettings().value(WCSAxes2DKey, true).toBool();
}

//-----------------------------------------------------------------------------
bool qSlicerAstroSettingsPage::wcsAxes3D()
{
  return QSettings().value(WCSAxes3DKey, false).toBool();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSettingsPage::applyWCSAxes2D()
{
  ApplyWCSAxes("vtkMRMLSliceNode", wcsAxes2D());
}

//-----------------------------------------------------------------------------
void qSlicerAstroSettingsPage::applyWCSAxes3D()
{
  ApplyWCSAxes("vtkMRMLViewNode", wcsAxes3D());
}

//-----------------------------------------------------------------------------
int qSlicerAstroSettingsPage::volumeRenderingQuality()
{
  return QSettings().value(QualityKey, vtkMRMLViewNode::Normal).toInt();
}

//-----------------------------------------------------------------------------
QString qSlicerAstroSettingsPage::volumeRenderingMethod()
{
  const QString method = QSettings().value(MethodKey).toString();
  if (method == "CPU" || method == "GPU")
    {
    return method;
    }
  // not chosen: the CPU where the OpenGL renders on the processor by
  // interpreting the shaders (the ray casting of a frame then takes
  // seconds), the GPU otherwise. Only Apple's OpenGL does (and on Linux an
  // OpenGL window without a display would end the application).
#ifdef Q_OS_MACOS
  return interpretsShaders(openGLRenderer()) ? QString("CPU") : QString("GPU");
#else
  return QString("GPU");
#endif
}

//-----------------------------------------------------------------------------
namespace
{
struct OpenGLInfo
{
  QString Renderer;
  double MemoryMegabytes{0.}; // 0: not reported, -1: not readable (VTK)
};

// read once (a window of one pixel, not shown; on Linux it needs a display)
const OpenGLInfo& ReadOpenGLInfo()
{
  static bool read = false;
  static OpenGLInfo info;
  if (read)
    {
    return info;
    }
  read = true;
  vtkNew<vtkRenderWindow> window;
  window->SetOffScreenRendering(1);
  window->SetSize(1, 1);
  window->Initialize();
  vtkOpenGLRenderWindow* openGLWindow = vtkOpenGLRenderWindow::SafeDownCast(window);
  if (!openGLWindow || !window->GetInitialized())
    {
    return info;
    }
  // "OpenGL renderer string:  <name>"
  const QString capabilities = QString::fromUtf8(openGLWindow->ReportCapabilities());
  const QString prefix = "OpenGL renderer string:";
  for (const QString& line : capabilities.split('\n'))
    {
    if (line.startsWith(prefix))
      {
      info.Renderer = line.mid(prefix.size()).trimmed();
      break;
      }
    }
  openGLWindow->MakeCurrent();
  const double bytes = ReportedGPUMemory(openGLWindow, 0);
  info.MemoryMegabytes = bytes > 0. ? bytes / (1024. * 1024.) : (bytes < 0. ? -1. : 0.);
  window->Finalize();
  return info;
}
} // end of anonymous namespace

//-----------------------------------------------------------------------------
QString qSlicerAstroSettingsPage::openGLRenderer()
{
  return ReadOpenGLInfo().Renderer;
}

//-----------------------------------------------------------------------------
double qSlicerAstroSettingsPage::reportedGPUMemoryMegabytes()
{
  return ReadOpenGLInfo().MemoryMegabytes;
}

//-----------------------------------------------------------------------------
double qSlicerAstroSettingsPage::gpuMemoryMegabytes()
{
  return std::max(0., QSettings().value(GPUMemoryKey, 0.).toDouble());
}

//-----------------------------------------------------------------------------
QString qSlicerAstroSettingsPage::automaticGPUMemoryText()
{
  const double reported = reportedGPUMemoryMegabytes();
  if (reported > 0.)
    {
    return qSlicerAstroSettingsPage::tr("Automatic: %1 GB, reported by the graphics driver.")
      .arg(reported / 1024., 0, 'f', 1);
    }
  if (reported < 0.)
    {
    return qSlicerAstroSettingsPage::tr("Automatic: 256 MB, the default of 3D Slicer.");
    }
  return qSlicerAstroSettingsPage::tr("Automatic: not reported by the graphics driver; the cubes are rendered "
                                      "from bricks only when larger than the largest 3D texture.");
}

//-----------------------------------------------------------------------------
bool qSlicerAstroSettingsPage::interpretsShaders(const QString& renderer)
{
  // Apple's OpenGL without a GPU (a Mac in a virtual machine, as the macOS
  // runners of GitHub): the fragment shaders are interpreted
  // (libGLProgrammability). Mesa's llvmpipe compiles them: the GPU ray
  // casting stays fast enough there.
  return renderer.contains("Apple Software Renderer");
}

//-----------------------------------------------------------------------------
double qSlicerAstroSettingsPage::autoShow3DMaximumMegabytes()
{
  return QSettings().value(AutoShow3DKey, 1024.).toDouble();
}

//-----------------------------------------------------------------------------
double qSlicerAstroSettingsPage::largeDataPercent()
{
  return 100. * QSettings().value(LargeDataKey, 0.25).toDouble();
}

//-----------------------------------------------------------------------------
QString qSlicerAstroSettingsPage::scenesDirectory()
{
  const QString defaultDirectory = QDir(QDir::homePath()).filePath("SlicerAstro/Scenes");
  const QString directory = QSettings().value(ScenesKey, defaultDirectory).toString();
  return directory.isEmpty() ? defaultDirectory : directory;
}

//-----------------------------------------------------------------------------
QString qSlicerAstroSettingsPage::voDirectory()
{
  // default: next to the scenes folder (<home>/SlicerAstro/VO)
  QDir scenes(scenesDirectory());
  const QString parent = scenes.cdUp() ? scenes.absolutePath() : QDir(QDir::homePath()).filePath("SlicerAstro");
  const QString defaultDirectory = QDir(parent).filePath("VO");
  const QString directory = QSettings().value(VODirectoryKey, defaultDirectory).toString();
  return directory.isEmpty() ? defaultDirectory : directory;
}

//-----------------------------------------------------------------------------
double qSlicerAstroSettingsPage::voMaximumGigabytes()
{
  return std::max(1., QSettings().value(VOMaximumSizeKey, 20.).toDouble());
}

//-----------------------------------------------------------------------------
int qSlicerAstroSettingsPage::voWorkers()
{
  return std::max(1, std::min(8, QSettings().value(VOWorkersKey, 3).toInt()));
}

//-----------------------------------------------------------------------------
void qSlicerAstroSettingsPage::applySettings(vtkSlicerAstroVolumeLogic* logic)
{
  if (!logic)
    {
    logic = AstroVolumeLogic();
    }
  if (!logic)
    {
    return;
    }
  logic->SetSaveCompressed(saveCompressed());
  logic->SetDefaultVolumeRenderingQuality(volumeRenderingQuality());
  logic->SetAutoShow3DMaximumMegabytes(autoShow3DMaximumMegabytes());
  logic->SetGPUMemorySize(static_cast<int>(std::lround(gpuMemoryMegabytes())));
  // the renderer of the new renderings (the renderings of the scene: when
  // the setting changes)
  logic->SetVolumeRenderingMethod(volumeRenderingMethod().toStdString(), false);
}

//-----------------------------------------------------------------------------
qSlicerAstroSettingsPage* qSlicerAstroSettingsPage::showSettings(QWidget* parent)
{
  QWidget* target = qSlicerAstroPage::targetFor(parent);
  if (!target)
    {
    return nullptr;
    }
  // one page per window
  qSlicerAstroSettingsPage* page = target->findChild<qSlicerAstroSettingsPage*>(
    "SlicerAstroSettings", Qt::FindDirectChildrenOnly);
  if (!page)
    {
    page = new qSlicerAstroSettingsPage(target);
    }
  page->updateFromSettings();
  page->showIn(target);
  return page;
}

//-----------------------------------------------------------------------------
void qSlicerAstroSettingsPage::updateFromSettings()
{
  Q_D(qSlicerAstroSettingsPage);
  const QString mode = qSlicerAstroTheme::instance()->mode();
  const QSignalBlocker themeBlocker(d->ThemeButton);
  d->ThemeButton->setCurrentIndex(mode == "light" ? 1 : (mode == "system" ? 2 : 0));
  const QSignalBlocker methodBlocker(d->MethodButton);
  d->MethodButton->setCurrentIndex(volumeRenderingMethod() == "CPU" ? 1 : 0);
  const QSignalBlocker compressedBlocker(d->CompressedCheckBox);
  d->CompressedCheckBox->setChecked(saveCompressed());
  const QSignalBlocker axes2DBlocker(d->WCSAxes2DCheckBox);
  d->WCSAxes2DCheckBox->setChecked(wcsAxes2D());
  const QSignalBlocker axes3DBlocker(d->WCSAxes3DCheckBox);
  d->WCSAxes3DCheckBox->setChecked(wcsAxes3D());
  const QSignalBlocker qualityBlocker(d->QualityButton);
  d->QualityButton->setCurrentIndex(std::max(0, std::min(2, volumeRenderingQuality())));
  const QSignalBlocker autoShowBlocker(d->AutoShowField);
  d->AutoShowField->setValue(autoShow3DMaximumMegabytes());
  const double memory = gpuMemoryMegabytes();
  const double reported = reportedGPUMemoryMegabytes();
  const QSignalBlocker memoryButtonBlocker(d->GPUMemoryButton);
  d->GPUMemoryButton->setCurrentIndex(memory > 0. ? 1 : 0);
  const QSignalBlocker memoryFieldBlocker(d->GPUMemoryField);
  // automatic: the memory reported, shown greyed
  d->GPUMemoryField->setValue((memory > 0. ? memory : (reported > 0. ? reported : 256.)) / 1024.);
  d->GPUMemoryField->setEnabled(memory > 0.);
  const QSignalBlocker largeBlocker(d->LargeDataField);
  d->LargeDataField->setValue(largeDataPercent());
  const QSignalBlocker scenesBlocker(d->ScenesEdit);
  d->ScenesEdit->setText(QDir::toNativeSeparators(scenesDirectory()));
  const QSignalBlocker ffmpegBlocker(d->FFmpegEdit);
  const QString foundProgram = qSlicerAstroFFmpeg::instance()->program();
  d->FFmpegEdit->setText(QDir::toNativeSeparators(qSlicerAstroFFmpeg::instance()->chosenProgram()));
  d->FFmpegEdit->setPlaceholderText(foundProgram.isEmpty() ? Tr("Not found") : QDir::toNativeSeparators(foundProgram));
  const QSignalBlocker voBlocker(d->VOEdit);
  d->VOEdit->setText(QDir::toNativeSeparators(voDirectory()));
  const QSignalBlocker voSizeBlocker(d->VOSizeField);
  d->VOSizeField->setValue(voMaximumGigabytes());
  const QSignalBlocker voWorkersBlocker(d->VOWorkersField);
  d->VOWorkersField->setValue(voWorkers());
  const QSignalBlocker vrBackendBlocker(d->VRBackendButton);
  d->VRBackendButton->setCurrentIndex(virtualRealityBackend() == "SteamVR" ? 1 : 0);
  const QSignalBlocker vrHandsBlocker(d->VRHandsCheckBox);
  d->VRHandsCheckBox->setChecked(virtualRealityHandGestures());
  const QSignalBlocker vrPassthroughBlocker(d->VRPassthroughCheckBox);
  d->VRPassthroughCheckBox->setChecked(virtualRealityPassthrough());
  const QSignalBlocker vrHintsBlocker(d->VRHintsCheckBox);
  d->VRHintsCheckBox->setChecked(virtualRealityHints());
  const QSignalBlocker vrMusicBlocker(d->VRMusicCheckBox);
  d->VRMusicCheckBox->setChecked(virtualRealityMusic());
}

//-----------------------------------------------------------------------------
QString qSlicerAstroSettingsPage::virtualRealityBackend()
{
  const QString backend = QSettings().value(VRBackendKey, "OpenXR").toString();
  return backend == "SteamVR" ? backend : QString("OpenXR");
}

//-----------------------------------------------------------------------------
bool qSlicerAstroSettingsPage::virtualRealityHandGestures()
{
  return QSettings().value(VRHandGesturesKey, true).toBool();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSettingsPage::setVirtualRealityHandGestures(bool enabled)
{
  QSettings().setValue(VRHandGesturesKey, enabled);
  this->updateFromSettings();
}

//-----------------------------------------------------------------------------
bool qSlicerAstroSettingsPage::virtualRealityPassthrough()
{
  return QSettings().value(VRPassthroughKey, false).toBool();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSettingsPage::setVirtualRealityPassthrough(bool enabled)
{
  QSettings().setValue(VRPassthroughKey, enabled);
  // a session in the headset follows (AstroWorkbenchLib.VRSession)
  this->updateFromSettings();
}

//-----------------------------------------------------------------------------
bool qSlicerAstroSettingsPage::virtualRealityHints()
{
  return QSettings().value(VRHintsKey, true).toBool();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSettingsPage::setVirtualRealityHints(bool enabled)
{
  QSettings().setValue(VRHintsKey, enabled);
  // a session in the headset follows (AstroWorkbenchLib.VRHints)
  this->updateFromSettings();
}

//-----------------------------------------------------------------------------
bool qSlicerAstroSettingsPage::virtualRealityMusic()
{
  return QSettings().value(VRMusicKey, true).toBool();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSettingsPage::setVirtualRealityMusic(bool enabled)
{
  QSettings().setValue(VRMusicKey, enabled);
  // a session in the headset follows (AstroWorkbenchLib.VRMusic)
  this->updateFromSettings();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSettingsPage::setVirtualRealityBackend(const QString& backend)
{
  QSettings().setValue(VRBackendKey, backend == "SteamVR" ? QString("SteamVR") : QString("OpenXR"));
  this->updateFromSettings();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSettingsPage::testVirtualReality()
{
  Q_D(qSlicerAstroSettingsPage);
#ifdef Slicer_USE_PYTHONQT
  qSlicerApplication* app = qSlicerApplication::application();
  if (app && app->pythonManager())
    {
    d->VRTestButton->setEnabled(false);
    d->VRMessage->showMessage("info", Tr("Looking for the headset…"));
    // the page goes to the test (kept by its callback until it finishes)
    const QString name = QString("_astroSettingsPage%1").arg(reinterpret_cast<quintptr>(this));
    app->pythonManager()->addObjectToPythonMain(name, this);
    app->pythonManager()->executeString(
      QString("__import__('AstroWorkbenchLib.VRSetup').VRSetup.startTest(%1)\ndel %1").arg(name));
    return;
    }
#endif
  d->VRMessage->showMessage("error", Tr("Virtual reality needs Python (not available in this build)."));
}

//-----------------------------------------------------------------------------
void qSlicerAstroSettingsPage::showVirtualRealityTestResult(bool ok, const QString& message, const QString& hint)
{
  Q_D(qSlicerAstroSettingsPage);
  d->VRTestButton->setEnabled(true);
  const QString text = hint.isEmpty() ? message : QString("%1\n%2").arg(message, hint);
  d->VRMessage->showMessage(ok ? "success" : "warning", text);
}

//-----------------------------------------------------------------------------
void qSlicerAstroSettingsPage::setSaveCompressed(bool compressed)
{
  QSettings().setValue(SaveCompressedKey, compressed);
  applySettings();
  this->updateFromSettings();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSettingsPage::setWCSAxes2D(bool visible)
{
  QSettings().setValue(WCSAxes2DKey, visible);
  applyWCSAxes2D();
  this->updateFromSettings();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSettingsPage::setWCSAxes3D(bool visible)
{
  QSettings().setValue(WCSAxes3DKey, visible);
  applyWCSAxes3D();
  this->updateFromSettings();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSettingsPage::setVolumeRenderingQuality(int quality)
{
  QSettings().setValue(QualityKey, quality);
  applySettings();
  this->updateFromSettings();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSettingsPage::setVolumeRenderingMethod(const QString& method)
{
  const QString value = method.toUpper() == "CPU" ? QString("CPU") : QString("GPU");
  QSettings().setValue(MethodKey, value);
  // Slicer's own setting of the default method (its Volume rendering
  // settings) follows
  QSettings().setValue("VolumeRendering/RenderingMethod", value == "CPU" ?
                         "vtkMRMLCPURayCastVolumeRenderingDisplayNode" : "vtkMRMLGPURayCastVolumeRenderingDisplayNode");
  vtkSlicerAstroVolumeLogic* logic = AstroVolumeLogic();
  if (logic)
    {
    logic->SetVolumeRenderingMethod(value.toStdString(), true);
    }
  this->updateFromSettings();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSettingsPage::setGPUMemoryMegabytes(double megabytes)
{
  const int value = static_cast<int>(std::lround(std::max(0., megabytes)));
  QSettings settings;
  settings.setValue(GPUMemoryKey, value);
  if (value > 0)
    {
    settings.setValue(GPUMemorySetKey, value);
    }
  // Slicer's own setting follows (the text of its GPU memory selector), as
  // it sets the views at startup
  settings.setValue(SlicerGPUMemoryKey, value > 0 ? QString("%1 MB").arg(value) : QString("0 MB (Default)"));
  applySettings();
  this->updateFromSettings();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSettingsPage::setAutoShow3DMaximumMegabytes(double megabytes)
{
  QSettings().setValue(AutoShow3DKey, std::max(0., megabytes));
  applySettings();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSettingsPage::setLargeDataPercent(double percent)
{
  QSettings().setValue(LargeDataKey, std::max(0.01, std::min(1., percent / 100.)));
}

//-----------------------------------------------------------------------------
void qSlicerAstroSettingsPage::setScenesDirectory(const QString& directory)
{
  if (!directory.trimmed().isEmpty())
    {
    QSettings().setValue(ScenesKey, QDir::fromNativeSeparators(directory.trimmed()));
    }
  this->updateFromSettings();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSettingsPage::setVODirectory(const QString& directory)
{
  const QString folder = QDir::fromNativeSeparators(directory.trimmed());
  if (!folder.isEmpty() && folder != voDirectory())
    {
    QSettings().setValue(VODirectoryKey, folder);
    emit this->voSettingsChanged();
    }
  this->updateFromSettings();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSettingsPage::setVOMaximumGigabytes(double gigabytes)
{
  QSettings().setValue(VOMaximumSizeKey, std::max(1., gigabytes));
  emit this->voSettingsChanged();
}

//-----------------------------------------------------------------------------
void qSlicerAstroSettingsPage::setVOWorkers(double workers)
{
  QSettings().setValue(VOWorkersKey, std::max(1, std::min(8, static_cast<int>(workers + 0.5))));
  emit this->voSettingsChanged();
}
