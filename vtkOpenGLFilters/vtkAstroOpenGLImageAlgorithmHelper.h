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

// .NAME vtkAstroOpenGLImageAlgorithmHelper - Help image algorithms use the GPU
// .SECTION Description
// Designed to make it easier to accelerate an image algorithm on the GPU

#ifndef vtkAstroOpenGLImageAlgorithmHelper_h
#define vtkAstroOpenGLImageAlgorithmHelper_h

#include "vtkObject.h"
#include "vtkOpenGLImageAlgorithmHelper.h"
#include "vtkOpenGLFiltersWin32Header.h"

class vtkRenderWindow;
class vtkTextureObject;

#include <algorithm>
#include <string>

/// Restores N values on scope exit (the GPU filters derive shader
/// parameters in place: this keeps the filter parameters unchanged).
template <typename T, int N>
struct vtkAstroRestoreOnExit
{
  explicit vtkAstroRestoreOnExit(T* values) : Values(values) { std::copy(values, values + N, this->Saved); }
  ~vtkAstroRestoreOnExit() { std::copy(this->Saved, this->Saved + N, this->Values); }
  T* Values;
  T Saved[N];
};

class VTK_OPENGLFILTERS_EXPORT vtkAstroOpenGLImageAlgorithmHelper : public vtkOpenGLImageAlgorithmHelper
{
public:
  static vtkAstroOpenGLImageAlgorithmHelper *New();
  vtkTypeMacro(vtkAstroOpenGLImageAlgorithmHelper, vtkOpenGLImageAlgorithmHelper);

  // Description:
  // Execute one-pass filter
  void Execute(
    vtkOpenGLImageAlgorithmCallback *cb,
    vtkImageData *inImage, vtkDataArray *inArray,
    vtkImageData *outImage, int outExt[6],
    const char *vertexCode,
    const char *fragmentCode,
    const char *geometryCode
    );

  // Description:
  // Execute 3-pass filter with different fragmentCode kernels
  void Execute(
    vtkOpenGLImageAlgorithmCallback *cb,
    vtkImageData *inImage, vtkDataArray *inArray,
    vtkImageData *outImage, int outExt[6],
    const char *vertexCode,
    const char *fragmentCodeX,
    const char *fragmentCodeY,
    const char *fragmentCodeZ,
    const char *geometryCode
    );

  // Description:
  // Execute n-pass filter with the same fragmentCode kernel
  void Execute(
    vtkOpenGLImageAlgorithmCallback *cb,
    vtkImageData *inImage, vtkDataArray *inArray,
    vtkImageData *outImage, int outExt[6],
    const char *vertexCode,
    const char *fragmentCode,
    const char *geometryCode,
    const int n
    );

  /// Values outside the image: zero (true, default: zero padding as the CPU
  /// filters) or the nearest edge voxel (false, e.g. for the gradient filter).
  vtkSetMacro(ZeroBorder, bool);
  vtkGetMacro(ZeroBorder, bool);

  /// The blanks (NaN) never reach the shaders: GLSL does not require NaN
  /// support (isnan may answer false, e.g. with Apple's OpenGL), so the
  /// textures get 0 in place of a blank.
  /// false (default): a blank counts as 0, as in the CPU smoothing filters
  /// (their sums skip the blanks).
  /// true (n-pass filter, one component): the blanks stay blank in the output,
  /// and the voxels with a blank among their 6 neighbours keep their value, as
  /// in the CPU gradient filter. If the input has blanks, the fragment code
  /// gets ASTRO_BLANKS defined and a sampler3D frozenTex (1 where the voxel
  /// keeps its value) in place of the line "//ASTRO::Blanks::Dec".
  vtkSetMacro(KeepBlanks, bool);
  vtkGetMacro(KeepBlanks, bool);

  /// The OpenGL renderer (GL_RENDERER) of the filters run with renderWindow,
  /// or with the offscreen window they create for themselves (null, read
  /// once): e.g. "Apple M2", "llvmpipe (LLVM 19.1.7, 256 bits)"; "" without
  /// OpenGL.
  static std::string GetRendererName(vtkRenderWindow* renderWindow);

  /// Whether SlicerAstro uses the GPU filters with this renderer: not with
  /// the "Apple Software Renderer" (macOS without a GPU, e.g. a virtual
  /// machine), where they gave NaN at random (CI, macOS 15 arm64). The cause
  /// was the blending VTK leaves on, fixed in Execute; the renderer stays
  /// excluded until the GPU filters diagnostic of the macOS CI confirms the
  /// fix with it. An unknown renderer ("") is tried.
  static bool IsRendererSupported(const std::string& renderer);

  /// Diagnostics of the GPU filters (vtkAstroOpenGLFiltersTest with
  /// SLICERASTRO_GPU_DIAGNOSTIC, macOS CI), off by default: each slice is
  /// cleared to DiagnosticClearValue before it is drawn (a texel left
  /// unwritten keeps that value; the old content of a target never reaches
  /// the result), and the fragments of the draws are counted: printed with
  /// the viewport, the scissor box and the blending when not as expected.
  static void SetDiagnostics(bool diagnostics);
  static bool GetDiagnostics();
  static constexpr float DiagnosticClearValue = -7777.f;

 protected:
  bool ZeroBorder{true};
  bool KeepBlanks{false};
  void ConfigureBorder(vtkTextureObject* texture);
  vtkAstroOpenGLImageAlgorithmHelper();
  ~vtkAstroOpenGLImageAlgorithmHelper();

 private:
  vtkAstroOpenGLImageAlgorithmHelper(const vtkAstroOpenGLImageAlgorithmHelper&);
  void operator=(const vtkAstroOpenGLImageAlgorithmHelper&);
};

#endif
