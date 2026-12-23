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

// AstroVolume includes
#include <vtkMRMLAstroFileWrite.h>

// VTK includes
#include <vtkCallbackCommand.h>
#include <vtkDataArray.h>
#include <vtkObjectFactory.h>
#include <vtkPointData.h>

// STD includes
#include <exception>

//----------------------------------------------------------------------------
namespace
{
/// (a function: made when it is first used)
vtkMRMLAstroFileWrite::RunnerType& Runner()
{
  static vtkMRMLAstroFileWrite::RunnerType runner;
  return runner;
}
}

//----------------------------------------------------------------------------
vtkStandardNewMacro(vtkMRMLAstroFileWrite);

//----------------------------------------------------------------------------
vtkMRMLAstroFileWrite::vtkMRMLAstroFileWrite()
{
  // the errors of the writer are kept for the user, not printed in a worker thread
  vtkNew<vtkCallbackCommand> errorCallback;
  errorCallback->SetCallback(vtkMRMLAstroFileWrite::ProcessWriterError);
  errorCallback->SetClientData(this);
  this->Writer->AddObserver(vtkCommand::ErrorEvent, errorCallback);
}

//----------------------------------------------------------------------------
vtkMRMLAstroFileWrite::~vtkMRMLAstroFileWrite() = default;

//----------------------------------------------------------------------------
void vtkMRMLAstroFileWrite::PrintSelf(ostream& os, vtkIndent indent)
{
  this->Superclass::PrintSelf(os, indent);
  os << indent << "FileName: " << this->FileName << "\n";
  os << indent << "Success: " << this->Success << "\n";
  os << indent << "ErrorMessage: " << this->ErrorMessage << "\n";
}

//----------------------------------------------------------------------------
void vtkMRMLAstroFileWrite::ProcessWriterError(vtkObject*, unsigned long, void* clientData, void* callData)
{
  vtkMRMLAstroFileWrite* self = static_cast<vtkMRMLAstroFileWrite*>(clientData);
  std::string message = callData ? static_cast<const char*>(callData) : "";
  // without the source line and the object address of vtkErrorMacro
  const size_t start = message.find("): ");
  if (start != std::string::npos)
    {
    message = message.substr(start + 3);
    }
  message.erase(message.find_last_not_of(" \n\r\t") + 1);
  if (!message.empty())
    {
    self->ErrorMessage += (self->ErrorMessage.empty() ? "" : "\n") + message;
    }
}

//----------------------------------------------------------------------------
std::string vtkMRMLAstroFileWrite::GetErrorSummary() const
{
  switch (this->Writer->GetErrorCode())
    {
    case vtkErrorCode::CannotOpenFileError:
      return "the file cannot be created in that folder";
    case vtkErrorCode::OutOfDiskSpaceError:
      return "the file could not be completed (is the disk full?)";
    case vtkFITSWriter::DataChangedError:
      return "the data were changed while they were being saved; save them again";
    case vtkFITSWriter::NotAFileError:
      return "that name is not the name of a file";
    case vtkFITSWriter::CannotReplaceFileError:
      return "the existing file cannot be replaced";
    default:
      return this->ErrorMessage.substr(0, this->ErrorMessage.find('\n'));
    }
}

//----------------------------------------------------------------------------
void vtkMRMLAstroFileWrite::SetFileName(const std::string& fileName)
{
  this->FileName = fileName;
  this->Writer->SetFileName(fileName.c_str());
}

//----------------------------------------------------------------------------
void vtkMRMLAstroFileWrite::SetImageData(vtkImageData* image)
{
  // an image of its own, with the same array of voxels: a node that changes
  // its image, or that is deleted, does not change this one
  this->ImageData->ShallowCopy(image);
  this->Writer->SetInputDataObject(this->ImageData);
  vtkDataArray* voxels = this->ImageData->GetPointData()->GetScalars();
  this->VoxelsTime = voxels ? voxels->GetMTime() : 0;
  this->SnapshotTime.Modified();
}

//----------------------------------------------------------------------------
void vtkMRMLAstroFileWrite::SetRunner(const RunnerType& runner)
{
  Runner() = runner;
}

//----------------------------------------------------------------------------
bool vtkMRMLAstroFileWrite::ExecuteAndWait()
{
  // (a smaller file is written in a moment, also compressed)
  const unsigned long minimumSize = 16 * 1024; // KiB
  const std::string name = this->FileName.substr(this->FileName.find_last_of("/\\") + 1);
  if (Runner() && this->ImageData->GetActualMemorySize() >= minimumSize &&
      Runner()("Saving " + name + "...", [this]() { this->Execute(); },
               [this]() { return static_cast<int>(100. * this->GetProgress()); }, [this]() { this->Cancel(); }))
    {
    return this->Success;
    }
  return this->Execute();
}

//----------------------------------------------------------------------------
bool vtkMRMLAstroFileWrite::Execute()
{
  this->Success = false;
  vtkDataArray* voxels = this->ImageData->GetPointData()->GetScalars();
  if (this->FileName.empty() || !voxels)
    {
    this->ErrorMessage = this->FileName.empty() ? "file name not specified" : "no data to write";
    return false;
    }
  this->Writer->SetVoxelsTime(this->VoxelsTime);
  try
    {
    // (stopped by Cancel: an error of the writer. A Cancel that comes when the
    // complete file is already put in its place is too late: it is saved)
    this->Success = this->Writer->Write() != 0 && !this->Writer->GetWriteError();
    }
  catch (const std::exception& error)
    {
    this->ErrorMessage = "cannot write " + this->FileName + ": " + error.what();
    }
  // the voxels: freed now if nobody else has them
  this->ImageData->Initialize();
  if (!this->Success && this->ErrorMessage.empty() && !this->IsCancelled())
    {
    this->ErrorMessage = this->FileName + " could not be written";
    }
  return this->Success;
}
