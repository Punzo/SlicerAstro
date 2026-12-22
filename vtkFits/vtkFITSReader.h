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

#ifndef __vtkFITSReader_h
#define __vtkFITSReader_h

// std includes
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

// VTK includes
#include "vtkMedicalImageReader2.h"

// VTK decleration
class vtkIntArray;
class vtkMatrix4x4;
class vtkStringArray;

// WCS includes (not CFITSIO: on Windows it brings windows.h, whose macros
// rename the methods of the headers included later, e.g. GetTempFileName)
#include "wcslib.h"

#include "vtkFitsWin32Header.h"

/// \brief Reads FITS files.
///
/// Reads FITS using the CFITSIO library
//
/// \sa vtkImageReader2
class VTK_FITS_EXPORT vtkFITSReader : public vtkMedicalImageReader2
{
public:
  static vtkFITSReader *New();

  vtkTypeMacro(vtkFITSReader,vtkMedicalImageReader2);

  ///
  /// Returns a IJK to RAS transformation matrix
  vtkMatrix4x4* GetRasToIjkMatrix();

  ///
  /// Get a list of keys in the header. Preferred method to use as it
  /// supports spaces in key names.
  std::vector<std::string> GetHeaderKeysVector();

  ///
  /// Get a value given a key in the header
  const char* GetHeaderValue(const char *key);

  ///
  /// Get WCSstruct
  ///
  struct wcsprm* GetWCSStruct();

  virtual void PrintSelf(ostream& os, vtkIndent indent) override;

  ///  is the given file name a FITS file?
  virtual int CanReadFile(const char* filename) override;

  ///
  /// Valid extentsions
  virtual const char* GetFileExtensions() override
    {
    return ".fits .fit .fts .fz .fits.fz .fits.gz .fit.gz .fts.gz";
    }

  ///
  /// A descriptive name for this format
  virtual const char* GetDescriptiveName() override
    {
    return "FITS - Flexible Image Transport System";
    }

  //Description:
  /// Report the status of the reading process.
  /// If this is different than zero, there have been some error
  /// parsing the complete header information.
  vtkGetMacro(ReadStatus,int);

  ///
  /// Point data field type
  vtkSetMacro(PointDataType,int);
  vtkGetMacro(PointDataType,int);

  ///
  /// Set the data type: int, float....
  vtkSetMacro(DataType,int);
  vtkGetMacro(DataType,int);

  ///
  /// Number of components
  vtkSetMacro(NumberOfComponents,int);
  vtkGetMacro(NumberOfComponents,int);

  ///
  /// WCSStatus
  vtkSetMacro(WCSStatus,int);
  vtkGetMacro(WCSStatus,int);


  ///
  /// Use image origin from the file
  void SetUseNativeOriginOn()
    {
    UseNativeOrigin = true;
    }

  ///
  /// Use image center as origin
  void SetUseNativeOriginOff()
    {
    UseNativeOrigin = false;
    }

  virtual vtkImageData * AllocateOutputData(vtkDataObject *out, vtkInformation* outInfo) override;

  virtual void AllocateOutputData(vtkImageData *out, vtkInformation* outInfo, int *uExtent) override
    { Superclass::AllocateOutputData(out, outInfo, uExtent); }

  bool AllocatePointData(vtkImageData *out, vtkInformation* outInfo);

  ///
  /// HDU (extension) to read: cfitsio absolute HDU number (1: the primary
  /// HDU); 0 (default): the first image HDU with data (e.g. the DATA
  /// extension of MUSE cubes, after an empty primary HDU).
  vtkSetMacro(HDUNumber, int);
  vtkGetMacro(HDUNumber, int);

  ///
  /// Sub-cube to read (UseSubExtent on): voxel extent (i0, i1, j0, j1, k0, k1;
  /// 0-based, inclusive) in the data of the file, clamped to the data. Only
  /// these voxels are read (fits_read_subset); the header (NAXISn, CRPIXn)
  /// and the WCS describe the sub-cube. Not for DSS plate solutions.
  vtkSetVector6Macro(SubExtent, int);
  vtkGetVector6Macro(SubExtent, int);
  vtkSetMacro(UseSubExtent, bool);
  vtkGetMacro(UseSubExtent, bool);
  vtkBooleanMacro(UseSubExtent, bool);

  ///
  /// The image HDUs with data of a FITS file (also .gz and tile-compressed
  /// .fz files), from the headers only: their cfitsio HDU numbers, names
  /// (EXTNAME, or PRIMARY / HDU n) and descriptions (dimensions and unit, e.g.
  /// "320 x 320 x 3681 · 10**(-20)*erg/s/cm**2/Angstrom"). Returns their
  /// number, -1 if the file can not be read.
  static int GetImageHDUs(const char* fileName, vtkIntArray* numbers, vtkStringArray* names,
                          vtkStringArray* descriptions);
#ifndef __VTK_WRAP__
  ///
  /// The same up to an HDU (lastHDU: its number; 0: the one opened by default;
  /// -1: all). To find the HDUs of a file compressed as a whole (.gz, .bz2),
  /// the data before them are decompressed: progress is called meanwhile with
  /// the fraction done, false stops it (then -1 is returned). The headers found
  /// are kept until the file changes, those of a file that was read too.
  /// complete: the HDUs of the whole file are known.
  static int FindImageHDUs(const char* fileName, vtkIntArray* numbers, vtkStringArray* names,
                           vtkStringArray* descriptions, int lastHDU,
                           const std::function<bool(double)>& progress, bool* complete = nullptr);
#endif

