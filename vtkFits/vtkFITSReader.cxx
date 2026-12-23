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
#include <cctype>
#include <cmath>
#include <vtkAstroWCSErrors.h>
#include <vtkAstroFITSErrors.h>
#include <vtkAstroFITSLock.h>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <stdio.h>
#include <string>
#include <bzlib.h>
#include <zlib.h>

// vtkASTRO includes
#include <vtkFITSReader.h>

// Qt includes
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <regex>
#include <system_error>
#include <vector>

// VTK includes
#include <vtkDataArray.h>
#include <vtkDoubleArray.h>
#include <vtkErrorCode.h>
#include <vtkFloatArray.h>
#include <vtkImageData.h>
#include <vtkIntArray.h>
#include <vtkMath.h>
#include <vtkInformation.h>
#include <vtkMatrix4x4.h>
#include <vtkNew.h>
#include <vtkObjectFactory.h>
#include <vtkPointData.h>
#include <vtkShortArray.h>
#include <vtkSmartPointer.h>
#include <vtksys/SystemTools.hxx>
#include <vtkStreamingDemandDrivenPipeline.h>
#include <vtkStringArray.h>
#include <vtkUnsignedCharArray.h>

// Slicer includes

// STD includes
#include <sstream>
#include <type_traits>
#include <limits>
#include <new>
#include <iomanip>

// SlicerAstro includes
#include <vtkAstroLogMessages.h>
#include <functional>

// Collect a message about the FITS header (see vtkFITSReader::AddHeaderMessage)
#define vtkFITSHeaderMessageMacro(level, x)                  \
  {                                                          \
  std::ostringstream vtkFITSHeaderMessageStream;             \
  vtkFITSHeaderMessageStream << x;                           \
  this->AddHeaderMessage(level, vtkFITSHeaderMessageStream.str()); \
  }

vtkStandardNewMacro(vtkFITSReader);

namespace
{
//----------------------------------------------------------------------------
/// Whether the third axis of a header is a wavelength (WAVE, AWAV)
bool IsWavelengthAxis(const std::map<std::string, std::string>& header)
{
  const std::map<std::string, std::string>::const_iterator ctype = header.find("SlicerAstro.CTYPE3");
  if (ctype == header.end())
    {
    return false;
    }
  std::string type = ctype->second;
  type.erase(0, type.find_first_not_of(" '"));
  type = type.substr(0, 4);
  return type == "WAVE" || type == "AWAV";
}
} // end of anonymous namespace

