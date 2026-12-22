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

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <vtkAstroFITSErrors.h>
#include <map>
#include <set>
#include <cctype>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <locale>
#include <zlib.h>
#include <stdio.h>

// vtkASTRO includes
#include <vtkFITSWriter.h>

// VTK includes
#include <vtkDoubleArray.h>
#include <vtkImageData.h>
#include <vtkMatrix4x4.h>
#include <vtkPointData.h>
#include <vtkObjectFactory.h>
#include <vtkInformation.h>
#include <vtkVersion.h>

// STD includes
#include <sstream>

namespace
{
//----------------------------------------------------------------------------
/// The file written, renamed to the one asked when it is complete: a save
/// that fails, is cancelled or is interrupted leaves an existing file as it
/// was. In the same directory (a rename does not copy), with the same
/// extensions (CFITSIO compresses the files named .gz).
class FITSOutputFile
{
public:
  explicit FITSOutputFile(const std::string& fileName)
    : Target(fileName)
  {
    static std::atomic<unsigned long> counter(0);
    std::error_code error;
    if (std::filesystem::is_symlink(this->Target, error))
      {
      // the file of the link is replaced, not the link
      const std::filesystem::path file = std::filesystem::canonical(this->Target, error);
      this->Target = error ? this->Target : file;
      }
    std::string name = this->Target.filename().string();
    std::string extension;
    for (const char* suffix : { ".fits.gz", ".fit.gz", ".fts.gz", ".gz", ".fits", ".fit", ".fts" })
      {
      const size_t size = strlen(suffix);
      if (name.size() > size && name.compare(name.size() - size, size, suffix) == 0)
        {
        extension = suffix;
        name.resize(name.size() - size);
        break;
        }
      }
    std::ostringstream unique;
    unique << name << ".saving-" << std::chrono::steady_clock::now().time_since_epoch().count() << "-" << counter++
           << extension;
    this->Temporary = this->Target.parent_path() / unique.str();
  }

  ~FITSOutputFile()
  {
    std::error_code error;
    std::filesystem::remove(this->Temporary, error);
  }

  FITSOutputFile(const FITSOutputFile&) = delete;
  FITSOutputFile& operator=(const FITSOutputFile&) = delete;

  std::string GetTemporaryName() const { return this->Temporary.string(); }

  /// The complete file takes the place of the previous one (at once: rename)
  bool Commit(std::string& message)
  {
    std::error_code error;
    const std::filesystem::file_status previous = std::filesystem::status(this->Target, error);
    if (!error && std::filesystem::is_regular_file(previous))
      {
      std::filesystem::permissions(this->Temporary, previous.permissions(), error);
      }
    std::filesystem::rename(this->Temporary, this->Target, error);
    message = error ? error.message() : "";
    return !error;
  }

private:
  std::filesystem::path Target;
  std::filesystem::path Temporary;
};
}

class AttributeMapType: public std::map<std::string, std::string> {};

vtkStandardNewMacro(vtkFITSWriter);

//----------------------------------------------------------------------------
vtkFITSWriter::vtkFITSWriter()
{
  this->FileName = nullptr;
  this->UseCompression = 0;
  this->FileType = VTK_BINARY;
  this->WriteErrorOff();
  this->Attributes = new AttributeMapType;
  this->WriteStatus = 0;
}

//----------------------------------------------------------------------------
vtkFITSWriter::~vtkFITSWriter()
{
  if ( this->FileName )
    {
    delete [] this->FileName;
    }

  if (this->Attributes)
    {
    delete this->Attributes;
    }

}

