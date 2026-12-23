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

#ifndef __qSlicerAstroFigureButton_h
#define __qSlicerAstroFigureButton_h

// Qt includes
#include <QPointer>
#include <QToolButton>

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class qSlicerAstroFigureMaker;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// \brief Camera button of a view: saves it as a figure with one click.
///
/// The one implementation of this control: SlicerAstro adds it to the bars of
/// the 2D and 3D view controllers of Slicer, and the AstroWorkbench to its
/// view bars. The figure is made by qSlicerAstroFigureMaker with the options
/// of the settings (folder, format, size); a check mark is shown when the file
/// is written, a warning sign if it could not be (the tooltip tells the file
/// or the reason, also shown in the status bar). It opens nothing: no menu, no
/// dialog.
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroFigureButton
  : public QToolButton
{
  Q_OBJECT
  /// Theme colour token of the icon (default "muted"; the AstroWorkbench
  /// bars use "view-subtle"), kept when the theme changes
  Q_PROPERTY(QString iconColorToken READ iconColorToken WRITE setIconColorToken)

public:
  explicit qSlicerAstroFigureButton(QWidget* parent = nullptr);
  ~qSlicerAstroFigureButton() override;

  /// The view of the figures: the one set, otherwise the 2D or 3D view of the
  /// widget the button is in
  Q_INVOKABLE QWidget* view() const;
  Q_INVOKABLE void setView(QWidget* view);

  Q_INVOKABLE qSlicerAstroFigureMaker* figureMaker() const;

  QString iconColorToken() const;
  void setIconColorToken(const QString& token);

public slots:
  /// Saves the figure of the view
  void save();

signals:
  /// Result of a click, for the status bar of the window
  void message(const QString& text);

protected slots:
  void onSaved(const QString& path);
  void onFailed(const QString& path, const QString& reason);
  void updateIcon();

private:
  void showResult(const QString& icon, const QString& token, const QString& text);

  QPointer<QWidget> View;
  qSlicerAstroFigureMaker* Maker{nullptr};
  QString IconColorToken{"muted"};
  /// Icon of the result of the last figure (empty: the camera)
  QString ResultIcon;
  QString ResultToken;
  /// The last figure has the finest detail
  bool Complete{true};
  int Results{0};
};

#endif
