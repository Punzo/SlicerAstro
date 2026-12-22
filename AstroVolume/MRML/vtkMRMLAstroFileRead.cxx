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
#include <vtkMRMLAstroFileRead.h>
#include <vtkMRMLAstroSegmentationStorageNode.h>
#include <vtkMRMLAstroVolumeNode.h>

// VTK includes
#include <vtkCallbackCommand.h>
#include <vtkDataArray.h>
#include <vtkDataSetAttributes.h>
#include <vtkErrorCode.h>
#include <vtkImageData.h>
#include <vtkNew.h>
#include <vtkObjectFactory.h>
#include <vtkPointData.h>
#include <vtkSMPThreadLocal.h>
#include <vtkSMPTools.h>

// STD includes
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <new>
#include <set>
#include <system_error>

//----------------------------------------------------------------------------
vtkStandardNewMacro(vtkMRMLAstroFileRead);

namespace
{
// Part of the progress for the reading of the voxels; the rest: what is
// computed from them
const double ReadingFraction = 0.9;

//----------------------------------------------------------------------------
/// Sorted non-zero values of a label image.
template <typename T>
std::vector<int> LabelValues(const T* values, vtkIdType numberOfValues)
{
  vtkSMPThreadLocal<std::set<int>> localLabels;
  vtkSMPTools::For(0, numberOfValues, [&](vtkIdType first, vtkIdType last)
    {
    std::set<int>& labels = localLabels.Local();
    int previous = 0;
    for (vtkIdType i = first; i < last; ++i)
      {
      const int value = values[i];
      if (value != 0 && value != previous)
        {
        labels.insert(value);
        previous = value;
        }
      }
    });
  std::set<int> labels;
  for (const std::set<int>& threadLabels : localLabels)
    {
    labels.insert(threadLabels.begin(), threadLabels.end());
    }
  return std::vector<int>(labels.begin(), labels.end());
}

//----------------------------------------------------------------------------
/// Westerbork Units to Jy/beam
template <typename T>
void ConvertWesterborkUnits(T* values, vtkIdType numberOfValues)
{
  vtkSMPTools::For(0, numberOfValues, [values](vtkIdType first, vtkIdType last)
    {
    for (vtkIdType i = first; i < last; ++i)
      {
      values[i] = static_cast<T>(values[i] * 0.005);
      }
    });
}

//----------------------------------------------------------------------------
// (main thread only)
std::vector<vtkSmartPointer<vtkMRMLAstroFileRead>>& PendingReads()
{
  static std::vector<vtkSmartPointer<vtkMRMLAstroFileRead>> reads;
  return reads;
}
}

//----------------------------------------------------------------------------
vtkMRMLAstroFileRead::vtkMRMLAstroFileRead()
{
  this->Reader = vtkSmartPointer<vtkFITSReader>::New();
  // the messages about the header: written by the storage node
  this->Reader->SetReportHeaderMessagesWhenRead(false);
  // the errors of the reader: in the error message
  vtkNew<vtkCallbackCommand> callback;
  callback->SetCallback(vtkMRMLAstroFileRead::ProcessReaderError);
  callback->SetClientData(this);
  this->Reader->AddObserver(vtkCommand::ErrorEvent, callback);
}

//----------------------------------------------------------------------------
vtkMRMLAstroFileRead::~vtkMRMLAstroFileRead()
{
  // (the reader may outlive this object)
  this->Reader->RemoveObservers(vtkCommand::ErrorEvent);
}

//----------------------------------------------------------------------------
void vtkMRMLAstroFileRead::PrintSelf(ostream& os, vtkIndent indent)
{
  this->Superclass::PrintSelf(os, indent);
  os << indent << "FileName: " << this->FileName << "\n";
  os << indent << "Content: " << (this->Content == Mask ? "mask" : "data cube") << "\n";
  os << indent << "HDUNumber: " << this->HDUNumber << "\n";
  os << indent << "UseSubExtent: " << this->UseSubExtent << "\n";
  os << indent << "Executed: " << this->Executed << "\n";
  os << indent << "Success: " << this->Success << "\n";
  os << indent << "ErrorMessage: " << this->ErrorMessage << "\n";
}

