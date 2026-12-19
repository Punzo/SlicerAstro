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

#ifndef __qSlicerAstroVolumeReader_h
#define __qSlicerAstroVolumeReader_h

// SlicerQt includes
#include "qSlicerFileReader.h"

#include "qSlicerAstroVolumeModuleExport.h"

class qSlicerAstroVolumeReaderPrivate;
class vtkSlicerVolumesLogic;

/// \ingroup SlicerAstro_QtModules_AstroVolume
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_EXPORT qSlicerAstroVolumeReader
  : public qSlicerFileReader
{
  Q_OBJECT
public:
  typedef qSlicerFileReader Superclass;
  qSlicerAstroVolumeReader(QObject* parent = 0);
  qSlicerAstroVolumeReader(vtkSlicerVolumesLogic* logic, QObject* parent = 0);
  ~qSlicerAstroVolumeReader() override;

  /// Get Volumes logic
  vtkSlicerVolumesLogic* logic()const;

  /// Set Volumes logic
  void setLogic(vtkSlicerVolumesLogic* logic);

  /// Return the description
  QString description() const override;

  /// Return the type of file readed by the class
  IOFileType fileType() const override;

  /// Return the the accepted file extensions
  QStringList extensions() const override;

  /// Define and return the I/O options widget
  qSlicerIOOptions* options() const override;

  /// Pictures (PNG, JPEG, ...) are read too, but below the image reader of
  /// Slicer: SlicerAstro chooses this reader for them (open page, VO)
  double canLoadFileConfidence(const QString& file) const override;

  /// Pictures (PNG, JPEG, GIF, TIFF, BMP) are loaded as AstroVolumes: a 2D
  /// FITS image (float, the luminance of the colours; transparent: blank)
  /// written in the temporary folder, then read as the FITS files
  bool load(const IOProperties& properties) override;

  /// A picture file name (by its extension)
  static bool isPicture(const QString& fileName);
  /// The 2D FITS image of a picture (the file written, empty: the picture
  /// could not be read or the FITS file written; error: why)
  static QString pictureToFITS(const QString& picture, QString* error = nullptr);
protected:
  QScopedPointer<qSlicerAstroVolumeReaderPrivate> d_ptr;

private:
  Q_DECLARE_PRIVATE(qSlicerAstroVolumeReader);
  Q_DISABLE_COPY(qSlicerAstroVolumeReader);
};

#endif
