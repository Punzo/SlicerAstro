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

// Qt includes
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QtEndian>

// MRML includes
#include <vtkMRMLSegmentationDisplayNode.h>
#include <vtkMRMLSegmentationNode.h>
#include <vtkMRMLTransformNode.h>

// SegmentationCore includes
#include <vtkOrientedImageData.h>
#include <vtkSegment.h>
#include <vtkSegmentation.h>
#include <vtkSegmentationConverter.h>

// VTK includes
#include <vtkCellArray.h>
#include <vtkDataArray.h>
#include <vtkGeneralTransform.h>
#include <vtkMath.h>
#include <vtkMatrix4x4.h>
#include <vtkNew.h>
#include <vtkPointData.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataNormals.h>
#include <vtkSmartPointer.h>
#include <vtkTransformPolyDataFilter.h>
#include <vtkTriangleFilter.h>

// STD includes
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <vector>

#include "qSlicerAstroBackgroundRunner.h"
#include "qSlicerAstroFigureMaker.h"
#include "qSlicerAstroModelExporter.h"

namespace
{
//-----------------------------------------------------------------------------
/// A segment with the data that its surface is made of
struct Part
{
  QString Name;
  double Color[3]{0.5, 0.5, 0.5};
  double Opacity{1.};
  /// The surface, or the labelmap and the label of the segment
  vtkSmartPointer<vtkPolyData> Surface;
  vtkSmartPointer<vtkOrientedImageData> Labelmap;
  double Label{1.};
  /// Voxels with this label
  std::array<int, 6> Extent{{0, -1, 0, -1, 0, -1}};
};

/// Triangles with a normal for each point, with the axes of the 3D programs
struct Mesh
{
  std::vector<float> Points;
  std::vector<float> Normals;
  std::vector<quint32> Triangles;
};

//-----------------------------------------------------------------------------
/// The boxes of all the labels of a labelmap, read once (segments share it)
template <typename T>
void FindExtents(const T* values, const int extent[6], std::map<double, std::array<int, 6>>& extents,
                 const std::atomic<bool>& cancelled)
{
  const vtkIdType width = extent[1] - extent[0] + 1;
  for (int k = extent[4]; k <= extent[5] && !cancelled; k++)
    {
    for (int j = extent[2]; j <= extent[3]; j++, values += width)
      {
      for (vtkIdType begin = 0; begin < width;)
        {
        const T value = values[begin];
        vtkIdType end = begin + 1;
        while (end < width && values[end] == value)
          {
          end++;
          }
        if (value != 0)
          {
          const int first = extent[0] + static_cast<int>(begin), last = extent[0] + static_cast<int>(end) - 1;
          const auto [found, added] = extents.insert({static_cast<double>(value), {{first, last, j, j, k, k}}});
          if (!added)
            {
            std::array<int, 6>& box = found->second;
            box = {{std::min(box[0], first), std::max(box[1], last), std::min(box[2], j), std::max(box[3], j),
                    box[4], k}};
            }
          }
        begin = end;
        }
      }
    }
}

//-----------------------------------------------------------------------------
template <typename T>
void CopyLabel(const T* values, const int from[6], double label, unsigned char* mask, const int box[6])
{
  const vtkIdType rowSize = from[1] - from[0] + 1;
  const vtkIdType sliceSize = rowSize * (from[3] - from[2] + 1);
  for (int k = box[4]; k <= box[5]; k++)
    {
    for (int j = box[2]; j <= box[3]; j++)
      {
      const T* row = values + (k - from[4]) * sliceSize + (j - from[2]) * rowSize - from[0];
      for (int i = box[0]; i <= box[1]; i++)
        {
        *mask++ = static_cast<double>(row[i]) == label ? 1 : 0;
        }
      }
    }
}

//-----------------------------------------------------------------------------
/// The surface that Slicer makes for a segment, from a labelmap with only its
/// voxels: the time does not depend on the size of the cube
vtkSmartPointer<vtkPolyData> MakeSurface(const Part& part, const std::string& conversionParameters)
{
  vtkNew<vtkOrientedImageData> labelmap;
  labelmap->SetExtent(const_cast<int*>(part.Extent.data()));
  labelmap->AllocateScalars(VTK_UNSIGNED_CHAR, 1);
  vtkNew<vtkMatrix4x4> imageToWorld;
  part.Labelmap->GetImageToWorldMatrix(imageToWorld);
  labelmap->SetGeometryFromImageToWorldMatrix(imageToWorld);
  unsigned char* mask = static_cast<unsigned char*>(labelmap->GetScalarPointer());
  switch (part.Labelmap->GetScalarType())
    {
    vtkTemplateMacro(CopyLabel(static_cast<const VTK_TT*>(part.Labelmap->GetScalarPointer()),
                               part.Labelmap->GetExtent(), part.Label, mask, part.Extent.data()));
    }
  const std::string labelmapName = vtkSegmentationConverter::GetBinaryLabelmapRepresentationName();
  const std::string surfaceName = vtkSegmentationConverter::GetClosedSurfaceRepresentationName();
  vtkNew<vtkSegment> segment;
  segment->SetLabelValue(1);
  segment->AddRepresentation(labelmapName, labelmap);
  vtkNew<vtkSegmentation> segmentation;
  segmentation->SetSourceRepresentationName(labelmapName);
  segmentation->DeserializeConversionParameters(conversionParameters);
  segmentation->AddSegment(segment, "segment");
  if (!segmentation->CreateRepresentation(surfaceName))
    {
    return nullptr;
    }
  return vtkPolyData::SafeDownCast(segment->GetRepresentation(surfaceName));
}

//-----------------------------------------------------------------------------
Mesh MakeMesh(vtkPolyData* surface, vtkMatrix4x4* toWorld, double unit)
{
  vtkNew<vtkTriangleFilter> triangles;
  triangles->SetInputData(surface);
  triangles->PassLinesOff();
  triangles->PassVertsOff();
  triangles->Update();
  vtkSmartPointer<vtkPolyData> data = triangles->GetOutput();
  if (!data->GetPointData()->GetNormals())
    {
    vtkNew<vtkPolyDataNormals> normals;
    normals->SetInputData(data);
    normals->SplittingOff();
    normals->Update();
    data = normals->GetOutput();
    }
  Mesh mesh;
  const vtkIdType numberOfPoints = data->GetNumberOfPoints();
  mesh.Points.reserve(3 * static_cast<std::size_t>(numberOfPoints));
  mesh.Normals.reserve(3 * static_cast<std::size_t>(numberOfPoints));
  vtkDataArray* normals = data->GetPointData()->GetNormals();
  // (the normals stay perpendicular with any transform)
  double normalMatrix[3][3];
  for (int row = 0; row < 3; row++)
    {
    for (int column = 0; column < 3; column++)
      {
      normalMatrix[row][column] = toWorld->GetElement(row, column);
      }
    }
  const bool mirrored = vtkMath::Determinant3x3(normalMatrix) < 0.;
  vtkMath::Invert3x3(normalMatrix, normalMatrix);
  vtkMath::Transpose3x3(normalMatrix, normalMatrix);
  for (vtkIdType index = 0; index < numberOfPoints; index++)
    {
    double point[4] = {0., 0., 0., 1.};
    data->GetPoint(index, point);
    toWorld->MultiplyPoint(point, point);
    // seen from the front as in the 3D views of SlicerAstro (the camera at the
    // anterior side, east at the left): x, y, z of the 3D programs are left,
    // superior, anterior
    mesh.Points.push_back(static_cast<float>(-unit * point[0]));
    mesh.Points.push_back(static_cast<float>(unit * point[2]));
    mesh.Points.push_back(static_cast<float>(unit * point[1]));
    double normal[3] = {0., 0., 1.};
    if (normals)
      {
      normals->GetTuple(index, normal);
      vtkMath::Multiply3x3(normalMatrix, normal, normal);
      }
    // (glTF: the length must be 1)
    if (!(vtkMath::Normalize(normal) > 0.))
      {
      normal[2] = 1.;
      }
    mesh.Normals.push_back(static_cast<float>(-normal[0]));
    mesh.Normals.push_back(static_cast<float>(normal[2]));
    mesh.Normals.push_back(static_cast<float>(normal[1]));
    }
  vtkCellArray* cells = data->GetPolys();
  mesh.Triangles.reserve(3 * static_cast<std::size_t>(cells->GetNumberOfCells()));
  vtkIdType size = 0;
  const vtkIdType* points = nullptr;
  for (cells->InitTraversal(); cells->GetNextCell(size, points);)
    {
    if (size == 3)
      {
      mesh.Triangles.push_back(static_cast<quint32>(points[0]));
      mesh.Triangles.push_back(static_cast<quint32>(points[mirrored ? 2 : 1]));
      mesh.Triangles.push_back(static_cast<quint32>(points[mirrored ? 1 : 2]));
      }
    }
  return mesh;
}

//-----------------------------------------------------------------------------
/// The colours of the materials of glTF are linear
double Linear(double value)
{
  return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
}

//-----------------------------------------------------------------------------
template <typename T>
bool WriteLittleEndian(QIODevice& file, const std::vector<T>& values)
{
  // (all the values have 4 bytes)
  static_assert(sizeof(T) == 4, "4 bytes");
#if Q_BYTE_ORDER == Q_BIG_ENDIAN
  std::vector<T> swapped(values.size());
  qToLittleEndian<quint32>(values.data(), static_cast<qsizetype>(values.size()), swapped.data());
  const char* bytes = reinterpret_cast<const char*>(swapped.data());
#else
  const char* bytes = reinterpret_cast<const char*>(values.data());
#endif
  const qint64 size = static_cast<qint64>(4 * values.size());
  return file.write(bytes, size) == size;
}

//-----------------------------------------------------------------------------
bool WriteNumber(QIODevice& file, quint32 number)
{
  return WriteLittleEndian(file, std::vector<quint32>{number});
}

//-----------------------------------------------------------------------------
/// glTF 2.0, binary: https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html
QString WriteGLB(const QString& path, const QString& name, const std::vector<Part>& parts,
                 const std::vector<Mesh>& meshes, const std::atomic<bool>& cancelled)
{
  QJsonArray nodes, meshArray, materials, accessors, views, children;
  qint64 offset = 0;
  const auto addView = [&views, &offset](qint64 size, int target)
    {
    views.append(QJsonObject{{"buffer", 0}, {"byteOffset", offset}, {"byteLength", size}, {"target", target}});
    offset += size;
    return static_cast<int>(views.size()) - 1;
    };
  const int floatType = 5126, unsignedIntType = 5125, arrayBuffer = 34962, elementArrayBuffer = 34963;
  for (std::size_t index = 0; index < parts.size(); index++)
    {
    const Part& part = parts[index];
    const Mesh& mesh = meshes[index];
    if (mesh.Triangles.empty())
      {
      continue;
      }
    double low[3], high[3];
    std::fill(low, low + 3, std::numeric_limits<double>::max());
    std::fill(high, high + 3, std::numeric_limits<double>::lowest());
    for (std::size_t value = 0; value < mesh.Points.size(); value++)
      {
      low[value % 3] = std::min(low[value % 3], static_cast<double>(mesh.Points[value]));
      high[value % 3] = std::max(high[value % 3], static_cast<double>(mesh.Points[value]));
      }
    const qint64 count = static_cast<qint64>(mesh.Points.size() / 3);
    const int first = static_cast<int>(accessors.size());
    accessors.append(QJsonObject{{"bufferView", addView(12 * count, arrayBuffer)}, {"componentType", floatType},
      {"count", count}, {"type", "VEC3"}, {"min", QJsonArray{low[0], low[1], low[2]}},
      {"max", QJsonArray{high[0], high[1], high[2]}}});
    accessors.append(QJsonObject{{"bufferView", addView(12 * count, arrayBuffer)}, {"componentType", floatType},
      {"count", count}, {"type", "VEC3"}});
    const qint64 triangles = static_cast<qint64>(mesh.Triangles.size());
    accessors.append(QJsonObject{{"bufferView", addView(4 * triangles, elementArrayBuffer)},
      {"componentType", unsignedIntType}, {"count", triangles}, {"type", "SCALAR"}});
    QJsonObject material{{"name", part.Name}, {"doubleSided", true}, {"pbrMetallicRoughness", QJsonObject{
      {"baseColorFactor", QJsonArray{Linear(part.Color[0]), Linear(part.Color[1]), Linear(part.Color[2]),
                                     part.Opacity}}, {"metallicFactor", 0.}, {"roughnessFactor", 0.6}}}};
    if (part.Opacity < 1.)
      {
      material.insert("alphaMode", "BLEND");
      }
    materials.append(material);
    meshArray.append(QJsonObject{{"name", part.Name}, {"primitives", QJsonArray{QJsonObject{
      {"attributes", QJsonObject{{"POSITION", first}, {"NORMAL", first + 1}}}, {"indices", first + 2},
      {"material", static_cast<int>(materials.size()) - 1}, {"mode", 4}}}}});
    children.append(static_cast<int>(nodes.size()));
    nodes.append(QJsonObject{{"name", part.Name}, {"mesh", static_cast<int>(meshArray.size()) - 1}});
    }
  nodes.append(QJsonObject{{"name", name}, {"children", children}});
  const QJsonObject document{{"asset", QJsonObject{{"version", "2.0"}, {"generator", "SlicerAstro"}}},
    {"scene", 0}, {"scenes", QJsonArray{QJsonObject{{"nodes", QJsonArray{static_cast<int>(nodes.size()) - 1}}}}},
    {"nodes", nodes}, {"meshes", meshArray}, {"materials", materials}, {"accessors", accessors},
    {"bufferViews", views}, {"buffers", QJsonArray{QJsonObject{{"byteLength", offset}}}}};
  QByteArray json = QJsonDocument(document).toJson(QJsonDocument::Compact);
  json.append(QByteArray((4 - json.size() % 4) % 4, ' '));
  const qint64 total = 12 + 8 + json.size() + 8 + offset;
  if (total > std::numeric_limits<quint32>::max())
    {
    return qSlicerAstroModelExporter::tr("The surfaces need more than the 4 GB of a GLB file: hide some segments, or "
                                         "use OBJ.");
    }

  QSaveFile file(path);
  bool written = file.open(QIODevice::WriteOnly) && WriteNumber(file, 0x46546C67) && WriteNumber(file, 2) &&
    WriteNumber(file, static_cast<quint32>(total)) && WriteNumber(file, static_cast<quint32>(json.size())) &&
    WriteNumber(file, 0x4E4F534A) && file.write(json) == json.size() &&
    WriteNumber(file, static_cast<quint32>(offset)) && WriteNumber(file, 0x004E4942);
  for (std::size_t index = 0; index < meshes.size() && written && !cancelled; index++)
    {
    if (!meshes[index].Triangles.empty())
      {
      written = WriteLittleEndian(file, meshes[index].Points) && WriteLittleEndian(file, meshes[index].Normals) &&
        WriteLittleEndian(file, meshes[index].Triangles);
      }
    }
  if (cancelled)
    {
    return QString();
    }
  return written && file.commit() ? QString() : file.errorString();
}

//-----------------------------------------------------------------------------
/// OBJ (Wavefront) with the colours in an MTL file beside it
QString WriteOBJ(const QString& path, const std::vector<Part>& parts, const std::vector<Mesh>& meshes,
                 const std::atomic<bool>& cancelled)
{
  const QFileInfo info(path);
  const QString materialPath = info.dir().filePath(info.completeBaseName() + ".mtl");
  QSaveFile materials(materialPath);
  QSaveFile file(path);
  if (!materials.open(QIODevice::WriteOnly))
    {
    return materials.errorString();
    }
  if (!file.open(QIODevice::WriteOnly))
    {
    return file.errorString();
    }
  bool written = materials.write("# SlicerAstro\n") > 0 && file.write("# SlicerAstro\n# x: right (west), y: up "
    "(north), z: to the viewer; millimetres\nmtllib " + QFileInfo(materialPath).fileName().toUtf8() + "\n") > 0;
  // (names without spaces, each one once: many programs need it)
  QSet<QString> names;
  std::size_t firstPoint = 1;
  for (std::size_t index = 0; index < parts.size() && written && !cancelled; index++)
    {
    const Part& part = parts[index];
    const Mesh& mesh = meshes[index];
    if (mesh.Triangles.empty())
      {
      continue;
      }
    QString name = part.Name.simplified().replace(' ', '_');
    name = name.isEmpty() ? QString("segment") : name;
    const QString base = name;
    for (int number = 2; names.contains(name); number++)
      {
      name = base + "_" + QString::number(number);
      }
    names.insert(name);
    char line[256];
    snprintf(line, sizeof(line), "Kd %.4f %.4f %.4f\nKa 0 0 0\nKs 0.1 0.1 0.1\nNs 20\nd %.4f\nillum 2\n",
             part.Color[0], part.Color[1], part.Color[2], part.Opacity);
    written = materials.write("newmtl " + name.toUtf8() + "\n" + line) > 0 &&
      file.write("o " + name.toUtf8() + "\nusemtl " + name.toUtf8() + "\n") > 0;
    QByteArray text;
    const int blockSize = 1 << 20;
    const auto add = [&](const char* added, int size, bool last = false)
      {
      text.append(added, size);
      if (text.size() > blockSize || last)
        {
        written = written && !cancelled && file.write(text) == text.size();
        text.clear();
        }
      };
    for (std::size_t value = 0; value < mesh.Points.size(); value += 3)
      {
      add(line, snprintf(line, sizeof(line), "v %.6g %.6g %.6g\n", mesh.Points[value], mesh.Points[value + 1],
                         mesh.Points[value + 2]));
      }
    for (std::size_t value = 0; value < mesh.Normals.size(); value += 3)
      {
      add(line, snprintf(line, sizeof(line), "vn %.4f %.4f %.4f\n", mesh.Normals[value], mesh.Normals[value + 1],
                         mesh.Normals[value + 2]));
      }
    for (std::size_t value = 0; value < mesh.Triangles.size(); value += 3)
      {
      const std::size_t a = firstPoint + mesh.Triangles[value], b = firstPoint + mesh.Triangles[value + 1],
        c = firstPoint + mesh.Triangles[value + 2];
      add(line, snprintf(line, sizeof(line), "f %zu//%zu %zu//%zu %zu//%zu\n", a, a, b, b, c, c));
      }
    add("", 0, true);
    firstPoint += mesh.Points.size() / 3;
    }
  if (cancelled)
    {
    return QString();
    }
  if (!written)
    {
    return file.error() != QFileDevice::NoError ? file.errorString() : materials.errorString();
    }
  if (!materials.commit())
    {
    return materials.errorString();
    }
  if (!file.commit())
    {
    QFile::remove(materialPath);
    return file.errorString();
    }
  return QString();
}

//-----------------------------------------------------------------------------
/// The segments of a mask that are exported, in their order
std::vector<std::string> ExportedSegments(vtkMRMLSegmentationNode* node, bool visibleOnly)
{
  std::vector<std::string> ids, exported;
  if (!node || !node->GetSegmentation())
    {
    return exported;
    }
  node->GetSegmentation()->GetSegmentIDs(ids);
  vtkMRMLSegmentationDisplayNode* display = vtkMRMLSegmentationDisplayNode::SafeDownCast(node->GetDisplayNode());
  const bool shown = !display || (display->GetVisibility() && display->GetVisibility3D());
  for (const std::string& id : ids)
    {
    if (!visibleOnly || (shown && (!display || (display->GetSegmentVisibility(id) &&
                                                display->GetSegmentVisibility3D(id)))))
      {
      exported.push_back(id);
      }
    }
  return exported;
}
}

