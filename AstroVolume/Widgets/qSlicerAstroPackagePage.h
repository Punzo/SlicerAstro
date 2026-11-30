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


#ifndef __qSlicerAstroPackagePage_h
#define __qSlicerAstroPackagePage_h

#include "qSlicerAstroPage.h"

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class qSlicerAstroPackagePagePrivate;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// The files of unpacked packages (tar) to import into the scene, a page in
/// place of the views (no dialog): the files SlicerAstro opens, with their
/// kind and size, ticked or not; the user chooses, the others stay in the
/// folder of the package. By default the page loads the files chosen (in
/// the order of the open page); setLoadsFiles(false): it only emits
/// filesChosen (e.g. the VO browser imports them with their provenance).
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroPackagePage : public qSlicerAstroPage
{
  Q_OBJECT

public:
  explicit qSlicerAstroPackagePage(QWidget* parent = nullptr);
  ~qSlicerAstroPackagePage() override;

  /// The packages and their unpacked files (all of them: the files
  /// SlicerAstro does not open are not listed), the files ticked
  Q_INVOKABLE void setFiles(const QStringList& packages, const QStringList& files, const QStringList& chosen);
  /// The files listed
  Q_INVOKABLE QStringList files() const;
  /// The files ticked
  Q_INVOKABLE QStringList chosenFiles() const;
  Q_INVOKABLE void setChosenFiles(const QStringList& paths);
  /// Import the files ticked (the button)
  Q_INVOKABLE void importChosen();
  /// The page loads the files chosen (default), otherwise only filesChosen
  void setLoadsFiles(bool loads);
  bool loadsFiles() const;
  /// What failed in the last import
  Q_INVOKABLE QString lastMessage() const;
  void showProblems(const QStringList& messages, bool some);

  /// The files of a package ticked at first: the data, masks, catalogues and
  /// scenes (not the pictures, the primary beams, the calibrators)
  static bool chosenByDefault(const QString& path);
  /// Show the page in the window of a widget (the main window: in place of
  /// its views); the page (one per window)
  static qSlicerAstroPackagePage* showPackage(const QStringList& packages, const QStringList& files,
                                              const QStringList& chosen, QWidget* parent = nullptr);

signals:
  void filesChosen(const QStringList& files);
  void filesImported(const QStringList& nodeIDs);

protected:
  QScopedPointer<qSlicerAstroPackagePagePrivate> d_ptr;

private:
  Q_DECLARE_PRIVATE(qSlicerAstroPackagePage);
  Q_DISABLE_COPY(qSlicerAstroPackagePage);
};

#endif