namespace
{
const size_t FITSBlockSize = 2880;
const size_t FITSCardSize = 80;

//----------------------------------------------------------------------------
std::string LowerCaseFileName(const char* fileName)
{
  return vtksys::SystemTools::LowerCase(fileName ? std::string(fileName) : std::string());
}

//----------------------------------------------------------------------------
bool EndsWith(const std::string& text, const std::string& suffix)
{
  return text.size() >= suffix.size() &&
         text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

//----------------------------------------------------------------------------
/// The suffix of a gzip- (.gz) or bzip2-compressed (.bz2) file name (empty:
/// not compressed as a whole; tile-compressed .fz files are read by cfitsio)
std::string CompressionSuffix(const char* fileName)
{
  const std::string name = LowerCaseFileName(fileName);
  for (const char* suffix : {".gz", ".bz2"})
    {
    if (EndsWith(name, suffix))
      {
      return suffix;
      }
    }
  return std::string();
}

//----------------------------------------------------------------------------
bool IsCompressedFileName(const char* fileName)
{
  return !CompressionSuffix(fileName).empty();
}

/// Called while a compressed file is read, with the fraction done (0 to 1);
/// false: stop
using FITSFileProgress = std::function<bool(double)>;

//----------------------------------------------------------------------------
/// The decompressed bytes of a gzip- or bzip2-compressed file, read in
/// order. A bzip2 file may hold several streams (e.g. written by pbzip2 or
/// lbzip2): they are read one after the other.
class CompressedStream
{
public:
  explicit CompressedStream(const char* fileName)
  {
    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(fileName, error);
    this->FileSize = error ? 0. : static_cast<double>(size);
    if (CompressionSuffix(fileName) == ".bz2")
      {
      this->File = fopen(fileName, "rb");
      this->Bzip2 = this->File != nullptr;
      }
    else
      {
      this->Gzip = gzopen(fileName, "rb");
      if (this->Gzip)
        {
        gzbuffer(this->Gzip, 1 << 20);
        }
      }
  }

  ~CompressedStream()
  {
    this->CloseBzip2Stream();
    if (this->File)
      {
      fclose(this->File);
      }
    if (this->Gzip)
      {
      gzclose(this->Gzip);
      }
  }

  CompressedStream(const CompressedStream&) = delete;
  CompressedStream& operator=(const CompressedStream&) = delete;

  bool IsOpen() const
  {
    return this->Gzip != nullptr || this->File != nullptr;
  }

  /// The number of bytes read (fewer than size: the end), -1: an error
  long long Read(char* buffer, size_t size)
  {
    if (this->Gzip)
      {
      long long total = 0;
      while (static_cast<size_t>(total) < size)
        {
        const unsigned int chunk = static_cast<unsigned int>(std::min<size_t>(size - total, 1 << 30));
        const int read = gzread(this->Gzip, buffer + total, chunk);
        if (read < 0)
          {
          return -1;
          }
        if (read == 0)
          {
          break;
          }
        total += read;
        }
      return total;
      }
    if (!this->Bzip2)
      {
      return -1;
      }
    long long total = 0;
    while (static_cast<size_t>(total) < size && !this->Ended)
      {
      if (!this->Stream && !this->OpenBzip2Stream())
        {
        break;
        }
      int error = BZ_OK;
      const int chunk = static_cast<int>(std::min<size_t>(size - total, 1 << 30));
      const int read = BZ2_bzRead(&error, this->Stream, buffer + total, chunk);
      if (error != BZ_OK && error != BZ_STREAM_END)
        {
        // bytes that are not a bzip2 stream after the first (e.g. padding)
        if (error == BZ_DATA_ERROR_MAGIC && this->Streams > 1)
          {
          this->Ended = true;
          break;
          }
        return -1;
        }
      total += read;
      if (error == BZ_STREAM_END)
        {
        // the bytes read after the end of the stream: the next stream
        void* unused = nullptr;
        int unusedCount = 0;
        BZ2_bzReadGetUnused(&error, this->Stream, &unused, &unusedCount);
        this->Unused.assign(static_cast<char*>(unused), static_cast<char*>(unused) + unusedCount);
        this->CloseBzip2Stream();
        }
      }
    return total;
  }

  /// Position in the compressed file (bytes)
  long long GetFilePosition() const
  {
    return this->Gzip ? static_cast<long long>(gzoffset(this->Gzip)) :
                        (this->File ? static_cast<long long>(ftell(this->File)) : 0);
  }

  /// Skip bytes (decompressed: they are read, in blocks); false: the end, an
  /// error, or stopped by progress (called with the fraction of the file read)
  bool Skip(long long bytes, const FITSFileProgress& progress)
  {
    std::vector<char> buffer(static_cast<size_t>(std::min<long long>(bytes, 1 << 20)));
    while (bytes > 0)
      {
      if (progress && !progress(this->FileSize > 0. ? std::min(1., this->GetFilePosition() / this->FileSize) : 0.))
        {
        return false;
        }
      const size_t chunk = static_cast<size_t>(std::min<long long>(bytes, static_cast<long long>(buffer.size())));
      if (this->Read(buffer.data(), chunk) != static_cast<long long>(chunk))
        {
        return false;
        }
      bytes -= static_cast<long long>(chunk);
      }
    return true;
  }

private:
  bool OpenBzip2Stream()
  {
    // another stream only if there are bytes after the previous one
    if (this->Unused.empty())
      {
      const int next = fgetc(this->File);
      if (next == EOF)
        {
        this->Ended = true;
        return false;
        }
      ungetc(next, this->File);
      }
    int error = BZ_OK;
    this->Stream = BZ2_bzReadOpen(&error, this->File, 0, 0, this->Unused.empty() ? nullptr : this->Unused.data(),
                                  static_cast<int>(this->Unused.size()));
    this->Unused.clear();
    if (error != BZ_OK)
      {
      this->CloseBzip2Stream();
      this->Ended = true;
      return false;
      }
    this->Streams++;
    return true;
  }

  void CloseBzip2Stream()
  {
    if (this->Stream)
      {
      int error = BZ_OK;
      BZ2_bzReadClose(&error, this->Stream);
      this->Stream = nullptr;
      }
  }

  gzFile Gzip{nullptr};
  FILE* File{nullptr};
  double FileSize{0.};
  bool Bzip2{false};
  BZFILE* Stream{nullptr};
  std::vector<char> Unused;
  int Streams{0};
  bool Ended{false};
};

//----------------------------------------------------------------------------
/// The bytes of a file that is not compressed (as CompressedStream)
class PlainStream
{
public:
  explicit PlainStream(const std::string& fileName)
    : File(fileName, std::ios::binary)
  {
  }
  bool IsOpen() const { return this->File.is_open(); }
  long long Read(char* buffer, size_t size)
  {
    this->File.read(buffer, static_cast<std::streamsize>(size));
    return static_cast<long long>(this->File.gcount());
  }
  bool Skip(long long bytes, const FITSFileProgress& progress)
  {
    if (progress && !progress(0.))
      {
      return false;
      }
    return static_cast<bool>(this->File.seekg(static_cast<std::streamoff>(bytes), std::ios::cur));
  }

private:
  std::ifstream File;
};

//----------------------------------------------------------------------------
/// The header of an HDU of a compressed file
struct CompressedHDU
{
  /// The blocks of the header
  std::vector<char> Header;
  bool HasAxes{false};
  /// An image with voxels
  bool Image{false};
  /// Where a file is opened by default (as fits_open_data): the first HDU
  /// that is not an empty image nor a table of time intervals
  bool Data{false};
  std::string Name;
  std::string Description;
};

/// The headers of the first HDUs of a compressed file (Complete: of all)
struct CompressedHeaders
{
  std::vector<CompressedHDU> HDUs;
  bool Complete{false};
  std::uintmax_t FileSize{0};
  std::filesystem::file_time_type FileTime;

  /// The index of the HDU opened by default, -1: none
  int GetDefaultIndex() const
  {
    for (size_t index = 0; index < this->HDUs.size(); index++)
      {
      if (this->HDUs[index].Data)
        {
        return static_cast<int>(index);
        }
      }
    return -1;
  }
  /// The headers up to lastHDU are there (HDU number; 0: up to the one opened
  /// by default, -1: all)
  bool Has(int lastHDU) const
  {
    return this->Complete || (lastHDU > 0 && static_cast<int>(this->HDUs.size()) >= lastHDU) ||
           (lastHDU == 0 && this->GetDefaultIndex() >= 0);
  }
};

//----------------------------------------------------------------------------
/// The value of a FITS card (KEYWORD = value / comment) as text, a string
/// without its quotes: two quotes in it are one, and it may have a slash
std::string CardValue(const std::string& card)
{
  std::string value;
  const size_t start = card.find_first_not_of(' ', 10);
  if (start != std::string::npos && card[start] == '\'')
    {
    for (size_t position = start + 1; position < card.size(); position++)
      {
      if (card[position] == '\'')
        {
        if (position + 1 >= card.size() || card[position + 1] != '\'')
          {
          break;
          }
        position++;
        }
      value += card[position];
      }
    }
  else if (start != std::string::npos)
    {
    value = card.substr(start, card.find('/', start) - start);
    }
  value.erase(0, value.find_first_not_of(' '));
  value.erase(value.find_last_not_of(' ') + 1);
  return value;
}

//----------------------------------------------------------------------------
/// Reads the headers of the HDUs of a stream, up to lastHDU (see
/// CompressedHeaders::Has): the data between them are skipped. Not Complete:
/// more HDUs may follow, or it was stopped by progress.
template <typename Stream>
void ReadHeaders(Stream& file, int lastHDU, const FITSFileProgress& progress, CompressedHeaders& headers)
{
  bool stopped = false;
  const FITSFileProgress check = [&progress, &stopped](double fraction)
    {
    stopped = progress && !progress(fraction);
    return !stopped;
    };
  std::vector<char> block(FITSBlockSize);
  for (int number = 1; number < 10000; number++)
    {
    CompressedHDU hdu;
    std::map<std::string, std::string> cards;
    bool end = false;
    // headers longer than 10000 blocks (about 29 MB) are not FITS headers
    for (int blockIndex = 0; blockIndex < 10000 && !end; blockIndex++)
      {
      if (file.Read(block.data(), FITSBlockSize) != static_cast<long long>(FITSBlockSize) ||
          (blockIndex == 0 && strncmp(block.data(), number == 1 ? "SIMPLE  =" : "XTENSION=", 9) != 0))
        {
        break;
        }
      hdu.Header.insert(hdu.Header.end(), block.begin(), block.end());
      for (size_t position = 0; position < FITSBlockSize; position += FITSCardSize)
        {
        const std::string card(block.data() + position, FITSCardSize);
        std::string key = card.substr(0, 8);
        if (key == "END     ")
          {
          end = true;
          break;
          }
        if (card[8] != '=')
          {
          continue;
          }
        const std::string value = CardValue(card);
        key.erase(key.find_last_not_of(' ') + 1);
        cards[key] = value;
        }
      }
    if (!end)
      {
      headers.Complete = true;
      return;
      }
    const long long bitpix = cards.count("BITPIX") ? std::llabs(std::atoll(cards["BITPIX"].c_str())) : 8;
    const int naxis = cards.count("NAXIS") ? std::atoi(cards["NAXIS"].c_str()) : 0;
    long long size = naxis > 0 ? 1 : 0;
    for (int axis = 1; axis <= naxis; axis++)
      {
      const std::string value = cards["NAXIS" + std::to_string(axis)];
      size *= std::atoll(value.c_str());
      hdu.Description += (axis > 1 ? " x " : "") + value;
      }
    if (cards.count("BUNIT") && !cards["BUNIT"].empty())
      {
      hdu.Description += " · " + cards["BUNIT"];
      }
    const bool image = number == 1 || cards["XTENSION"] == "IMAGE";
    hdu.HasAxes = naxis > 0;
    hdu.Image = image && size > 0;
    std::string extension = cards["EXTNAME"];
    hdu.Name = !extension.empty() ? extension : (number == 1 ? "PRIMARY" : "HDU " + std::to_string(number));
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    hdu.Data = image ? hdu.Image :
      (extension.find("GTI") == std::string::npos && extension.compare(0, 8, "OBSTABLE") != 0);
    const long long pcount = cards.count("PCOUNT") ? std::atoll(cards["PCOUNT"].c_str()) : 0;
    const long long gcount = cards.count("GCOUNT") ? std::atoll(cards["GCOUNT"].c_str()) : 1;
    headers.HDUs.push_back(std::move(hdu));
    if (headers.Has(lastHDU))
      {
      return;
      }
    // the data (and the extra bytes of tables), padded to the FITS blocks
    const long long bytes = bitpix / 8 * gcount * (pcount + size);
    const long long padded = (bytes + static_cast<long long>(FITSBlockSize) - 1) /
                             static_cast<long long>(FITSBlockSize) * static_cast<long long>(FITSBlockSize);
    if (padded > 0 && !file.Skip(padded, check))
      {
      // (the end of a truncated file: no more HDUs)
      headers.Complete = !stopped;
      return;
      }
    }
  headers.Complete = true;
}

//----------------------------------------------------------------------------
/// The headers read from the compressed files are kept (as long as the file
/// is not changed): finding an HDU after a large one decompresses all the data
/// before it. For all the threads.
class CompressedHeadersCache
{
public:
  static CompressedHeadersCache& Instance()
  {
    static CompressedHeadersCache cache;
    return cache;
  }

  static bool Identify(const std::string& fileName, CompressedHeaders& headers)
  {
    std::error_code sizeError;
    std::error_code timeError;
    headers.FileSize = std::filesystem::file_size(fileName, sizeError);
    headers.FileTime = std::filesystem::last_write_time(fileName, timeError);
    return !sizeError && !timeError;
  }

  std::shared_ptr<const CompressedHeaders> Get(const std::string& fileName)
  {
    CompressedHeaders current;
    if (!Identify(fileName, current))
      {
      return nullptr;
      }
    const std::lock_guard<std::mutex> lock(this->Mutex);
    const auto it = this->Files.find(fileName);
    if (it == this->Files.end() || it->second->FileSize != current.FileSize ||
        it->second->FileTime != current.FileTime)
      {
      return nullptr;
      }
    return it->second;
  }

  void Set(const std::string& fileName, const std::shared_ptr<const CompressedHeaders>& headers)
  {
    const std::lock_guard<std::mutex> lock(this->Mutex);
    if (this->Files.size() >= 64)
      {
      this->Files.clear();
      }
    this->Files[fileName] = headers;
  }

private:
  std::mutex Mutex;
  std::map<std::string, std::shared_ptr<const CompressedHeaders>> Files;
};

//----------------------------------------------------------------------------
/// The headers of a compressed file up to lastHDU (see CompressedHeaders::Has),
/// read if they are not known; nullptr: it can not be opened, or stopped
std::shared_ptr<const CompressedHeaders> GetCompressedHeaders(const char* fileName, int lastHDU,
                                                              const FITSFileProgress& progress)
{
  std::shared_ptr<const CompressedHeaders> known = CompressedHeadersCache::Instance().Get(fileName);
  if (known && known->Has(lastHDU))
    {
    return known;
    }
  std::shared_ptr<CompressedHeaders> headers = std::make_shared<CompressedHeaders>();
  const bool identified = CompressedHeadersCache::Identify(fileName, *headers);
  CompressedStream file(fileName);
  if (!file.IsOpen())
    {
    return nullptr;
    }
  ReadHeaders(file, lastHDU, progress, *headers);
  if (!headers->Has(lastHDU))
    {
    return nullptr;
    }
  if (identified)
    {
    CompressedHeadersCache::Instance().Set(fileName, headers);
    }
  return headers;
}

//----------------------------------------------------------------------------
/// The headers of all the HDUs of a compressed file, from its decompressed
/// copy (nothing to decompress again)
void KeepHeadersOfDecompressedFile(const char* fileName, const std::string& decompressedFileName)
{
  const std::shared_ptr<const CompressedHeaders> known = CompressedHeadersCache::Instance().Get(fileName);
  if (known && known->Complete)
    {
    return;
    }
  std::shared_ptr<CompressedHeaders> headers = std::make_shared<CompressedHeaders>();
  PlainStream file(decompressedFileName);
  if (!file.IsOpen() || !CompressedHeadersCache::Identify(fileName, *headers))
    {
    return;
    }
  ReadHeaders(file, -1, FITSFileProgress(), *headers);
  CompressedHeadersCache::Instance().Set(fileName, headers);
}

//----------------------------------------------------------------------------
/// The bytes of a FITS file without data that has the header of an HDU of a
/// compressed file, and the number of the HDU in it: the first one, or after a
/// primary HDU without data (that of the file if it has none).
int MakeHeaderFile(const CompressedHeaders& headers, int index, std::vector<char>& content)
{
  content.clear();
  if (index > 0)
    {
    if (!headers.HDUs[0].HasAxes)
      {
      content = headers.HDUs[0].Header;
      }
    else
      {
      std::string primary;
      for (const char* card : {"SIMPLE  =                    T", "BITPIX  =                    8",
                               "NAXIS   =                    0", "EXTEND  =                    T", "END"})
        {
        primary += card;
        primary.resize((primary.size() + FITSCardSize - 1) / FITSCardSize * FITSCardSize, ' ');
        }
      primary.resize(FITSBlockSize, ' ');
      content.assign(primary.begin(), primary.end());
      }
    }
  content.insert(content.end(), headers.HDUs[index].Header.begin(), headers.HDUs[index].Header.end());
  return index > 0 ? 2 : 1;
}

//----------------------------------------------------------------------------
// Name of a new temporary file for the decompressed copy of fileName (in the
// temporary directory of the system). Characters with a meaning in the
// extended file names of cfitsio ([, (, ...) are replaced.
std::string TemporaryFITSFileName(const char* fileName)
{
  static std::atomic<unsigned long> counter(0);
  std::string name = std::filesystem::path(fileName).filename().string();
  name = name.substr(0, name.size() - CompressionSuffix(fileName).size());
  for (char& c : name)
    {
    if (!isalnum(static_cast<unsigned char>(c)) && c != '.' && c != '-' && c != '_')
      {
      c = '_';
      }
    }
  std::ostringstream unique;
  unique << "SlicerAstro-" << std::chrono::steady_clock::now().time_since_epoch().count()
         << "-" << counter++ << "-" << name;
  std::error_code error;
  std::filesystem::path directory = std::filesystem::temp_directory_path(error);
  if (error)
    {
    directory = std::filesystem::path(fileName).parent_path();
    }
  return (directory / unique.str()).string();
}

//----------------------------------------------------------------------------
bool DecompressFile(const char* fileName, const std::string& outputFileName, const FITSFileProgress& progress)
{
  CompressedStream input(fileName);
  if (!input.IsOpen())
    {
    return false;
    }
  FILE* output = fopen(outputFileName.c_str(), "wb");
  if (!output)
    {
    return false;
    }
  std::vector<char> buffer(1 << 20);
  bool success = true;
  std::error_code sizeError;
  const double compressedSize = static_cast<double>(std::filesystem::file_size(fileName, sizeError));
  long long read = 0;
  while ((read = input.Read(buffer.data(), buffer.size())) > 0)
    {
    if (progress && !progress(!sizeError && compressedSize > 0. ? input.GetFilePosition() / compressedSize : 0.))
      {
      success = false;
      break;
      }
    if (fwrite(buffer.data(), 1, static_cast<size_t>(read), output) != static_cast<size_t>(read))
      {
      success = false;
      break;
      }
    }
  if (read < 0)
    {
    success = false;
    }
  if (fclose(output) != 0)
    {
    success = false;
    }
  return success;
}

//----------------------------------------------------------------------------
// Opens a FITS file with cfitsio at its first HDU with data (as
// fits_open_data). cfitsio inflates gzip- and bzip2-compressed files in memory: instead,
// for reading the header only the headers are kept (in memory; what is before
// the HDU is decompressed, see CompressedHeadersCache),
// and for reading the data the file is decompressed to a temporary file.
// The file is closed, and the temporary file removed, at destruction.
class FITSFileOpener
{
public:
  /// progress: called while a compressed file is decompressed (may stop it)
  explicit FITSFileOpener(fitsfile** file, const FITSFileProgress& progress = FITSFileProgress())
    : File(file)
    , Progress(progress)
  {
  }

  ~FITSFileOpener()
  {
    int status = 0;
    this->Close(&status);
    if (!this->TemporaryFileName.empty())
      {
      std::error_code error;
      std::filesystem::remove(this->TemporaryFileName, error);
      }
  }

  FITSFileOpener(const FITSFileOpener&) = delete;
  FITSFileOpener& operator=(const FITSFileOpener&) = delete;

  /// hdu: cfitsio absolute HDU number, 0: the first HDU with data
  int Open(const char* fileName, bool headerOnly, int* status, int hdu = 0)
  {
    *this->File = nullptr;
    if (!IsCompressedFileName(fileName))
      {
      return OpenAt(fileName, hdu, status);
      }
    if (headerOnly)
      {
      const std::shared_ptr<const CompressedHeaders> headers =
        GetCompressedHeaders(fileName, std::max(hdu, 0), this->Progress);
      const int index = headers ? (hdu > 0 ? hdu - 1 : headers->GetDefaultIndex()) : -1;
      if (index < 0 || index >= static_cast<int>(headers->HDUs.size()))
        {
        *status = headers && hdu > 0 ? BAD_HDU_NUM : FILE_NOT_OPENED;
        return *status;
        }
      const int number = MakeHeaderFile(*headers, index, this->Headers);
      this->Lock.Acquire();
      // cfitsio keeps the address of these two variables while the file is open
      this->HeadersAddress = this->Headers.data();
      this->HeadersSize = this->Headers.size();
      if (fits_open_memfile(this->File, "header.fits", READONLY, &this->HeadersAddress,
                            &this->HeadersSize, 0, nullptr, status))
        {
        return *status;
        }
      if (hdu > 0)
        {
        return this->GoToImage(number, status);
        }
      return fits_movabs_hdu(*this->File, number, nullptr, status);
      }
    this->TemporaryFileName = TemporaryFITSFileName(fileName);
    if (!DecompressFile(fileName, this->TemporaryFileName, this->Progress))
      {
      *status = FILE_NOT_OPENED;
      return *status;
      }
    KeepHeadersOfDecompressedFile(fileName, this->TemporaryFileName);
    return OpenAt(this->TemporaryFileName.c_str(), hdu, status);
  }

  /// Opens a (not compressed as a whole) file at an HDU (0: the first with data)
  int OpenAt(const char* fileName, int hdu, int* status)
  {
    this->Lock.Acquire();
    // (a file of the disk, its name as it is: in the names of fits_open_file and
    // fits_open_data, [, ( and others have a meaning, e.g. in "cube[2].fits")
    if (fits_open_diskfile(this->File, fileName, READONLY, status))
      {
      return *status;
      }
    if (hdu <= 0)
      {
      return this->GoToFirstHDUWithData(status);
      }
    return this->GoToImage(hdu, status);
  }

  /// Moves to an HDU, which must be an image (or a tile-compressed one)
  int GoToImage(int hdu, int* status)
  {
    int hduType = IMAGE_HDU;
    if (fits_movabs_hdu(*this->File, hdu, &hduType, status))
      {
      return *status;
      }
    if (hduType != IMAGE_HDU)
      {
      *status = NOT_IMAGE;
      }
    return *status;
  }

  /// Moves to the HDU where fits_open_data opens a file: the first one that is
  /// not an empty image nor a table of time intervals (the first one of all
  /// if there is none).
  int GoToFirstHDUWithData(int* status)
  {
    int hduType = IMAGE_HDU;
    fits_get_hdu_type(*this->File, &hduType, status);
    while (*status == 0)
      {
      if (hduType == IMAGE_HDU)
        {
        int naxis = 0;
        LONGLONG sizes[9] = { 0 };
        fits_get_img_dim(*this->File, &naxis, status);
        fits_get_img_sizell(*this->File, 9, sizes, status);
        if (*status == 0 && naxis > 0 && std::find(sizes, sizes + std::min(naxis, 9), 0) == sizes + std::min(naxis, 9))
          {
          break;
          }
        }
      else
        {
        char name[FLEN_VALUE] = { 0 };
        int nameStatus = 0;
        fits_read_key(*this->File, TSTRING, "EXTNAME", name, nullptr, &nameStatus);
        fits_uppercase(name);
        if (!strstr(name, "GTI") && strncmp(name, "OBSTABLE", 8) != 0)
          {
          break;
          }
        }
      if (*status == 0 && fits_movrel_hdu(*this->File, 1, &hduType, status) == END_OF_FILE)
        {
        *status = 0;
        fits_clear_errmsg();
        fits_movabs_hdu(*this->File, 1, &hduType, status);
        break;
        }
      }
    return *status;
  }

  int Close(int* status)
  {
    if (*this->File)
      {
      fits_close_file(*this->File, status);
      *this->File = nullptr;
      }
    return *status;
  }

  /// Between two blocks of voxels: another thread can use CFITSIO
  void GiveWay() { this->Lock.GiveWay(); }

private:
  // (until the end of the opener: the messages of CFITSIO are read after)
  vtkAstroFITSLock Lock;
  fitsfile** File;
  FITSFileProgress Progress;
  std::vector<char> Headers;
  void* HeadersAddress = nullptr;
  size_t HeadersSize = 0;
  std::string TemporaryFileName;
};

//----------------------------------------------------------------------------
// The header of a tile-compressed image (.fz, stored in a binary table) as
// the header of the uncompressed image, for reading the cards; other HDUs
// are read directly.
class UncompressedHeader
{
public:
  explicit UncompressedHeader(fitsfile* file)
    : File(file)
  {
    int status = 0;
    if (file && fits_is_compressed_image(file, &status))
      {
      if (fits_create_file(&this->Temporary, "mem://", &status) ||
          fits_img_decompress_header(file, this->Temporary, &status))
        {
        if (this->Temporary)
          {
          int closeStatus = 0;
          fits_delete_file(this->Temporary, &closeStatus);
          this->Temporary = nullptr;
          }
        fits_clear_errmsg();
        }
      }
  }

  ~UncompressedHeader()
  {
    if (this->Temporary)
      {
      int status = 0;
      fits_close_file(this->Temporary, &status);
      }
  }

  UncompressedHeader(const UncompressedHeader&) = delete;
  UncompressedHeader& operator=(const UncompressedHeader&) = delete;

  fitsfile* Get() const
  {
    return this->Temporary ? this->Temporary : this->File;
  }

private:
  fitsfile* File;
  fitsfile* Temporary = nullptr;
};
}

//----------------------------------------------------------------------------
struct vtkFITSReader::OpenFile
{
  fitsfile* fptr{nullptr};
};

//----------------------------------------------------------------------------
vtkFITSReader::vtkFITSReader()
{
  this->RasToIjkMatrix = nullptr;
  this->CurrentFileName = nullptr;
  this->UseNativeOrigin = true;
  this->File = std::make_unique<OpenFile>();
  this->ReadStatus = 0;
  // wcslib releases wcsprm structs with free(): allocate them with calloc.
  this->WCS = static_cast<struct wcsprm*>(calloc(1, sizeof(struct wcsprm)));
  this->WCS->flag = -1;
  wcserr_enable(1);
  if((this->WCSStatus = wcsini(1, 0, this->WCS)))
    {
    vtkErrorMacro(<< vtkAstroWCSErrorMessage("wcsini", this->WCSStatus, this->WCS));
    }
  // ReadWCS (array of NWCS structs) is allocated by wcspih in AllocateWCS()
  this->ReadWCS = nullptr;
  this->NWCS = 0;
  this->WCSStatus = 0;
  this->FixGipsyHeaderOn = false;
  this->GipsyOpticalVelocity = false;
}

//----------------------------------------------------------------------------
vtkFITSReader::~vtkFITSReader()
{
  if (this->RasToIjkMatrix)
    {
    this->RasToIjkMatrix->Delete();
    this->RasToIjkMatrix = nullptr;
    }


  if (this->CurrentFileName)
    {
    delete [] this->CurrentFileName;
    this->CurrentFileName = nullptr;
    }

  // WCS is a single struct owned by the reader
  if (this->WCS)
    {
    wcsfree(this->WCS);
    free(this->WCS);
    this->WCS = nullptr;
    }

  // ReadWCS is the array of NWCS structs allocated by wcspih
  if (this->ReadWCS)
    {
    if ((this->WCSStatus = wcsvfree(&this->NWCS, &this->ReadWCS)))
      {
      vtkErrorMacro("vtkFITSReader::~vtkFITSReader: WCSLIB wcsvfree() failed (status " << this->WCSStatus << ").");
      }
    this->ReadWCS = nullptr;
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

  // floating point: all the significant digits of the header values (the
  // default precision of 6 digits changes e.g. CRVAL3 of a frequency axis)
  if (std::is_floating_point<T>::value)
    {
    strstream << std::setprecision(std::numeric_limits<double>::digits10);
    }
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
// Rotation of the celestial axes (CROTA2, degrees, FITS convention) of the
// matrix M_ij = CDELT_i * PC_ij (or CD_ij), for the pixel steps cdelt1 and
// cdelt2: from both columns of the matrix (averaged)
double CelestialRotation(double m11, double m12, double m21, double m22, double cdelt1, double cdelt2)
{
  if (cdelt1 == 0. || cdelt2 == 0.)
    {
    return 0.;
    }
  const double sine = m21 / cdelt1 - m12 / cdelt2;
  const double cosine = m11 / cdelt1 + m22 / cdelt2;
  return atan2(sine, cosine) * 180. / PI;
}

//----------------------------------------------------------------------------
std::string DoubleToString(double Value)
{
  return NumberToString<double>(Value);
}

//----------------------------------------------------------------------------
std::string ZeroPadNumber(int num)
{
  std::stringstream ss;

  // the number is converted to string with the help of stringstream
  ss << num;
  std::string ret;
  ss >> ret;

  // Append zero chars
  int str_length = ret.length();
  for (int ii = 0; ii < 7 - str_length; ii++)
    ret = "0" + ret;
  return ret;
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

}// end namespace

//----------------------------------------------------------------------------
vtkMatrix4x4* vtkFITSReader::GetRasToIjkMatrix()
{
  this->ExecuteInformation();
  return this->RasToIjkMatrix;
}

//----------------------------------------------------------------------------
std::vector<std::string> vtkFITSReader::GetHeaderKeysVector()
{
  std::vector<std::string> keys;

  for (std::map<std::string,std::string>::iterator i = this->HeaderKeyValue.begin();
       i != this->HeaderKeyValue.end(); i++)
    {
    keys.push_back( i->first );
    }
  return keys;
}

//----------------------------------------------------------------------------
const char* vtkFITSReader::GetHeaderValue(const char *key)
{
  std::map<std::string,std::string>::iterator i = this->HeaderKeyValue.find(key);
  if (i != HeaderKeyValue.end())
    {
    return (i->second.c_str());
    }
  else
    {
    return nullptr;
    }
}

//----------------------------------------------------------------------------
struct wcsprm* vtkFITSReader::GetWCSStruct()
{
  this->ExecuteInformation();
  return this->WCS;
}

//----------------------------------------------------------------------------
int vtkFITSReader::CanReadFile(const char* filename)
{

  // Check the extension first to avoid opening files that do not
  // look like fits.  The file must have an appropriate extension to be
  // recognized.
  std::string fname = filename;
  if (fname == "")
    {
    vtkDebugMacro(<<"vtkFITSReader::CanReadFile: No filename specified.");
    return false;
    }

  // .fits, .fit, .fts, tile-compressed .fz, gzip- or bzip2-compressed .gz,
  // .bz2 (read without decompressing the file next to it)
  std::string name = LowerCaseFileName(filename);
  name = name.substr(0, name.size() - CompressionSuffix(filename).size());
  if (!EndsWith(name, ".fits") && !EndsWith(name, ".fit") &&
      !EndsWith(name, ".fts") && !EndsWith(name, ".fz"))
    {
    vtkDebugMacro(<<"vtkFITSReader::CanReadFile: The filename extension is not recognized.");
    return false;
    }

  if (this->AstroExecuteInformation())
    {
    return true;
    }

  return false;
}

//----------------------------------------------------------------------------
bool vtkFITSReader::AstroExecuteInformation()
{
  const FITSFileProgress whileNotCancelled = [this](double) { return !this->ReadCancelled; };
  FITSFileOpener opener(&this->File->fptr, whileNotCancelled);
  if(opener.Open(this->GetFileName(), true, &this->ReadStatus, this->HDUNumber))
    {
    if (!this->ReadCancelled)
      {
      vtkErrorMacro("vtkFITSReader::AstroExecuteInformation: could not open "
                    << this->GetFileName() << ": " << vtkAstroFITSErrorMessage(this->ReadStatus));
      }
    return false;
    }

  // Push FITS header key/value pair data into std::map
  if(!this->AllocateHeader())
    {
    vtkErrorMacro("vtkFITSReader::AstroExecuteInformation: "
                  "Failed to allocateFitsHeader. The data will not be loaded.");
    return false;
    }
  if (!this->ApplySubExtentToHeader())
    {
    return false;
    }

  // Set type information
  std::string dataModel = this->GetHeaderValue("SlicerAstro.DATAMODEL");

  if (!dataModel.compare("MASK"))
    {
    // the smallest type is found while the voxels are read (ReadMaskVoxels)
    const int maskType = this->MaskScalarType == VTK_VOID ? VTK_UNSIGNED_CHAR :
                         this->MaskScalarType == VTK_INT ? VTK_INT : VTK_SHORT;
    this->SetDataType( maskType );
    this->SetDataScalarType( maskType );
    }
  else if (!dataModel.compare("DATA") ||
           !dataModel.compare("MODEL") ||
           !dataModel.compare("ZEROMOMENTMAP") ||
           !dataModel.compare("FIRSTMOMENTMAP") ||
           !dataModel.compare("SECONDMOMENTMAP") ||
           !dataModel.compare("PROFILE") ||
           !dataModel.compare("PVDIAGRAM"))
    {
    switch(StringToInt(this->GetHeaderValue("SlicerAstro.BITPIX")))
      {
      case 8:
        this->SetDataType( VTK_FLOAT );
        this->SetDataScalarType( VTK_FLOAT );
        break;
      case 16:
        this->SetDataType( VTK_FLOAT );
        this->SetDataScalarType( VTK_FLOAT );
        break;
      case 32:
        this->SetDataType( VTK_FLOAT );
        this->SetDataScalarType( VTK_FLOAT );
        break;
      case -32:
        this->SetDataType( VTK_FLOAT );
        this->SetDataScalarType( VTK_FLOAT );
        break;
      case 64:
        this->SetDataType( VTK_DOUBLE );
        this->SetDataScalarType( VTK_DOUBLE );
        break;
      case -64:
        this->SetDataType( VTK_DOUBLE );
        this->SetDataScalarType( VTK_DOUBLE );
        break;
      default:
        vtkErrorMacro("vtkFITSReader::AstroExecuteInformation: Could not allocate data type.");
        return false;
      }
    }
  else
    {
    vtkErrorMacro("vtkFITSReader::AstroExecuteInformation: Could not find the DATAMODEL keyword.");
    return false;
    }

  if (opener.Close(&this->ReadStatus))
    {
    vtkErrorMacro("could not close " << this->GetFileName() << ": " << vtkAstroFITSErrorMessage(this->ReadStatus));
    }

  return true;
}


//----------------------------------------------------------------------------
void vtkFITSReader::ExecuteInformation()
{
  if (this->CurrentFileName != nullptr &&
      !strcmp (this->CurrentFileName, this->GetFileName()))
    {
    return;
    }

  // New file: new header messages
  this->HeaderMessages.clear();
  this->NumberOfReportedHeaderMessages = 0;

  if (this->CurrentFileName != nullptr)
    {
    delete [] this->CurrentFileName;
    }

  this->CurrentFileName = new char[1 + strlen(this->GetFileName())];
  strcpy (this->CurrentFileName, this->GetFileName());

  const FITSFileProgress whileNotCancelled = [this](double) { return !this->ReadCancelled; };
  FITSFileOpener opener(&this->File->fptr, whileNotCancelled);
  if(opener.Open(this->GetFileName(), true, &this->ReadStatus, this->HDUNumber))
    {
    if (!this->ReadCancelled)
      {
      vtkErrorMacro("vtkFITSReader::ExecuteInformation: could not open "
                    << this->GetFileName() << ": " << vtkAstroFITSErrorMessage(this->ReadStatus));
      }
    return;
    }

  this->HeaderKeyValue.clear();

  if (this->RasToIjkMatrix)
    {
    this->RasToIjkMatrix->Delete();
    }
  this->RasToIjkMatrix = vtkMatrix4x4::New();
  this->RasToIjkMatrix->Identity();

  this->SetPointDataType(vtkDataSetAttributes::SCALARS);
  this->SetNumberOfComponents(1);

  // Push FITS header key/value pair data into std::map
  if(!this->AllocateHeader())
    {
    vtkErrorMacro("vtkFITSReader::ExecuteInformation: Failed to allocateFitsHeader.");
    return;
    }
  if (!this->ApplySubExtentToHeader())
    {
    return;
    }

  // Push FITS header key/value pair data into std::map
  if(this->FixGipsyHeader() == 0)
    {
    vtkErrorMacro("vtkFITSReader::ExecuteInformation: Failed to FixGipsyHeader.");
    return;
    }

  // Push FITS header into WCS struct
  if(!this->AllocateWCS())
    {
    this->WCSStatus = -1;
    vtkErrorMacro("vtkFITSReader::ExecuteInformation: Failed to allocateWCS.");
    }
  else
    {
    this->ApplySubExtentToWCS();
    }

  // Set type information
  std::string dataModel = this->GetHeaderValue("SlicerAstro.DATAMODEL");

  if (!dataModel.compare("MASK"))
    {
    // the smallest type is found while the voxels are read (ReadMaskVoxels)
    const int maskType = this->MaskScalarType == VTK_VOID ? VTK_UNSIGNED_CHAR :
                         this->MaskScalarType == VTK_INT ? VTK_INT : VTK_SHORT;
    this->SetDataType( maskType );
    this->SetDataScalarType( maskType );
    }
  else if (!dataModel.compare("DATA") ||
           !dataModel.compare("MODEL") ||
           !dataModel.compare("ZEROMOMENTMAP") ||
           !dataModel.compare("FIRSTMOMENTMAP") ||
           !dataModel.compare("SECONDMOMENTMAP") ||
           !dataModel.compare("PROFILE") ||
           !dataModel.compare("PVDIAGRAM"))
    {
    switch(StringToInt(this->GetHeaderValue("SlicerAstro.BITPIX")))
      {
      case 8:
        this->SetDataType( VTK_FLOAT );
        this->SetDataScalarType( VTK_FLOAT );
        break;
      case 16:
        this->SetDataType( VTK_FLOAT );
        this->SetDataScalarType( VTK_FLOAT );
        break;
      case 32:
        this->SetDataType( VTK_FLOAT );
        this->SetDataScalarType( VTK_FLOAT );
        break;
      case -32:
        this->SetDataType( VTK_FLOAT );
        this->SetDataScalarType( VTK_FLOAT );
        break;
      case 64:
        this->SetDataType( VTK_DOUBLE );
        this->SetDataScalarType( VTK_DOUBLE );
        break;
      case -64:
        this->SetDataType( VTK_DOUBLE );
        this->SetDataScalarType( VTK_DOUBLE );
        break;
      default:
        vtkErrorMacro("vtkFITSReader::ExecuteInformation: Could not allocate data type.");
        return;
      }
    }
  else
    {
    vtkErrorMacro("vtkFITSReader::ExecuteInformation: Could not find the DATAMODEL keyword.");
    return;
    }

  // Set axis information
  int dataExtent[6]={0};
  double spacings[3]={0.};
  double origin[3]={0.};
  unsigned int naxes = StringToInt(this->GetHeaderValue("SlicerAstro.NAXIS"));

  //calculate the dataExtent and setting the Spacings and Origin
  for (unsigned int axii = 0; axii < naxes; axii++)
    {
    dataExtent[2*axii] = 0;
    dataExtent[2*axii+1] = StringToInt(this->GetHeaderValue(("SlicerAstro.NAXIS"+IntToString(axii+1)).c_str())) - 1;
    origin[axii] = 0.0;
    spacings[axii] = 1.0;
    }

  const double cdelt[3] = {
    StringToDouble(this->GetHeaderValue("SlicerAstro.CDELT1")),
    naxes > 1 ? StringToDouble(this->GetHeaderValue("SlicerAstro.CDELT2")) : 0.,
    naxes > 2 ? StringToDouble(this->GetHeaderValue("SlicerAstro.CDELT3")) : 0.};
  const int dimensions[3] = {dataExtent[1] - dataExtent[0] + 1, dataExtent[3] - dataExtent[2] + 1,
                             dataExtent[5] - dataExtent[4] + 1};
  vtkFITSReader::ComputeRasToIjkMatrix(naxes, dimensions, cdelt, !this->UseNativeOrigin, this->RasToIjkMatrix);

  this->SetDataExtent(dataExtent);
  this->SetDataSpacing(spacings);
  this->SetDataOrigin(origin);

  this->vtkImageReader2::ExecuteInformation();

  if (opener.Close(&this->ReadStatus))
    {
    vtkErrorMacro("could not close " << this->GetFileName() << ": " << vtkAstroFITSErrorMessage(this->ReadStatus));
    }
}

//----------------------------------------------------------------------------
bool vtkFITSReader::AllocateHeader()
{ 
   char card[FLEN_CARD];/* Standard string lengths defined in fitsio.h */
   char val[FLEN_VALUE];
   char com[FLEN_COMMENT];
   char key[FLEN_KEYWORD];
   int keylen = FLEN_KEYWORD;

   int nkeys, ii;

   if (!this->File->fptr)
     {
     vtkErrorMacro("vtkFITSReader::AllocateHeader :"
                   " fptr file pointer not found.");
     return false;
     }

   // cards of the uncompressed image for tile-compressed images (.fz)
   UncompressedHeader headerFile(this->File->fptr);
   fits_get_hdrspace(headerFile.Get(), &nkeys, nullptr, &this->ReadStatus); /* get # of keywords */

   /* Read and print each keywords */
   int histCont = 0, commCont = 0;
   this->HeaderKeyValue["SlicerAstro.DSS"] = "0";
   for (ii = 1; ii <= nkeys; ii++)
     {
     if (fits_read_record(headerFile.Get(), ii, card, &this->ReadStatus))
       {
       continue;
       }
     if (fits_get_keyname(card, key, &keylen, &this->ReadStatus))
       {
       continue;
       }
     std::string strkey(key);
     if (fits_parse_value(card, val, com, &this->ReadStatus))
       {
       continue;
       }

     std::string str(val);
     // string values (quoted): the quotes removed, doubled quotes unescaped,
     // leading and trailing spaces removed; the spaces inside are kept (e.g.
     // OBJECT = 'NGC 2403', segment names) and no exponent is converted
     const bool quoted = !str.empty() && str[0] == '\'';
     if (quoted)
       {
       const std::string::size_type last = str.find_last_of('\'');
       str = last > 0 ? str.substr(1, last - 1) : str.substr(1);
       std::string::size_type doubled = str.find("''");
       while (doubled != std::string::npos)
         {
         str.erase(doubled, 1);
         doubled = str.find("''", doubled + 1);
         }
       const std::string::size_type first = str.find_first_not_of(' ');
       str = first == std::string::npos ? std::string() : str.substr(first, str.find_last_not_of(' ') - first + 1);
       // strings that read as numbers (e.g. DATASUM = '375578418'): the
       // writer keeps them as strings
       if (IsNumber(str))
         {
         std::string& stringKeywords = this->HeaderKeyValue["FITSStringKeywords"];
         stringKeywords += (stringKeywords.empty() ? "" : " ") + strkey;
         }
       }
     size_t pos = quoted ? std::string::npos : str.find("D+");
     if (pos != std::string::npos)
       {
       double value = StringToDouble(str.substr(0, pos).c_str());
       double exponent = StringToDouble(str.substr(pos + 2).c_str());
       str = DoubleToString(value * pow(10, exponent));
       }
     pos = quoted ? std::string::npos : str.find("d+");
     if (pos != std::string::npos)
       {
       double value = StringToDouble(str.substr(0, pos).c_str());
       double exponent = StringToDouble(str.substr(pos + 2).c_str());
       str = DoubleToString(value * pow(10, exponent));
       }
     pos = quoted ? std::string::npos : str.find("D-");
     if (pos != std::string::npos)
       {
       double value = StringToDouble(str.substr(0, pos).c_str());
       double exponent = StringToDouble(str.substr(pos + 2).c_str());
       str = DoubleToString(value * pow(10, -exponent));
       }
     pos = quoted ? std::string::npos : str.find("d-");
     if (pos != std::string::npos)
       {
       double value = StringToDouble(str.substr(0, pos).c_str());
       double exponent = StringToDouble(str.substr(pos + 2).c_str());
       str = DoubleToString(value * pow(10, -exponent));
       }
     pos = quoted ? std::string::npos : str.find("E+");
     if (pos != std::string::npos)
       {
       double value = StringToDouble(str.substr(0, pos).c_str());
       double exponent = StringToDouble(str.substr(pos + 2).c_str());
       str = DoubleToString(value * pow(10, exponent));
       }
     pos = quoted ? std::string::npos : str.find("e+");
     if (pos != std::string::npos)
       {
       double value = StringToDouble(str.substr(0, pos).c_str());
       double exponent = StringToDouble(str.substr(pos + 2).c_str());
       str = DoubleToString(value * pow(10, exponent));
       }
     pos = quoted ? std::string::npos : str.find("E-");
     if (pos != std::string::npos)
       {
       double value = StringToDouble(str.substr(0, pos).c_str());
       double exponent = StringToDouble(str.substr(pos + 2).c_str());
       str = DoubleToString(value * pow(10, -exponent));
       }
     pos = quoted ? std::string::npos : str.find("e-");
     if (pos != std::string::npos)
       {
       double value = StringToDouble(str.substr(0, pos).c_str());
       double exponent = StringToDouble(str.substr(pos + 2).c_str());
       str = DoubleToString(value * pow(10, -exponent));
       }


     // WCSLIB can not deal with PPO, AMDX or AMDY matrices
     if(strkey.find("PPO") != std::string::npos ||
        strkey.find("AMDX") != std::string::npos ||
        strkey.find("AMDY") != std::string::npos)
       {
       this->HeaderKeyValue["SlicerAstro.DSS"] = "1";
       }

     if (!strkey.compare("COMMENT"))
       {
       str = card;
       if (str.find("FITS (Flexible Image Transport System) format is defined") != std::string::npos ||
           str.find("volume 376, page 359; bibcode:") != std::string::npos)
         {
         continue;
         }

       if (str.size() < 8)
         {
         continue;
         }
       str = str.substr(8);

       if (str.find_first_of('@') != std::string::npos)
         {
         std::replace(str.begin(), str.end(), '@', 'a');
         }
       if (str.find_first_of('$') != std::string::npos)
         {
         std::replace(str.begin(), str.end(), '$', 's');
         }
       if (str.find_first_of('%') != std::string::npos)
         {
         std::replace(str.begin(), str.end(), '%', 't');
         }
       if (str.find_first_of('&') != std::string::npos)
         {
         std::replace(str.begin(), str.end(), '&', 'e');
         }
       if (str.find_first_of('"') != std::string::npos)
         {
         std::replace(str.begin(), str.end(), '"', '|');
         }

       commCont++;
       strkey = "SlicerAstro._" + strkey + ZeroPadNumber(commCont);
       this->HeaderKeyValue[strkey] = str;
       }
     else if (!strkey.compare("HISTORY"))
       {
       str = card;
       if (str.size() < 8)
         {
         continue;
         }
       str = str.substr(8);

       if (str.find_first_of('@') != std::string::npos)
         {
         std::replace(str.begin(), str.end(), '@', 'a');
         }
       if (str.find_first_of('$') != std::string::npos)
         {
         std::replace(str.begin(), str.end(), '$', 's');
         }
       if (str.find_first_of('%') != std::string::npos)
         {
         std::replace(str.begin(), str.end(), '%', 't');
         }
       if (str.find_first_of('&') != std::string::npos)
         {
         std::replace(str.begin(), str.end(), '&', 'e');
         }
       if (str.find_first_of('"') != std::string::npos)
         {
         std::replace(str.begin(), str.end(), '"', '|');
         }

       histCont++;
       strkey = "SlicerAstro._" + strkey + ZeroPadNumber(histCont);
       this->HeaderKeyValue[strkey] = str;
       }
     else
       {
       if (!quoted)
         {
         str.erase(std::remove_if(str.begin(), str.end(), isspace), str.end());
         }
       if (str.empty())
         {
         continue;
         }
       strkey = "SlicerAstro." + strkey;
       this->HeaderKeyValue[strkey] = str;
       }
     }

   if (this->HeaderKeyValue.find("SlicerAstro.NAXIS") == this->HeaderKeyValue.end())
     {
     vtkErrorMacro("vtkFITSReader::AllocateHeader :"
                   " The fits header is missing the NAXIS keyword. "
                   "It is not possible to load the datacube.");
     return false;
     }

   int n = StringToInt((this->HeaderKeyValue.at("SlicerAstro.NAXIS")).c_str());

   // observed frequency of a single-channel frequency axis (continuum images,
   // e.g. RA, DEC, FREQ, STOKES): the axis is removed below, the frequency is
   // kept for the primary beam of mosaics (SlicerAstro attribute, not written)
   for (int axis = 3; axis <= 4 && axis <= n; axis++)
     {
     const std::string suffix = std::to_string(axis);
     std::map<std::string, std::string>::const_iterator size = this->HeaderKeyValue.find("SlicerAstro.NAXIS" + suffix);
     std::map<std::string, std::string>::const_iterator ctype = this->HeaderKeyValue.find("SlicerAstro.CTYPE" + suffix);
     std::map<std::string, std::string>::const_iterator crval = this->HeaderKeyValue.find("SlicerAstro.CRVAL" + suffix);
     if (size == this->HeaderKeyValue.end() || StringToInt(size->second.c_str()) != 1 ||
         ctype == this->HeaderKeyValue.end() || crval == this->HeaderKeyValue.end())
       {
       continue;
       }
     std::string type = ctype->second;
     type.erase(std::remove_if(type.begin(), type.end(), [](char c) { return c == '\'' || c == ' '; }), type.end());
     if (type.compare(0, 4, "FREQ"))
       {
       continue;
       }
     std::map<std::string, std::string>::const_iterator cdelt = this->HeaderKeyValue.find("SlicerAstro.CDELT" + suffix);
     std::map<std::string, std::string>::const_iterator crpix = this->HeaderKeyValue.find("SlicerAstro.CRPIX" + suffix);
     std::map<std::string, std::string>::const_iterator cunit = this->HeaderKeyValue.find("SlicerAstro.CUNIT" + suffix);
     double frequency = StringToDouble(crval->second.c_str());
     if (cdelt != this->HeaderKeyValue.end() && crpix != this->HeaderKeyValue.end())
       {
       frequency += (1. - StringToDouble(crpix->second.c_str())) * StringToDouble(cdelt->second.c_str());
       }
     std::string unit = cunit != this->HeaderKeyValue.end() ? cunit->second : std::string("Hz");
     unit.erase(std::remove_if(unit.begin(), unit.end(), [](char c) { return c == '\'' || c == ' '; }), unit.end());
     std::transform(unit.begin(), unit.end(), unit.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
     const double scale = unit == "KHZ" ? 1.e3 : unit == "MHZ" ? 1.e6 : unit == "GHZ" ? 1.e9 : 1.;
     if (frequency * scale > 0.)
       {
       this->HeaderKeyValue["SlicerAstro.ObservedFrequency"] = DoubleToString(frequency * scale);
       }
     }

   if (n == 4 && this->HeaderKeyValue.find("SlicerAstro.NAXIS4") != this->HeaderKeyValue.end())
     {
     int n4 = StringToInt((this->HeaderKeyValue.at("SlicerAstro.NAXIS4")).c_str());
     if(n4 == 1)
       {
       this->HeaderKeyValue["SlicerAstro.NAXIS"] = "3";
       this->HeaderKeyValue.erase("SlicerAstro.NAXIS4");
       vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderInformation, "the 4th dimension keywords have been removed.");
       n = 3;
       }
     else
       {
       vtkErrorMacro("vtkFITSReader::AllocateHeader : "
                     "Datacube with polarization (NAXIS=4 and NAXIS4>1) are not supported. "<<
                     "If you want to visualize 4 dimensional data, contact: "<<
                     "Davide Punzo, punzodavide@hotmail.it");
       return false;
       }
     }

   if (this->HeaderKeyValue.find("SlicerAstro.NAXIS4") != this->HeaderKeyValue.end())
     {
     this->HeaderKeyValue.erase("SlicerAstro.NAXIS4");
     }
   if (this->HeaderKeyValue.find("SlicerAstro.CDELT4") != this->HeaderKeyValue.end())
     {
     this->HeaderKeyValue.erase("SlicerAstro.CDELT4");
     }
   if (this->HeaderKeyValue.find("SlicerAstro.CRPIX4") != this->HeaderKeyValue.end())
     {
     this->HeaderKeyValue.erase("SlicerAstro.CRPIX4");
     }
   if (this->HeaderKeyValue.find("SlicerAstro.CRVAL4") != this->HeaderKeyValue.end())
     {
     this->HeaderKeyValue.erase("SlicerAstro.CRVAL4");
     }
   if (this->HeaderKeyValue.find("SlicerAstro.CTYPE4") != this->HeaderKeyValue.end())
     {
     this->HeaderKeyValue.erase("SlicerAstro.CTYPE4");
     }
   if (this->HeaderKeyValue.find("SlicerAstro.CUNIT4") != this->HeaderKeyValue.end())
     {
     this->HeaderKeyValue.erase("SlicerAstro.CUNIT4");
     }
   if (this->HeaderKeyValue.find("SlicerAstro.CROTA4") != this->HeaderKeyValue.end())
     {
     this->HeaderKeyValue.erase("SlicerAstro.CROTA4");
     }

   if (n == 3 && this->HeaderKeyValue.find("SlicerAstro.NAXIS3") != this->HeaderKeyValue.end())
     {
     int n3 = StringToInt((this->HeaderKeyValue.at("SlicerAstro.NAXIS3")).c_str());
     if (n3 == 1)
       {
       this->HeaderKeyValue["SlicerAstro.NAXIS"] = "2";
       n = 2;
       }
     }

   if (n == 2)
     {
     if (this->HeaderKeyValue.find("SlicerAstro.NAXIS3") != this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue.erase("SlicerAstro.NAXIS3");
       }
     if (this->HeaderKeyValue.find("SlicerAstro.CDELT3") != this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue.erase("SlicerAstro.CDELT3");
       }
     if (this->HeaderKeyValue.find("SlicerAstro.CRPIX3") != this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue.erase("SlicerAstro.CRPIX3");
       }
     if (this->HeaderKeyValue.find("SlicerAstro.CRVAL3") != this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue.erase("SlicerAstro.CRVAL3");
       }
     if (this->HeaderKeyValue.find("SlicerAstro.CTYPE3") != this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue.erase("SlicerAstro.CTYPE3");
       }
     if (this->HeaderKeyValue.find("SlicerAstro.CUNIT3") != this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue.erase("SlicerAstro.CUNIT3");
       }
     if (this->HeaderKeyValue.find("SlicerAstro.CROTA3") != this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue.erase("SlicerAstro.CROTA3");
       }
     }

   if (n == 2 && this->HeaderKeyValue.find("SlicerAstro.NAXIS2") != this->HeaderKeyValue.end())
     {
     int n2 = StringToInt((this->HeaderKeyValue.at("SlicerAstro.NAXIS2")).c_str());
     if (n2 == 1)
       {
       this->HeaderKeyValue["SlicerAstro.NAXIS"] = "1";
       n = 1;
       }
     }

   if (n == 1)
     {
     if (this->HeaderKeyValue.find("SlicerAstro.NAXIS2") != this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue.erase("SlicerAstro.NAXIS2");
       }
     if (this->HeaderKeyValue.find("SlicerAstro.CDELT2") != this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue.erase("SlicerAstro.CDELT2");
       }
     if (this->HeaderKeyValue.find("SlicerAstro.CRPIX2") != this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue.erase("SlicerAstro.CRPIX2");
       }
     if (this->HeaderKeyValue.find("SlicerAstro.CRVAL2") != this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue.erase("SlicerAstro.CRVAL2");
       }
     if (this->HeaderKeyValue.find("SlicerAstro.CTYPE2") != this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue.erase("SlicerAstro.CTYPE2");
       }
     if (this->HeaderKeyValue.find("SlicerAstro.CUNIT2") != this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue.erase("SlicerAstro.CUNIT2");
       }
     if (this->HeaderKeyValue.find("SlicerAstro.CROTA2") != this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue.erase("SlicerAstro.CROTA2");
       }
     }

   if (n < 1 || n > 4)
     {
       vtkErrorMacro("vtkFITSReader::AllocateHeader : "
                     "the data has wrong dimensionality. Please, check the fits header.");
     return false;
     }

   std::string temp = "SlicerAstro.NAXIS";

   if (n > 3)
     {
     vtkErrorMacro("vtkFITSReader::AllocateHeader : "
                   "SlicerAstro, currently, can't load datacube with NAXIS > 3.");
     return false;
     }

   for (ii = 1; ii <= n; ii++)
     {
     temp += IntToString(ii);

     if(this->HeaderKeyValue.find(temp.c_str()) == this->HeaderKeyValue.end())
       {
       vtkErrorMacro("vtkFITSReader::AllocateHeader : "
                     "The fits header is missing the NAXIS" << ii <<
                     " keyword. It is not possible to load the datacube.");
       return false;
       }

     temp.erase(temp.size()-1);
     }

   if (this->HeaderKeyValue.find("SlicerAstro.CRPIX1") == this->HeaderKeyValue.end())
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "The fits header is missing the CRPIX1 keyword.");
     this->HeaderKeyValue["SlicerAstro.CRPIX1"] = "0.0";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.CRPIX2") == this->HeaderKeyValue.end() && n > 1)
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "The fits header is missing the CRPIX2 keyword.");
     this->HeaderKeyValue["SlicerAstro.CRPIX2"] = "0.0";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.CRPIX3") == this->HeaderKeyValue.end() && n > 2)
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "The fits header is missing the CRPIX3 keyword.");
     this->HeaderKeyValue["SlicerAstro.CRPIX3"] = "0.0";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.CRVAL1") == this->HeaderKeyValue.end())
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "The fits header is missing the CRVAL1 keyword.");
     this->HeaderKeyValue["SlicerAstro.CRVAL1"] = "UNDEFINED";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.CRVAL2") == this->HeaderKeyValue.end() && n > 1)
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "The fits header is missing the CRVAL2 keyword.");
     this->HeaderKeyValue["SlicerAstro.CRVAL2"] = "UNDEFINED";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.CRVAL3") == this->HeaderKeyValue.end() && n > 2)
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "The fits header is missing the CRVAL3 keyword.");
     this->HeaderKeyValue["SlicerAstro.CRVAL3"] = "UNDEFINED";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.CTYPE1") == this->HeaderKeyValue.end())
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "The fits header is missing the CTYPE1 keyword.");
     this->HeaderKeyValue["SlicerAstro.CTYPE1"] = "NONE";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.CTYPE2") == this->HeaderKeyValue.end() && n > 1)
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "The fits header is missing the CTYPE2 keyword.");
     this->HeaderKeyValue["SlicerAstro.CTYPE2"] = "NONE";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.CTYPE3") == this->HeaderKeyValue.end() && n > 2)
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "The fits header is missing the CTYPE3 keyword.");
     this->HeaderKeyValue["SlicerAstro.CTYPE3"] = "NONE";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.CUNIT1") == this->HeaderKeyValue.end())
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderInformation, "The fits header is missing the CUNIT1 keyword. Assuming degree.");
     this->HeaderKeyValue["SlicerAstro.CUNIT1"] = "DEGREE";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.CUNIT2") == this->HeaderKeyValue.end() && n > 1)
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderInformation, "The fits header is missing the CUNIT2 keyword. Assuming degree.");
     this->HeaderKeyValue["SlicerAstro.CUNIT2"] = "DEGREE";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.CUNIT3") == this->HeaderKeyValue.end() && n > 2)
     {
     std::string ctype3 = this->HeaderKeyValue.at("SlicerAstro.CTYPE3");
     // FITS WCS default units (as WCSLIB): Hz, m, m/s
     if(!(ctype3.compare(0,4,"FREQ")))
       {
       vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderInformation, "The fits header is missing the CUNIT3 keyword. Assuming Hz.");
       this->HeaderKeyValue["SlicerAstro.CUNIT3"] = "Hz";
       }
     else if (!(ctype3.compare(0,4,"WAVE")) || !(ctype3.compare(0,4,"AWAV")))
       {
       vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderInformation, "The fits header is missing the CUNIT3 keyword. Assuming m.");
       this->HeaderKeyValue["SlicerAstro.CUNIT3"] = "m";
       }
     else
       {
       vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderInformation, "The fits header is missing the CUNIT3 keyword. Assuming m/s.");
       this->HeaderKeyValue["SlicerAstro.CUNIT3"] = "m/s";
       }
     }

   if (this->HeaderKeyValue.find("SlicerAstro.CDELT1") == this->HeaderKeyValue.end())
     {
     this->HeaderKeyValue["SlicerAstro.CDELT1"] = "1.0";
     this->HeaderKeyValue["FITSDefault.CDELT1"] = "1.0";
     }

   if (!strcmp(this->HeaderKeyValue["SlicerAstro.DSS"].c_str(), "1") &&
       !strcmp(this->HeaderKeyValue["SlicerAstro.CDELT1"].c_str(), "1.0"))
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "PPO, AMDX and AMDY matrices are not WCS fits standard. "
                     "Some opeartions (such as reprojection) will not be available. "
                     "Please provide data with PC matrix formalism "
                     "for full WCS support in SlicerAstro. "
                     "Proper dss images can be found at http://archive.eso.org/dss/dss");
     }

   if (this->HeaderKeyValue.find("SlicerAstro.CDELT2") == this->HeaderKeyValue.end() && n > 1)
     {
     this->HeaderKeyValue["SlicerAstro.CDELT2"] = "1.0";
     this->HeaderKeyValue["FITSDefault.CDELT2"] = "1.0";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.CDELT3") == this->HeaderKeyValue.end() && n > 2)
     {
     this->HeaderKeyValue["SlicerAstro.CDELT3"] = "1.0";
     this->HeaderKeyValue["FITSDefault.CDELT3"] = "1.0";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.CROTA1") == this->HeaderKeyValue.end())
     {
     this->HeaderKeyValue["SlicerAstro.CROTA1"] = "0.";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.CROTA2") == this->HeaderKeyValue.end() && n > 1)
     {
     this->HeaderKeyValue["SlicerAstro.CROTA2"] = "0.";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.CROTA3") == this->HeaderKeyValue.end() && n > 2)
     {
     this->HeaderKeyValue["SlicerAstro.CROTA3"] = "0.";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.BITPIX") == this->HeaderKeyValue.end())
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "The fits header is missing the BITPIX keyword. Using in default 32 (float).");
     this->HeaderKeyValue["SlicerAstro.BITPIX"] = "32";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.BTYPE") == this->HeaderKeyValue.end())
     {
     this->HeaderKeyValue["SlicerAstro.BTYPE"] = "NONE";
     this->HeaderKeyValue["FITSAdded.BTYPE"] = "NONE";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.BUNIT") == this->HeaderKeyValue.end())
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderInformation, "The fits header is missing the BUNIT keyword.");
     this->HeaderKeyValue["SlicerAstro.BUNIT"] = "UNDEFINED";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.BMAJ") == this->HeaderKeyValue.end())
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderInformation, "The fits header is missing the BMAJ keyword.");
     this->HeaderKeyValue["SlicerAstro.BMAJ"] = "UNDEFINED";
     }
   else if (StringToDouble(this->HeaderKeyValue["SlicerAstro.BMAJ"].c_str()) <= 0.)
     {
     // e.g. BMAJ = -1: the beam is not defined
     this->HeaderKeyValue["SlicerAstro.BMAJ"] = "UNDEFINED";
     }

   if (!strcmp(this->HeaderKeyValue["SlicerAstro.BMAJ"].c_str(), "UNDEFINED"))
     {
     // 3DBAROLO
     if (this->HeaderKeyValue.find("SlicerAstro.BBMAJ") != this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue["SlicerAstro.BMAJ"] = this->HeaderKeyValue["SlicerAstro.BBMAJ"];
       vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "Beam information recovered from alternative keywords (3DBAROLO) "
                        << "BMAJ = " << this->HeaderKeyValue["SlicerAstro.BMAJ"] << " DEGREE. "
                        << "It is recommended to check the value.");
       }
     // GIPSY
     else if (this->HeaderKeyValue.find("SlicerAstro.BMMAJ") != this->HeaderKeyValue.end())
       {
       double BMMAJ = StringToDouble(this->HeaderKeyValue["SlicerAstro.BMMAJ"].c_str());
       BMMAJ /= 3600.;
       this->HeaderKeyValue["SlicerAstro.BMAJ"] = DoubleToString(BMMAJ);
       vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "Beam information recovered from alternative keywords (GIPSY) "
                        << "BMAJ = " << this->HeaderKeyValue["SlicerAstro.BMAJ"] << " DEGREE. "
                        << "It is recommended to check the value.");
       }
     else
       {
       for (std::map<std::string,std::string>::iterator it = this->HeaderKeyValue.begin(); it != this->HeaderKeyValue.end(); ++it)
         {
         // CASA
         //> restoration: 37.5693 by 19.9686 (arcsec) at pa -54.7538 (deg)
         std::string HistoryKeyword = it->second;
         size_t found = HistoryKeyword.find("restoration:");
         if (found != std::string::npos)
           {
           std::string BMAJString = HistoryKeyword.substr(found + 12, HistoryKeyword.find("by") - found - 12);
           double BMAJ = StringToDouble(BMAJString.c_str());
           if (HistoryKeyword.find("arcsec") != std::string::npos)
             {
             BMAJ /= 3600.;
             }
           this->HeaderKeyValue["SlicerAstro.BMAJ"] = DoubleToString(BMAJ);
           vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "Beam information recovered from alternative keywords (CASA) "
                            << "BMAJ = " << this->HeaderKeyValue["SlicerAstro.BMAJ"] << " DEGREE. "
                            << "It is recommended to check the value.");
           break;
           }

         // MIRIAD
         // RESTOR: Beam =  5.303E+01 x  3.266E+01 arcsec, pa =  6.485E+00 degrees
         found = HistoryKeyword.find("RESTOR: Beam");
         if (found != std::string::npos)
           {
           std::string BMAJString = HistoryKeyword.substr(HistoryKeyword.find("Beam =") + 6,
                                                          HistoryKeyword.find("x") - HistoryKeyword.find("Beam =") - 6);
           double BMAJ = StringToDouble(BMAJString.c_str());
           if (HistoryKeyword.find("arcsec") != std::string::npos)
             {
             BMAJ /= 3600.;
             }
           this->HeaderKeyValue["SlicerAstro.BMAJ"] = DoubleToString(BMAJ);
           vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "Beam information recovered from alternative keywords (MIRIAD) "
                            << "BMAJ = " << this->HeaderKeyValue["SlicerAstro.BMAJ"] << " DEGREE. "
                            << "It is recommended to check the value.");
           break;
           }

         // AIPS
         // AIPS   CLEAN BMAJ=  8.3333E-03 BMIN=  8.3333E-03 BPA=   0.00
         found = HistoryKeyword.find("BMAJ=");
         if (found != std::string::npos)
           {
           std::string BMAJString = HistoryKeyword.substr(found + 5, HistoryKeyword.find("BMIN") - found - 5);
           double BMAJ = StringToDouble(BMAJString.c_str());
           if (HistoryKeyword.find("arcsec") != std::string::npos)
             {
             BMAJ /= 3600.;
             }
           this->HeaderKeyValue["SlicerAstro.BMAJ"] = DoubleToString(BMAJ);
           vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "Beam information recovered from alternative keywords (AIPS) "
                            << "BMAJ = " << this->HeaderKeyValue["SlicerAstro.BMAJ"] << " DEGREE. "
                            << "It is recommended to check the value.");
           break;
           }
         }
       }
     }

   if (this->HeaderKeyValue.find("SlicerAstro.BMIN") == this->HeaderKeyValue.end())
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderInformation, "The fits header is missing the BMIN keyword.");
     this->HeaderKeyValue["SlicerAstro.BMIN"] = "UNDEFINED";
     }
   else if (StringToDouble(this->HeaderKeyValue["SlicerAstro.BMIN"].c_str()) <= 0.)
     {
     // e.g. BMIN = -1: the beam is not defined
     this->HeaderKeyValue["SlicerAstro.BMIN"] = "UNDEFINED";
     }

   if (!strcmp(this->HeaderKeyValue["SlicerAstro.BMIN"].c_str(), "UNDEFINED"))
     {
     // 3DBAROLO
     if (this->HeaderKeyValue.find("SlicerAstro.BBMIN") != this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue["SlicerAstro.BMIN"] = this->HeaderKeyValue["SlicerAstro.BBMIN"];
       vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "Beam information recovered from alternative keywords (3DBAROLO) "
                        << "BMIN = " << this->HeaderKeyValue["SlicerAstro.BMIN"] << " DEGREE. "
                        << "It is recommended to check the value.");
       }
     // GIPSY
     else if (this->HeaderKeyValue.find("SlicerAstro.BMMIN") != this->HeaderKeyValue.end())
       {
       double BMMIN = StringToDouble(this->HeaderKeyValue["SlicerAstro.BMMIN"].c_str());
       BMMIN /= 3600.;
       this->HeaderKeyValue["SlicerAstro.BMIN"] = DoubleToString(BMMIN);
       vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "Beam information recovered from alternative keywords (GIPSY) "
                        << "BMIN = " << this->HeaderKeyValue["SlicerAstro.BMIN"] << " DEGREE. "
                        << "It is recommended to check the value.");
       }
     else
       {
       for (std::map<std::string,std::string>::iterator it = this->HeaderKeyValue.begin(); it != HeaderKeyValue.end(); ++it)
         {
         // CASA
         //> restoration: 37.5693 by 19.9686 (arcsec) at pa -54.7538 (deg)
         std::string HistoryKeyword = it->second;
         size_t found = HistoryKeyword.find("restoration:");
         if (found != std::string::npos)
           {
           std::string BMINString = HistoryKeyword.substr(HistoryKeyword.find("by") + 2,
                                                          HistoryKeyword.find_first_of("(") - HistoryKeyword.find("by") - 2);
           double BMIN = StringToDouble(BMINString.c_str());
           if (HistoryKeyword.find("arcsec") != std::string::npos)
             {
             BMIN /= 3600.;
             }
           this->HeaderKeyValue["SlicerAstro.BMIN"] = DoubleToString(BMIN);
           vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "Beam information recovered from alternative keywords (CASA) "
                            << "BMIN = " << this->HeaderKeyValue["SlicerAstro.BMIN"] << " DEGREE. "
                            << "It is recommended to check the value.");
           break;
           }

         // MIRIAD
         // RESTOR: Beam =  5.303E+01 x  3.266E+01 arcsec, pa =  6.485E+00 degrees
         found = HistoryKeyword.find("RESTOR: Beam");
         if (found != std::string::npos)
           {
           std::string BMINString = HistoryKeyword.substr(HistoryKeyword.find("x") + 1,
                                                          HistoryKeyword.find(",") - 7 - HistoryKeyword.find("x") - 1);
           double BMIN = StringToDouble(BMINString.c_str());
           if (HistoryKeyword.find("arcsec") != std::string::npos)
             {
             BMIN /= 3600.;
             }
           this->HeaderKeyValue["SlicerAstro.BMIN"] = DoubleToString(BMIN);
           vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "Beam information recovered from alternative keywords (MIRIAD) "
                            << "BMIN = " << this->HeaderKeyValue["SlicerAstro.BMIN"] << " DEGREE. "
                            << "It is recommended to check the value.");
           break;
           }

         // AIPS
         // AIPS   CLEAN BMAJ=  8.3333E-03 BMIN=  8.3333E-03 BPA=   0.00
         found = HistoryKeyword.find("BMIN=");
         if (found != std::string::npos)
           {
           std::string BMINString = HistoryKeyword.substr(found + 5, HistoryKeyword.find("BPA=") - found - 5);
           double BMIN = StringToDouble(BMINString.c_str());
           if (HistoryKeyword.find("arcsec") != std::string::npos)
             {
             BMIN /= 3600.;
             }
           this->HeaderKeyValue["SlicerAstro.BMIN"] = DoubleToString(BMIN);
           vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "Beam information recovered from alternative keywords (AIPS) "
                            << "BMIN = " << this->HeaderKeyValue["SlicerAstro.BMIN"] << " DEGREE. "
                            << "It is recommended to check the value.");
           break;
           }
         }
       }
     }

   if (this->HeaderKeyValue.find("SlicerAstro.BPA") == this->HeaderKeyValue.end())
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderInformation, "The fits header is missing the BPA keyword.");
     this->HeaderKeyValue["SlicerAstro.BPA"] = "UNDEFINED";
     }

   if (!strcmp(this->HeaderKeyValue["SlicerAstro.BPA"].c_str(), "UNDEFINED"))
     {
     double RadToDeg = 45. / atan(1.);
     // 3DBAROLO
     if (this->HeaderKeyValue.find("SlicerAstro.BBPA") != this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue["SlicerAstro.BPA"] = this->HeaderKeyValue["SlicerAstro.BBPA"];
       vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "Beam information recovered from alternative keywords (3DBAROLO) "
                        << "BPA = " << this->HeaderKeyValue["SlicerAstro.BPA"] << " DEGREE. "
                        << "It is recommended to check the value.");
       }
     // GIPSY
     else if (this->HeaderKeyValue.find("SlicerAstro.BMPA") != this->HeaderKeyValue.end())
       {
       double BMPA = StringToDouble(this->HeaderKeyValue["SlicerAstro.BMPA"].c_str());
       BMPA /= 3600.;
       this->HeaderKeyValue["SlicerAstro.BPA"] = DoubleToString(BMPA);
       vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "Beam information recovered from alternative keywords (GIPSY) "
                        << "BPA = " << this->HeaderKeyValue["SlicerAstro.BPA"] << " DEGREE. "
                        << "It is recommended to check the value.");
       }
     else
       {
       for (std::map<std::string,std::string>::iterator it = this->HeaderKeyValue.begin(); it != this->HeaderKeyValue.end(); ++it)
         {
         // CASA
         //> restoration: 37.5693 by 19.9686 (arcsec) at pa -54.7538 (deg)
         std::string HistoryKeyword = it->second;
         size_t found = HistoryKeyword.find("restoration:");
         if (found != std::string::npos)
           {
           std::string BPAString = HistoryKeyword.substr(HistoryKeyword.find("pa") + 2,
                                                         HistoryKeyword.find_last_of("(") - HistoryKeyword.find("pa") - 2);
           double BPA = StringToDouble(BPAString.c_str());
           if (HistoryKeyword.find("rad") != std::string::npos)
             {
             BPA *= RadToDeg;
             }
           this->HeaderKeyValue["SlicerAstro.BPA"] = DoubleToString(BPA);
           vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "Beam information recovered from alternative keywords (CASA) "
                            << "BPA = " << this->HeaderKeyValue["SlicerAstro.BPA"] << " DEGREE. "
                            << "It is recommended to check the value.");
           break;
           }

         // MIRIAD
         // RESTOR: Beam =  5.303E+01 x  3.266E+01 arcsec, pa =  6.485E+00 degrees
         found = HistoryKeyword.find("RESTOR: Beam");
         if (found != std::string::npos)
           {
           std::string BPAString = HistoryKeyword.substr(HistoryKeyword.find("pa =") + 4);
           double BPA = StringToDouble(BPAString.c_str());
           if (HistoryKeyword.find("rad") != std::string::npos)
             {
             BPA *= RadToDeg;
             }
           this->HeaderKeyValue["SlicerAstro.BPA"] = DoubleToString(BPA);
           vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "Beam information recovered from alternative keywords (MIRIAD) "
                            << "BPA = " << this->HeaderKeyValue["SlicerAstro.BPA"] << " DEGREE. "
                            << "It is recommended to check the value.");
           break;
           }

         // AIPS
         // AIPS   CLEAN BMAJ=  8.3333E-03 BMIN=  8.3333E-03 BPA=   0.00
         found = HistoryKeyword.find("BPA=");
         if (found != std::string::npos)
           {
           std::string BPAString = HistoryKeyword.substr(found + 4);
           double BPA = StringToDouble(BPAString.c_str());
           if (HistoryKeyword.find("rad") != std::string::npos)
             {
             BPA *= RadToDeg;
             }
           this->HeaderKeyValue["SlicerAstro.BPA"] = DoubleToString(BPA);
           vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "Beam information recovered from alternative keywords (AIPS) "
                            << "BPA = " << this->HeaderKeyValue["SlicerAstro.BPA"] << " DEGREE. "
                            << "It is recommended to check the value.");
           break;
           }
         }
       }
     }

   if (this->HeaderKeyValue.find("SlicerAstro.BZERO") == this->HeaderKeyValue.end())
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderInformation, "The fits header is missing the BZERO keyword. Assuming a value equal to zero.");
     this->HeaderKeyValue["SlicerAstro.BZERO"] = "0.";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.BSCALE") == this->HeaderKeyValue.end())
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderInformation, "The fits header is missing the BSCALE keyword. Assuming a value equal to 1.");
     this->HeaderKeyValue["SlicerAstro.BSCALE"] = "1.";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.BLANK") == this->HeaderKeyValue.end())
     {
     // no blank voxels (BLANK applies to integer data only; floating point
     // data use NaN): the attribute is kept for compatibility, without message
     this->HeaderKeyValue["SlicerAstro.BLANK"] = "0.";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.DATAMODEL") == this->HeaderKeyValue.end())
     {
     // Guess the data model from the file name
     // CurrentFileName is set only once ExecuteInformation has run
     const char* currentFile = this->CurrentFileName ? this->CurrentFileName : this->GetFileName();
     const std::string baseName = vtkFITSReader::GetNameWithoutExtension(currentFile ? currentFile : "");
     std::function<bool(const char*)> nameContains = [&baseName](const char* keyword)
       {
       // keyword delimited by word boundaries or underscores
       const std::regex pattern(std::string("(\\b|_)(") + keyword + ")(\\b|_)");
       return std::regex_search(baseName, pattern);
       };

     // Masks created by SoFiA (https://gitlab.com/SoFiA-Admin/SoFiA-2): integer
     // source IDs, SoFiA control parameters in the history (the moment maps
     // of SoFiA have the same history but floating point data)
     bool sofiaMask = false;
     if (StringToInt(this->GetHeaderValue("SlicerAstro.BITPIX")) > 0)
       {
       for (const std::pair<const std::string, std::string>& keyValue : this->HeaderKeyValue)
         {
         if (keyValue.first.compare(0, 20, "SlicerAstro._HISTORY") == 0 &&
             keyValue.second.find("SoFiA") != std::string::npos)
           {
           sofiaMask = true;
           break;
           }
         }
       }

     if (sofiaMask ||
         nameContains("[Ll]abel(s)?") ||
         nameContains("[Ss]eg") ||
         nameContains("[Mm]ask"))
       {
       this->HeaderKeyValue["SlicerAstro.DATAMODEL"] = "MASK";
       }
     else if (nameContains("[Mm]odel") ||
              nameContains("[Mm]od"))
       {
       this->HeaderKeyValue["SlicerAstro.DATAMODEL"] = "MODEL";
       }
     else if (nameContains("[Pp]rofile"))
       {
       this->HeaderKeyValue["SlicerAstro.DATAMODEL"] = "PROFILE";
       }
     else if (nameContains("[Pp][Vv][Dd]iagram"))
       {
       this->HeaderKeyValue["SlicerAstro.DATAMODEL"] = "PVDIAGRAM";
       }
     else if (nameContains("0(th)?[Mm]omentMap") ||
              nameContains("[Mm]om0(th)?"))
       {
       this->HeaderKeyValue["SlicerAstro.DATAMODEL"] = "ZEROMOMENTMAP";
       }
     else if (nameContains("1(st)?[Mm]omentMap") ||
              nameContains("[Mm]om1(st)?"))
       {
       this->HeaderKeyValue["SlicerAstro.DATAMODEL"] = "FIRSTMOMENTMAP";
       }
     else if (nameContains("2(nd)?[Mm]omentMap") ||
              nameContains("[Mm]om2(nd)?"))
       {
       this->HeaderKeyValue["SlicerAstro.DATAMODEL"] = "SECONDMOMENTMAP";
       }
     else
       {
       this->HeaderKeyValue["SlicerAstro.DATAMODEL"] = "DATA";
       }
     }

   if (this->HeaderKeyValue.find("SlicerAstro.DATAMAX") == this->HeaderKeyValue.end())
     {
     this->HeaderKeyValue["SlicerAstro.DATAMAX"] = "0.";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.DATAMIN") == this->HeaderKeyValue.end())
     {
     this->HeaderKeyValue["SlicerAstro.DATAMIN"] = "0.";
     }

   this->HeaderKeyValue["SlicerAstro.DisplayThreshold"] = "0.";

   HeaderKeyValue["SlicerAstro.HistoMinSel"] = "0.";
   HeaderKeyValue["SlicerAstro.HistoMaxSel"] = "0.";

   if (this->HeaderKeyValue.find("SlicerAstro.DUNIT3") == this->HeaderKeyValue.end() && n > 2)
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderInformation, "The fits header is missing the DUNIT3 keyword.");
     this->HeaderKeyValue["SlicerAstro.DUNIT3"] = "NONE";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.DRVAL3") == this->HeaderKeyValue.end() && n > 2)
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderInformation, "The fits header is missing the DRVAL3 keyword.");
     this->HeaderKeyValue["SlicerAstro.DRVAL3"] = "0.";
     }

   // Rest frequency: RESTFRQ (FITS WCS standard, e.g. CASA, JCMT) or
   // RESTFREQ (older convention); SlicerAstro.RESTFREQ holds the value used
   if (this->HeaderKeyValue.find("SlicerAstro.RESTFRQ") != this->HeaderKeyValue.end())
     {
     const std::string restfrq = this->HeaderKeyValue.at("SlicerAstro.RESTFRQ");
     std::map<std::string, std::string>::const_iterator restfreq =
       this->HeaderKeyValue.find("SlicerAstro.RESTFREQ");
     if (restfreq != this->HeaderKeyValue.end())
       {
       const double restfrqValue = StringToDouble(restfrq.c_str());
       const double restfreqValue = StringToDouble(restfreq->second.c_str());
       if (fabs(restfrqValue - restfreqValue) > 1.E-09 * fabs(restfrqValue))
         {
         vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "RESTFRQ (" << restfrq << ") and RESTFREQ ("
                         << restfreq->second << ") differ: the rest frequency is RESTFRQ.");
         }
       }
     this->HeaderKeyValue["SlicerAstro.RESTFREQ"] = restfrq;
     }

   // optical data: rest wavelength (RESTWAV, or RESTWAVE) in m
   if (this->HeaderKeyValue.find("SlicerAstro.RESTFREQ") == this->HeaderKeyValue.end())
     {
     std::map<std::string, std::string>::const_iterator restwav =
       this->HeaderKeyValue.find("SlicerAstro.RESTWAV");
     if (restwav == this->HeaderKeyValue.end())
       {
       restwav = this->HeaderKeyValue.find("SlicerAstro.RESTWAVE");
       }
     const double restwavValue = restwav != this->HeaderKeyValue.end() ?
       StringToDouble(restwav->second.c_str()) : 0.;
     if (restwavValue > 0.)
       {
       this->HeaderKeyValue["SlicerAstro.RESTFREQ"] = DoubleToString(299792458. / restwavValue);
       }
     }

   if (this->HeaderKeyValue.find("SlicerAstro.RESTFREQ") == this->HeaderKeyValue.end())
     {
     if (this->HeaderKeyValue.find("SlicerAstro.FREQ0") != this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue["SlicerAstro.RESTFREQ"] = this->HeaderKeyValue.at("SlicerAstro.FREQ0");
       }
     else if (n > 2 && IsWavelengthAxis(this->HeaderKeyValue))
       {
       // optical data (e.g. MUSE cubes) without a rest wavelength: no line
       // is assumed, the spectral axis stays in wavelengths (the line can be
       // set later, e.g. in the Info section of SlicerAstro)
       vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderInformation, "The fits header has no rest wavelength "
                       "(RESTWAV) or frequency (RESTFRQ): the spectral axis is kept in wavelengths.");
       this->HeaderKeyValue["SlicerAstro.RESTFREQ"] = "0.";
       }
     else if (n > 2)
       {
       std::string dunit3 = this->HeaderKeyValue.at("SlicerAstro.DUNIT3");
       std::string cunit3 = this->HeaderKeyValue.at("SlicerAstro.CUNIT3");
       double drval3 = StringToDouble(this->HeaderKeyValue.at("SlicerAstro.DRVAL3").c_str());
       double crval3 = StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CRVAL3").c_str());
       if (!dunit3.compare("NONE") || fabs(drval3) < 1.E-06 ||
           !cunit3.compare("NONE") || fabs(crval3) < 1.E-06)
         {
         vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "The fits header is missing the RESTFREQ keyword. "
                         "Assuming HI data, i.e. RESTFREQ = 1.420405752E+09.");
         this->HeaderKeyValue["SlicerAstro.RESTFREQ"] = "1.420405752E+09";
         }
       else
         {
         double drval3ms = 0.;
         double crval3hz = 0.;
         if (!dunit3.compare("KM/S") || !dunit3.compare("km/s"))
           {
           drval3ms = drval3 * 1000;
           }
         else if (!dunit3.compare("M/S") || !dunit3.compare("m/s"))
           {
           drval3ms = drval3;
           }
         if (!cunit3.compare("HZ") || !cunit3.compare("hz") || !cunit3.compare("Hz"))
           {
           crval3hz = crval3;
           }
         else if (!cunit3.compare("MHZ") || !cunit3.compare("MHz") || !cunit3.compare("Mhz") || !cunit3.compare("mhz"))
           {
           crval3hz = crval3 * 1.E06;
           }
         else if (!cunit3.compare("GHZ") || !cunit3.compare("GHz") || !cunit3.compare("Ghz") || !cunit3.compare("ghz"))
           {
           crval3hz = crval3 * 1.E09;
           }
         double freq0 = crval3hz * sqrt((299792458. + drval3ms) / (299792458. - drval3ms));
         this->HeaderKeyValue["SlicerAstro.RESTFREQ"] = DoubleToString(freq0);
         }
       }
     else
       {
       // images (no spectral axis): the rest frequency is not used
       this->HeaderKeyValue["SlicerAstro.RESTFREQ"] = "1.420405752E+09";
       }
     }

   if (this->HeaderKeyValue.find("SlicerAstro.DATE-OBS") == this->HeaderKeyValue.end())
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderInformation, "The fits header is missing the DATE-OBS keyword.");
     this->HeaderKeyValue["SlicerAstro.DATE-OBS"] = "";
     this->HeaderKeyValue["FITSAdded.DATE-OBS"] = "";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.EQUINOX") == this->HeaderKeyValue.end())
     {
     if (this->HeaderKeyValue.find("SlicerAstro.EPOCH") != this->HeaderKeyValue.end())
       {
       vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderInformation, "The fits header is missing the EQUINOX keyword. "
                                 "Using the value of the EPOCH keyword (" << this->HeaderKeyValue.at("SlicerAstro.EPOCH") << ").");
       this->HeaderKeyValue["SlicerAstro.EQUINOX"] = this->HeaderKeyValue.at("SlicerAstro.EPOCH");
       }
     else
       {
       vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "The fits header is missing the EQUINOX and EPOCH keywords. Assuming J2000.");
       this->HeaderKeyValue["SlicerAstro.EQUINOX"] = "2000.";
       this->HeaderKeyValue["FITSAdded.EQUINOX"] = "2000.";
       }
     }

   if (this->HeaderKeyValue.find("SlicerAstro.RADESYS") == this->HeaderKeyValue.end())
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderInformation, "The fits header is missing the RADESYS keyword.");
     this->HeaderKeyValue["SlicerAstro.RADESYS"] = "";
     this->HeaderKeyValue["FITSAdded.RADESYS"] = "";
     }

   if (this->HeaderKeyValue.find("SlicerAstro.CELLSCAL") == this->HeaderKeyValue.end())
     {
     this->HeaderKeyValue["SlicerAstro.CELLSCAL"] = "";
     this->HeaderKeyValue["FITSAdded.CELLSCAL"] = "";
     }
   else
     {
     vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "Found CELLSCAL keyword in fits header. SlicerAstro does not support it.");
     }

   if (this->HeaderKeyValue.find("SlicerAstro.TELESCOP") == this->HeaderKeyValue.end())
     {
     if (this->HeaderKeyValue.find("SlicerAstro.TELESC") != this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue["SlicerAstro.TELESCOP"] = this->HeaderKeyValue.at("SlicerAstro.TELESC");
       }
     else
       {
       this->HeaderKeyValue["SlicerAstro.TELESCOP"] = "";
       this->HeaderKeyValue["FITSAdded.TELESCOP"] = "";
       }
     }

   if (this->HeaderKeyValue.find("SlicerAstro.OBJECT") == this->HeaderKeyValue.end())
     {
     this->HeaderKeyValue["SlicerAstro.OBJECT"] = "";
     this->HeaderKeyValue["FITSAdded.OBJECT"] = "";
     }

   // Check pc, cd matrices and cdelt values
   if (n > 1)
     {
     bool pcMatrixFound = false;
     bool cdMatrixFound = false;
     bool cDeltNotValid = false;

     // pc matrix
     if (this->HeaderKeyValue.find("SlicerAstro.PC1_1") == this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue["SlicerAstro.PC1_1"] = "0.";
       }
     if (this->HeaderKeyValue.find("SlicerAstro.PC1_2") == this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue["SlicerAstro.PC1_2"] = "0.";
       }
     if (this->HeaderKeyValue.find("SlicerAstro.PC2_1") == this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue["SlicerAstro.PC2_1"] = "0.";
       }
     if (this->HeaderKeyValue.find("SlicerAstro.PC2_2") == this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue["SlicerAstro.PC2_2"] = "0.";
       }

     if (this->HeaderKeyValue.find("SlicerAstro.PC001001") == this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue["SlicerAstro.PC001001"] = "0.";
       }
     if (this->HeaderKeyValue.find("SlicerAstro.PC001002") == this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue["SlicerAstro.PC001002"] = "0.";
       }
     if (this->HeaderKeyValue.find("SlicerAstro.PC002001") == this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue["SlicerAstro.PC002001"] = "0.";
       }
     if (this->HeaderKeyValue.find("SlicerAstro.PC002002") == this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue["SlicerAstro.PC002002"] = "0.";
       }


     if (fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.PC1_1").c_str())) > 1.E-6 ||
         fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.PC1_2").c_str())) > 1.E-6 ||
         fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.PC2_1").c_str())) > 1.E-6 ||
         fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.PC2_2").c_str())) > 1.E-6 ||
         fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.PC001001").c_str())) > 1.E-6 ||
         fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.PC001002").c_str())) > 1.E-6 ||
         fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.PC002001").c_str())) > 1.E-6 ||
         fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.PC002002").c_str())) > 1.E-6)
       {
       pcMatrixFound = true;
       }

     if (n == 3)
       {
       if (this->HeaderKeyValue.find("SlicerAstro.PC1_3") == this->HeaderKeyValue.end())
         {
         this->HeaderKeyValue["SlicerAstro.PC1_3"] = "0.";
         }
       if (this->HeaderKeyValue.find("SlicerAstro.PC2_3") == this->HeaderKeyValue.end())
         {
         this->HeaderKeyValue["SlicerAstro.PC2_3"] = "0.";
         }
       if (this->HeaderKeyValue.find("SlicerAstro.PC3_1") == this->HeaderKeyValue.end())
         {
         this->HeaderKeyValue["SlicerAstro.PC3_1"] = "0.";
         }
       if (this->HeaderKeyValue.find("SlicerAstro.PC3_2") == this->HeaderKeyValue.end())
         {
         this->HeaderKeyValue["SlicerAstro.PC3_2"] = "0.";
         }
       if (this->HeaderKeyValue.find("SlicerAstro.PC3_3") == this->HeaderKeyValue.end())
         {
         this->HeaderKeyValue["SlicerAstro.PC3_3"] = "0.";
         }

       if (this->HeaderKeyValue.find("SlicerAstro.PC001003") == this->HeaderKeyValue.end())
         {
         this->HeaderKeyValue["SlicerAstro.PC001003"] = "0.";
         }
       if (this->HeaderKeyValue.find("SlicerAstro.PC002003") == this->HeaderKeyValue.end())
         {
         this->HeaderKeyValue["SlicerAstro.PC002003"] = "0.";
         }
       if (this->HeaderKeyValue.find("SlicerAstro.PC003001") == this->HeaderKeyValue.end())
         {
         this->HeaderKeyValue["SlicerAstro.PC003001"] = "0.";
         }
       if (this->HeaderKeyValue.find("SlicerAstro.PC003002") == this->HeaderKeyValue.end())
         {
         this->HeaderKeyValue["SlicerAstro.PC003002"] = "0.";
         }
       if (this->HeaderKeyValue.find("SlicerAstro.PC003003") == this->HeaderKeyValue.end())
         {
         this->HeaderKeyValue["SlicerAstro.PC003003"] = "0.";
         }

       if (fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.PC1_3").c_str())) > 1.E-6 ||
           fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.PC2_3").c_str())) > 1.E-6 ||
           fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.PC3_1").c_str())) > 1.E-6 ||
           fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.PC3_2").c_str())) > 1.E-6 ||
           fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.PC3_3").c_str())) > 1.E-6 ||
           fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.PC001003").c_str())) > 1.E-6 ||
           fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.PC002003").c_str())) > 1.E-6 ||
           fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.PC003001").c_str())) > 1.E-6 ||
           fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.PC003002").c_str())) > 1.E-6 ||
           fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.PC003003").c_str())) > 1.E-6)
         {
         pcMatrixFound = true;
         }
       }

     // cdelti
     if (fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CDELT1").c_str())) < 1.E-9 ||
         fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CDELT1").c_str()) - 1.) < 1.E-9 ||
         fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CDELT2").c_str())) < 1.E-9 ||
         fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CDELT2").c_str()) - 1.) < 1.E-9 )
       {
       cDeltNotValid = true;
       }
     if (n > 2)
       {
       if (fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CDELT3").c_str())) < 1.E-9 ||
           fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CDELT3").c_str()) - 1.) < 1.E-9)
         {
         cDeltNotValid = true;
         }
       }

     // cd matrix
     if (this->HeaderKeyValue.find("SlicerAstro.CD1_1") == this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue["SlicerAstro.CD1_1"] = "0.";
       }
     if (this->HeaderKeyValue.find("SlicerAstro.CD1_2") == this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue["SlicerAstro.CD1_2"] = "0.";
       }
     if (this->HeaderKeyValue.find("SlicerAstro.CD2_1") == this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue["SlicerAstro.CD2_1"] = "0.";
       }
     if (this->HeaderKeyValue.find("SlicerAstro.CD2_2") == this->HeaderKeyValue.end())
       {
       this->HeaderKeyValue["SlicerAstro.CD2_2"] = "0.";
       }

     if (fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CD1_1").c_str())) > 1.E-6 ||
         fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CD1_2").c_str())) > 1.E-6 ||
         fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CD2_1").c_str())) > 1.E-6 ||
         fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CD2_2").c_str())) > 1.E-6)
       {
       cdMatrixFound = true;
       }

     if (n == 3)
       {
       if (this->HeaderKeyValue.find("SlicerAstro.CD1_3") == this->HeaderKeyValue.end())
         {
         this->HeaderKeyValue["SlicerAstro.CD1_3"] = "0.";
         }
       if (this->HeaderKeyValue.find("SlicerAstro.CD2_3") == this->HeaderKeyValue.end())
         {
         this->HeaderKeyValue["SlicerAstro.CD2_3"] = "0.";
         }
       if (this->HeaderKeyValue.find("SlicerAstro.CD3_1") == this->HeaderKeyValue.end())
         {
         this->HeaderKeyValue["SlicerAstro.CD3_1"] = "0.";
         }
       if (this->HeaderKeyValue.find("SlicerAstro.CD3_2") == this->HeaderKeyValue.end())
         {
         this->HeaderKeyValue["SlicerAstro.CD3_2"] = "0.";
         }
       if (this->HeaderKeyValue.find("SlicerAstro.CD3_3") == this->HeaderKeyValue.end())
         {
         this->HeaderKeyValue["SlicerAstro.CD3_3"] = "0.";
         }
       if (fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CD1_3").c_str())) > 1.E-6 ||
           fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CD2_3").c_str())) > 1.E-6 ||
           fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CD3_1").c_str())) > 1.E-6 ||
           fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CD3_2").c_str())) > 1.E-6 ||
           fabs(StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CD3_3").c_str())) > 1.E-6)
         {
         cdMatrixFound = true;
         }
       }

     if (cdMatrixFound && !cDeltNotValid && !pcMatrixFound)
       {
       vtkErrorMacro("vtkFITSReader::AllocateWCS: "
                     "cd matrix and cdelti found and pc matrix missing. This wcs keyword "
                     "combiantion is prohibited by FITS standards.");
       return false;
       }
     }

   if (this->ReadStatus)
     {
     vtkErrorMacro("vtkFITSReader::AllocateHeader: error while reading the header of " << this->GetFileName()
                   << ": " << vtkAstroFITSErrorMessage(this->ReadStatus));
     }

   return true;
}

//----------------------------------------------------------------------------
int vtkFITSReader::FixGipsyHeader()
{
  int n = StringToInt((this->HeaderKeyValue.at("SlicerAstro.NAXIS")).c_str());
  if (n != 3)
    {
    return 2;
    }

  std::vector<std::string> GipsyKeywords;
  GipsyKeywords.push_back("FREQ-OHEL");
  GipsyKeywords.push_back("FREQ-OLSR");
  GipsyKeywords.push_back("FREQ-RHEL");
  GipsyKeywords.push_back("FREQ-RLSR");

  if (!this->HeaderKeyValue.at("SlicerAstro.CTYPE3").compare(GipsyKeywords[0].c_str()) ||
      !this->HeaderKeyValue.at("SlicerAstro.CTYPE3").compare(GipsyKeywords[1].c_str()) ||
      !this->HeaderKeyValue.at("SlicerAstro.CTYPE3").compare(GipsyKeywords[2].c_str()) ||
      !this->HeaderKeyValue.at("SlicerAstro.CTYPE3").compare(GipsyKeywords[3].c_str()))
    {
    double c = 299792458.0;
    double vel = 0.;

    // Get Velocity reference info
    if(this->HeaderKeyValue.find("SlicerAstro.VELR") != this->HeaderKeyValue.end())
      {
      vel = StringToDouble(this->HeaderKeyValue.at("SlicerAstro.VELR").c_str());
      }
    else
      {
      if (!this->HeaderKeyValue.at("SlicerAstro.DRVAL3").compare("0.") ||
          !this->HeaderKeyValue.at("SlicerAstro.DUNIT3").compare("NONE"))
        {
        vtkErrorMacro("vtkFITSReader::FixGipsyHeader: could not find DRVAL3 or DUNIT3.");
        return 0;
        }
      else
        {
        vel = StringToDouble(this->HeaderKeyValue.at("SlicerAstro.DRVAL3").c_str());
        if (!this->HeaderKeyValue.at("SlicerAstro.DUNIT3").compare("km/s") ||
            !this->HeaderKeyValue.at("SlicerAstro.DUNIT3").compare("KM/S"))
          {
          vel *= 1000.;
          }
        }
      }

    if (fabs(vel) < 1.E-06)
      {
      vtkErrorMacro("vtkFITSReader::FixGipsyHeader: could not find velocity information.");
      return 0;
      }

    // Convert reference frequency to Hz
    double freq  = StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CRVAL3").c_str());
    double dfreq = StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CDELT3").c_str());
    std::string unit  = this->HeaderKeyValue.at("SlicerAstro.CUNIT3");
    std::vector<std::string> unitKeywords;
    unitKeywords.push_back("HZ");
    unitKeywords.push_back("Hz");
    unitKeywords.push_back("hz");
    unitKeywords.push_back("KHZ");
    unitKeywords.push_back("KHz");
    unitKeywords.push_back("Khz");
    unitKeywords.push_back("khz");
    unitKeywords.push_back("MHZ");
    unitKeywords.push_back("MHz");
    unitKeywords.push_back("Mhz");
    unitKeywords.push_back("mhz");
    unitKeywords.push_back("GHZ");
    unitKeywords.push_back("GHz");
    unitKeywords.push_back("Ghz");
    unitKeywords.push_back("ghz");

    bool found = false;
    for (unsigned int ii = 0; ii < unitKeywords.size(); ii++)
      {
      if (!unit.compare(unitKeywords[ii]))
        {
        double multi;
        if (ii > 10)
          {
          multi = 1.E+09;
          }
        else if (ii > 6)
          {
          multi = 1.E+06;
          }
        else if (ii > 2)
          {
          multi = 1.E+03;
          }
        else
          {
          multi = 1.;
          }
        freq  *= multi;
        dfreq *= multi;
        found = true;
        break;
        }
      }

    if (!found)
      {
      vtkErrorMacro("vtkFITSReader::FixGipsyHeader : Freq unit not found.");
      return 0;
      }

    // Need rest frequency for conversion
    double freq0;
    if (!this->HeaderKeyValue.at("SlicerAstro.RESTFREQ").compare("0."))
      {
      vtkErrorMacro("vtkFITSReader::FixGipsyHeader: could not find RESTFREQ.");
      return 0;
      }
    else
      {
      freq0 = StringToDouble(this->HeaderKeyValue.at("SlicerAstro.RESTFREQ").c_str());
      }

    // Calculate reference frequency in the barycentric system
    double freqB;
    this->GipsyOpticalVelocity =
      !this->HeaderKeyValue.at("SlicerAstro.CTYPE3").compare(GipsyKeywords[0].c_str()) ||
      !this->HeaderKeyValue.at("SlicerAstro.CTYPE3").compare(GipsyKeywords[1].c_str());
    if (this->GipsyOpticalVelocity)
      {
      freqB = freq0 / (1. + (vel / c));
      }
    else
      {
      freqB = freq0 * (1. - (vel / c));
      }

    // Calculate topocentric velocity
    double velT = c * (((freqB * freqB) - (freq * freq)) / ((freqB * freqB) + (freq * freq)));
    double dfreqB = dfreq * (c - velT) / sqrt((c * c) - (velT * velT));

    this->HeaderKeyValue["SlicerAstro.CTYPE3"] = "FREQ";
    this->HeaderKeyValue["SlicerAstro.CUNIT3"] = "HZ";
    this->HeaderKeyValue["SlicerAstro.CRVAL3"] = DoubleToString(freqB);
    this->HeaderKeyValue["SlicerAstro.CDELT3"] = DoubleToString(dfreqB);

    vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "found Gipsy header keywords."
                    " CTYPE3, CUNIT3, CRVAL3 and CDELT3 has been automatically converted.");
    this->FixGipsyHeaderOn = true;
    }

  return 1;
}

//----------------------------------------------------------------------------
std::string vtkFITSReader::GetVelocityTypeForSpectralAxis(const std::string& ctype) const
{
  const std::string type = ctype.substr(0, 4);
  if (type == "VRAD" || type == "VOPT")
    {
    return type;
    }
  // frequency axes (radio data, e.g. HI): radio velocity, unless the Gipsy
  // header used the optical convention
  if (type == "FREQ" || type == "AFRQ" || type == "ENER" || type == "WAVN")
    {
    return this->FixGipsyHeaderOn && this->GipsyOpticalVelocity ? "VOPT" : "VRAD";
    }
  // wavelength (optical data), redshift, relativistic velocity: optical velocity
  return "VOPT";
}

//----------------------------------------------------------------------------
void vtkFITSReader::ConvertCDMatrixToPC(struct wcsprm* wcs)
{
  // wcssptr loses the spectral pixel step of a CDi_j matrix (e.g. the MUSE
  // cubes: CD3_3 without CDELT3): the velocity would be the same in all the
  // channels. The matrix is given in the equivalent PCi_j and CDELTi form
  // (CDELTi = CDi_i) before the conversion.
  if (!wcs || !(wcs->altlin & 2) || (wcs->altlin & 1))
    {
    return;
    }
  const int n = wcs->naxis;
  for (int i = 0; i < n; i++)
    {
    const double cdelt = fabs(wcs->cd[i * n + i]) > 0. ? wcs->cd[i * n + i] : 1.;
    wcs->cdelt[i] = cdelt;
    for (int j = 0; j < n; j++)
      {
      wcs->pc[i * n + j] = wcs->cd[i * n + j] / cdelt;
      }
    }
  wcs->altlin = 1;
  wcs->flag = 0;
}

//----------------------------------------------------------------------------
bool vtkFITSReader::AllocateWCS()
{
  char *header = nullptr;
  int  i, nkeyrec = 0, nreject, stat[NWCSFIX];

  // read header from fits file
  int hdrStatus = 0;
  // header of the uncompressed image for tile-compressed images (.fz)
  if (fits_convert_hdr2str(this->File->fptr, 1, nullptr, 0, &header, &nkeyrec, &hdrStatus) || !header)
    {
    vtkErrorMacro("vtkFITSReader::AllocateWCS: could not read the header of " << this->GetFileName()
                  << ": " << vtkAstroFITSErrorMessage(hdrStatus));
    this->WCSStatus = hdrStatus;
    return false;
    }

  std::string stdHeader(header);
  fits_free_memory(header, &hdrStatus);
  header = nullptr;
  size_t found;

  // fix gipsy keywords in wcs
  int n = StringToInt((this->HeaderKeyValue.at("SlicerAstro.NAXIS")).c_str());
  if (this->FixGipsyHeaderOn && n == 3)
    {
    found = stdHeader.find("CTYPE3");
    if (found != std::string::npos)
      {
      size_t first = stdHeader.find("=", found);
      if (first != std::string::npos)
        {
        std::string blankString = "                                                                       ";
        std::string replaceString = "'" + HeaderKeyValue.at("SlicerAstro.CTYPE3") + "'";
        blankString.replace(1, replaceString.size(), replaceString);
        stdHeader.replace(first + 1, blankString.size(), blankString);
        }
      else
        {
        vtkErrorMacro("vtkFITSReader::AllocateWCS: Gipsy CTYPE3 keyword could not be replaced.");
        return false;
        }
      }

    found = stdHeader.find("CUNIT3");
    if (found != std::string::npos)
      {
      size_t first = stdHeader.find("=", found);
      if (first != std::string::npos)
        {
        std::string blankString = "                                                                       ";
        std::string replaceString = "'" + this->HeaderKeyValue.at("SlicerAstro.CUNIT3") + "'";
        blankString.replace(1, replaceString.size(), replaceString);
        stdHeader.replace(first + 1, blankString.size(), blankString);
        }
      else
        {
        vtkErrorMacro("vtkFITSReader::AllocateWCS: Gipsy CUNIT3 keyword could not be replaced.");
        return false;
        }
      }

    found = stdHeader.find("CRVAL3");
    if (found != std::string::npos)
      {
      size_t first = stdHeader.find("=", found);
      if (first != std::string::npos)
        {
        std::string blankString = "                                                                       ";
        std::string replaceString = this->HeaderKeyValue.at("SlicerAstro.CRVAL3");
        blankString.replace(1, replaceString.size(), replaceString);
        stdHeader.replace(first + 1, blankString.size(), blankString);
        }
      else
        {
        vtkErrorMacro("vtkFITSReader::AllocateWCS: Gipsy CRVAL3 keyword could not be replaced.");
        return false;
        }
      }

    found = stdHeader.find("CDELT3");
    if (found != std::string::npos)
      {
      size_t first = stdHeader.find("=", found);
      if (first != std::string::npos)
        {
        std::string blankString = "                                                                       ";
        std::string replaceString = this->HeaderKeyValue.at("SlicerAstro.CDELT3");
        blankString.replace(1, replaceString.size(), replaceString);
        stdHeader.replace(first + 1, blankString.size(), blankString);
        }
      else
        {
        vtkErrorMacro("vtkFITSReader::AllocateWCS: Gipsy CDELT3 keyword could not be replaced.");
        return false;
        }
      }
    }

  // Rest frequency for WCSLIB: the value used by SlicerAstro in the RESTFRQ
  // and RESTFREQ cards (wcspih reads both), or a new RESTFRQ card
  if (this->HeaderKeyValue.find("SlicerAstro.RESTFREQ") != this->HeaderKeyValue.end())
    {
    std::string restFrequency = this->HeaderKeyValue.at("SlicerAstro.RESTFREQ");
    if (restFrequency.size() < 20)
      {
      restFrequency.insert(0, 20 - restFrequency.size(), ' ');
      }
    std::string valueField = "= " + restFrequency;
    valueField.resize(72, ' ');
    bool restFrequencyCard = false;
    size_t endCard = std::string::npos;
    for (size_t card = 0; card + 80 <= stdHeader.size(); card += 80)
      {
      const std::string key = stdHeader.substr(card, 8);
      if (key == "RESTFRQ " || key == "RESTFREQ")
        {
        stdHeader.replace(card + 8, 72, valueField);
        restFrequencyCard = true;
        }
      else if (key == "END     " && endCard == std::string::npos)
        {
        endCard = card;
        }
      }
    if (!restFrequencyCard)
      {
      std::string newCard = "RESTFRQ " + valueField;
      stdHeader.insert(endCard == std::string::npos ? stdHeader.size() : endCard, newCard);
      nkeyrec++;
      }
    }

  // update wcs from fits header
  std::vector<char> headerBuffer(stdHeader.begin(), stdHeader.end());
  headerBuffer.push_back('\0');

  // Release the structs of a previous read
  if (this->ReadWCS)
    {
    wcsvfree(&this->NWCS, &this->ReadWCS);
    this->ReadWCS = nullptr;
    }

  if ((this->WCSStatus = wcspih(headerBuffer.data(), nkeyrec, WCSHDR_all, 2, &nreject, &this->NWCS, &this->ReadWCS)))
    {
    // ReadWCS may not be allocated when wcspih fails
    vtkErrorMacro("vtkFITSReader::AllocateWCS: WCSLIB wcspih() could not parse the WCS keywords of the FITS header (status "
                  << this->WCSStatus << (this->WCSStatus == 2 ? ": memory allocation failed" : this->WCSStatus == 4 ? ": fatal error in the parser" : "") << ").");
    return false;
    }
  if (this->NWCS < 1 || !this->ReadWCS)
    {
    vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "no WCS found in the FITS header.");
    this->WCSStatus = 1;
    return false;
    }

  // Alternate WCS descriptions (e.g. CTYPE3A in CASA or JCMT products): the
  // primary WCS is used
  struct wcsprm* readWCS = this->ReadWCS;
  if (this->NWCS > 1)
    {
    for (int iwcs = 0; iwcs < this->NWCS; iwcs++)
      {
      if (this->ReadWCS[iwcs].alt[0] == ' ' || this->ReadWCS[iwcs].alt[0] == '\0')
        {
        readWCS = this->ReadWCS + iwcs;
        break;
        }
      }
    vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderInformation, "the FITS header has " << this->NWCS
                    << " WCS descriptions: the " << (readWCS->alt[0] == ' ' || readWCS->alt[0] == '\0' ?
                    std::string("primary") : std::string("alternate ") + readWCS->alt) << " one is used.");
    }

  // run automatic wcs fix (the messages in info are allocated by wcslib)
  struct wcserr info[NWCSFIX] = {};
  if ((this->WCSStatus = wcsfixi(7, 0, readWCS, stat, info)))
    {
    vtkErrorMacro("vtkFITSReader::AllocateWCS: wcsfix error: "<<this->WCSStatus);
    }

  std::string print = "vtkFITSReader::AllocateWCS: wcsfix status returns: (";
  for (i = 0; i < NWCSFIX; i++)
    {
    print += IntToString(stat[i])+",";
    }
  print += ")";

  vtkDebugMacro(<<print);

  for (i = 0; i < NWCSFIX; i++)
    {
    if (info[i].status < -1 || 0 < info[i].status)
      {
      // Fixes applied by WCSLIB to non-standard keywords (e.g. units and dates)
      vtkDebugMacro("wcsfix message from " << (info[i].function ? info[i].function : "")
                    << " at line " << info[i].line_no << " of " << (info[i].file ? info[i].file : ""));
      std::string fixMessage = info[i].msg ? info[i].msg : "";
      fixMessage = std::regex_replace(fixMessage, std::regex("\\s+"), " ");
      vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderInformation, "WCSLIB "
                                << (info[i].function ? info[i].function : "wcsfix") << ": " << fixMessage);
      }
    free(info[i].msg);
    info[i].msg = nullptr;
    }

  // Reduce wcs dimensionality to the real one
  int readWcsAxis = readWCS->naxis;
  int nsub = 3;
  int axes[3];

  if (n == 3 && readWcsAxis >= 3)
    {
    nsub = 3;
    axes[0] = WCSSUB_LONGITUDE;
    axes[1] = WCSSUB_LATITUDE;
    axes[2] = WCSSUB_SPECTRAL;
    }
  else if (n == 2 && readWcsAxis >= 2)
    {
    nsub = 2;
    axes[0] = WCSSUB_LONGITUDE;
    axes[1] = WCSSUB_LATITUDE;
    axes[2] = -WCSSUB_SPECTRAL;
    }
  else if (n == 1 && readWcsAxis >= 1)
    {
    // the first axis, whatever its type (e.g. the spectral axis of a spectrum)
    nsub = 1;
    axes[0] = 1;
    axes[1] = 0;
    axes[2] = 0;
    }
  else
    {
    vtkErrorMacro("vtkFITSReader::AllocateWCS: "
                  "it is not possible to copy WCS from a volume with "
                  "naxis < than the naxis of the current volume. ");
    return false;
    }

  // Release the previous content of WCS before copying the sub-image WCS
  wcsfree(this->WCS);
  this->WCS->flag = -1;
  if ((this->WCSStatus = wcssub(1, readWCS, &nsub, axes, this->WCS)))
    {
    vtkErrorMacro("vtkFITSReader::AllocateWCS: "
                  << vtkAstroWCSErrorMessage("wcssub", this->WCSStatus, this->WCS));
    return false;
    }

  // A CD matrix in the file: its spectral step is CD3_3 (CDELT3 is ignored;
  // 1 when the file has no CD3_3, after wcsfix). Written as CDELT3 when the
  // spectral keywords of the file are written back.
  if ((this->WCS->altlin & 2) && !(this->WCS->altlin & 1) && this->WCS->naxis > 2 && this->WCS->cd)
    {
    this->HeaderKeyValue["FITSMatrix.CD3_3"] = DoubleToString(this->WCS->cd[2 * this->WCS->naxis + 2]);
    }

  // set internally the wcs
  const bool dssHeader = !strcmp(this->HeaderKeyValue["SlicerAstro.DSS"].c_str(), "1");
  if ((this->WCSStatus = wcsset(this->WCS)) && dssHeader &&
      (this->WCS->lin.dispre != nullptr || this->WCS->lin.disseq != nullptr))
    {
    // DSS plate solution that WCSLIB could not translate (e.g. incomplete:
    // singular distortion): the standard WCS of the header is used instead
    vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "the DSS plate solution could not be used ("
                    << vtkAstroWCSErrorMessage("wcsset", this->WCSStatus, this->WCS)
                    << "): the standard WCS keywords are used.");
    lindist(1, &this->WCS->lin, nullptr, 0);
    lindist(2, &this->WCS->lin, nullptr, 0);
    this->WCS->flag = 0;
    this->WCSStatus = 0;
    }
  else if (this->WCSStatus)
    {
    vtkErrorMacro("vtkFITSReader::AllocateWCS: " << vtkAstroWCSErrorMessage("wcsset", this->WCSStatus, this->WCS));
    }

  if (n != this->WCS->naxis)
    {
    vtkErrorMacro("vtkFITSReader::AllocateWCS: "
                  "the dimensionality of the WCS and of the SlicerAstro attribute do not correspond.");
    return false;
    }

  if (this->WCS->naxis > 3)
    {
    vtkErrorMacro("vtkFITSReader::AllocateWCS: "
                  "the dimensionality of the WCS > 3 SlicerAstro can not visualize such data.");
    return false;
    }

  // DSS plate solution (PPO, AMDX, AMDY) translated by WCSLIB into a
  // distortion with its own linear transformation: kept as it is (the exact
  // astrometry of the plate). The standard WCS of the header (an approximation
  // of the plate solution) is used only when WCSLIB could not translate it.
  const bool dssDistortion = this->WCS->lin.dispre != nullptr || this->WCS->lin.disseq != nullptr;
  if (dssHeader && !dssDistortion)
    {
    if (this->WCS->naxis != 2)
      {
      vtkErrorMacro("vtkFITSReader::AllocateWCS: "
                    "the dimensionality of the WCS != 2 for dss images. Please check the header.");
      return false;
      }

    if (this->HeaderKeyValue.find("SlicerAstro.CDELT1") != this->HeaderKeyValue.end())
      {
      this->WCS->cdelt[0] = StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CDELT1").c_str());
      }
    else
      {
      vtkErrorMacro("vtkFITSReader::AllocateWCS: "
                    "DSS image CDELT1 not found. Provide DSS image with CDELT1 keyword.");
      return false;
      }

    if (this->HeaderKeyValue.find("SlicerAstro.CDELT2") != this->HeaderKeyValue.end())
      {
      this->WCS->cdelt[1] = StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CDELT2").c_str());
      }
    else
      {
      vtkErrorMacro("vtkFITSReader::AllocateWCS: "
                    "DSS image CDELT2 not found. Provide DSS image with CDELT2 keyword.");
      return false;
      }

    if (this->HeaderKeyValue.find("SlicerAstro.CRPIX1") != this->HeaderKeyValue.end())
      {
      this->WCS->crpix[0] = StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CRPIX1").c_str());
      }
    else
      {
      vtkErrorMacro("vtkFITSReader::AllocateWCS: "
                    "DSS image CRPIX1 not found. Provide DSS image with CRPIX1 keyword.");
      return false;
      }

    if (this->HeaderKeyValue.find("SlicerAstro.CRPIX2") != this->HeaderKeyValue.end())
      {
      this->WCS->crpix[1] = StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CRPIX2").c_str());
      }
    else
      {
      vtkErrorMacro("vtkFITSReader::AllocateWCS: "
                    "DSS image CRPIX2 not found. Provide DSS image with CRPIX2 keyword.");
      return false;
      }

    if (this->HeaderKeyValue.find("SlicerAstro.CRVAL1") != this->HeaderKeyValue.end())
      {
      this->WCS->crval[0] = StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CRVAL1").c_str());
      }
    else
      {
      vtkErrorMacro("vtkFITSReader::AllocateWCS: "
                    "DSS image CRVAL1 not found. Provide DSS image with CRVAL1 keyword.");
      return false;
      }

    if (this->HeaderKeyValue.find("SlicerAstro.CRVAL2") != this->HeaderKeyValue.end())
      {
      this->WCS->crval[1] = StringToDouble(this->HeaderKeyValue.at("SlicerAstro.CRVAL2").c_str());
      }
    else
      {
      vtkErrorMacro("vtkFITSReader::AllocateWCS: "
                    "DSS image CRVAL2 not found. Provide DSS image with CRVAL2 keyword.");
      return false;
      }


    this->WCS->crota[0] = 0.;
    this->WCS->crota[1] = 0.;

    this->WCS->cd[0] = 0.;
    this->WCS->cd[1] = 0.;
    this->WCS->cd[2] = 0.;
    this->WCS->cd[3] = 0.;

    // PCi_j, or the old PC00i00j form (missing keywords are "0." in the header map)
    const char* pcKeys[2][4] = { { "PC1_1", "PC1_2", "PC2_1", "PC2_2" },
                                 { "PC001001", "PC001002", "PC002001", "PC002002" } };
    bool pcFound = false;
    for (int form = 0; form < 2 && !pcFound; form++)
      {
      double pc[4] = { 0., 0., 0., 0. };
      for (int ii = 0; ii < 4; ii++)
        {
        std::map<std::string, std::string>::const_iterator value =
          this->HeaderKeyValue.find(std::string("SlicerAstro.") + pcKeys[form][ii]);
        pc[ii] = value != this->HeaderKeyValue.end() ? StringToDouble(value->second.c_str()) : 0.;
        }
      if (fabs(pc[0] * pc[3] - pc[1] * pc[2]) > 1.E-12)
        {
        std::copy(pc, pc + 4, this->WCS->pc);
        pcFound = true;
        }
      }
    if (!pcFound)
      {
      vtkErrorMacro("vtkFITSReader::AllocateWCS: "
                    "DSS image PC Matrix not found. Provide DSS image with PC matrix.");
      return false;
      }
    // the linear transformation is the PC matrix and CDELT (CD and CROTA cleared)
    this->WCS->altlin = 1;

    // the native pole of the header, or the default one of the projection:
    // WCSLIB set it for the reference point of the plate solution, undefined
    // when this is incomplete (e.g. the image was rotated by 180 degrees)
    const std::map<std::string, std::string>::const_iterator lonpole = this->HeaderKeyValue.find("SlicerAstro.LONPOLE");
    const std::map<std::string, std::string>::const_iterator latpole = this->HeaderKeyValue.find("SlicerAstro.LATPOLE");
    this->WCS->lonpole = lonpole != this->HeaderKeyValue.end() ? StringToDouble(lonpole->second.c_str()) : UNDEFINED;
    this->WCS->latpole = latpole != this->HeaderKeyValue.end() ? StringToDouble(latpole->second.c_str()) : 90.;

    this->WCS->flag = 0;
    }

  double CRVAL1 = this->WCS->crval[0];
  std::string CUNIT1 = this->HeaderKeyValue.at("SlicerAstro.CUNIT1");

  if (CUNIT1.find("DEGREE") != std::string::npos ||
      CUNIT1.find("degree") != std::string::npos ||
      CUNIT1.find("deg") != std::string::npos)
    {
    while (CRVAL1 < 0. ||  CRVAL1 > 360.)
      {
      if (CRVAL1 < 0.)
        {
        CRVAL1 += 360.;
        }
      else if (CRVAL1 > 360.)
        {
        CRVAL1 -= 360.;
        }
      }
    }
  else if (CUNIT1.find("RADIAN") != std::string::npos ||
           CUNIT1.find("radian") != std::string::npos ||
           CUNIT1.find("rad") != std::string::npos)
    {
    while (CRVAL1 < 0. ||  CRVAL1 > 2 * PI)
      {
      if (CRVAL1 < 0.)
        {
        CRVAL1 += 2 * PI;
        }
      else if (CRVAL1 > 2 * PI)
        {
        CRVAL1 -= 2 * PI;
        }
      }
    }

  this->WCS->crval[0] = CRVAL1;

  // Check pc, cd matrices and cdelt values
  bool cdMatrixFound = false;
  if (n > 1)
    {
    bool pcMatrixFound = false;
    if ((fabs(this->WCS->pc[0]) > 1.E-6 ||
         fabs(this->WCS->pc[1]) > 1.E-6 ||
         fabs(this->WCS->pc[2]) > 1.E-6 ||
         fabs(this->WCS->pc[3]) > 1.E-6))
      {
      pcMatrixFound = true;
      }
    if (n > 2)
      {
      if (fabs(this->WCS->pc[4]) > 1.E-6 ||
          fabs(this->WCS->pc[5]) > 1.E-6 ||
          fabs(this->WCS->pc[6]) > 1.E-6 ||
          fabs(this->WCS->pc[7]) > 1.E-6 ||
          fabs(this->WCS->pc[8]) > 1.E-6)
        {
        pcMatrixFound = true;
        }
      }

    bool cDeltNotValid = false, isSpectralStepValid = true;
    if (fabs(this->WCS->cdelt[0]) < 1.E-9 ||
        fabs(this->WCS->cdelt[0] - 1.) < 1.E-9 ||
        fabs(this->WCS->cdelt[1]) < 1.E-9 ||
        fabs(this->WCS->cdelt[1] - 1.) < 1.E-9 )
      {
      cDeltNotValid = true;
      }
    if (n > 2)
      {
      // the spectral step can be tiny in SI units (e.g. 1.E-10 m for 1 Angstrom);
      // 1 is the default of a missing CDELT3 (a step of 1 in the file is valid)
      isSpectralStepValid = this->WCS->cdelt[2] != 0. &&
        (fabs(this->WCS->cdelt[2] - 1.) >= 1.E-9 ||
         this->HeaderKeyValue.find("FITSDefault.CDELT3") == this->HeaderKeyValue.end());
      if (!isSpectralStepValid)
        {
        cDeltNotValid = true;
        }
      }

    if ((fabs(this->WCS->cd[0]) > 1.E-6 ||
         fabs(this->WCS->cd[1]) > 1.E-6 ||
         fabs(this->WCS->cd[2]) > 1.E-6 ||
         fabs(this->WCS->cd[3]) > 1.E-6))
      {
      cdMatrixFound = true;
      }
    if (n > 2)
      {
      if (fabs(this->WCS->cd[4]) > 1.E-6 ||
          fabs(this->WCS->cd[5]) > 1.E-6 ||
          fabs(this->WCS->cd[6]) > 1.E-6 ||
          fabs(this->WCS->cd[7]) > 1.E-6 ||
          fabs(this->WCS->cd[8]) > 1.E-6)
        {
        cdMatrixFound = true;
        }
      }

    // 1 is also the default of missing steps: valid (degrees) if it is in the
    // file, but for a CD matrix, that has the steps
    const auto isStepInFile = [this](int axis)
      {
      return fabs(this->WCS->cdelt[axis]) >= 1.E-9 &&
        (fabs(this->WCS->cdelt[axis] - 1.) >= 1.E-9 ||
         this->HeaderKeyValue.find("FITSDefault.CDELT" + IntToString(axis + 1)) == this->HeaderKeyValue.end());
      };
    if (cDeltNotValid && !cdMatrixFound && isStepInFile(0) && isStepInFile(1) && (n < 3 || isSpectralStepValid))
      {
      cDeltNotValid = false;
      }

    if (!pcMatrixFound && !cdMatrixFound && cDeltNotValid)
      {
      vtkErrorMacro("vtkFITSReader::AllocateWCS: "
                    "WCS didn't find either pc matrix, cdelti and cd matrix.");
      return false;
      }

    if (pcMatrixFound && !cdMatrixFound && cDeltNotValid)
      {
      vtkErrorMacro("vtkFITSReader::AllocateWCS: "
                    "WCS found pc matrix, but cdelti are invalid (CDELT1 = " << this->WCS->cdelt[0]
                    << ", CDELT2 = " << this->WCS->cdelt[1] << ").");
      return false;
      }

    if ((!pcMatrixFound && cdMatrixFound) ||
        (pcMatrixFound && cdMatrixFound && cDeltNotValid))
      {
      double cd11 = 0., cd12 = 0., cd21 = 0., cd22 = 0.;
      if (n == 2)
        {
        cd11 = this->WCS->cd[0];
        cd12 = this->WCS->cd[1];
        cd21 = this->WCS->cd[2];
        cd22 = this->WCS->cd[3];
        }
      else if (n == 3)
        {
        cd11 = this->WCS->cd[0];
        cd12 = this->WCS->cd[1];
        cd21 = this->WCS->cd[3];
        cd22 = this->WCS->cd[4];
        }

      double CDELT1 = 0.;
      double CDELT2 = 0.;
      double CROTA2 = 0.;
      if (fabs(cd12) < 1.E-6 && fabs(cd21) < 1.E-6)
        {
        CROTA2 = 0.0;
        CDELT1 = cd11;
        CDELT2 = cd22;
        }
      else
        {
        // FITS convention: CDELT2 > 0, CDELT1 with the sign of the
        // determinant (CDELT1 < 0 for the usual images, East to the left)
        double det = cd11 * cd22 - cd12 * cd21;
        if (fabs(det) < 1.E-12)
          {
          vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderWarning, "Determinant of CD matrix == 0. This means that the CD keyword may be wrong. "
                          "Please check that the CD matrix is not actually the PC matrix.");
          }
        CDELT1 = (det < 0. ? -1. : 1.) * sqrt(cd11 * cd11 + cd21 * cd21);
        CDELT2 = sqrt(cd12 * cd12 + cd22 * cd22);
        CROTA2 = CelestialRotation(cd11, cd12, cd21, cd22, CDELT1, CDELT2);
        }

      this->HeaderKeyValue["SlicerAstro.CDELT1"] = DoubleToString(CDELT1);
      this->HeaderKeyValue["SlicerAstro.CDELT2"] = DoubleToString(CDELT2);
      this->HeaderKeyValue["SlicerAstro.CROTA2"] = DoubleToString(CROTA2);

      if (n == 3)
        {
        this->HeaderKeyValue["SlicerAstro.CDELT3"] = DoubleToString(this->WCS->cd[8]);
        }
      }

    if (pcMatrixFound && !cDeltNotValid)
      {
      double pc11 = 0., pc12 = 0., pc21 = 0., pc22 = 0.;
      if (n == 2)
        {
        pc11 = this->WCS->pc[0];
        pc12 = this->WCS->pc[1];
        pc21 = this->WCS->pc[2];
        pc22 = this->WCS->pc[3];
        }
      else if (n == 3)
        {
        pc11 = this->WCS->pc[0];
        pc12 = this->WCS->pc[1];
        pc21 = this->WCS->pc[3];
        pc22 = this->WCS->pc[4];
        }

      double CROTA2 = 0.;
      if (fabs(pc12) > 1.E-6 && fabs(pc21) > 1.E-6)
        {
        // rotation with the pixel steps of the header (CDELT_i * PC_ij)
        const double cdelt1 = this->WCS->cdelt[0];
        const double cdelt2 = this->WCS->cdelt[1];
        CROTA2 = CelestialRotation(cdelt1 * pc11, cdelt1 * pc12, cdelt2 * pc21, cdelt2 * pc22, cdelt1, cdelt2);
        }

      this->HeaderKeyValue["SlicerAstro.CROTA2"] = DoubleToString(CROTA2);
      }
    }

  // set internally the wcs
  if ((this->WCSStatus = wcsset(this->WCS)))
    {
    vtkErrorMacro("vtkFITSReader::AllocateWCS: " << vtkAstroWCSErrorMessage("wcsset", this->WCSStatus, this->WCS));
    }

  // DSS plate solution: its rotation is in the distortion (the matrix of the
  // translation of WCSLIB is in plate coordinates): CROTA2 measured from the
  // mapping at the centre of the image (the +y axis is at -CROTA2 from north
  // through east)
  if (dssDistortion && !this->WCSStatus && this->WCS->naxis == 2 &&
      this->HeaderKeyValue.find("SlicerAstro.NAXIS1") != this->HeaderKeyValue.end() &&
      this->HeaderKeyValue.find("SlicerAstro.NAXIS2") != this->HeaderKeyValue.end())
    {
    const double cx = 0.5 * (StringToDouble(this->HeaderKeyValue.at("SlicerAstro.NAXIS1").c_str()) + 1.);
    const double cy = 0.5 * (StringToDouble(this->HeaderKeyValue.at("SlicerAstro.NAXIS2").c_str()) + 1.);
    double pixels[4] = {cx, cy - 0.5, cx, cy + 0.5};
    double imgcrd[4], phi[2], theta[2], world[4];
    int stat[2] = {0, 0};
    if (!wcsp2s(this->WCS, 2, 2, pixels, imgcrd, phi, theta, world, stat))
      {
      double dlon = world[2] - world[0];
      dlon -= 360. * std::round(dlon / 360.);
      const double yEast = dlon * cos(0.5 * (world[1] + world[3]) * PI / 180.);
      const double yNorth = world[3] - world[1];
      this->HeaderKeyValue["SlicerAstro.CROTA2"] = DoubleToString(-atan2(yEast, yNorth) * 180. / PI);
      }
    }

  // project third axes always as a velocity: radio velocity for radio data
  // (frequency axis, e.g. HI), optical velocity for optical data
  if (this->WCS->naxis > 2)
    {
    std::string ctype2 = this->WCS->ctype[2];
    std::string velocityType = this->GetVelocityTypeForSpectralAxis(ctype2);
    // a wavelength axis without a rest wavelength or frequency stays in
    // wavelengths (no velocity without a line)
    const bool wavelengthAxis = !ctype2.compare(0, 4, "WAVE") || !ctype2.compare(0, 4, "AWAV");
    const bool restKnown = this->WCS->restfrq > 0. || this->WCS->restwav > 0.;
    const bool convert = ctype2.compare(0, 4, velocityType) != 0 && (restKnown || !wavelengthAxis);
    if (convert &&
        (this->WCS->altlin & 2) && !(this->WCS->altlin & 1))
      {
      vtkFITSReader::ConvertCDMatrixToPC(this->WCS);
      if ((this->WCSStatus = wcsset(this->WCS)))
        {
        vtkErrorMacro("vtkFITSReader::AllocateWCS: " << vtkAstroWCSErrorMessage("wcsset", this->WCSStatus, this->WCS));
        }
      }
    if (convert)
      {
      int index = 2;
      char ctypeS[9];
      snprintf(ctypeS, sizeof(ctypeS), "%s-???", velocityType.c_str());

      if ((this->WCSStatus = wcssptr(this->WCS, &index, ctypeS)))
        {
        vtkErrorMacro("vtkFITSReader::AllocateWCS: the spectral axis " << ctype2 << " could not be converted to "
                      << velocityType << " with the rest frequency " << this->WCS->restfrq
                      << " Hz (check RESTFRQ in the header). "
                      << vtkAstroWCSErrorMessage("wcssptr", this->WCSStatus, this->WCS));
        }
      else
        {
        vtkFITSHeaderMessageMacro(vtkFITSReader::HeaderInformation, "3rd WCS axes has been converted "
                        "from "<<ctype2<< " to "<<this->WCS->ctype[2]<<".");
        }

      if ((this->WCSStatus = wcsset(this->WCS)))
        {
        vtkErrorMacro("vtkFITSReader::AllocateWCS: " << vtkAstroWCSErrorMessage("wcsset", this->WCSStatus, this->WCS));
        }
      }
    }

  if (this->WCSStatus != 0)
    {
    vtkErrorMacro("vtkFITSReader::AllocateWCS: WCSlib failed to create WCSstruct. "<<
                  "World coordinates will not be displayed.");
    return false;
    }

  // copy everything also in the astroVolume attributes
  this->HeaderKeyValue["SlicerAstro.CRVAL1"] = DoubleToString(this->WCS->crval[0]);
  if (!cdMatrixFound)
    {
    this->HeaderKeyValue["SlicerAstro.CDELT1"] = DoubleToString(this->WCS->cdelt[0]);
    }
  this->HeaderKeyValue["SlicerAstro.CRPIX1"] = DoubleToString(this->WCS->crpix[0]);
  this->HeaderKeyValue["SlicerAstro.CTYPE1"] = this->WCS->ctype[0];
  this->HeaderKeyValue["SlicerAstro.CUNIT1"] = this->WCS->cunit[0];

  if (n > 1)
    {
    this->HeaderKeyValue["SlicerAstro.CRVAL2"] = DoubleToString(this->WCS->crval[1]);
    if (!cdMatrixFound)
      {
      this->HeaderKeyValue["SlicerAstro.CDELT2"] = DoubleToString(this->WCS->cdelt[1]);
      }
    this->HeaderKeyValue["SlicerAstro.CRPIX2"] = DoubleToString(this->WCS->crpix[1]);
    this->HeaderKeyValue["SlicerAstro.CTYPE2"] = this->WCS->ctype[1];
    this->HeaderKeyValue["SlicerAstro.CUNIT2"] = this->WCS->cunit[1];

    this->HeaderKeyValue["SlicerAstro.PC1_1"] = DoubleToString(this->WCS->pc[0]);
    this->HeaderKeyValue["SlicerAstro.PC1_2"] = DoubleToString(this->WCS->pc[1]);
    this->HeaderKeyValue["SlicerAstro.PC2_1"] = DoubleToString(this->WCS->pc[2]);
    this->HeaderKeyValue["SlicerAstro.PC2_2"] = DoubleToString(this->WCS->pc[3]);

    if (this->HeaderKeyValue.find("SlicerAstro.PC001001") != this->HeaderKeyValue.end())
      {
      this->HeaderKeyValue.erase("SlicerAstro.PC001001");
      }
    if (this->HeaderKeyValue.find("SlicerAstro.PC001002") != this->HeaderKeyValue.end())
      {
      this->HeaderKeyValue.erase("SlicerAstro.PC001002");
      }
    if (this->HeaderKeyValue.find("SlicerAstro.PC002001") != this->HeaderKeyValue.end())
      {
      this->HeaderKeyValue.erase("SlicerAstro.PC002001");
      }
    if (this->HeaderKeyValue.find("SlicerAstro.PC002002") != this->HeaderKeyValue.end())
      {
      this->HeaderKeyValue.erase("SlicerAstro.PC002002");
      }

    if (this->HeaderKeyValue.find("SlicerAstro.CD1_1") != this->HeaderKeyValue.end())
      {
      this->HeaderKeyValue.erase("SlicerAstro.CD1_1");
      }
    if (this->HeaderKeyValue.find("SlicerAstro.CD1_2") != this->HeaderKeyValue.end())
      {
      this->HeaderKeyValue.erase("SlicerAstro.CD1_2");
      }
    if (this->HeaderKeyValue.find("SlicerAstro.CD2_1") != this->HeaderKeyValue.end())
      {
      this->HeaderKeyValue.erase("SlicerAstro.CD2_1");
      }
    if (this->HeaderKeyValue.find("SlicerAstro.CD2_2") != this->HeaderKeyValue.end())
      {
      this->HeaderKeyValue.erase("SlicerAstro.CD2_2");
      }
    }

  if (n > 2)
    {
    this->HeaderKeyValue["SlicerAstro.CRVAL3"] = DoubleToString(this->WCS->crval[2]);
    if (!cdMatrixFound)
      {
      this->HeaderKeyValue["SlicerAstro.CDELT3"] = DoubleToString(this->WCS->cdelt[2]);
      }
    this->HeaderKeyValue["SlicerAstro.CRPIX3"] = DoubleToString(this->WCS->crpix[2]);
    this->HeaderKeyValue["SlicerAstro.CTYPE3"] = this->WCS->ctype[2];
    this->HeaderKeyValue["SlicerAstro.CUNIT3"] = this->WCS->cunit[2];

    this->HeaderKeyValue["SlicerAstro.PC1_3"] = DoubleToString(this->WCS->pc[2]);
    this->HeaderKeyValue["SlicerAstro.PC2_1"] = DoubleToString(this->WCS->pc[3]);
    this->HeaderKeyValue["SlicerAstro.PC2_2"] = DoubleToString(this->WCS->pc[4]);
    this->HeaderKeyValue["SlicerAstro.PC2_3"] = DoubleToString(this->WCS->pc[5]);
    this->HeaderKeyValue["SlicerAstro.PC3_1"] = DoubleToString(this->WCS->pc[6]);
    this->HeaderKeyValue["SlicerAstro.PC3_2"] = DoubleToString(this->WCS->pc[7]);
    this->HeaderKeyValue["SlicerAstro.PC3_3"] = DoubleToString(this->WCS->pc[8]);

    if (this->HeaderKeyValue.find("SlicerAstro.PC001003") != this->HeaderKeyValue.end())
      {
      this->HeaderKeyValue.erase("SlicerAstro.PC001003");
      }
    if (this->HeaderKeyValue.find("SlicerAstro.PC002001") != this->HeaderKeyValue.end())
      {
      this->HeaderKeyValue.erase("SlicerAstro.PC002001");
      }
    if (this->HeaderKeyValue.find("SlicerAstro.PC002002") != this->HeaderKeyValue.end())
      {
      this->HeaderKeyValue.erase("SlicerAstro.PC002002");
      }
    if (this->HeaderKeyValue.find("SlicerAstro.PC002003") != this->HeaderKeyValue.end())
      {
      this->HeaderKeyValue.erase("SlicerAstro.PC002003");
      }
    if (this->HeaderKeyValue.find("SlicerAstro.PC003001") != this->HeaderKeyValue.end())
      {
      this->HeaderKeyValue.erase("SlicerAstro.PC003001");
      }
    if (this->HeaderKeyValue.find("SlicerAstro.PC003002") != this->HeaderKeyValue.end())
      {
      this->HeaderKeyValue.erase("SlicerAstro.PC003002");
      }
    if (this->HeaderKeyValue.find("SlicerAstro.PC003003") != this->HeaderKeyValue.end())
      {
      this->HeaderKeyValue.erase("SlicerAstro.PC003003");
      }

    if (this->HeaderKeyValue.find("SlicerAstro.CD1_3") != this->HeaderKeyValue.end())
      {
      this->HeaderKeyValue.erase("SlicerAstro.CD1_3");
      }
    if (this->HeaderKeyValue.find("SlicerAstro.CD2_1") != this->HeaderKeyValue.end())
      {
      this->HeaderKeyValue.erase("SlicerAstro.CD2_1");
      }
    if (this->HeaderKeyValue.find("SlicerAstro.CD2_2") != this->HeaderKeyValue.end())
      {
      this->HeaderKeyValue.erase("SlicerAstro.CD2_2");
      }
    if (this->HeaderKeyValue.find("SlicerAstro.CD2_3") != this->HeaderKeyValue.end())
      {
      this->HeaderKeyValue.erase("SlicerAstro.CD2_3");
      }
    if (this->HeaderKeyValue.find("SlicerAstro.CD3_1") != this->HeaderKeyValue.end())
      {
      this->HeaderKeyValue.erase("SlicerAstro.CD3_1");
      }
    if (this->HeaderKeyValue.find("SlicerAstro.CD3_2") != this->HeaderKeyValue.end())
      {
      this->HeaderKeyValue.erase("SlicerAstro.CD3_2");
      }
    if (this->HeaderKeyValue.find("SlicerAstro.CD3_3") != this->HeaderKeyValue.end())
      {
      this->HeaderKeyValue.erase("SlicerAstro.CD3_3");
      }
    }

  // The linear transformation in the attributes is CDELTi (the pixel steps
  // used by the modules) and PCi_j. WCSLIB uses the matrix
  // M_ij = cdelt_i * pc_ij (after wcsset: CDi_j in pc, cdelt = 1, for a CD
  // matrix); PCi_j = M_ij / CDELTi, so that the attributes (written in the
  // saved files) give the coordinates of WCSLIB.
  if (n > 1)
    {
    const int naxis = this->WCS->naxis;
    const int axes = std::min(n, naxis);
    const bool cdForm = (this->WCS->altlin & 2) && !(this->WCS->altlin & 1);
    for (int i = 0; i < axes; i++)
      {
      const std::string cdeltKey = "SlicerAstro.CDELT" + IntToString(i + 1);
      double step = this->WCS->cdelt[i];
      // the celestial steps of a CD matrix (with its rotation) and the steps
      // of a CD matrix in WCSLIB (cdelt = 1) are those of the attributes
      if (cdForm || (cdMatrixFound && i < 2))
        {
        std::map<std::string, std::string>::const_iterator cdelt = this->HeaderKeyValue.find(cdeltKey);
        step = cdelt != this->HeaderKeyValue.end() ? StringToDouble(cdelt->second.c_str()) : 0.;
        }
      const double diagonal = this->WCS->cdelt[i] * this->WCS->pc[i * naxis + i];
      if (step == 0. || !std::isfinite(step))
        {
        step = diagonal != 0. ? diagonal : 1.;
        }
      this->HeaderKeyValue[cdeltKey] = DoubleToString(step);
      for (int j = 0; j < axes; j++)
        {
        const double m = this->WCS->cdelt[i] * this->WCS->pc[i * naxis + j];
        this->HeaderKeyValue["SlicerAstro.PC" + IntToString(i + 1) + "_" + IntToString(j + 1)] =
          DoubleToString(m / step);
        }
      }
    }

  // projection parameters (e.g. NCP is SIN with PV2_1 and PV2_2 after wcsfix)
  for (int k = 0; k < this->WCS->npv; k++)
    {
    const struct pvcard& pv = this->WCS->pv[k];
    if (pv.i >= 1 && pv.i <= n)
      {
      this->HeaderKeyValue["SlicerAstro.PV" + IntToString(pv.i) + "_" + IntToString(pv.m)] = DoubleToString(pv.value);
      }
    }

  return true;
}

