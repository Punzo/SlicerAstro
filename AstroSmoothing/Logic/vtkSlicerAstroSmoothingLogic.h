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

#ifndef __vtkSlicerAstroSmoothingLogic_h
#define __vtkSlicerAstroSmoothingLogic_h

// Slicer includes
#include "vtkSlicerModuleLogic.h"
class vtkMRMLVolumeNode;
class vtkSlicerAstroVolumeLogic;
// vtk includes
class vtkImageAlgorithm;
class vtkRenderWindow;
// AstroSmoothings includes
#include "vtkSlicerAstroSmoothingModuleLogicExport.h"

// STD includes
#include <atomic>
#include <functional>
#include <string>
class vtkMRMLAstroSmoothingParametersNode;
class vtkMRMLAstroVolumeNode;

/// \class vtkSlicerAstroSmoothingLogic
/// \brief AstroSmoothing module filters a Volume using several techniques.
/// The algorithms are optmized for Astronomical Neutral Hydrogen (HI) data.
///
/// The set of filters are: anisotropic box; anisotropic Gaussian; intensity-driven gradient.
/// These algorithms are available in SlicerAstro as parallelized implementations on both
/// CPU and GPU hardware, offering interactive performance when processing data-cubes
/// of dimensions up to 10^7 voxels and very fast performance (< 3.5 sec)
/// for larger ones (up to 10^8 voxels).

