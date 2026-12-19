/*==============================================================================

  Copyright (c) Kapteyn Astronomical Institute
  University of Groningen, Groningen, Netherlands. All Rights Reserved.

  See COPYRIGHT.txt
  or http://www.slicer.org/copyright/copyright.txt for details.

  This file was originally developed by Davide Punzo, punzodavide@hotmail.it.

==============================================================================*/

// GPU (OpenGL) smoothing filters compared with the CPU (vtkSMPTools) filters
// on synthetic cubes with blank (NaN) voxels, for float and double inputs and
// for all the shader paths (single-pass 3D kernels, separable multi-pass
// kernels, iterative gradient with even and odd iteration counts).
// Also checks that the input image is not modified. Requires an OpenGL
// context (run with a display, e.g. xvfb-run).

#include "vtkAstroImageGradientSmooth.h"
#include "vtkAstroImageKernelSmooth.h"
#include "vtkAstroImageSeparableSmooth.h"
#include "vtkAstroOpenGLImageBox.h"
#include "vtkAstroOpenGLImageGaussian.h"
#include "vtkAstroOpenGLImageGradient.h"
#include "vtkAstroOpenGLImageAlgorithmHelper.h"

// VTK includes
#include <vtkDoubleArray.h>
#include <vtkImageData.h>
#include <vtkNew.h>
#include <vtkPointData.h>
#include <vtkRenderWindow.h>
#include <vtkSmartPointer.h>

// STD includes
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <limits>
#include <random>
#include <vector>