//----------------------------------------------------------------------------
void vtkMRMLAstroFileRead::ProcessReaderError(vtkObject*, unsigned long, void* clientData, void* callData)
{
  // (in the thread of Execute)
  vtkMRMLAstroFileRead* self = static_cast<vtkMRMLAstroFileRead*>(clientData);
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
std::string vtkMRMLAstroFileRead::GetErrorSummary() const
{
  if (this->OutOfMemory || this->Reader->GetErrorCode() == vtkFITSReader::NotEnoughMemoryError)
    {
    return "there is not enough memory";
    }
  if (this->Reader->GetErrorCode() == vtkErrorCode::PrematureEndOfFileError)
    {
    return "the file is not complete or it is damaged";
    }
  if (this->Reader->GetErrorCode() == vtkErrorCode::CannotOpenFileError)
    {
    return "the file cannot be opened";
    }
  return this->ErrorMessage.substr(0, this->ErrorMessage.find('\n'));
}

//----------------------------------------------------------------------------
double vtkMRMLAstroFileRead::GetProgress() const
{
  return ReadingFraction * this->Reader->GetReadProgress();
}

//----------------------------------------------------------------------------
void vtkMRMLAstroFileRead::Cancel()
{
  this->Reader->CancelRead();
}

//----------------------------------------------------------------------------
bool vtkMRMLAstroFileRead::Execute()
{
  if (this->Executed)
    {
    return this->Success;
    }
  this->Executed = true;
  try
    {
    this->Success = this->ReadFile() && !this->IsCancelled() &&
                    (this->Content == Mask ? this->ProcessMask() : this->ProcessDataCube()) && !this->IsCancelled();
    }
  catch (const std::bad_alloc&)
    {
    this->OutOfMemory = true;
    this->ErrorMessage = "not enough memory for " + this->FileName;
    }
  catch (const std::exception& error)
    {
    this->ErrorMessage = "cannot read " + this->FileName + ": " + error.what();
    }
  if (!this->Success)
    {
    // the memory of the voxels: freed now, not when the read is deleted
    this->ImageData = nullptr;
    this->Reader->GetOutput()->Initialize();
    }
  return this->Success;
}

//----------------------------------------------------------------------------
bool vtkMRMLAstroFileRead::ReadFile()
{
  if (this->FileName.empty())
    {
    this->ErrorMessage = "file name not specified";
    return false;
    }
  const bool mask = this->Content == Mask;
  if (this->CenterImage)
    {
    this->Reader->SetUseNativeOriginOff();
    }
  else
    {
    this->Reader->SetUseNativeOriginOn();
    }
  if (mask)
    {
    // The smallest type that holds the source IDs: 1 byte per voxel up to 255,
    // 2 bytes up to 32767, 4 bytes for those of larger surveys
    this->Reader->SetMaskScalarType(VTK_VOID);
    }
  this->Reader->SetFileName(this->FileName.c_str());
  if (!mask)
    {
    this->Reader->SetHDUNumber(this->HDUNumber);
    this->Reader->SetSubExtent(this->SubExtent);
    this->Reader->SetUseSubExtent(this->UseSubExtent);
    }
  if (!this->Reader->CanReadFile(this->FileName.c_str()))
    {
    this->ErrorMessage = "cannot read " + this->FileName + ": not a FITS file or corrupted header";
    return false;
    }
  this->Reader->UpdateInformation();
  if (this->IsCancelled())
    {
    return false;
    }
  if (mask)
    {
    const char* dataModel = this->Reader->GetHeaderValue("SlicerAstro.DATAMODEL");
    if (!dataModel || strcmp(dataModel, "MASK") != 0)
      {
      this->ErrorMessage = this->FileName + " is not a mask (DATAMODEL = " + (dataModel ? dataModel : "") + ")";
      return false;
      }
    }
  else if (this->Reader->GetPointDataType() != vtkDataSetAttributes::SCALARS &&
           this->Reader->GetNumberOfComponents() > 1)
    {
    this->ErrorMessage = this->FileName + " is not an image or a data cube";
    return false;
    }

  this->Reader->Update();
  vtkImageData* output = this->Reader->GetOutput();
  if (this->Reader->GetErrorCode() != vtkErrorCode::NoError || !output || !output->GetPointData()->GetScalars() ||
      output->GetNumberOfPoints() < 1)
    {
    if (this->ErrorMessage.empty() && !this->IsCancelled())
      {
      this->ErrorMessage = "the voxels of " + this->FileName + " could not be read";
      }
    return false;
    }
  // Detached from the pipeline of the reader: the voxel buffer is shared, not
  // duplicated. Keeping the pipeline connected would keep the reader alive and
  // could trigger a full re-read of the file on any upstream modification.
  this->ImageData = vtkSmartPointer<vtkImageData>::New();
  this->ImageData->ShallowCopy(output);
  this->ImageData->SetSpacing(1., 1., 1.);
  this->ImageData->SetOrigin(0., 0., 0.);
  this->SpectralKeywords = vtkFITSReader::ReadHeaderKeywords(
    this->FileName.c_str(), vtkFITSReader::GetSpectralAxisKeywords(), mask ? 0 : this->HDUNumber);
  return true;
}

//----------------------------------------------------------------------------
bool vtkMRMLAstroFileRead::ProcessDataCube()
{
  if (this->Reader->GetWCSStruct() == nullptr)
    {
    this->ErrorMessage = "the WCS of " + this->FileName + " could not be allocated";
    return false;
    }
  vtkDataArray* scalars = this->ImageData->GetPointData()->GetScalars();
  const char* unit = this->Reader->GetHeaderValue("SlicerAstro.BUNIT");
  if (unit && !strcmp(unit, "W.U."))
    {
    switch (scalars->GetDataType())
      {
      case VTK_DOUBLE:
        ConvertWesterborkUnits(static_cast<double*>(scalars->GetVoidPointer(0)), scalars->GetNumberOfValues());
        break;
      case VTK_FLOAT:
        ConvertWesterborkUnits(static_cast<float*>(scalars->GetVoidPointer(0)), scalars->GetNumberOfValues());
        break;
      default:
        this->ErrorMessage = "the voxels of " + this->FileName + " in Westerbork Units are not floating point values";
        return false;
      }
    scalars->Modified();
    }

  // the range of the data, from the data: DATAMIN and DATAMAX of a header
  // can be stale (e.g. WEIN069: written before the data were processed)
  // or rounded, while thresholds, histograms and the display take them as
  // the limits of the values (a DATAMAX below the maximum excludes data)
  if (!vtkMRMLAstroVolumeNode::ComputeDataRange(this->ImageData, this->DataRange))
    {
    this->ErrorMessage = "the range of the voxels of " + this->FileName + " could not be calculated";
    return false;
    }
  if (this->IsCancelled())
    {
    return false;
    }
  const char* threshold = this->Reader->GetHeaderValue("SlicerAstro.DisplayThreshold");
  if (threshold && !strcmp(threshold, "0."))
    {
    const char* naxis = this->Reader->GetHeaderValue("SlicerAstro.NAXIS");
    this->Noise = vtkMRMLAstroVolumeNode::ComputeNoise(this->ImageData, naxis ? atoi(naxis) : 0, this->DataRange);
    }
  if (this->IsCancelled())
    {
    return false;
    }
  // without isolated outliers (e.g. stars in optical data)
  this->DisplayWindow[0] = this->DataRange[0];
  this->DisplayWindow[1] = this->DataRange[1];
  vtkMRMLAstroVolumeNode::ComputeClippedWindow(
    this->ImageData, vtkMRMLAstroVolumeNode::GetDefaultClipPercentage(), this->DisplayWindow);
  if (this->IsCancelled())
    {
    return false;
    }
  // the ranges the displays ask for: VTK keeps them until the voxels change
  double range[2] = {0., 0.};
  this->ImageData->GetScalarRange(range);
  scalars->GetFiniteRange(range, 0);
  return true;
}

//----------------------------------------------------------------------------
bool vtkMRMLAstroFileRead::ProcessMask()
{
  switch (this->ImageData->GetScalarType())
    {
    vtkTemplateMacro(this->Labels = LabelValues(static_cast<VTK_TT*>(this->ImageData->GetScalarPointer()),
                                                this->ImageData->GetNumberOfPoints()));
    }
  this->CatalogNames = vtkMRMLAstroSegmentationStorageNode::ReadSoFiACatalogNames(this->FileName);
  return true;
}

//----------------------------------------------------------------------------
bool vtkMRMLAstroFileRead::HasSameData(vtkMRMLAstroFileRead* other) const
{
  // (the same file, also with its path written in another way)
  std::error_code error;
  return (this->FileName == other->FileName || std::filesystem::equivalent(this->FileName, other->FileName, error)) &&
         this->Content == other->Content &&
         this->HDUNumber == other->HDUNumber && this->CenterImage == other->CenterImage &&
         this->UseSubExtent == other->UseSubExtent &&
         (!this->UseSubExtent || std::equal(this->SubExtent, this->SubExtent + 6, other->SubExtent));
}

//----------------------------------------------------------------------------
void vtkMRMLAstroFileRead::AddPending(vtkMRMLAstroFileRead* read)
{
  if (read)
    {
    PendingReads().push_back(read);
    }
}

//----------------------------------------------------------------------------
void vtkMRMLAstroFileRead::RemovePending(vtkMRMLAstroFileRead* read)
{
  std::vector<vtkSmartPointer<vtkMRMLAstroFileRead>>& reads = PendingReads();
  reads.erase(std::remove(reads.begin(), reads.end(), read), reads.end());
}

//----------------------------------------------------------------------------
vtkSmartPointer<vtkMRMLAstroFileRead> vtkMRMLAstroFileRead::TakePending(vtkMRMLAstroFileRead* wanted)
{
  std::vector<vtkSmartPointer<vtkMRMLAstroFileRead>>& reads = PendingReads();
  for (std::vector<vtkSmartPointer<vtkMRMLAstroFileRead>>::iterator it = reads.begin(); it != reads.end(); ++it)
    {
    if ((*it)->Executed && (*it)->Success && (*it)->HasSameData(wanted))
      {
      vtkSmartPointer<vtkMRMLAstroFileRead> read = *it;
      reads.erase(it);
      return read;
      }
    }
  wanted->Execute();
  return wanted;
}