  ///
  /// Scalar type of the voxels of masks (DATAMODEL = MASK): VTK_SHORT
  /// (default, label map volumes), VTK_INT (e.g. source IDs of SoFiA
  /// masks larger than 32767) or VTK_VOID: the smallest of
  /// GetMaskScalarTypeForRange for the labels of the file (segmentations: the
  /// mask of a very large cube must fit in the memory with the cube).
  vtkSetMacro(MaskScalarType, int);
  vtkGetMacro(MaskScalarType, int);

  ///
  /// Smallest scalar type for labels between minimum and maximum:
  /// VTK_UNSIGNED_CHAR, VTK_SHORT or VTK_INT.
  static int GetMaskScalarTypeForRange(int minimum, int maximum);

  ///
  /// Return true if the file is a FITS mask: DATAMODEL = 'MASK', a mask
  /// created by SoFiA (integer data with SoFiA history) or a file name
  /// containing mask, seg or label. Only the header is read.
  static bool IsMaskFile(const char* fileName);

  /// Name of a file without its folder and its FITS extension (.fits, .fit,
  /// .fts, also compressed: .gz, .Z, .fz, .bz2); the other dots are part of
  /// the name: "NGC2403_v1.2_mask" of NGC2403_v1.2_mask.fits.gz. The last
  /// extension is removed from the name of another file.
  static std::string GetNameWithoutExtension(const std::string& fileName);

  /// Rotation of the celestial axes (CROTA2, degrees, FITS convention) of the
  /// linear transformation M_ij = CDELT_i PC_ij (or CD_ij), averaged over both
  /// columns (skewed matrices, e.g. DSS plate solutions), as SlicerAstro.CROTA2
  /// of the files read by this reader. Pixel steps: the column norms, CDELT1
  /// with the sign of the determinant.
  static double ComputeCelestialRotation(double m11, double m12, double m21, double m22);

  /// RAS to IJK matrix of SlicerAstro data (orientation from the signs of
  /// CDELT1-3 and of CRVAL2; origin at the centre of the data if center, at
  /// the first voxel otherwise), as for files read by this reader: used also
  /// for data created by SlicerAstro (e.g. reprojections).
  static void ComputeRasToIjkMatrix(int naxes, const int dimensions[3], const double cdelt[3],
                                    double crval2, bool center, vtkMatrix4x4* rasToIjk);

  ///
  /// Values of header keywords as they are in the file (string values
  /// without quotes); keywords not in the header are not in the map.
  /// The reader converts some keywords (e.g. the spectral axis FREQ ->
  /// VOPT-F2W): this gives the original ones, to write the file back.
  static std::map<std::string, std::string> ReadHeaderKeywords(const char* fileName,
                                                               const std::vector<std::string>& keys,
                                                               int hduNumber = 0);

  ///
  /// Keywords of the spectral axis that the reader converts or adds
  /// (CTYPE3, CRVAL3, CDELT3, CUNIT3, CRPIX3, ..., RESTFREQ, DRVAL3, DUNIT3).
  static std::vector<std::string> GetSpectralAxisKeywords();

  /// A CDi_j matrix given in the equivalent PCi_j and CDELTi form (CDELTi =
  /// CDi_i): needed before converting the spectral axis with wcssptr, which
  /// loses the spectral step of a CD matrix (e.g. MUSE cubes). Call wcsset
  /// afterwards. Nothing for a PCi_j matrix.
  static void ConvertCDMatrixToPC(struct wcsprm* wcs);

  ///
  /// Messages about the FITS header of the current file: missing keywords,
  /// assumed values and the fixes applied by WCSLIB. They are collected
  /// while the header is parsed and written once to the log (as
  /// information or as warnings) when the data is read.
  enum HeaderMessageLevel
    {
    HeaderInformation = 0,
    HeaderWarning = 1
    };
  int GetNumberOfHeaderMessages();
  int GetNthHeaderMessageLevel(int n);
  std::string GetNthHeaderMessage(int n);
  /// Write the header messages not yet written to the log.
  void ReportHeaderMessages();
  /// The messages are written when the data is read (default), or only with
  /// ReportHeaderMessages(): a file read in a worker thread, its messages
  /// written in the main thread.
  void SetReportHeaderMessagesWhenRead(bool report) { this->ReportHeaderMessagesWhenRead = report; }

  /// Error code (GetErrorCode) when the voxels do not fit in memory:
  /// vtkErrorCode has none (its codes for the users start at 40000)
  enum { NotEnoughMemoryError = 40001 };

