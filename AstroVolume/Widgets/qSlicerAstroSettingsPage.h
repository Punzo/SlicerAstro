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

#ifndef __qSlicerAstroSettingsPage_h
#define __qSlicerAstroSettingsPage_h

#include "qSlicerAstroPage.h"

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class qSlicerAstroSettingsPagePrivate;
class vtkSlicerAstroVolumeLogic;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// Settings of SlicerAstro, a page in place of the views (no dialog):
/// appearance, 3D views (renderer GPU or CPU, quality, memory of the graphics
/// card, cubes shown in 3D automatically), files (compressed FITS, scenes folder), loading (a part
/// of large files) and the sky search. The changes apply at once and are
/// kept in the application settings (keys SlicerAstro/...).
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroSettingsPage : public qSlicerAstroPage
{
  Q_OBJECT

public:
  explicit qSlicerAstroSettingsPage(QWidget* parent = nullptr);
  ~qSlicerAstroSettingsPage() override;

  /// The settings applied to the AstroVolume logic (at startup and after a
  /// change); nullptr: the logic of the AstroVolume module
  static void applySettings(vtkSlicerAstroVolumeLogic* logic = nullptr);

  /// Show the settings in the window of a widget (the main window: in place
  /// of its views); the page (one per window)
  static qSlicerAstroSettingsPage* showSettings(QWidget* parent = nullptr);

  /// Values (Python: slicer.qSlicerAstroSettingsPage.name(), by the
  /// decorators of qSlicerAstroVolumeModuleWidgetsPythonQtDecorators.h)
  static bool saveCompressed();
  /// Whether the 2D (3D) views show the WCS axes at the start (2D: yes, 3D: no)
  static bool wcsAxes2D();
  static bool wcsAxes3D();
  /// The WCS axes of the settings in the views of the scene and in the new ones
  static void applyWCSAxes2D();
  static void applyWCSAxes3D();
  static int volumeRenderingQuality();
  /// "GPU" or "CPU": the one chosen, else "CPU" where the OpenGL interprets
  /// the shaders (interpretsShaders), "GPU" otherwise
  static QString volumeRenderingMethod();
  /// The renderer of the OpenGL (GL_RENDERER, read once); empty without
  /// OpenGL
  static QString openGLRenderer();
  /// Whether an OpenGL renderer runs the shaders on the processor by
  /// interpreting them ("Apple Software Renderer"): the GPU ray casting of
  /// a cube takes seconds a frame there
  static bool interpretsShaders(const QString& renderer);
  static double autoShow3DMaximumMegabytes();
  /// Memory of the graphics card for the GPU ray casting of the 3D views
  /// (MB): 0 (default) the memory the graphics driver reports
  /// (reportedGPUMemoryMegabytes), otherwise the value set
  static double gpuMemoryMegabytes();
  /// The memory the graphics driver reports (MB, read once): 0 when it does
  /// not report it, -1 with a VTK that cannot read it (3D Slicer: its
  /// default of 256 MB is used)
  static double reportedGPUMemoryMegabytes();
  /// What "Automatic" means on this computer (a sentence for the settings)
  static QString automaticGPUMemoryText();
  static double largeDataPercent();
  static QString scenesDirectory();
  /// Virtual Observatory: the folder of the searches and of the retrieved
  /// data (default: the parent of the scenes folder + /VO), its maximum size
  /// (GB; the oldest retrieved data are removed above it) and the number of
  /// worker processes of the searches
  static QString voDirectory();
  static double voMaximumGigabytes();
  static int voWorkers();
  /// Virtual reality: the backend of SlicerVirtualReality, "OpenXR"
  /// (default) or "SteamVR" (OpenVR)
  static QString virtualRealityBackend();
  /// The hands drive AstroVR when the controllers are put down (default true;
  /// the same key as AstroWorkbenchLib.VRSetup)
  static bool virtualRealityHandGestures();
  /// The room (the cameras of the headset) in place of the Milky Way
  /// (default false; AstroWorkbenchLib.VRSetup)
  static bool virtualRealityPassthrough();
  /// The hint cards beside the hands in the headset (default true;
  /// AstroWorkbenchLib.VRSetup)
  static bool virtualRealityHints();
  /// Holst's "Venus" while in the headset (default true;
  /// AstroWorkbenchLib.VRSetup and VRMusic)
  static bool virtualRealityMusic();

signals:
  /// The settings of the Virtual Observatory changed (folder, size, workers)
  void voSettingsChanged();

public slots:
  /// "OpenXR" or "SteamVR"
  void setVirtualRealityBackend(const QString& backend);
  void setVirtualRealityHandGestures(bool enabled);
  void setVirtualRealityPassthrough(bool enabled);
  void setVirtualRealityHints(bool enabled);
  void setVirtualRealityMusic(bool enabled);
  /// Finds the runtime of the headset and connects to it for a moment
  /// (AstroWorkbenchLib.VRSetup); the result in the card
  void testVirtualReality();
  /// The result of testVirtualReality (called by AstroWorkbenchLib.VRSetup)
  void showVirtualRealityTestResult(bool ok, const QString& message, const QString& hint);
  void setSaveCompressed(bool compressed);
  void setWCSAxes2D(bool visible);
  void setWCSAxes3D(bool visible);
  /// vtkMRMLViewNode::VolumeRenderingQuality (0 adaptive, 1 normal, 2 maximum)
  void setVolumeRenderingQuality(int quality);
  /// "GPU" or "CPU": the renderings of the scene and the new ones
  void setVolumeRenderingMethod(const QString& method);
  void setAutoShow3DMaximumMegabytes(double megabytes);
  /// The memory of the graphics card for the 3D views (MB), 0: automatic;
  /// the 3D views change at once
  void setGPUMemoryMegabytes(double megabytes);
  void setLargeDataPercent(double percent);
  void setScenesDirectory(const QString& directory);
  void setVODirectory(const QString& directory);
  void setVOMaximumGigabytes(double gigabytes);
  void setVOWorkers(double workers);
  /// The fields from the settings
  void updateFromSettings();

protected:
  QScopedPointer<qSlicerAstroSettingsPagePrivate> d_ptr;

private:
  Q_DECLARE_PRIVATE(qSlicerAstroSettingsPage);
  Q_DISABLE_COPY(qSlicerAstroSettingsPage);
};

#endif