//----------------------------------------------------------------------------
vtkImageData *vtkFITSReader::AllocateOutputData(vtkDataObject *out, vtkInformation* outInfo){
  vtkImageData *res = vtkImageData::SafeDownCast(out);
  if (!res)
    {
    vtkErrorMacro("vtkFITSReader::AllocateOutputData: Call to AllocateOutputData with"
                    " non vtkImageData output.");
    return nullptr;
    }

  this->ExecuteInformation();

  res->SetExtent(this->GetUpdateExtent());

  if (!this->AllocatePointData(res, outInfo))
    {
    vtkErrorMacro("vtkFITSReader::AllocateOutputData: AllocatePointData failed.");
    return nullptr;
    }

  return res;
}

//----------------------------------------------------------------------------
bool vtkFITSReader::AllocatePointData(vtkImageData *out, vtkInformation* outInfo) {

  vtkDataArray *pd = nullptr;
  int Extent[6];
  out->GetExtent(Extent);

  // if the scalar type has not been set then we have a problem
  if (this->DataType == VTK_VOID)
    {
    vtkErrorMacro("vtkFITSReader::AllocatePointData:"
                  " attempt to allocate void scalars.");
    return false;
    }

  // number of voxels as a 64-bit value: cubes may exceed 2^31 voxels
  const vtkIdType numberOfTuples = static_cast<vtkIdType>(Extent[1] - Extent[0] + 1) *
                                   static_cast<vtkIdType>(Extent[3] - Extent[2] + 1) *
                                   static_cast<vtkIdType>(Extent[5] - Extent[4] + 1);

  // if we currently have scalars then just adjust the size
  pd = out->GetPointData()->GetScalars();

  if (pd && pd->GetDataType() == this->DataType
      && pd->GetReferenceCount() == 1)
    {
    pd->SetNumberOfComponents(this->GetNumberOfComponents());
    pd->SetNumberOfTuples(numberOfTuples);
    // Since the execute method will be modifying the scalars
    // directly.
    pd->Modified();
    return true;
    }

  // allocate the new scalars
  switch (this->DataType)
    {
    case VTK_DOUBLE:
      pd = vtkDoubleArray::New();
      break;
    case VTK_FLOAT:
      pd = vtkFloatArray::New();
      break;
    case VTK_SHORT:
      pd = vtkShortArray::New();
      break;
    case VTK_INT:
      pd = vtkIntArray::New();
      break;
    case VTK_UNSIGNED_CHAR:
      pd = vtkUnsignedCharArray::New();
      break;
    default:
      vtkErrorMacro("vtkFITSReader::AllocatePointData: Could not allocate data type.");
      return false;
    }
  vtkDataObject::SetPointDataActiveScalarInfo(outInfo,
    this->DataType, this->GetNumberOfComponents());
  pd->SetNumberOfComponents(this->GetNumberOfComponents());

  // allocate enough memory
  try
    {
    pd->SetNumberOfTuples(numberOfTuples);
    }
  catch (const std::bad_alloc&)
    {
    // (the size of the array is checked)
    }
  if (pd->GetNumberOfTuples() != numberOfTuples || (numberOfTuples > 0 && !pd->GetVoidPointer(0)))
    {
    vtkErrorMacro("vtkFITSReader::AllocatePointData: not enough memory for "
                  << numberOfTuples << " voxels.");
    this->SetErrorCode(vtkFITSReader::NotEnoughMemoryError);
    pd->Delete();
    return false;
    }

  out->GetPointData()->SetScalars(pd);
  vtkDataObject::SetPointDataActiveScalarInfo(outInfo,
         this->DataType, this->GetNumberOfComponents());

  pd->Delete();
  return true;
}

