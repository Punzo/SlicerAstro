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
#include <QFile>
#include <QFileInfo>

// Slicer includes
#include <vtkMRMLMessageCollection.h>

// STD includes
#include <algorithm>

// VTK includes
#include <vtkCommand.h>

// SlicerAstro includes
#include "qSlicerAstroPackageReader.h"
#include <qSlicerAstroOpenPage.h>
#include <qSlicerAstroPage.h>

//-----------------------------------------------------------------------------
qSlicerAstroPackageReader::qSlicerAstroPackageReader(QObject* parent)
  : Superclass(parent)
{
}

//-----------------------------------------------------------------------------
qSlicerAstroPackageReader::~qSlicerAstroPackageReader() = default;

//-----------------------------------------------------------------------------
QString qSlicerAstroPackageReader::description() const
{
  return tr("Package (SlicerAstro)");
}

//-----------------------------------------------------------------------------
qSlicerIO::IOFileType qSlicerAstroPackageReader::fileType() const
{
  return QString("AstroPackageFile");
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroPackageReader::extensions() const
{
  return QStringList() << "Package (*.tar *.tgz *.tar.gz *.tar.bz2 *.tar.xz *.txz *.zip)";
}

//-----------------------------------------------------------------------------
double qSlicerAstroPackageReader::canLoadFileConfidence(const QString& file) const
{
  const double confidence = this->Superclass::canLoadFileConfidence(file);
  if (confidence <= 0. || !file.toLower().endsWith(".zip"))
    {
    return confidence;
    }
  // the names of the files of a zip are in its central directory, at its end
  QFile zip(file);
  if (!zip.open(QIODevice::ReadOnly))
    {
    return confidence;
    }
  const qint64 tail = 8 * 1024 * 1024;
  zip.seek(std::max<qint64>(0, zip.size() - tail));
  const bool scene = zip.read(tail).toLower().contains(".mrml");
  return scene ? 0. : 0.6;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroPackageReader::load(const IOProperties& properties)
{
  const QString fileName = properties.value("fileName").toString();
  this->setLoadedNodes(QStringList());
  QStringList messages;
  QStringList packages;
  QStringList files;
  qSlicerAstroOpenPage::loadFiles(QStringList() << fileName, &messages, &packages, &files);
  if (files.isEmpty())
    {
    const QString message = messages.isEmpty() ? tr("%1: no files in the package.").arg(QFileInfo(fileName).fileName()) :
                                                 messages.join("\n");
    this->userMessages()->AddMessage(vtkCommand::ErrorEvent, message.toStdString());
    return false;
    }
  // the user chooses the files to load (a page, after the Add data dialog)
  qSlicerAstroOpenPage::askPackageFiles(packages, files, messages);
  return true;
}
