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

#include <array>
#include <vtkAstroFITSErrors.h>
#include <map>
#include <cstdlib>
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
  ss << num;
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
  remove(this->GetFileName());

  fits_create_file(&fptr, this->GetFileName(), &WriteStatus);

  switch (vtkType){
    case  VTK_DOUBLE:
      fits_create_imgll(fptr, DOUBLE_IMG, naxes, naxe.data(), &WriteStatus);
      break;
    case VTK_FLOAT:
      fits_create_imgll(fptr, FLOAT_IMG, naxes, naxe.data(), &WriteStatus);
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
        (!tmp.compare("BLANK")))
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

    std::string ts = ((ait->second).substr(0,1));
    if (!tmp.compare(0,5,"NAXIS"))
      {
      int ti = StringToInt((ait->second).c_str());;
      fits_update_key(fptr, TINT, tmp.c_str(), &ti, "", &WriteStatus);
      }
    else if (!(std::string::npos != ts.find_first_of("-1234567890"))
               || (!tmp.compare(0,4,"DATE")) || (!tmp.compare(0,8, "CELLSCAL"))
               || (!tmp.compare(0,8,"DATATYPE"))
               || (!tmp.compare(0,6,"SEGNAM")) || (!tmp.compare(0,6,"SEGCOL"))
               || (!tmp.compare(0,6,"SEGTRM")))
      {
      fits_update_key(fptr, TSTRING, tmp.c_str(), (char *) (ait->second).c_str(), "", &WriteStatus);
      }
    else
      {
      double td;
      td = StringToDouble((ait->second).c_str());
      fits_update_key(fptr, TDOUBLE, tmp.c_str(), &td, "", &WriteStatus);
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
      switch (vtkType)
        {
        case  VTK_DOUBLE:
          if(fits_write_img(fptr, TDOUBLE, 1, dim, buffer, &WriteStatus))
            {
            vtkErrorMacro(<< vtkAstroFITSErrorMessage(WriteStatus));
            vtkErrorMacro("Write: Error writing "<< this->GetFileName());
            this->WriteErrorOn();
            }
          break;
        case VTK_FLOAT:
          if(fits_write_img(fptr, TFLOAT, 1, dim, buffer, &WriteStatus))
            {
            vtkErrorMacro(<< vtkAstroFITSErrorMessage(WriteStatus));
            vtkErrorMacro("Write: Error writing "<< this->GetFileName());
            this->WriteErrorOn();
            }
          break;
        case VTK_SHORT:
          if(fits_write_img(fptr, TSHORT, 1, dim, buffer, &WriteStatus))
            {
            vtkErrorMacro(<< vtkAstroFITSErrorMessage(WriteStatus));
            vtkErrorMacro("Write: Error writing "<< this->GetFileName());
            this->WriteErrorOn();
            }
          break;
        case VTK_INT:
          if(fits_write_img(fptr, TINT, 1, dim, buffer, &WriteStatus))
            {
            vtkErrorMacro("Write: Error writing "<< this->GetFileName() << ": " << vtkAstroFITSErrorMessage(WriteStatus));
            this->WriteErrorOn();
            }
          break;
        }
      break;
    case VTK_ASCII:
     vtkErrorMacro("In 3DSlicer FITS table are not supported");
    break;
  }

  // Free the FITS struct
  if (fits_close_file(fptr, &WriteStatus))
    {
    vtkErrorMacro("Write: Error closing " << this->GetFileName() << ": " << vtkAstroFITSErrorMessage(WriteStatus));
    this->WriteErrorOn();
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

