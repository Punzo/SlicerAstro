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

  This file was originally developed by Davide Punzo, punzodavide@hotmail.it.

==============================================================================*/


#ifndef __qSlicerAstroPackageReader_h
#define __qSlicerAstroPackageReader_h

// Slicer includes
#include "qSlicerFileReader.h"

#include "qSlicerAstroVolumeModuleExport.h"

/// \ingroup SlicerAstro_QtModules_AstroVolume
/// Packages (tar, zip) in the Add data dialog of Slicer and dropped files:
/// unpacked next to them, then the user chooses the files to load
/// (qSlicerAstroPackagePage, in place of the views). Nothing is loaded by
/// the reader itself.
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_EXPORT qSlicerAstroPackageReader : public qSlicerFileReader
{
  Q_OBJECT
public:
  typedef qSlicerFileReader Superclass;
  explicit qSlicerAstroPackageReader(QObject* parent = nullptr);
  ~qSlicerAstroPackageReader() override;

  QString description() const override;
  IOFileType fileType() const override;
  QStringList extensions() const override;
  /// Above Slicer's scene reader for the zip files that are not scenes
  /// (no .mrml file in them), which it reads too
  double canLoadFileConfidence(const QString& file) const override;
  bool load(const IOProperties& properties) override;

private:
  Q_DISABLE_COPY(qSlicerAstroPackageReader);
};

#endif
