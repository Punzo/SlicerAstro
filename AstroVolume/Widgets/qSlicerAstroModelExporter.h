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

#ifndef __qSlicerAstroModelExporter_h
#define __qSlicerAstroModelExporter_h

// Qt includes
#include <QObject>
#include <QString>

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class vtkMRMLNode;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// The segments of a mask as surfaces for other 3D programs: a GLB file (glTF
/// 2.0, one file with the colours), or an OBJ file with its MTL file of the
/// colours. Each segment is an object with its name, colour and opacity.
///
/// The surfaces are the ones shown in the 3D views if the mask has them; the
/// others are made as Slicer does, with the smoothing of the mask. All the work
/// is done in the background (qSlicerAstroBackgroundRunner).
///
/// The axes of these programs: x to the right (west), y up (north), z to the
/// viewer. Seen from the front a mask is as in the 3D views of SlicerAstro.
/// One voxel of the grid of the cube has the size that it has in the 3D views;
/// the unit is the metre in a GLB file (1000 voxels of 1 mm: 1 m), the
/// millimetre in an OBJ file.
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroModelExporter : public QObject
{
  Q_OBJECT
  /// "glb" or "obj"
  Q_PROPERTY(QString format READ format WRITE setFormat)
  /// Only the segments shown in the 3D views
  Q_PROPERTY(bool visibleOnly READ isVisibleOnly WRITE setVisibleOnly)

public:
  typedef QObject Superclass;
  explicit qSlicerAstroModelExporter(QObject* parent = nullptr);
  ~qSlicerAstroModelExporter() override;

  QString format() const;
  bool isVisibleOnly() const;

  /// Number of segments that would be exported
  Q_INVOKABLE int numberOfSegments(vtkMRMLNode* segmentationNode) const;
  /// Export a mask in the folder of the figures. Returns the path of the file
  /// (empty: not written, failed() has the reason, none if it was cancelled)
  Q_INVOKABLE QString exportMask(vtkMRMLNode* segmentationNode);

public slots:
  void setFormat(const QString& format);
  void setVisibleOnly(bool visibleOnly);

signals:
  void finished(const QString& path);
  void failed(const QString& reason);

private:
  Q_DISABLE_COPY(qSlicerAstroModelExporter);
  QString Format{"glb"};
  bool VisibleOnly{true};
};

#endif