namespace
{
const int Dims[3] = {31, 23, 17};
const double SigmatoFWHM = 2.3548200450309493;
int failures = 0;
/// SLICERASTRO_GPU_DIAGNOSTIC: where the GPU results differ (see Diagnose)
bool diagnostics = false;
/// the input of the filters compared last (Diagnose: blanks of the input)
vtkImageData* currentInput = nullptr;

//----------------------------------------------------------------------------
vtkSmartPointer<vtkImageData> MakeCube(int scalarType, bool withBlanks)
{
  vtkSmartPointer<vtkImageData> image = vtkSmartPointer<vtkImageData>::New();
  image->SetDimensions(Dims[0], Dims[1], Dims[2]);
  image->AllocateScalars(scalarType, 1);
  std::mt19937 generator(7);
  std::normal_distribution<double> noise(0., 1.);
  vtkDataArray* scalars = image->GetPointData()->GetScalars();
  for (vtkIdType i = 0; i < image->GetNumberOfPoints(); ++i)
    {
    const bool blank = withBlanks && (i * 2654435761u) % 37 == 0;
    scalars->SetTuple1(i, blank ? std::numeric_limits<double>::quiet_NaN() : noise(generator));
    }
  return image;
}

//----------------------------------------------------------------------------
std::vector<double> Values(vtkImageData* image)
{
  std::vector<double> values(image->GetNumberOfPoints());
  for (vtkIdType i = 0; i < image->GetNumberOfPoints(); ++i)
    values[i] = image->GetPointData()->GetScalars()->GetTuple1(i);
  return values;
}

//----------------------------------------------------------------------------
/// Diagnostics: the voxels where the GPU differs, by kind: U a texel left
/// unwritten (the value the slices are cleared to,
/// vtkAstroOpenGLImageAlgorithmHelper::DiagnosticClearValue), N NaN computed
/// by the GPU, X a wrong value; per slice the count and the bounding box of
/// each kind, and the map of the first slices with differences (lower case:
/// a blank of the input there, '.' equal, 'b' a blank of the input, equal).
void Diagnose(const std::vector<double>& g, const std::vector<double>& c, double tolerance)
{
  const double sentinel = vtkAstroOpenGLImageAlgorithmHelper::DiagnosticClearValue;
  const std::vector<double> input = currentInput ? Values(currentInput) : std::vector<double>();
  const int sliceSize = Dims[0] * Dims[1];
  int maps = 0;
  for (int z = 0; z < Dims[2]; ++z)
    {
    std::string map;
    int count[3] = {0, 0, 0};
    int box[3][4] = {{Dims[0], -1, Dims[1], -1}, {Dims[0], -1, Dims[1], -1}, {Dims[0], -1, Dims[1], -1}};
    for (int y = Dims[1] - 1; y >= 0; --y)
      {
      for (int x = 0; x < Dims[0]; ++x)
        {
        const size_t i = static_cast<size_t>(z) * sliceSize + static_cast<size_t>(y) * Dims[0] + x;
        const bool blank = !input.empty() && std::isnan(input[i]);
        int kind = -1;
        if (std::fabs(g[i] - sentinel) < 0.5)
          kind = 0;
        else if (std::isnan(g[i]) != std::isnan(c[i]))
          kind = 1;
        else if (!std::isnan(c[i]) && std::fabs(g[i] - c[i]) >= tolerance)
          kind = 2;
        if (kind < 0)
          {
          map += blank ? 'b' : '.';
          continue;
          }
        ++count[kind];
        box[kind][0] = std::min(box[kind][0], x);
        box[kind][1] = std::max(box[kind][1], x);
        box[kind][2] = std::min(box[kind][2], y);
        box[kind][3] = std::max(box[kind][3], y);
        map += blank ? "unx"[kind] : "UNX"[kind];
        }
      map += '\n';
      }
    if (!count[0] && !count[1] && !count[2])
      {
      continue;
      }
    std::cout << "        z" << z << ":";
    const char* kinds[3] = {"unwritten", "NaN", "wrong"};
    for (int kind = 0; kind < 3; ++kind)
      {
      if (count[kind])
        {
        std::cout << " " << kinds[kind] << " " << count[kind] << " in x " << box[kind][0] << "-" << box[kind][1]
                  << " y " << box[kind][2] << "-" << box[kind][3] << ";";
        }
      }
    std::cout << std::endl;
    if (maps < 3)
      {
      ++maps;
      std::cout << "        map of z" << z << " (top row: y " << Dims[1] - 1 << ")" << std::endl << map;
      }
    }
}

//----------------------------------------------------------------------------
void Compare(vtkImageData* gpu, vtkImageData* cpu, double tolerance, const char* name)
{
  const std::vector<double> g = Values(gpu), c = Values(cpu);
  double maxDiff = 0.;
  size_t maxAt = 0;
  int nanMismatch = 0;
  for (size_t i = 0; i < c.size(); ++i)
    {
    if (std::isnan(g[i]) != std::isnan(c[i]))
      {
      ++nanMismatch;
      continue;
      }
    if (!std::isnan(c[i]) && std::fabs(g[i] - c[i]) > maxDiff)
      {
      maxDiff = std::fabs(g[i] - c[i]);
      maxAt = i;
      }
    }
  const bool ok = nanMismatch == 0 && maxDiff < tolerance;
  std::cout << (ok ? "ok      " : "FAILED  ") << name << ": max difference " << maxDiff
            << ", blank mismatches " << nanMismatch;
  if (!(nanMismatch == 0 && maxDiff < tolerance))
    {
    std::cout << " at (" << maxAt % Dims[0] << ", " << (maxAt / Dims[0]) % Dims[1] << ", "
              << maxAt / (Dims[0] * Dims[1]) << ") gpu " << g[maxAt] << " cpu " << c[maxAt];
    }
  std::cout << std::endl;
  if (nanMismatch)
    {
    // where the blanks differ (SLICERASTRO_GPU_DIAGNOSTIC: by kind, with
    // the maps of the slices)
    int gpuOnly = 0, cpuOnly = 0;
    std::vector<int> perSlice(Dims[2], 0);
    for (size_t i = 0; i < c.size(); ++i)
      {
      if (std::isnan(g[i]) != std::isnan(c[i]))
        {
        ++(std::isnan(g[i]) ? gpuOnly : cpuOnly);
        ++perSlice[i / (Dims[0] * Dims[1])];
        }
      }
    std::cout << "        blank only on the GPU " << gpuOnly << ", only on the CPU " << cpuOnly
              << "; per slice (of " << Dims[0] * Dims[1] << " voxels):";
    for (int z = 0; z < Dims[2]; ++z)
      {
      if (perSlice[z])
        std::cout << " z" << z << "=" << perSlice[z];
      }
    std::cout << std::endl;
    }
  if (!ok && diagnostics)
    Diagnose(g, c, tolerance);
  if (!ok)
    ++failures;
}

//----------------------------------------------------------------------------
void CheckUnchanged(vtkImageData* input, const std::vector<double>& before, const char* name)
{
  const std::vector<double> after = Values(input);
  bool same = after.size() == before.size();
  for (size_t i = 0; same && i < after.size(); ++i)
    same = (after[i] == before[i]) || (std::isnan(after[i]) && std::isnan(before[i]));
  double spacing[3];
  input->GetSpacing(spacing);
  same = same && spacing[0] == 1. && spacing[1] == 1. && spacing[2] == 1.;
  if (!same)
    {
    std::cout << "FAILED  " << name << ": the input image was modified" << std::endl;
    ++failures;
    }
}

//----------------------------------------------------------------------------
vtkSmartPointer<vtkDoubleArray> Gaussian1D(double fwhm, int length)
{
  vtkSmartPointer<vtkDoubleArray> kernel = vtkSmartPointer<vtkDoubleArray>::New();
  const double sigma = fwhm / SigmatoFWHM;
  const int r = (length - 1) / 2;
  double sum = 0.;
  for (int i = -r; i <= r; ++i)
    {
    const double v = std::exp(-i * i / (2. * sigma * sigma));
    kernel->InsertNextValue(v);
    sum += v;
    }
  for (vtkIdType i = 0; i < kernel->GetNumberOfTuples(); ++i)
    kernel->SetValue(i, kernel->GetValue(i) / sum);
  return kernel;
}

//----------------------------------------------------------------------------
vtkSmartPointer<vtkDoubleArray> Gaussian3D(const double fwhm[3], const int length[3])
{
  vtkSmartPointer<vtkDoubleArray> kernel = vtkSmartPointer<vtkDoubleArray>::New();
  const int r[3] = {(length[0] - 1) / 2, (length[1] - 1) / 2, (length[2] - 1) / 2};
  double sum = 0.;
  for (int k = -r[2]; k <= r[2]; ++k)
    for (int j = -r[1]; j <= r[1]; ++j)
      for (int i = -r[0]; i <= r[0]; ++i)
        {
        const double sx = fwhm[0] / SigmatoFWHM, sy = fwhm[1] / SigmatoFWHM, sz = fwhm[2] / SigmatoFWHM;
        const double v = std::exp(-(i * i / (2 * sx * sx) + j * j / (2 * sy * sy) + k * k / (2 * sz * sz)));
        kernel->InsertNextValue(v);
        sum += v;
        }
  for (vtkIdType i = 0; i < kernel->GetNumberOfTuples(); ++i)
    kernel->SetValue(i, kernel->GetValue(i) / sum);
  return kernel;
}

//----------------------------------------------------------------------------
void RunAll(int scalarType, bool withBlanks, vtkRenderWindow* renderWindow)
{
  const std::string suffix = std::string(scalarType == VTK_FLOAT ? " float" : " double") +
                             (withBlanks ? " with blanks" : "");
  const double tolerance = 2e-5; // float GPU arithmetic (data ~ N(0, 1))

  // Box: anisotropic (single pass 3D) and isotropic (separable, 3 passes)
  for (int iso = 0; iso < 2; ++iso)
    {
    vtkSmartPointer<vtkImageData> cube = MakeCube(scalarType, withBlanks);
    currentInput = cube;
    const std::vector<double> before = Values(cube);
    const int n[3] = {iso ? 5 : 3, 5, iso ? 5 : 7};
    vtkNew<vtkAstroOpenGLImageBox> gpu;
    gpu->SetRenderWindow(renderWindow);
    gpu->SetInputData(cube);
    gpu->SetKernelLength(n[0], n[1], n[2]);
    gpu->Update();
    vtkNew<vtkAstroImageKernelSmooth> cpu;
    cpu->SetInputData(cube);
    cpu->SetBoxKernel(n[0], n[1], n[2]);
    cpu->Update();
    Compare(gpu->GetOutput(), cpu->GetOutput(), tolerance,
            ((iso ? "isotropic box" : "anisotropic box") + suffix).c_str());
    CheckUnchanged(cube, before, "box");
    }

  // Gaussian: anisotropic (single pass 3D) and isotropic (separable, 3 passes)
  for (int iso = 0; iso < 2; ++iso)
    {
    vtkSmartPointer<vtkImageData> cube = MakeCube(scalarType, withBlanks);
    currentInput = cube;
    const std::vector<double> before = Values(cube);
    const double fwhm[3] = {iso ? 3. : 2., 3., iso ? 3. : 4.};
    const int length[3] = {iso ? 5 : 3, 5, iso ? 5 : 7};
    vtkNew<vtkAstroOpenGLImageGaussian> gpu;
    gpu->SetRenderWindow(renderWindow);
    gpu->SetInputData(cube);
    gpu->SetKernelLength(length[0], length[1], length[2]);
    gpu->SetFWHM(fwhm[0], fwhm[1], fwhm[2]);
    gpu->SetRotationAngles(0., 0., 0.);
    gpu->Update();
    // a second execution must give the same result (no parameter drift)
    gpu->Modified();
    gpu->Update();
    vtkSmartPointer<vtkImageData> cpuOutput;
    if (iso)
      {
      vtkNew<vtkAstroImageSeparableSmooth> cpu;
      cpu->SetInputData(cube);
      vtkSmartPointer<vtkDoubleArray> kernel = Gaussian1D(fwhm[0], length[0]);
      for (int axis = 0; axis < 3; ++axis)
        cpu->SetAxisKernel(axis, kernel);
      cpu->Update();
      cpuOutput = cpu->GetOutput();
      }
    else
      {
      vtkNew<vtkAstroImageKernelSmooth> cpu;
      cpu->SetInputData(cube);
      cpu->SetKernel(Gaussian3D(fwhm, length), length[0], length[1], length[2]);
      cpu->Update();
      cpuOutput = cpu->GetOutput();
      }
    Compare(gpu->GetOutput(), cpuOutput, tolerance,
            ((iso ? "isotropic Gaussian" : "anisotropic Gaussian") + suffix).c_str());
    CheckUnchanged(cube, before, "Gaussian");
    }

  // Gradient: even and odd number of iterations (GPU ping-pong)
  for (int iterations : {4, 7})
    {
    vtkSmartPointer<vtkImageData> cube = MakeCube(scalarType, withBlanks);
    currentInput = cube;
    const std::vector<double> before = Values(cube);
    vtkNew<vtkAstroOpenGLImageGradient> gpu;
    gpu->SetRenderWindow(renderWindow);
    gpu->SetInputData(cube);
    gpu->SetCl(5., 5., 3.);
    gpu->SetK(1.5);
    gpu->SetTimeStep(0.0325);
    gpu->SetRMS(0.8);
    gpu->SetAccuracy(iterations);
    gpu->Update();
    vtkNew<vtkAstroImageGradientSmooth> cpu;
    cpu->SetInputData(cube);
    cpu->SetConductance(5., 5., 3.);
    cpu->SetK(1.5);
    cpu->SetTimeStep(0.0325);
    cpu->SetNoise(0.8);
    cpu->SetNumberOfIterations(iterations);
    cpu->Update();
    Compare(gpu->GetOutput(), cpu->GetOutput(), tolerance,
            ("gradient, " + std::to_string(iterations) + " iterations" + suffix).c_str());
    CheckUnchanged(cube, before, "gradient");
    }
}
//----------------------------------------------------------------------------
// GPU or not: the renderer of the OpenGL context (vtkRenderWindow::ReportCapabilities)
const int SkipReturnCode = 77; // SKIP_RETURN_CODE of the test (CMakeLists.txt)

std::string ToLower(std::string text)
{
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return text;
}

/// The value of a line "key value" of vtkRenderWindow::ReportCapabilities
std::string Capability(const std::string& capabilities, const std::string& key)
{
  const std::size_t start = capabilities.find(key);
  if (start == std::string::npos)
    {
    return "";
    }
  std::size_t end = capabilities.find('\n', start);
  std::string value = capabilities.substr(start + key.size(), end == std::string::npos ? std::string::npos : end - start - key.size());
  value.erase(0, value.find_first_not_of(" \t"));
  return value;
}

/// The GPU filters need OpenGL 3.2 (3D float textures rendered into): the
/// tests are skipped on older contexts (e.g. "GDI Generic", OpenGL 1.1, a
/// Windows without an OpenGL driver). Everywhere else the GPU results are
/// compared with the CPU (as AstroSmoothingSelfTest.py), the software OpenGL
/// of Mesa (llvmpipe) and Apple's OpenGL included: the shaders get no NaN
/// (blanks), GLSL does not require NaN support.
bool HasOpenGL32(const std::string& version)
{
  int major = 0, minor = 0;
  if (std::sscanf(version.c_str(), "%d.%d", &major, &minor) != 2)
    {
    return true; // unknown: tried
    }
  return major > 3 || (major == 3 && minor >= 2);
}

// SLICERASTRO_TEST_GPU: 1/ON runs the GPU tests, 0/OFF skips them, unset
// (auto) runs them with OpenGL 3.2 or later (reason: why they are skipped)
bool RunGPUTests(const std::string& renderer, const std::string& version, std::string& reason)
{
  const char* value = std::getenv("SLICERASTRO_TEST_GPU");
  const std::string choice = value ? ToLower(value) : "";
  if (choice == "1" || choice == "on" || choice == "yes" || choice == "true")
    {
    return true;
    }
  if (choice == "0" || choice == "off" || choice == "no" || choice == "false")
    {
    reason = "SLICERASTRO_TEST_GPU=" + choice;
    return false;
    }
  if (renderer.empty())
    {
    reason = "OpenGL renderer unknown";
    return false;
    }
  if (!HasOpenGL32(version))
    {
    reason = "OpenGL " + version + ", the GPU filters need 3.2 (SLICERASTRO_TEST_GPU=1 runs the comparisons anyway)";
    return false;
    }
  // the renderer of the offscreen context of the filters too (EGL on Linux)
  const std::string filters = vtkAstroOpenGLImageAlgorithmHelper::GetRendererName(nullptr);
  for (const std::string& name : {renderer, filters})
    {
    if (!vtkAstroOpenGLImageAlgorithmHelper::IsRendererSupported(name))
      {
      reason = name + ": not used by the GPU filters (the smoothing runs on the CPU there, "
               "SLICERASTRO_TEST_GPU=1 runs the comparisons anyway)";
      return false;
      }
    }
  return true;
}
} // namespace