//----------------------------------------------------------------------------
vtkTypeBool vtkFITSReader::ProcessRequest(vtkInformation* request, vtkInformationVector** inputVector,
                                          vtkInformationVector* outputVector)
{
  return this->Superclass::ProcessRequest(request, inputVector, outputVector) || this->ReadCancelled;
}

//----------------------------------------------------------------------------
// This function reads a data from a file.  The datas extent/axes
// are assumed to be the same as the file extent/order.
void vtkFITSReader::ExecuteDataWithInformation(vtkDataObject *output, vtkInformation* outInfo)
{
  if (this->GetOutputInformation(0))
    {
    this->GetOutputInformation(0)->Set(
      vtkStreamingDemandDrivenPipeline::UPDATE_EXTENT(),
    this->GetOutputInformation(0)->Get(
      vtkStreamingDemandDrivenPipeline::WHOLE_EXTENT()), 6);
    }
  this->ReadProgress = 0.;
  vtkImageData *data = this->AllocateOutputData(output, outInfo);

  if (data == nullptr)
    {
    vtkErrorMacro(<< "vtkFITSReader::ExecuteDataWithInformation: "
                     "data not allocated.");
    if (this->GetErrorCode() != vtkFITSReader::NotEnoughMemoryError)
      {
      this->SetErrorCode(vtkErrorCode::UnknownError);
      }
    return;
    }

  if (this->GetFileName() == nullptr)
    {
    vtkErrorMacro(<< "vtkFITSReader::ExecuteDataWithInformation: "
                     "Either a FileName or FilePrefix must be specified.");
    return;
    }

  // Open the fits.  Yes, this means that the file is being opened
  // twice: once by ExecuteInformation, and once here. A gzip-compressed file
  // is decompressed to a temporary file (removed when the data are read):
  // cfitsio would decompress it in memory, doubling the memory used.
  // (half of the progress, see SetVoxelsProgress)
  FITSFileOpener opener(&this->File->fptr, [this](double fraction)
    {
    this->ReadProgress = 0.5 * std::min(1., fraction);
    return !this->ReadCancelled;
    });
  if(opener.Open(this->GetFileName(), false, &this->ReadStatus, this->HDUNumber))
    {
    this->SetErrorCode(vtkErrorCode::CannotOpenFileError);
    if (!this->ReadCancelled)
      {
      vtkErrorMacro("vtkFITSReader::ExecuteDataWithInformation: "
                    "could not open "<< this->GetFileName() << ": " << vtkAstroFITSErrorMessage(this->ReadStatus));
      }
    return;
    }

  data->GetPointData()->GetScalars()->SetName("FITSImage");
  this->ComputeDataIncrements();
  // value of the undefined (BLANK) voxels: NaN for floating point data,
  // 0 (background) for masks
  // (each of the type of the data: cfitsio reads the null value with the
  // type of the voxels)
  float nullFloat = NAN;
  double nullDouble = NAN;
  short nullShort = 0;
  int nullInt = 0;
  // load the data
  bool success = false;
  this->BetweenBlocks = [&opener]() { opener.GiveWay(); };
  switch (this->DataType)
    {
    case VTK_DOUBLE:
      success = this->ReadFITSVoxels(TDOUBLE, &nullDouble, data);
      break;
    case VTK_FLOAT:
      success = this->ReadFITSVoxels(TFLOAT, &nullFloat, data);
      break;
    case VTK_SHORT:
      success = this->ReadFITSVoxels(TSHORT, &nullShort, data);
      break;
    case VTK_INT:
      success = this->ReadFITSVoxels(TINT, &nullInt, data);
      break;
    case VTK_UNSIGNED_CHAR:
      success = this->ReadMaskVoxels(data);
      vtkDataObject::SetPointDataActiveScalarInfo(outInfo, data->GetScalarType(), 1);
      break;
    default:
      vtkErrorMacro("vtkFITSReader::ExecuteDataWithInformation: Could not load data");
      break;
    }
  this->BetweenBlocks = nullptr;
  if (!success)
    {
    // the voxels are not (all) read: the users of the reader check the error
    const bool outOfMemory = this->GetErrorCode() == vtkFITSReader::NotEnoughMemoryError;
    this->SetErrorCode(outOfMemory ? static_cast<int>(vtkFITSReader::NotEnoughMemoryError) : static_cast<int>(vtkErrorCode::PrematureEndOfFileError));
    if (!this->ReadCancelled && !outOfMemory)
      {
      vtkErrorMacro("vtkFITSReader::ExecuteDataWithInformation: could not read the voxels of "
                    << this->GetFileName() << ": " << vtkAstroFITSErrorMessage(this->ReadStatus));
      }
    return;
    }

  // The data has been read: report what was found in the header
  if (this->ReportHeaderMessagesWhenRead)
    {
    this->ReportHeaderMessages();
    }

  if (opener.Close(&this->ReadStatus))
    {
    vtkErrorMacro("vtkFITSReader::ExecuteDataWithInformation: could not close "
                  << this->GetFileName() << ": " << vtkAstroFITSErrorMessage(this->ReadStatus));
    }
}

