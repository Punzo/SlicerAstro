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

#ifndef __vtkFITSWriter_h
#define __vtkFITSWriter_h

// VTK includes (not CFITSIO: on Windows it brings windows.h, whose macros
// rename the methods of the headers included later, e.g. GetTempFileName)
#include <vtkErrorCode.h>
#include "vtkWriter.h"

// VTK declaration
class vtkDoubleArray;
class vtkMatrix4x4;
class vtkImageData;
class AttributeMapType;

#include "vtkFitsWin32Header.h"

// STD includes
#include <atomic>

/// \brief Writes fits files.
///
/// vtkFITSWriter writes FITS files.
///
/// \sa vtkFITSReader
class VTK_FITS_EXPORT vtkFITSWriter : public vtkWriter
{
public:

  vtkTypeMacro(vtkFITSWriter,vtkWriter);
  void PrintSelf(ostream& os, vtkIndent indent) override;

  static vtkFITSWriter *New();

  ///
  /// Get the input to this writer.
  vtkImageData* GetInput();
  vtkImageData* GetInput(int port);

  ///
  /// Specify file name of vtk polygon data file to write.
  vtkSetStringMacro(FileName);
  vtkGetStringMacro(FileName);

  vtkSetClampMacro(FileType,int,VTK_ASCII,VTK_BINARY);
  vtkGetMacro(FileType,int);
  void SetFileTypeToASCII() {this->SetFileType(VTK_ASCII);};
  void SetFileTypeToBinary() {this->SetFileType(VTK_BINARY);};

  /// GetErrorCode after a writing that failed: these, or
  /// vtkErrorCode::CannotOpenFileError (the file cannot be created in its
  /// folder), vtkErrorCode::OutOfDiskSpaceError (it cannot be completed)
  enum WriteErrorCodes
    {
    DataChangedError = vtkErrorCode::UserError + 1, ///< the voxels were modified meanwhile (SetVoxelsTime)
    NotAFileError,                                  ///< the name is the one of a folder or a device
    CannotReplaceFileError                          ///< the existing file cannot be replaced
    };

  vtkBooleanMacro(WriteError, int);
  vtkSetMacro(WriteError, int);
  vtkGetMacro(WriteError, int);

  ///
  /// Writing in a worker thread: GetWriteProgress (0 to 1) and CancelWrite
  /// can be called from any thread meanwhile. The file is written next to
  /// the one asked and renamed when it is complete: an existing file is not
  /// changed by a writing that is cancelled or fails (GetWriteError).
  double GetWriteProgress() const { return this->WriteProgress; }
  void CancelWrite() { this->WriteCancelled = true; }
  bool IsWriteCancelled() const { return this->WriteCancelled; }
  /// Modified time of the voxels (their array) to be written: if they have
  /// changed at the end the writing fails (0: not checked)
  void SetVoxelsTime(vtkMTimeType time) { this->VoxelsTime = time; }

  /// Method to set an attribute that will be passed into the FITS
  /// file on write
  void SetAttribute(const std::string& name, const std::string& value);
  const char* GetAttribute(const std::string& key);

protected:
  vtkFITSWriter();
  ~vtkFITSWriter();

  virtual int FillInputPortInformation(int port, vtkInformation *info) override;

  ///
  /// Write method. It is called by vtkWriter::Write();
  void WriteData() override;

  ///
  /// Flag to set to on when a write error occured
  int WriteError;

  char *FileName;

  int FileType;

  AttributeMapType *Attributes;

  int WriteStatus;
  std::atomic<double> WriteProgress{0.};
  std::atomic<bool> WriteCancelled{false};
  vtkMTimeType VoxelsTime{0};

  /// Compresses a file with gzip, the progress from progressStart to 1. False
  /// if it fails (true when it is stopped by CancelWrite).
  bool CompressFile(const std::string& fileName, const std::string& compressedName, double progressStart);

private:
  vtkFITSWriter(const vtkFITSWriter&);  /// Not implemented.
  void operator=(const vtkFITSWriter&);  /// Not implemented.

};

#endif
