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

#ifndef __qSlicerAstroFigureOptions_h
#define __qSlicerAstroFigureOptions_h

// Qt includes
#include <QObject>

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class QCheckBox;
class QLineEdit;
class QWidget;
class qSlicerAstroFigureMaker;
class qSlicerAstroSegmentedButton;
class qSlicerAstroValueField;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// \brief Controls of the options of the figures (qSlicerAstroFigureMaker).
///
/// The same controls in the settings of SlicerAstro and in the Export panel of
/// the AstroWorkbench: a change in one is shown in the other at once.
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroFigureOptions
  : public QObject
{
  Q_OBJECT
public:
  /// The controls are created in this widget, to be placed in its layout
  explicit qSlicerAstroFigureOptions(QWidget* parent);
  ~qSlicerAstroFigureOptions() override;

  /// "Folder", "Format", "Width", "Resolution", "Quality" or "Background";
  /// null for another name
  Q_INVOKABLE QWidget* control(const QString& name) const;
  /// Name of a control to be shown to the user
  Q_INVOKABLE QString title(const QString& name) const;
  /// What a control does, in a sentence
  Q_INVOKABLE QString description(const QString& name) const;

  Q_INVOKABLE qSlicerAstroFigureMaker* figureMaker() const;

public slots:
  void updateFromOptions();

private:
  qSlicerAstroFigureMaker* Maker{nullptr};
  QWidget* FolderControl{nullptr};
  QLineEdit* FolderEdit{nullptr};
  qSlicerAstroSegmentedButton* FormatButton{nullptr};
  qSlicerAstroSegmentedButton* WidthButton{nullptr};
  qSlicerAstroValueField* ResolutionField{nullptr};
  qSlicerAstroValueField* QualityField{nullptr};
  QCheckBox* WhiteCheckBox{nullptr};
};

#endif