//----------------------------------------------------------------------------
void vtkFITSReader::PrintSelf(ostream& os, vtkIndent indent)
{
  this->Superclass::PrintSelf(os,indent);
}

//----------------------------------------------------------------------------
void vtkFITSReader::AddHeaderMessage(int level, const std::string& message)
{
  for (const std::pair<int, std::string>& headerMessage : this->HeaderMessages)
    {
    if (headerMessage.second == message)
      {
      return;
      }
    }
  vtkDebugMacro("Header message: " << message);
  this->HeaderMessages.emplace_back(level, message);
}

//----------------------------------------------------------------------------
void vtkFITSReader::ReportHeaderMessages()
{
  const char* fileName = this->CurrentFileName ? this->CurrentFileName : this->GetFileName();
  const std::string name = fileName ? vtksys::SystemTools::GetFilenameName(fileName) : std::string();
  for (; this->NumberOfReportedHeaderMessages < this->HeaderMessages.size(); ++this->NumberOfReportedHeaderMessages)
    {
    const std::pair<int, std::string>& headerMessage = this->HeaderMessages[this->NumberOfReportedHeaderMessages];
    vtkAstroLogMessage(this,
                       headerMessage.first == vtkFITSReader::HeaderWarning ? vtkAstroLogLevel::Warning
                                                                           : vtkAstroLogLevel::Information,
                       name + ": " + headerMessage.second);
    }
}