//-----------------------------------------------------------------------------
qSlicerAstroModelExporter::qSlicerAstroModelExporter(QObject* parent)
  : Superclass(parent)
{
}

//-----------------------------------------------------------------------------
qSlicerAstroModelExporter::~qSlicerAstroModelExporter() = default;

//-----------------------------------------------------------------------------
QString qSlicerAstroModelExporter::format() const
{
  return this->Format;
}

//-----------------------------------------------------------------------------
void qSlicerAstroModelExporter::setFormat(const QString& format)
{
  this->Format = format == "obj" ? "obj" : "glb";
}

//-----------------------------------------------------------------------------
bool qSlicerAstroModelExporter::isVisibleOnly() const
{
  return this->VisibleOnly;
}

//-----------------------------------------------------------------------------
void qSlicerAstroModelExporter::setVisibleOnly(bool visibleOnly)
{
  this->VisibleOnly = visibleOnly;
}

//-----------------------------------------------------------------------------
int qSlicerAstroModelExporter::numberOfSegments(vtkMRMLNode* segmentationNode) const
{
  return static_cast<int>(ExportedSegments(vtkMRMLSegmentationNode::SafeDownCast(segmentationNode),
                                           this->VisibleOnly).size());
}

//-----------------------------------------------------------------------------
QString qSlicerAstroModelExporter::exportMask(vtkMRMLNode* segmentationNode)
{
  vtkMRMLSegmentationNode* node = vtkMRMLSegmentationNode::SafeDownCast(segmentationNode);
  const std::vector<std::string> ids = ExportedSegments(node, this->VisibleOnly);
  if (ids.empty())
    {
    emit this->failed(node && !ExportedSegments(node, false).empty() ? tr("The mask or all its segments are hidden.") :
                                                                       tr("The mask has no segments."));
    return QString();
    }
  vtkSegmentation* segmentation = node->GetSegmentation();
  vtkMRMLSegmentationDisplayNode* display = vtkMRMLSegmentationDisplayNode::SafeDownCast(node->GetDisplayNode());
  const std::string labelmapName = vtkSegmentationConverter::GetBinaryLabelmapRepresentationName();
  const std::string surfaceName = vtkSegmentationConverter::GetClosedSurfaceRepresentationName();
  std::vector<Part> parts;
  for (const std::string& id : ids)
    {
    vtkSegment* segment = segmentation->GetSegment(id);
    Part part;
    part.Name = QString::fromUtf8(segment->GetName() ? segment->GetName() : id.c_str());
    segment->GetColor(part.Color);
    if (display)
      {
      part.Opacity = std::max(0., std::min(1., display->GetSegmentOpacity3D(id) * display->GetOpacity3D() *
                                               display->GetOpacity()));
      }
    part.Surface = vtkPolyData::SafeDownCast(segment->GetRepresentation(surfaceName));
    part.Labelmap = vtkOrientedImageData::SafeDownCast(segment->GetRepresentation(labelmapName));
    part.Label = segment->GetLabelValue();
    parts.push_back(part);
    }
  vtkNew<vtkMatrix4x4> toWorld;
  // (a transform that is not a matrix: applied to the points)
  vtkNew<vtkGeneralTransform> generalToWorld;
  vtkMRMLTransformNode* transformNode = node->GetParentTransformNode();
  const bool linear = !transformNode || transformNode->IsTransformToWorldLinear();
  if (transformNode && linear)
    {
    transformNode->GetMatrixTransformToWorld(toWorld);
    }
  else if (transformNode)
    {
    transformNode->GetTransformToWorld(generalToWorld);
    }
  const std::string parameters = segmentation->SerializeAllConversionParameters();

  qSlicerAstroFigureMaker maker;
  const QString maskName = QString::fromUtf8(node->GetName() ? node->GetName() : "mask");
  const QString fileName = qSlicerAstroFigureMaker::fileName(maskName);
  const QString path = maker.newPath(fileName.isEmpty() ? QString("mask") : fileName, this->Format,
    this->Format == "obj" ? QStringList({"mtl"}) : QStringList());
  if (path.isEmpty())
    {
    emit this->failed(tr("The folder of the figures cannot be created: %1")
      .arg(QDir::toNativeSeparators(maker.directory())));
    return QString();
    }

  std::atomic<int> progress{0};
  std::atomic<bool> cancelled{false};
  QString error;
  bool empty = true;
  const bool glb = this->Format == "glb";
  // (the input is blocked meanwhile, but Cancel: the mask is not copied)
  qSlicerAstroBackgroundRunner::run(nullptr, tr("Exporting the mask"), [&]()
    {
    std::map<vtkOrientedImageData*, std::map<double, std::array<int, 6>>> extents;
    std::vector<Mesh> meshes(parts.size());
    for (std::size_t index = 0; index < parts.size() && !cancelled; index++)
      {
      Part& part = parts[index];
      if (!part.Surface && part.Labelmap && part.Labelmap->GetScalarPointer())
        {
        if (!extents.count(part.Labelmap))
          {
          std::map<double, std::array<int, 6>>& boxes = extents[part.Labelmap];
          switch (part.Labelmap->GetScalarType())
            {
            vtkTemplateMacro(FindExtents(static_cast<const VTK_TT*>(part.Labelmap->GetScalarPointer()),
                                         part.Labelmap->GetExtent(), boxes, cancelled));
            }
          }
        const auto box = extents[part.Labelmap].find(part.Label);
        if (box != extents[part.Labelmap].end())
          {
          part.Extent = box->second;
          part.Surface = MakeSurface(part, parameters);
          }
        }
      if (part.Surface && part.Surface->GetNumberOfPoints() > 0)
        {
        if (!linear)
          {
          vtkNew<vtkTransformPolyDataFilter> filter;
          filter->SetInputData(part.Surface);
          filter->SetTransform(generalToWorld);
          filter->Update();
          part.Surface = filter->GetOutput();
          }
        meshes[index] = MakeMesh(part.Surface, toWorld, glb ? 0.001 : 1.);
        empty = empty && meshes[index].Triangles.empty();
        }
      progress = static_cast<int>(90. * (index + 1) / parts.size());
      }
    if (!cancelled && !empty)
      {
      error = glb ? WriteGLB(path, maskName, parts, meshes, cancelled) : WriteOBJ(path, parts, meshes, cancelled);
      progress = 100;
      }
    }, [&progress]()
    {
    return progress.load();
    }, [&cancelled]()
    {
    cancelled = true;
    });
  // (Cancel after the end: the file is there)
  if (cancelled && !QFileInfo::exists(path))
    {
    return QString();
    }
  if (empty || !error.isEmpty())
    {
    emit this->failed(empty ? tr("The segments are empty.") : tr("The mask cannot be written: %1").arg(error));
    return QString();
    }
  emit this->finished(path);
  return path;
}
