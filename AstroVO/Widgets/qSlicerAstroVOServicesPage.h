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

#ifndef __qSlicerAstroVOServicesPage_h
#define __qSlicerAstroVOServicesPage_h

// Qt includes
#include <QWidget>

#include "qSlicerAstroVOModuleWidgetsExport.h"

class qSlicerAstroVODatabase;
class qSlicerAstroVOJobManager;
class qSlicerAstroVOServicesPagePrivate;

/// \ingroup SlicerAstro_QtModules_AstroVO_Widgets
/// The archives of the sky browser, a page of the browser (no dialog): the
/// list of the services (state of their last answer, searched or not) and
/// the editor of the service chosen: all its information, Test (does it
/// answer: an ObsCore query, the list of a MocServer), Save (kept in the
/// settings of the application), Reset (a service of SlicerAstro back to its
/// description), Remove (a service added), Add; the archives of the IVOA
/// registry (RegTAP: TAP services with an ObsCore table), found by keywords
/// and waveband and added to the list, in place of the editor.
class Q_SLICERASTRO_QTMODULES_ASTROVO_WIDGETS_EXPORT qSlicerAstroVOServicesPage : public QWidget
{
  Q_OBJECT

public:
  explicit qSlicerAstroVOServicesPage(QWidget* parent = nullptr);
  ~qSlicerAstroVOServicesPage() override;

  void setDatabase(qSlicerAstroVODatabase* database);
  void setJobManager(qSlicerAstroVOJobManager* jobs);

  /// The service shown in the editor (-1: none, 0: a new one)
  Q_INVOKABLE int currentService() const;
  Q_INVOKABLE void selectService(int id);
  /// A new service in the editor (saved with Save)
  Q_INVOKABLE void addService();
  /// The editor has changes not saved
  Q_INVOKABLE bool hasChanges() const;
  /// Save the editor (false with the reason in the message of the page)
  Q_INVOKABLE bool save();
  /// Test the service of the editor (with its values not saved yet); the id
  /// of the job
  Q_INVOKABLE int test();

  /// The registry in place of the editor (false: the editor again)
  Q_INVOKABLE void showRegistry(bool show = true);
  Q_INVOKABLE bool isRegistryShown() const;
  /// Search the registry (keywords in the title, description or name; a
  /// waveband: radio, millimeter, infrared, optical...); the id of the job
  Q_INVOKABLE int findInRegistry(const QString& keywords = QString(), const QString& waveband = QString());
  /// The archives found (maps: ivoid, name, title, description, url,
  /// wavebands, known)
  Q_INVOKABLE QVariantList registryResults() const;
  /// Add an archive found to the list (enabled); its id, -1 on error
  Q_INVOKABLE int addFromRegistry(int row);

public slots:
  /// The list read again from the database
  void refresh();

signals:
  /// "Back to the results"
  void closeRequested();

protected:
  QScopedPointer<qSlicerAstroVOServicesPagePrivate> d_ptr;

private:
  Q_DECLARE_PRIVATE(qSlicerAstroVOServicesPage);
  Q_DISABLE_COPY(qSlicerAstroVOServicesPage);
};

#endif