//----------------------------------------------------------------------------
int vtkFITSReader::GetNumberOfHeaderMessages()
{
  return static_cast<int>(this->HeaderMessages.size());
}

//----------------------------------------------------------------------------
int vtkFITSReader::GetNthHeaderMessageLevel(int n)
{
  if (n < 0 || n >= this->GetNumberOfHeaderMessages())
    {
    vtkErrorMacro("GetNthHeaderMessageLevel: invalid index " << n);
    return HeaderInformation;
    }
  return this->HeaderMessages[n].first;
}

//----------------------------------------------------------------------------
std::string vtkFITSReader::GetNthHeaderMessage(int n)
{
  if (n < 0 || n >= this->GetNumberOfHeaderMessages())
    {
    vtkErrorMacro("GetNthHeaderMessage: invalid index " << n);
    return std::string();
    }
  return this->HeaderMessages[n].second;
}

//----------------------------------------------------------------------------
double vtkFITSReader::ComputeCelestialRotation(double m11, double m12, double m21, double m22)
{
  const double det = m11 * m22 - m12 * m21;
  const double cdelt1 = (det < 0. ? -1. : 1.) * sqrt(m11 * m11 + m21 * m21);
  const double cdelt2 = sqrt(m12 * m12 + m22 * m22);
  return CelestialRotation(m11, m12, m21, m22, cdelt1, cdelt2);
}