namespace
{
//----------------------------------------------------------------------------
template <typename T> T StringToNumber(const char* num)
{
  std::stringstream ss;
  ss << (num ? num : "");
  T result;
  return ss >> result ? result : 0;
}

//----------------------------------------------------------------------------
int StringToInt(const char* str)
{
  return StringToNumber<int>(str);
}

//----------------------------------------------------------------------------
double StringToDouble(const char* str)
{
  return StringToNumber<double>(str);
}

//----------------------------------------------------------------------------
template <typename T> std::string NumberToString(T V)
{
    std::string stringValue;
    std::stringstream strstream;
    strstream << V;
    strstream >> stringValue;
    return stringValue;
}

//----------------------------------------------------------------------------
std::string IntToString(int Value)
{
    return NumberToString<int>(Value);
}

//----------------------------------------------------------------------------
// a value that is a number as a whole (e.g. "375578418", not "0.9 m")
bool IsNumber(const std::string& value)
{
  if (value.empty())
    {
    return false;
    }
  char* end = nullptr;
  strtod(value.c_str(), &end);
  return end && *end == '\0' && end != value.c_str();
}

//----------------------------------------------------------------------------
// an integer literal (e.g. NITERS = 1334907)
bool IsInteger(const std::string& value)
{
  std::string::size_type start = (!value.empty() && (value[0] == '-' || value[0] == '+')) ? 1 : 0;
  return value.size() > start && value.size() < 19 &&
         value.find_first_not_of("0123456789", start) == std::string::npos;
}

//----------------------------------------------------------------------------
// the fewest significant digits (15 to 17) with which a value reads back as
// itself (as cfitsio formats it: %.*G)
int RoundTripDigits(double value)
{
  int digits = std::numeric_limits<double>::digits10;
  for (; digits < std::numeric_limits<double>::max_digits10; digits++)
    {
    char text[64];
    std::snprintf(text, sizeof(text), "%.*G", digits, value);
    std::istringstream readBack(text);
    readBack.imbue(std::locale::classic());
    double readValue = 0.;
    if ((readBack >> readValue) && readValue == value)
      {
      break;
      }
    }
  return digits;
}

//----------------------------------------------------------------------------
// floating point keywords (written as such also when their value is an integer)
bool IsFloatingPointKeyword(const std::string& key)
{
  static const char* prefixes[] = { "CRVAL", "CDELT", "CRPIX", "CROTA", "PC", "CD", "PV", "RESTF", "RESTW",
                                    "EQUINOX", "EPOCH", "LONPOLE", "LATPOLE", "MJD", "BMAJ", "BMIN", "BPA",
                                    "DATAMIN", "DATAMAX", "OBSGEO", "VELOSYS", "ZSOURCE", "OBSFREQ", "DRVAL" };
  for (const char* prefix : prefixes)
    {
    if (!key.compare(0, strlen(prefix), prefix))
      {
      return true;
      }
    }
  return false;
}
}// end namespace


//----------------------------------------------------------------------------
vtkImageData* vtkFITSWriter::GetInput()
{
  return vtkImageData::SafeDownCast(this->Superclass::GetInput());
}

//----------------------------------------------------------------------------
vtkImageData* vtkFITSWriter::GetInput(int port)
{
  return vtkImageData::SafeDownCast(this->Superclass::GetInput(port));
}

//----------------------------------------------------------------------------
int vtkFITSWriter::FillInputPortInformation(
  int vtkNotUsed(port), vtkInformation *info)
{
  info->Set(vtkAlgorithm::INPUT_REQUIRED_DATA_TYPE(), "vtkImageData");
  return 1;

}

// Utility function for compressing files
//----------------------------------------------------------------------------
bool vtkFITSWriter::compress_one_file(const char *infilename, const char *outfilename)
{
  FILE *infile = fopen(infilename, "rb");
  gzFile outfile = gzopen(outfilename, "wb");
  if (!infile || !outfile)
    {
    return false;
    }

  char inbuffer[128];
  int num_read = 0;
  unsigned long total_read = 0;
  while ((num_read = fread(inbuffer, 1, sizeof(inbuffer), infile)) > 0)
    {
    total_read += num_read;
    gzwrite(outfile, inbuffer, num_read);
    }
  fclose(infile);
  gzclose(outfile);

  return true;
}