  ///
  /// Reading in a worker thread: the voxels are read in blocks. GetReadProgress
  /// (the fraction done, 0 to 1) and CancelRead can be called
  /// from any thread meanwhile; CancelRead stops the reading after the current
  /// block (also the decompression of a .gz or .bz2 file). Then, and when the
  /// voxels can not be read, GetErrorCode() is not vtkErrorCode::NoError and
  /// the output is not valid.
  double GetReadProgress() const { return this->ReadProgress; }
  void CancelRead() { this->ReadCancelled = true; }
  bool IsReadCancelled() const { return this->ReadCancelled; }

  /// A reading cancelled is not a failure of the pipeline, which would log an
  /// error.
  vtkTypeBool ProcessRequest(vtkInformation* request, vtkInformationVector** inputVector,
                             vtkInformationVector* outputVector) override;

protected:
  vtkFITSReader();
  ~vtkFITSReader();

  vtkMatrix4x4* RasToIjkMatrix;

  char* CurrentFileName;

  int PointDataType;
  int DataType;
  int NumberOfComponents;
  bool UseNativeOrigin;

  /// The file being read (CFITSIO)
  struct OpenFile;
  std::unique_ptr<OpenFile> File;
  int ReadStatus;

  struct wcsprm *WCS;
  struct wcsprm *ReadWCS;
  int WCSStatus;
  int NWCS;

  std::map <std::string, std::string> HeaderKeyValue;

  virtual void ExecuteInformation() override;
  virtual bool AstroExecuteInformation();
  virtual void ExecuteDataWithInformation(vtkDataObject *output, vtkInformation* outInfo) override;

  // SlicerAstro can read up to NAXIS = 3 and it assumes
  // the first 2 axes are the spatial (celestial) and
  // the third axis is the spectral one.
  bool AllocateHeader();
  // Fix the third spectral axis for datacube generated with Gipsy
  int FixGipsyHeader();
  bool AllocateWCS();
  int HDUNumber{0};
  int SubExtent[6]{0, -1, 0, -1, 0, -1};
  bool UseSubExtent{false};
  /// offset of the sub-cube read in the data of the file (voxels)
  int SubExtentOffset[3]{0, 0, 0};
  /// NAXISn and CRPIXn of the header for the sub-cube; false if it can not be
  /// read (e.g. a DSS plate solution)
  bool ApplySubExtentToHeader();
  /// Shifts the reference pixel of the WCS to the sub-cube
  void ApplySubExtentToWCS();
  /// The voxels are read in blocks of whole planes: slices of the third axis,
  /// or rows of an image. The axis of the planes, their number and size.
  static int GetPlaneAxis(const int dimensions[3]);
  /// Number of planes of the block that starts at a plane: about 4 million
  /// voxels, ending with a tile of a tile-compressed file (a tile is
  /// decompressed once)
  int GetNumberOfBlockPlanes(int firstPlane, const int dimensions[3], int tilePlanes) const;
  /// Planes of the tiles of a tile-compressed file (1: not compressed)
  int GetNumberOfTilePlanes(int planeAxis);
  /// Reads some planes (of all the voxels, or of the sub-cube) with cfitsio
  int ReadFITSPlanes(int fitsType, void* nullValue, void* buffer, const int dimensions[3], int firstPlane,
                     int numberOfPlanes, int* anyNull);
  /// Progress of the reading: fraction of the voxels read (any type)
  void SetVoxelsProgress(double fraction);
  /// Called after each block of voxels (see vtkAstroFITSLock)
  std::function<void()> BetweenBlocks;
  /// Reads all the voxels (or the sub-cube), block by block
  bool ReadFITSVoxels(int fitsType, void* nullValue, vtkImageData* data);
  /// Reads the labels of a mask; the scalars become wider if the labels need it
  bool ReadMaskVoxels(vtkImageData* data);


  bool FixGipsyHeaderOn;
  // Gipsy optical velocity convention (FREQ-OHEL, FREQ-OLSR)
  bool GipsyOpticalVelocity;

  // Velocity type of the 3rd axis ("VRAD" or "VOPT") for the spectral type
  // of the header: frequency axes (radio data, e.g. HI) as radio velocity,
  // wavelength axes (optical data) as optical velocity; velocity axes keep
  // their definition.
  std::string GetVelocityTypeForSpectralAxis(const std::string& ctype) const;

  /// Add a header message (duplicates are ignored: the header can be parsed
  /// more than once).
  void AddHeaderMessage(int level, const std::string& message);
  std::vector<std::pair<int, std::string>> HeaderMessages;
  size_t NumberOfReportedHeaderMessages = 0;
  int MaskScalarType = VTK_SHORT;
  bool ReportHeaderMessagesWhenRead = true;
  std::atomic<double> ReadProgress{0.};
  std::atomic<bool> ReadCancelled{false};

private:
  vtkFITSReader(const vtkFITSReader&);  /// Not implemented.
  void operator=(const vtkFITSReader&);  /// Not implemented.

};

#endif
