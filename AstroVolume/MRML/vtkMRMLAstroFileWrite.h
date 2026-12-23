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

#ifndef __vtkMRMLAstroFileWrite_h
#define __vtkMRMLAstroFileWrite_h

// VTK includes
#include <vtkImageData.h>
#include <vtkNew.h>
#include <vtkObject.h>
#include <vtkSmartPointer.h>
#include <vtkTimeStamp.h>

// vtkFits includes
#include <vtkFITSWriter.h>

#include <vtkSlicerAstroVolumeModuleMRMLExport.h>

// STD includes
#include <functional>
#include <string>

/// \brief The writing of a FITS data cube or mask, without the MRML scene.
///
/// A storage node prepares it in the main thread (PrepareWrite): the header
/// and the voxels as they are at that moment. Execute() uses no MRML node, so
/// it can run in a worker thread while the user goes on; the storage node
/// then takes the result, in the main thread (FinishWrite).
///
/// The voxels of a mask are merged in an image of their own (as for every
/// saving): the mask can be edited meanwhile. The voxels of a data cube are
/// shared, not copied: they are not edited in SlicerAstro (the modules make
/// new volumes); if a script changes them meanwhile, the writing fails and an
/// existing file is not changed.
/// \ingroup SlicerAstro_QtModules_AstroVolumeNode
class VTK_MRML_ASTRO_EXPORT vtkMRMLAstroFileWrite : public vtkObject
{
public:
  static vtkMRMLAstroFileWrite* New();
  vtkTypeMacro(vtkMRMLAstroFileWrite, vtkObject);
  void PrintSelf(ostream& os, vtkIndent indent) override;

  /// The writer, with the header
  vtkFITSWriter* GetWriter() { return this->Writer; }
  void SetFileName(const std::string& fileName);
  std::string GetFileName() const { return this->FileName; }
  /// The voxels of now (shared) and the time of this state of the data: what
  /// is modified later is not in the file
  void SetImageData(vtkImageData* image);
  vtkTimeStamp GetSnapshotTime() const { return this->SnapshotTime; }

  /// Write the file (any thread, once). False: an error or cancelled, the
  /// file is as it was before.
  bool Execute();

  /// Write the file and return when it is written, for a storage node that
  /// must know the result (e.g. the Save data dialog of 3D Slicer, which then
  /// saves the scene with the names of the files). In the application, a large
  /// file is written by the runner, in a worker thread: the window is not
  /// frozen, it shows the progress and Cancel, and no other input is accepted.
  /// Otherwise (small file, no runner) as Execute().
  bool ExecuteAndWait();

  /// Runs work in a worker thread and returns true when it is done, or false
  /// at once if it cannot (the work was not run). label describes the work,
  /// progress returns 0 to 100, cancel requests to stop it. Set by the module.
  typedef std::function<bool(const std::string& label, const std::function<void()>& work,
                             const std::function<int()>& progress,
                             const std::function<void()>& cancel)> RunnerType;
  static void SetRunner(const RunnerType& runner);

  /// \name From any thread, also during Execute()
  //@{
  double GetProgress() const { return this->Writer->GetWriteProgress(); }
  void Cancel() { this->Writer->CancelWrite(); }
  bool IsCancelled() const { return this->Writer->IsWriteCancelled(); }
  //@}

  /// \name The results, after Execute()
  //@{
  bool GetSuccess() const { return this->Success; }
  std::string GetErrorMessage() const { return this->ErrorMessage; }
  /// The reason of the error in a few words, for the user (after "...could
  /// not be saved: "; GetErrorMessage has the details)
  std::string GetErrorSummary() const;
  //@}

protected:
  vtkMRMLAstroFileWrite();
  ~vtkMRMLAstroFileWrite() override;

  static void ProcessWriterError(vtkObject* caller, unsigned long event, void* clientData, void* callData);

  std::string FileName;
  vtkNew<vtkFITSWriter> Writer;
  vtkNew<vtkImageData> ImageData;
  vtkTimeStamp SnapshotTime;
  vtkMTimeType VoxelsTime{0};
  std::string ErrorMessage;
  bool Success{false};

private:
  vtkMRMLAstroFileWrite(const vtkMRMLAstroFileWrite&) = delete;
  void operator=(const vtkMRMLAstroFileWrite&) = delete;
};

#endif