//----------------------------------------------------------------------------
void vtkFITSReader::ComputeRasToIjkMatrix(int naxes, const int dimensions[3], const double cdelt[3],
                                          bool center, vtkMatrix4x4* rasToIjk)
{
  if (!rasToIjk)
    {
    return;
    }
  rasToIjk->Identity();
  double theta1 = (cdelt[0] >= 0.) ? 0. : vtkMath::Pi();
  double theta2 = 0.;
  if (naxes > 1)
    {
    theta2 = (cdelt[1] >= 0.) ? 0. : vtkMath::Pi();
    }
  double theta3 = 0.;
  if (naxes > 2)
    {
    theta3 = (cdelt[2] >= 0.) ? 0. : vtkMath::Pi();
    }
  theta1 += vtkMath::Pi()/2.;

  if (naxes == 2)
    {
    if (cdelt[0] < 0.)
      {
      theta3 += vtkMath::Pi();
      }
    }

  if (naxes > 2)
    {
    if (cdelt[2] > 0.)
      {
      theta3 += vtkMath::Pi();
      }
    }

  rasToIjk->SetElement(0, 0, cos(theta2) * cos(theta3));
  rasToIjk->SetElement(0, 1, 0.);
  rasToIjk->SetElement(0, 2, 0.);
  rasToIjk->SetElement(1, 0, 0.);
  rasToIjk->SetElement(1, 1, 0.);
  rasToIjk->SetElement(1, 2, sin(theta1) * cos(theta3));
  rasToIjk->SetElement(2, 0, 0.);
  rasToIjk->SetElement(2, 1, -sin(theta1) * cos(theta2));
  rasToIjk->SetElement(2, 2, 0.);

  for (unsigned int ii = 0; ii < 3; ii++)
    {
    // centred: the origin of RAS at the centre of the data
    rasToIjk->SetElement(ii, 3, center ? (dimensions[ii] - 1) / 2.0 : 0.);
    }
}