//----------------------------------------------------------------------------
int main(int, char*[])
{
  vtkNew<vtkRenderWindow> renderWindow;
  renderWindow->SetShowWindow(false);
  renderWindow->Initialize();
  const std::string capabilities = renderWindow->ReportCapabilities() ? renderWindow->ReportCapabilities() : "";
  const std::string renderer = Capability(capabilities, "OpenGL renderer string:");
  const std::string version = Capability(capabilities, "OpenGL version string:");
  std::cout << "OpenGL renderer: " << (renderer.empty() ? "(unknown)" : renderer)
            << ", version: " << (version.empty() ? "(unknown)" : version) << std::endl;
  std::cout << "OpenGL renderer of the filters (offscreen): "
            << vtkAstroOpenGLImageAlgorithmHelper::GetRendererName(nullptr) << std::endl;
  // the renderers of the GPU filters: all but the Apple Software Renderer
  if (vtkAstroOpenGLImageAlgorithmHelper::IsRendererSupported("Apple Software Renderer") ||
      !vtkAstroOpenGLImageAlgorithmHelper::IsRendererSupported("Apple M2") ||
      !vtkAstroOpenGLImageAlgorithmHelper::IsRendererSupported("llvmpipe (LLVM 19.1.7, 256 bits)") ||
      !vtkAstroOpenGLImageAlgorithmHelper::IsRendererSupported(""))
    {
    std::cerr << "FAILED  vtkAstroOpenGLImageAlgorithmHelper::IsRendererSupported" << std::endl;
    return EXIT_FAILURE;
    }
  if (!renderer.empty() && vtkAstroOpenGLImageAlgorithmHelper::GetRendererName(renderWindow) != renderer)
    {
    std::cerr << "FAILED  vtkAstroOpenGLImageAlgorithmHelper::GetRendererName of the render window: "
              << vtkAstroOpenGLImageAlgorithmHelper::GetRendererName(renderWindow) << std::endl;
    return EXIT_FAILURE;
    }
  // SLICERASTRO_GPU_DIAGNOSTIC: the comparisons on every renderer, three
  // times, with the diagnostics of the GPU filters and of the differences
  const char* diagnosticValue = std::getenv("SLICERASTRO_GPU_DIAGNOSTIC");
  diagnostics = diagnosticValue && *diagnosticValue && std::string(diagnosticValue) != "0";
  if (diagnostics)
    {
    vtkAstroOpenGLImageAlgorithmHelper::SetDiagnostics(true);
    for (int run = 1; run <= 3; ++run)
      {
      std::cout << "== GPU diagnostic, run " << run << " of 3" << std::endl;
      RunAll(VTK_FLOAT, false, nullptr);
      RunAll(VTK_FLOAT, true, nullptr);
      RunAll(VTK_DOUBLE, true, nullptr);
      RunAll(VTK_FLOAT, true, renderWindow);
      }
    vtkAstroOpenGLImageAlgorithmHelper::SetDiagnostics(false);
    std::cout << "== GPU diagnostic: " << failures << " check(s) failed in 3 runs" << std::endl;
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
    }
  std::string reason;
  if (!RunGPUTests(renderer, version, reason))
    {
    std::cout << "vtkAstroOpenGLFiltersTest skipped: " << reason << std::endl;
    return SkipReturnCode;
    }

  // Filters with their own offscreen context, and with a shared render window
  RunAll(VTK_FLOAT, false, nullptr);
  RunAll(VTK_FLOAT, true, nullptr);
  RunAll(VTK_DOUBLE, true, nullptr);
  RunAll(VTK_FLOAT, true, renderWindow);

  // The targets of the draws filled with a value before each draw: the old
  // content of a texel must not reach the result (a new texture is not
  // initialized, e.g. NaN with the Apple Software Renderer: the draws
  // blended with it while VTK left blending on)
  std::cout << "-- targets filled with " << vtkAstroOpenGLImageAlgorithmHelper::DiagnosticClearValue
            << " before each draw" << std::endl;
  vtkAstroOpenGLImageAlgorithmHelper::SetDiagnostics(true);
  RunAll(VTK_FLOAT, true, nullptr);
  RunAll(VTK_FLOAT, true, renderWindow);
  vtkAstroOpenGLImageAlgorithmHelper::SetDiagnostics(false);

  if (failures)
    {
    std::cerr << failures << " check(s) failed" << std::endl;
    return EXIT_FAILURE;
    }
  std::cout << "vtkAstroOpenGLFiltersTest passed" << std::endl;
  return EXIT_SUCCESS;
}
