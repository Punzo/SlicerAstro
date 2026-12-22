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

#ifndef __vtkMRMLAstroFileRead_h
#define __vtkMRMLAstroFileRead_h

// VTK includes
#include <vtkImageData.h>
#include <vtkObject.h>
#include <vtkSmartPointer.h>

// vtkFits includes
#include <vtkFITSReader.h>

#include <vtkSlicerAstroVolumeModuleMRMLExport.h>

// STD includes
#include <map>
#include <string>
#include <vector>


/// \brief The reading of a FITS data cube or mask, without the MRML scene.
///
/// Everything of the reading of a file that takes long: the voxels, their
/// range, the noise and the display window of a data cube, the labels of a
/// mask. Execute() uses no MRML node, no scene and no widget: it can run in a
/// worker thread, while GetProgress() and Cancel() are called from another.
///
/// The storage nodes (vtkMRMLAstroVolumeStorageNode and
/// vtkMRMLAstroSegmentationStorageNode) always read through this class, in
/// the main thread: they take the pending read of their file
/// (TakePending), if it was read ahead in a worker thread, or read it then.
/// Only they change the nodes. So a file read ahead gives the same nodes as a
/// file read directly.
/// \ingroup SlicerAstro_QtModules_AstroVolumeNode
class VTK_MRML_ASTRO_EXPORT vtkMRMLAstroFileRead : public vtkObject
{
public:
  static vtkMRMLAstroFileRead* New();
  vtkTypeMacro(vtkMRMLAstroFileRead, vtkObject);
  void PrintSelf(ostream& os, vtkIndent indent) override;

  enum FileContent
    {
    DataCube = 0,
    Mask = 1
    };

  /// \name What to read (to be set before Execute)
  //@{
  vtkSetStdStringFromCharMacro(FileName);
  vtkGetCharFromStdStringMacro(FileName);
  vtkSetMacro(Content, int);
  vtkGetMacro(Content, int);
  /// HDU (extension), 0: the first image; only of a data cube
  vtkSetMacro(HDUNumber, int);
  vtkGetMacro(HDUNumber, int);
  /// Part of a data cube (i0, i1, j0, j1, k0, k1), if UseSubExtent
  vtkSetVector6Macro(SubExtent, int);
  vtkGetVector6Macro(SubExtent, int);
  vtkSetMacro(UseSubExtent, bool);
  vtkGetMacro(UseSubExtent, bool);
  vtkSetMacro(CenterImage, bool);
  vtkGetMacro(CenterImage, bool);
  //@}

  /// Read the file (any thread, once). False: an error (GetErrorMessage) or
  /// The reason of the failure in a few words, for the user (without the file
  /// name; GetErrorMessage has the details)
  std::string GetErrorSummary() const;
  /// cancelled.
  bool Execute();
  bool IsExecuted() const { return this->Executed; }

  /// \name While Execute() runs, from any thread
  //@{
  /// Fraction done, 0 to 1
  double GetProgress() const;
  void Cancel();
  bool IsCancelled() const { return this->Reader->IsReadCancelled(); }
  //@}

  /// \name The results, after Execute()
  //@{
  bool GetSuccess() const { return this->Success; }
  std::string GetErrorMessage() const { return this->ErrorMessage; }
  /// The reader: the header of the file and its WCS
  vtkFITSReader* GetReader() { return this->Reader; }
  /// The voxels (spacing 1, origin 0); nullptr: not read. Their ranges are
  /// already computed (cached in the image and in its scalars).
  vtkImageData* GetImageData() { return this->ImageData; }
  /// Data cube: range of the finite voxels, default window of the 2D
  /// colours, noise (negative: the threshold of the header is used)
  vtkGetVector2Macro(DataRange, double);
  vtkGetVector2Macro(DisplayWindow, double);
  vtkGetMacro(Noise, double);
  /// Mask: the sorted labels, and their names in the SoFiA catalogue
  const std::vector<int>& GetLabels() const { return this->Labels; }
  const std::map<int, std::string>& GetCatalogNames() const { return this->CatalogNames; }
  /// Keywords of the spectral axis as in the file (the reader converts them)
  const std::map<std::string, std::string>& GetOriginalSpectralKeywords() const { return this->SpectralKeywords; }
  //@}

  /// \name Files read ahead (main thread only)
  /// A read added here is used by the storage node that reads the same part
  /// of the same file; the one who adds it removes it after the loading.
  //@{
  static void AddPending(vtkMRMLAstroFileRead* read);
  static void RemovePending(vtkMRMLAstroFileRead* read);
  /// The pending read of the same data as the given one (no longer pending),
  /// or the given one, executed now
  static vtkSmartPointer<vtkMRMLAstroFileRead> TakePending(vtkMRMLAstroFileRead* wanted);
  //@}

protected:
  vtkMRMLAstroFileRead();
  ~vtkMRMLAstroFileRead() override;
  vtkMRMLAstroFileRead(const vtkMRMLAstroFileRead&) = delete;
  void operator=(const vtkMRMLAstroFileRead&) = delete;

  bool ReadFile();
  bool ProcessDataCube();
  bool ProcessMask();
  bool HasSameData(vtkMRMLAstroFileRead* other) const;
  static void ProcessReaderError(vtkObject* caller, unsigned long event, void* clientData, void* callData);

  std::string FileName;
  int Content{DataCube};
  int HDUNumber{0};
  int SubExtent[6]{0, -1, 0, -1, 0, -1};
  bool UseSubExtent{false};
  bool CenterImage{true};

  vtkSmartPointer<vtkFITSReader> Reader;
  vtkSmartPointer<vtkImageData> ImageData;
  bool Executed{false};
  bool Success{false};
  bool OutOfMemory{false};
  std::string ErrorMessage;
  double DataRange[2]{0., 0.};
  double DisplayWindow[2]{0., 0.};
  double Noise{-1.};
  std::vector<int> Labels;
  std::map<int, std::string> CatalogNames;
  std::map<std::string, std::string> SpectralKeywords;
};

#endif