/// The intensity-driven gradient filter, due to its adaptive characteristics,
/// is the optimal choice for HI data. Therefore,
/// it is the default method when the automatic mode has been chosen.
/// This algorithm preserves the detailed structure of the signal with
/// high signal-to-noise ratio (> 3) at the highest resolution, while
/// smoothing only the faint part of the signal (signal-to-noise ratio < 3).
/// For more information regarding the filters and their performance,
/// default parameters, advantages and disadvantages, we refer
/// to 10.1016/j.ascom.2016.09.002.
///
/// \ingroup SlicerAstro_QtModules_AstroSmoothing
class VTK_SLICERASTRO_ASTROSMOOTHING_MODULE_LOGIC_EXPORT vtkSlicerAstroSmoothingLogic
  : public vtkSlicerModuleLogic
{
public:

  static vtkSlicerAstroSmoothingLogic *New();
  vtkTypeMacro(vtkSlicerAstroSmoothingLogic,vtkSlicerModuleLogic);
  void PrintSelf(ostream& os, vtkIndent indent) override;

  /// Set AstroVolume module logic
  void SetAstroVolumeLogic(vtkSlicerAstroVolumeLogic* logic);

  /// Get AstroVolume module logic
  vtkSlicerAstroVolumeLogic* GetAstroVolumeLogic();

  /// Register MRML Node classes to Scene.
  /// Gets called automatically when the MRMLScene is attached to this logic class
  virtual void RegisterNodes() override;

  /// Run smoothing algorithm
  /// \param MRML parameter node
  /// \param vtkRenderWindow to init the GPU algorithm
  /// \return Success flag
  int Apply(vtkMRMLAstroSmoothingParametersNode *pnode, vtkRenderWindow *renderWindow);

#ifndef __VTK_WRAP__
  /// Start the smoothing without blocking the user interface (CPU filters in
  /// a worker thread; the OpenGL filters need the GUI thread and
  /// run synchronously); done(success) is called in the GUI thread at its
  /// end. Returns false if it could not start (done is not called).
  /// Synchronous if synchronous is true.
  bool StartApply(vtkMRMLAstroSmoothingParametersNode *pnode, vtkRenderWindow *renderWindow,
                  const std::function<void(bool)>& done, bool synchronous = false);
#endif

  /// Spectral resolution of the output (FWHM in channels) of a smoothing
  /// along the spectral axis: the spectral FWHM of the input
  /// (vtkMRMLAstroVolumeNode::GetSpectralFWHM) and the one of the kernel
  /// added in quadrature (box: its width; Gaussian: its FWHM along the
  /// spectral axis, rotations included). 0 if the spectral resolution does
  /// not change (2D data, no spectral smoothing, intensity-driven filter).
  static double ComputeSmoothedSpectralFWHM(vtkMRMLAstroVolumeNode* input,
                                            vtkMRMLAstroSmoothingParametersNode* pnode);

  /// Beam of the data after a Gaussian smoothing: the beam of the input
  /// convolved with the kernel projected on the sky (its 3D covariance,
  /// rotations included, marginalized over the spectral axis and mapped to
  /// the sky with the WCS at the centre of the field). Beams as (major, minor,
  /// position angle): FWHM in arc seconds, degrees from north through east.
  /// Also the Gaussian of the kernel on the sky (kernel). Returns false if
  /// the input has no beam or no celestial WCS, or the filter is not Gaussian.
  static bool ComputeSmoothedBeam(vtkMRMLAstroVolumeNode* input, vtkMRMLAstroSmoothingParametersNode* pnode,
                                  double newBeam[3], double kernel[3]);

  /// GPU backend used when the parameters node selects the GPU hardware:
  /// "OpenGL", or an empty string if SlicerAstro has been built without GPU
  /// support.
  static std::string GetGPUBackend();

  /// Description of the GPU backend in use.
  static std::string GetGPUBackendDescription();

  /// Progress (0-100) of the CPU filter in progress (thread safe), and
  /// cancel request (Apply returns 0).
  int GetSmoothingProgress() { return this->SmoothingProgress; }
  void CancelSmoothing() { this->SmoothingCancelRequested = true; }


protected:
  /// The filter of the parameters (Apply, StartApply)
  int ApplyFilter(vtkMRMLAstroSmoothingParametersNode *pnode, vtkRenderWindow *renderWindow);

  /// Run a smoothing filter (CPU or GPU) on the input volume of \a pnode and
  /// set its output (without copying the voxels) as the output volume image.
  /// inBackground: the filter runs in the background runner of the AstroVolume
  /// logic (worker thread). The OpenGL filters run in the calling (GUI)
  /// thread: their OpenGL context can not be made current in another thread.
  int RunSmoothingFilter(vtkMRMLAstroSmoothingParametersNode* pnode,
                         vtkImageAlgorithm* filter, const char* filterName, bool inBackground = true);

  vtkSlicerAstroSmoothingLogic();
  virtual ~vtkSlicerAstroSmoothingLogic();

  /// Run anisotropic box filter algorithm on CPU
  /// \param MRML parameter node
  /// \return Success flag
  int AnisotropicBoxCPUFilter(vtkMRMLAstroSmoothingParametersNode *pnode);

  /// Run isotropic box filter algorithm on CPU
  /// \param MRML parameter node
  /// \return Success flag
  int IsotropicBoxCPUFilter(vtkMRMLAstroSmoothingParametersNode *pnode);

  /// Run box filter algorithm on GPU
  /// \param MRML parameter node
  /// \param vtkRenderWindow to init the GPU algorithm
  /// \return Success flag
  int BoxGPUFilter(vtkMRMLAstroSmoothingParametersNode *pnode, vtkRenderWindow* renderWindow);

  /// Run anisotropic Gaussian filter algorithm on CPU
  /// \param MRML parameter node
  /// \return Success flag
  int AnisotropicGaussianCPUFilter(vtkMRMLAstroSmoothingParametersNode *pnode);

  /// Run isotropic Gaussian filter algorithm on CPU
  /// \param MRML parameter node
  /// \return Success flag
  int IsotropicGaussianCPUFilter(vtkMRMLAstroSmoothingParametersNode *pnode);

  /// Run Gaussian filter algorithm on GPU
  /// \param MRML parameter node
  /// \param vtkRenderWindow to init the GPU algorithm
  /// \return Success flag
  int GaussianGPUFilter(vtkMRMLAstroSmoothingParametersNode *pnode, vtkRenderWindow* renderWindow);

  /// Run intensity-driven gradient filter algorithm on CPU
  /// \param MRML parameter node
  /// \return Success flag
  int GradientCPUFilter(vtkMRMLAstroSmoothingParametersNode *pnode);

  /// Run intensity-driven gradient filter algorithm on GPU
  /// \param MRML parameter node
  /// \param vtkRenderWindow to init the GPU algorithm
  /// \return Success flag
  int GradientGPUFilter(vtkMRMLAstroSmoothingParametersNode *pnode, vtkRenderWindow* renderWindow);

private:
  vtkSlicerAstroSmoothingLogic(const vtkSlicerAstroSmoothingLogic&); // Not implemented
  void operator=(const vtkSlicerAstroSmoothingLogic&);           // Not implemented

  class vtkInternal;
  vtkInternal* Internal;

  std::atomic<int> SmoothingProgress{0};
  std::atomic<bool> SmoothingCancelRequested{false};

  /// Name of a filter including the hardware used, e.g. "Box Filter (CPU)".
  std::string FilterName(const char* name) const;
};

#endif