//----------------------------------------------------------------------------
bool vtkFITSReader::IsMaskFile(const char* fileName)
{
  if (!fileName || !*fileName)
    {
    return false;
    }
  fitsfile* file = nullptr;
  FITSFileOpener opener(&file);
  int status = 0;
  if (opener.Open(fileName, true, &status))
    {
    fits_clear_errmsg();
    return false;
    }
  UncompressedHeader headerFile(file);

  bool isMask = false;
  bool decided = false;
  char value[FLEN_VALUE] = {0};
  int keyStatus = 0;
  if (!fits_read_keyword(headerFile.Get(), "DATAMODEL", value, nullptr, &keyStatus))
    {
    std::string dataModel(value);
    dataModel.erase(std::remove_if(dataModel.begin(), dataModel.end(),
                                   [](char c) { return c == '\'' || c == ' '; }), dataModel.end());
    isMask = dataModel == "MASK";
    decided = true;
    }

  int bitpix = 0;
  keyStatus = 0;
  fits_get_img_type(file, &bitpix, &keyStatus);
  if (!decided && bitpix > 0)
    {
    // SoFiA masks: integer data with the SoFiA control parameters in the history
    int numberOfKeys = 0;
    keyStatus = 0;
    fits_get_hdrspace(headerFile.Get(), &numberOfKeys, nullptr, &keyStatus);
    char card[FLEN_CARD] = {0};
    for (int key = 1; key <= numberOfKeys && !isMask; ++key)
      {
      keyStatus = 0;
      if (fits_read_record(headerFile.Get(), key, card, &keyStatus))
        {
        break;
        }
      if (!strncmp(card, "HISTORY", 7) && strstr(card, "SoFiA"))
        {
        isMask = true;
        }
      }
    }
  fits_clear_errmsg();
  if (decided || isMask)
    {
    return isMask;
    }

  // Name of the file
  const std::string baseName = vtkFITSReader::GetNameWithoutExtension(fileName);
  const std::regex pattern("(\\b|_)([Ll]abel(s)?|[Ss]eg|[Mm]ask)(\\b|_)");
  return bitpix > 0 && std::regex_search(baseName, pattern);
}

//----------------------------------------------------------------------------
std::string vtkFITSReader::GetNameWithoutExtension(const std::string& fileName)
{
  // (not std::filesystem: the text is UTF-8, also on Windows)
  const std::string name = fileName.substr(fileName.find_last_of("/\\") + 1);
  static const std::regex fits("(\\.(fits|fit|fts))?\\.(gz|z|fz|bz2)$|\\.(fits|fit|fts)$", std::regex::icase);
  std::smatch match;
  if (std::regex_search(name, match, fits) && match.position(0) > 0)
    {
    return name.substr(0, match.position(0));
    }
  const size_t dot = name.find_last_of('.');
  return dot == std::string::npos || dot == 0 ? name : name.substr(0, dot);
}

//----------------------------------------------------------------------------
std::vector<std::string> vtkFITSReader::GetSpectralAxisKeywords()
{
  return { "CTYPE3", "CRVAL3", "CDELT3", "CUNIT3", "CRPIX3", "CROTA3", "CD3_3", "PC3_3",
           "RESTFREQ", "RESTFRQ", "DRVAL3", "DUNIT3" };
}

//----------------------------------------------------------------------------
std::map<std::string, std::string> vtkFITSReader::ReadHeaderKeywords(const char* fileName,
                                                                     const std::vector<std::string>& keys,
                                                                     int hduNumber)
{
  std::map<std::string, std::string> keywords;
  fitsfile* file = nullptr;
  FITSFileOpener opener(&file);
  int status = 0;
  if (!fileName || opener.Open(fileName, true, &status, hduNumber))
    {
    fits_clear_errmsg();
    return keywords;
    }
  UncompressedHeader headerFile(file);
  for (const std::string& key : keys)
    {
    char value[FLEN_VALUE] = { 0 };
    int keyStatus = 0;
    if (fits_read_keyword(headerFile.Get(), key.c_str(), value, nullptr, &keyStatus))
      {
      continue;
      }
    std::string text(value);
    if (!text.empty() && text.front() == '\'')
      {
      text = text.substr(1, text.find_last_of('\'') - 1);
      text.erase(text.find_last_not_of(' ') + 1);
      }
    keywords[key] = text;
    }
  opener.Close(&status);
  fits_clear_errmsg();
  return keywords;
}

//----------------------------------------------------------------------------
bool vtkFITSReader::ApplySubExtentToHeader()
{
  this->SubExtentOffset[0] = this->SubExtentOffset[1] = this->SubExtentOffset[2] = 0;
  if (!this->UseSubExtent)
    {
    return true;
    }
  if (this->HeaderKeyValue.count("SlicerAstro.DSS") && this->HeaderKeyValue.at("SlicerAstro.DSS") == "1")
    {
    vtkErrorMacro("vtkFITSReader: a part of " << (this->GetFileName() ? this->GetFileName() : "")
                  << " can not be read: the plate solution of a DSS image is for the whole image.");
    return false;
    }
  const int naxes = StringToInt(this->GetHeaderValue("SlicerAstro.NAXIS"));
  for (int axis = 0; axis < naxes && axis < 3; axis++)
    {
    const std::string naxisKey = "SlicerAstro.NAXIS" + IntToString(axis + 1);
    const std::string crpixKey = "SlicerAstro.CRPIX" + IntToString(axis + 1);
    const int size = StringToInt(this->GetHeaderValue(naxisKey.c_str()));
    // clamped to the data of the file
    const int first = std::max(0, std::min(this->SubExtent[2 * axis], size - 1));
    const int last = std::max(first, std::min(this->SubExtent[2 * axis + 1], size - 1));
    this->SubExtentOffset[axis] = first;
    this->HeaderKeyValue[naxisKey] = IntToString(last - first + 1);
    if (this->HeaderKeyValue.count(crpixKey))
      {
      this->HeaderKeyValue[crpixKey] = DoubleToString(StringToDouble(this->HeaderKeyValue.at(crpixKey).c_str()) - first);
      }
    }
  return true;
}

//----------------------------------------------------------------------------
void vtkFITSReader::ApplySubExtentToWCS()
{
  if (!this->UseSubExtent || !this->WCS || this->WCSStatus != 0)
    {
    return;
    }
  for (int axis = 0; axis < this->WCS->naxis && axis < 3; axis++)
    {
    this->WCS->crpix[axis] -= this->SubExtentOffset[axis];
    }
  this->WCS->flag = 0;
  if ((this->WCSStatus = wcsset(this->WCS)))
    {
    vtkErrorMacro(<< vtkAstroWCSErrorMessage("wcsset", this->WCSStatus, this->WCS));
    }
}

//----------------------------------------------------------------------------
void vtkFITSReader::SetVoxelsProgress(double fraction)
{
  // (half of the progress is for the decompression)
  const double start = IsCompressedFileName(this->GetFileName()) ? 0.5 : 0.;
  this->ReadProgress = start + (1. - start) * fraction;
  if (this->BetweenBlocks)
    {
    this->BetweenBlocks();
    }
}

//----------------------------------------------------------------------------
int vtkFITSReader::GetPlaneAxis(const int dimensions[3])
{
  return dimensions[2] > 1 ? 2 : (dimensions[1] > 1 ? 1 : 0);
}

//----------------------------------------------------------------------------
int vtkFITSReader::GetNumberOfTilePlanes(int planeAxis)
{
  int status = 0;
  if (!fits_is_compressed_image(this->File->fptr, &status))
    {
    return 1;
    }
  // (without the keyword: the tiles are the rows of the image)
  long planes = 1;
  if (fits_read_key(this->File->fptr, TLONG, ("ZTILE" + IntToString(planeAxis + 1)).c_str(), &planes, nullptr, &status))
    {
    fits_clear_errmsg();
    return 1;
    }
  return static_cast<int>(std::max(1L, std::min<long>(planes, VTK_INT_MAX)));
}

//----------------------------------------------------------------------------
int vtkFITSReader::GetNumberOfBlockPlanes(int firstPlane, const int dimensions[3], int tilePlanes) const
{
  const vtkIdType blockSize = 4 * 1024 * 1024;
  const int axis = vtkFITSReader::GetPlaneAxis(dimensions);
  const vtkIdType planeSize = axis == 2 ? static_cast<vtkIdType>(dimensions[0]) * dimensions[1] :
                              (axis == 1 ? dimensions[0] : 1);
  const vtkIdType planes = std::max<vtkIdType>(1, blockSize / std::max<vtkIdType>(1, planeSize));
  // up to the end of a tile, in the planes of the file
  const vtkIdType offset = this->UseSubExtent ? this->SubExtentOffset[axis] : 0;
  const vtkIdType end = (offset + firstPlane + planes + tilePlanes - 1) / tilePlanes * tilePlanes - offset;
  return static_cast<int>(std::min<vtkIdType>(end, dimensions[axis]) - firstPlane);
}

//----------------------------------------------------------------------------
bool vtkFITSReader::ReadFITSVoxels(int fitsType, void* nullValue, vtkImageData* data)
{
  int dims[3] = {1, 1, 1};
  data->GetDimensions(dims);
  const int axis = vtkFITSReader::GetPlaneAxis(dims);
  const vtkIdType planeSize = data->GetNumberOfPoints() / std::max(1, dims[axis]);
  const int tilePlanes = this->GetNumberOfTilePlanes(axis);
  vtkDataArray* voxels = data->GetPointData()->GetScalars();
  int anyNull = 0;
  for (int plane = 0; plane < dims[axis];)
    {
    const int planes = this->GetNumberOfBlockPlanes(plane, dims, tilePlanes);
    if (this->ReadCancelled ||
        this->ReadFITSPlanes(fitsType, nullValue, voxels->GetVoidPointer(planeSize * plane), dims, plane, planes,
                             &anyNull))
      {
      return false;
      }
    plane += planes;
    this->SetVoxelsProgress(static_cast<double>(plane) / dims[axis]);
    }
  return true;
}

//----------------------------------------------------------------------------
bool vtkFITSReader::ReadMaskVoxels(vtkImageData* data)
{
  int dims[3] = {1, 1, 1};
  data->GetDimensions(dims);
  const int axis = vtkFITSReader::GetPlaneAxis(dims);
  const vtkIdType numberOfVoxels = data->GetNumberOfPoints();
  if (numberOfVoxels < 1)
    {
    return true;
    }
  const vtkIdType planeSize = numberOfVoxels / dims[axis];
  // some planes at a time: a mask is as large as its cube
  const int tilePlanes = this->GetNumberOfTilePlanes(axis);
  std::vector<int> block;
  int nullInt = 0;
  int anyNull = 0;
  for (int plane = 0; plane < dims[axis];)
    {
    const int planes = this->GetNumberOfBlockPlanes(plane, dims, tilePlanes);
    const vtkIdType first = planeSize * plane;
    const vtkIdType size = planeSize * planes;
    if (static_cast<vtkIdType>(block.size()) < size)
      {
      block.resize(size);
      }
    if (this->ReadCancelled ||
        this->ReadFITSPlanes(TINT, &nullInt, block.data(), dims, plane, planes, &anyNull))
      {
      return false;
      }
    const std::pair<std::vector<int>::const_iterator, std::vector<int>::const_iterator> range =
      std::minmax_element(block.cbegin(), block.cbegin() + size);
    const int type = vtkFITSReader::GetMaskScalarTypeForRange(*range.first, *range.second);
    vtkSmartPointer<vtkDataArray> voxels = data->GetPointData()->GetScalars();
    if (vtkDataArray::GetDataTypeSize(type) > voxels->GetDataTypeSize())
      {
      // larger labels than in the previous planes
      vtkSmartPointer<vtkDataArray> wider = vtkSmartPointer<vtkDataArray>::Take(vtkDataArray::CreateDataArray(type));
      wider->SetName(voxels->GetName());
      try
        {
        wider->SetNumberOfTuples(numberOfVoxels);
        }
      catch (const std::bad_alloc&)
        {
        // (the size of the array is checked)
        }
      if (wider->GetNumberOfTuples() != numberOfVoxels || !wider->GetVoidPointer(0))
        {
        vtkErrorMacro("vtkFITSReader::ReadMaskVoxels: not enough memory for " << numberOfVoxels << " voxels.");
        this->SetErrorCode(vtkFITSReader::NotEnoughMemoryError);
        return false;
        }
      if (first > 0)
        {
        wider->InsertTuples(0, first, 0, voxels);
        }
      data->GetPointData()->SetScalars(wider);
      voxels = wider;
      }
    void* output = voxels->GetVoidPointer(first);
    switch (voxels->GetDataType())
      {
      vtkTemplateMacro(std::transform(block.cbegin(), block.cbegin() + size, static_cast<VTK_TT*>(output),
                                      [](int label) { return static_cast<VTK_TT>(label); }));
      }
    plane += planes;
    this->SetVoxelsProgress(static_cast<double>(plane) / dims[axis]);
    }
  return true;
}

//----------------------------------------------------------------------------
int vtkFITSReader::GetMaskScalarTypeForRange(int minimum, int maximum)
{
  if (minimum >= VTK_UNSIGNED_CHAR_MIN && maximum <= VTK_UNSIGNED_CHAR_MAX)
    {
    return VTK_UNSIGNED_CHAR;
    }
  return minimum >= VTK_SHORT_MIN && maximum <= VTK_SHORT_MAX ? VTK_SHORT : VTK_INT;
}

//----------------------------------------------------------------------------
int vtkFITSReader::ReadFITSPlanes(int fitsType, void* nullValue, void* buffer, const int dimensions[3], int firstPlane,
                                  int numberOfPlanes, int* anyNull)
{
  const int planeAxis = vtkFITSReader::GetPlaneAxis(dimensions);
  if (!this->UseSubExtent)
    {
    const LONGLONG planeSize = planeAxis == 2 ? static_cast<LONGLONG>(dimensions[0]) * dimensions[1] :
                               (planeAxis == 1 ? dimensions[0] : 1);
    return fits_read_img(this->File->fptr, fitsType, planeSize * firstPlane + 1, planeSize * numberOfPlanes, nullValue,
                         buffer, anyNull, &this->ReadStatus);
    }
  // the sub-cube: first and last pixels (1-based) on each axis of the file
  int naxis = 0;
  if (fits_get_img_dim(this->File->fptr, &naxis, &this->ReadStatus))
    {
    return this->ReadStatus;
    }
  std::vector<long> firstPixel(std::max(naxis, 1), 1);
  std::vector<long> lastPixel(std::max(naxis, 1), 1);
  std::vector<long> increment(std::max(naxis, 1), 1);
  const int naxes = StringToInt(this->GetHeaderValue("SlicerAstro.NAXIS"));
  for (int axis = 0; axis < std::min(naxis, 3); axis++)
    {
    if (axis < naxes)
      {
      firstPixel[axis] = this->SubExtentOffset[axis] + 1;
      lastPixel[axis] = this->SubExtentOffset[axis] + dimensions[axis];
      if (axis == planeAxis)
        {
        firstPixel[axis] += firstPlane;
        lastPixel[axis] = firstPixel[axis] + numberOfPlanes - 1;
        }
      }
    }
  return fits_read_subset(this->File->fptr, fitsType, firstPixel.data(), lastPixel.data(), increment.data(), nullValue,
                          buffer, anyNull, &this->ReadStatus);
}

//----------------------------------------------------------------------------
int vtkFITSReader::GetImageHDUs(const char* fileName, vtkIntArray* numbers, vtkStringArray* names,
                                vtkStringArray* descriptions)
{
  return vtkFITSReader::FindImageHDUs(fileName, numbers, names, descriptions, -1, std::function<bool(double)>());
}

//----------------------------------------------------------------------------
int vtkFITSReader::FindImageHDUs(const char* fileName, vtkIntArray* numbers, vtkStringArray* names,
                                 vtkStringArray* descriptions, int lastHDU,
                                 const std::function<bool(double)>& progress, bool* complete)
{
  if (complete)
    {
    *complete = true;
    }
  if (numbers)
    {
    numbers->Reset();
    }
  if (names)
    {
    names->Reset();
    }
  if (descriptions)
    {
    descriptions->Reset();
    }
  if (!fileName || !*fileName)
    {
    return -1;
    }
  int count = 0;
  if (IsCompressedFileName(fileName))
    {
    const std::shared_ptr<const CompressedHeaders> headers = GetCompressedHeaders(fileName, lastHDU, progress);
    if (complete)
      {
      *complete = headers && headers->Complete;
      }
    if (!headers)
      {
      return -1;
      }
    for (size_t index = 0; index < headers->HDUs.size(); index++)
      {
      const CompressedHDU& hdu = headers->HDUs[index];
      if (!hdu.Image)
        {
        continue;
        }
      count++;
      if (numbers)
        {
        numbers->InsertNextValue(static_cast<int>(index) + 1);
        }
      if (names)
        {
        names->InsertNextValue(hdu.Name);
        }
      if (descriptions)
        {
        descriptions->InsertNextValue(hdu.Description);
        }
      }
    return count;
    }

  vtkAstroFITSLock lock;
  lock.Acquire();
  fitsfile* file = nullptr;
  int status = 0;
  if (fits_open_diskfile(&file, fileName, READONLY, &status))
    {
    fits_clear_errmsg();
    return -1;
    }
  int hdus = 0;
  fits_get_num_hdus(file, &hdus, &status);
  for (int hdu = 1; hdu <= hdus && status == 0; hdu++)
    {
    int hduType = ANY_HDU;
    if (fits_movabs_hdu(file, hdu, &hduType, &status))
      {
      break;
      }
    int naxis = 0;
    fits_get_img_dim(file, &naxis, &status);
    if (hduType != IMAGE_HDU || naxis <= 0)
      {
      status = 0;
      continue;
      }
    std::vector<LONGLONG> sizes(naxis, 0);
    fits_get_img_sizell(file, naxis, sizes.data(), &status);
    std::string dimensions;
    bool empty = false;
    for (int axis = 0; axis < naxis; axis++)
      {
      dimensions += (axis > 0 ? " x " : "") + std::to_string(sizes[axis]);
      empty = empty || sizes[axis] <= 0;
      }
    char value[FLEN_VALUE] = "";
    int keyStatus = 0;
    std::string name = hdu == 1 ? "PRIMARY" : "HDU " + std::to_string(hdu);
    if (!fits_read_key(file, TSTRING, "EXTNAME", value, nullptr, &keyStatus) && *value)
      {
      name = value;
      }
    keyStatus = 0;
    std::string unit;
    if (!fits_read_key(file, TSTRING, "BUNIT", value, nullptr, &keyStatus) && *value)
      {
      unit = value;
      }
    if (empty || status)
      {
      status = 0;
      continue;
      }
    count++;
    if (numbers)
      {
      numbers->InsertNextValue(hdu);
      }
    if (names)
      {
      names->InsertNextValue(name);
      }
    if (descriptions)
      {
      descriptions->InsertNextValue(dimensions + (unit.empty() ? std::string() : " · " + unit));
      }
    }
  status = 0;
  fits_close_file(file, &status);
  fits_clear_errmsg();
  return count;
}