//----------------------------------------------------------------------------
// Writes all the data from the input.
void vtkFITSWriter::WriteData()
{

  this->WriteErrorOff();
  this->WriteStatus = 0;
  this->WriteProgress = 0.;
  if (this->GetFileName() == nullptr)
    {
    vtkErrorMacro("FileName has not been set. Cannot save file");
    this->WriteErrorOn();
    return;
    }

  // Fill in image information.
  vtkImageData *input = this->GetInput();
  vtkDataArray *array;
  array = static_cast<vtkDataArray *> (input->GetPointData()->GetScalars());
  int vtkType = array->GetDataType();
  void *buffer = array->GetVoidPointer(0);
  // Axis sizes: from the SlicerAstro.NAXISn attributes (they may drop
  // degenerate axes), falling back on the image dimensions.
  const unsigned int naxes = static_cast<unsigned int>(input->GetDataDimension());
  int dims[3] = {1, 1, 1};
  input->GetDimensions(dims);
  std::array<LONGLONG, 3> naxe = {1, 1, 1};
  LONGLONG dim = 1;
  for (unsigned int axii = 0; axii < naxes && axii < 3; axii++)
    {
    const char* naxisAttribute = this->GetAttribute("SlicerAstro.NAXIS" + IntToString(axii + 1));
    naxe[axii] = (naxisAttribute && *naxisAttribute) ? StringToInt(naxisAttribute) : dims[axii];
    dim *= naxe[axii];
    }
  if (dim != static_cast<LONGLONG>(input->GetNumberOfPoints()))
    {
    vtkErrorMacro("Write: NAXISn attributes do not match the image dimensions.");
    this->WriteErrorOn();
    return;
    }

  //allocate FITS struct
  FITSOutputFile output(this->GetFileName());
  const std::string outputName = output.GetTemporaryName();
  fits_create_file(&fptr, outputName.c_str(), &WriteStatus);

  switch (vtkType){
    case  VTK_DOUBLE:
      fits_create_imgll(fptr, DOUBLE_IMG, naxes, naxe.data(), &WriteStatus);
      break;
    case VTK_FLOAT:
      fits_create_imgll(fptr, FLOAT_IMG, naxes, naxe.data(), &WriteStatus);
      break;
    case VTK_UNSIGNED_CHAR:
      fits_create_imgll(fptr, BYTE_IMG, naxes, naxe.data(), &WriteStatus);
      break;
    case  VTK_SHORT:
      fits_create_imgll(fptr, SHORT_IMG, naxes, naxe.data(), &WriteStatus);
      break;
    case  VTK_INT:
      fits_create_imgll(fptr, LONG_IMG, naxes, naxe.data(), &WriteStatus);
      break;
    default:
      vtkErrorMacro("Write: data type " << vtkImageScalarTypeNameMacro(vtkType) << " is not supported.");
      fits_close_file(fptr, &WriteStatus);
      this->WriteErrorOn();
      return;
  }

  // write the header.
  fits_write_comment(fptr, "processed by SlicerAstro (https://github.com/Punzo/SlicerAstro)", &WriteStatus);

  // the quoted values of the file that read as numbers (strings)
  std::set<std::string> stringKeywords;
  if (const char* stringKeywordList = this->GetAttribute("FITSStringKeywords"))
    {
    std::istringstream list(stringKeywordList);
    std::string key;
    while (list >> key)
      {
      stringKeywords.insert(key);
      }
    }
  // the linear transformation is written as PCi_j and CDELTi (CROTAi are
  // not allowed with PCi_j)
  const bool pcMatrix = this->GetAttribute("SlicerAstro.PC1_1") != nullptr;

  // fits_write_key
  AttributeMapType::iterator ait;
  for (ait = this->Attributes->begin(); ait != this->Attributes->end(); ++ait)
    {
    std::size_t pos = ait->first.find("SlicerAstro.");
    if (pos == std::string::npos)
      {
      continue;
      }
    std::string tmp = ait->first.substr(pos+12);
    // BITPIX, BSCALE, BZERO and BLANK describe the stored values of the
    // original file: the data are written as they are in memory (physical
    // values; NaN blanks for floating point data, 0 for the background of
    // masks), so these keywords must not be copied.
    if ((!tmp.compare(0,6,"SIMPLE")) ||
        (!tmp.compare(0,18,"DisplayThreshold")) ||
        (!tmp.compare("ObservedFrequency")) ||
        (!tmp.compare(0,11,"HistoMinSel")) ||
        (!tmp.compare(0,11,"HistoMaxSel")) ||
        (!tmp.compare("BITPIX")) ||
        (!tmp.compare("BSCALE")) ||
        (!tmp.compare("BZERO")) ||
        (!tmp.compare("BLANK")) ||
        // the structure of the original HDU (e.g. an extension) and its
        // checksums: not those of the written file
        (!tmp.compare("XTENSION")) ||
        (!tmp.compare("EXTEND")) ||
        (!tmp.compare("PCOUNT")) ||
        (!tmp.compare("GCOUNT")) ||
        (!tmp.compare("INHERIT")) ||
        (!tmp.compare("CHECKSUM")) ||
        (!tmp.compare("DATASUM")) ||
        // SlicerAstro flag of the DSS plate solutions (found again from
        // their keywords when the file is read)
        (!tmp.compare("DSS")) ||
        (pcMatrix && !tmp.compare(0, 5, "CROTA")) ||
        // the CD matrix is written as PCi_j and CDELTi
        (pcMatrix && tmp.size() > 2 && !tmp.compare(0, 2, "CD") && isdigit(tmp[2])))
      {
      continue;
      }
    // defaults of the reader (e.g. EQUINOX assumed J2000): not in the file
    const char* added = this->GetAttribute("FITSAdded." + tmp);
    if (added && ait->second == added)
      {
      continue;
      }
    if (!tmp.compare(0,9,"DATAMODEL"))
      {
      // SlicerAstro keyword: kept for masks, so that they are read back as masks
      if (!ait->second.compare("MASK"))
        {
        fits_update_key(fptr, TSTRING, "DATAMODEL", (char*) "MASK", "SlicerAstro data model", &WriteStatus);
        }
      continue;
      }

    std::string tmp2 = ait->second;
    if (!tmp2.compare("UNDEFINED"))
      {
      continue;
      }

    if (!tmp.compare(0,8,"_COMMENT"))
      {
      continue;
      }
    if(!tmp.compare(0,8,"_HISTORY"))
      {
      continue;
      }

    const std::string& value = ait->second;
    if (!tmp.compare(0,5,"NAXIS"))
      {
      int ti = StringToInt(value.c_str());
      fits_update_key(fptr, TINT, tmp.c_str(), &ti, "", &WriteStatus);
      }
    else if (!IsNumber(value) || stringKeywords.count(tmp)
               || (!tmp.compare(0,4,"DATE")) || (!tmp.compare(0,8, "CELLSCAL"))
               || (!tmp.compare(0,8,"DATATYPE"))
               || (!tmp.compare(0,6,"SEGNAM")) || (!tmp.compare(0,6,"SEGCOL"))
               || (!tmp.compare(0,6,"SEGTRM")))
      {
      if ((value == "T" || value == "F") && !stringKeywords.count(tmp))
        {
        // logical values (unquoted T or F)
        int logical = value == "T" ? 1 : 0;
        fits_update_key(fptr, TLOGICAL, tmp.c_str(), &logical, "", &WriteStatus);
        }
      else
        {
        fits_update_key(fptr, TSTRING, tmp.c_str(), (char *) value.c_str(), "", &WriteStatus);
        }
      }
    else if (IsInteger(value) && !IsFloatingPointKeyword(tmp))
      {
      LONGLONG integer = strtoll(value.c_str(), nullptr, 10);
      fits_update_key(fptr, TLONGLONG, tmp.c_str(), &integer, "", &WriteStatus);
      }
    else
      {
      // the value as read back: TDOUBLE would write 15 significant digits,
      // a rounding (e.g. a DATAMAX below the maximum of the data)
      double td = StringToDouble(value.c_str());
      fits_update_key_dbl(fptr, tmp.c_str(), td, -RoundTripDigits(td), "", &WriteStatus);
      }
    }

  // Write comment
  for (ait = this->Attributes->begin(); ait != this->Attributes->end(); ++ait)
    {
    std::size_t pos = ait->first.find("SlicerAstro._");
    if (pos == std::string::npos)
      {
      continue;
      }

    std::string tmp = ait->first.substr(pos+13);
    std::string tmp2 = ait->second;

    if (!tmp.compare(0,7,"COMMENT") && tmp2.compare("processed by SlicerAstro (https://github.com/Punzo/SlicerAstro)"))
      {  
      fits_write_comment(fptr, tmp2.c_str(), &WriteStatus);
      continue;
      }
    }

  // Write history
  for (ait = this->Attributes->begin(); ait != this->Attributes->end(); ++ait)
    {
    std::size_t pos = ait->first.find("SlicerAstro._");
    if (pos == std::string::npos)
      {
      continue;
      }

    std::string tmp = ait->first.substr(pos+13);
    std::string tmp2 = ait->second;

    if(!tmp.compare(0,7,"HISTORY"))
      {
      fits_write_history(fptr, tmp2.c_str(), &WriteStatus);
      continue;
      }
    }

  // Write the FITS to file.

  int fileType = this->GetFileType();

  switch (fileType)
    {
    case VTK_BINARY:
      {
      // (another type: error above)
      const int fitsType = vtkType == VTK_DOUBLE ? TDOUBLE : (vtkType == VTK_FLOAT ? TFLOAT :
        (vtkType == VTK_UNSIGNED_CHAR ? TBYTE : (vtkType == VTK_SHORT ? TSHORT : TINT)));
      // in blocks: the writing can be followed and stopped from another thread
      const LONGLONG blockSize = 4 * 1024 * 1024;
      const LONGLONG voxelSize = array->GetDataTypeSize();
      for (LONGLONG first = 0; first < dim && !this->WriteCancelled; first += blockSize)
        {
        const LONGLONG size = std::min(blockSize, dim - first);
        if (fits_write_img(fptr, fitsType, first + 1, size, static_cast<char*>(buffer) + first * voxelSize,
                           &WriteStatus))
          {
          vtkErrorMacro("Write: Error writing " << this->GetFileName() << ": " << vtkAstroFITSErrorMessage(WriteStatus));
          this->WriteErrorOn();
          break;
          }
        this->WriteProgress = static_cast<double>(first + size) / dim;
        }
      break;
      }
    case VTK_ASCII:
     vtkErrorMacro("In 3DSlicer FITS table are not supported");
     this->WriteErrorOn();
    break;
  }

  // Free the FITS struct
  if (fits_close_file(fptr, &WriteStatus))
    {
    if (!this->WriteError)
      {
      vtkErrorMacro("Write: Error closing " << this->GetFileName() << ": " << vtkAstroFITSErrorMessage(WriteStatus));
      }
    this->WriteErrorOn();
    }
  if (this->WriteCancelled)
    {
    this->WriteErrorOn();
    }
  else if (this->VoxelsTime > 0 && array->GetMTime() != this->VoxelsTime)
    {
    vtkErrorMacro("Write: the data have changed while " << this->GetFileName() << " was written");
    this->WriteErrorOn();
    }
  if (this->WriteError)
    {
    // (the incomplete file is removed, an existing one is as it was)
    return;
    }
  std::string message;
  if (!output.Commit(message))
    {
    vtkErrorMacro("Write: " << this->GetFileName() << " could not be replaced: " << message);
    this->WriteErrorOn();
    return;
    }

  if (!this->GetUseCompression())
    {
    return;
    }

  // Compress file
  std::string FileName = this->GetFileName();
  std::string compressedName = FileName + ".gz";

  if(!vtkFITSWriter::compress_one_file(FileName.c_str(), compressedName.c_str()))
    {
    vtkErrorMacro(<<"vtkFITSWriter::WriteData Error: Compression failed.");
    }

  if (remove(this->GetFileName()) != 0)
    {
    vtkErrorMacro("vtkFITSWriter::WriteData Error: Error deleting the decompressed file: "<< this->GetFileName() << ":");
    }

  return;
}

void vtkFITSWriter::PrintSelf(ostream& os, vtkIndent indent)
{
  this->Superclass::PrintSelf(os,indent);
}

void vtkFITSWriter::SetAttribute(const std::string& name, const std::string& value)
{
  if (!this->Attributes)
    {
    return;
    }

  (*this->Attributes)[name] = value;
}

const char* vtkFITSWriter::GetAttribute(const std::string &key)
{
  std::map<std::string,std::string>::iterator i = Attributes->find(key);
  if (i != Attributes->end())
    {
    return (i->second.c_str());
    }
  else
    {
    return nullptr;
    }
}

