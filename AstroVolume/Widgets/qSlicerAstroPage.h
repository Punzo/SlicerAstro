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

#ifndef __qSlicerAstroPage_h
#define __qSlicerAstroPage_h

// Qt includes
#include <QPointer>
#include <QWidget>

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class QVBoxLayout;
class qSlicerAstroPage;
class qSlicerAstroPagePrivate;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// The owner of the pages shown in the main window: the AstroWorkbench
/// shows them in its layout (in place of the views and the panels, as its
/// home page) when it is active; otherwise a page covers the area of the
/// views by itself. The instance is also the property "SlicerAstroPageHost"
/// of the application (Python).
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroPageHost : public QObject
{
  Q_OBJECT
  Q_PROPERTY(bool active READ isActive WRITE setActive)

public:
  static qSlicerAstroPageHost* instance();

  /// An owner (the AstroWorkbench) shows the pages of the main window
  bool isActive() const;
  void setActive(bool active);

  /// The page shown in the main window (nullptr: none)
  Q_INVOKABLE qSlicerAstroPage* currentPage() const;
  /// The settings of SlicerAstro shown in the window of a widget (the main
  /// window: in place of its views); the page
  Q_INVOKABLE qSlicerAstroPage* showSettings(QWidget* widget = nullptr);
  /// The page to open data from the disk (see qSlicerAstroOpenPage)
  Q_INVOKABLE qSlicerAstroPage* showOpen(QWidget* widget = nullptr);
  /// Load files as the page does (packages unpacked, the data first, the
  /// catalogues last); the IDs of the nodes loaded. When some files fail,
  /// the page shows what failed. The files of tar packages are chosen by
  /// the user first (qSlicerAstroPackagePage).
  Q_INVOKABLE QStringList openFiles(const QStringList& paths);
  /// Show what could not be loaded (on the page to open data)
  Q_INVOKABLE void showProblems(const QStringList& messages);

signals:
  /// A page of the main window is shown or closed (for the owner)
  void pageShown(qSlicerAstroPage* page);
  void pageClosed(qSlicerAstroPage* page);

protected:
  explicit qSlicerAstroPageHost(QObject* parent = nullptr);
  /// Files dropped on the main window (while active) are opened as the page
  /// opens them (instead of the Add data dialog of Slicer)
  bool eventFilter(QObject* watched, QEvent* event) override;
  friend class qSlicerAstroPage;
  bool Active{false};
  QPointer<QWidget> DropTarget;
  QPointer<qSlicerAstroPage> Current;
};

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// A page of SlicerAstro in place of the content of a window (no dialog):
/// a header (Back, title, subtitle) and a column of content, centred and
/// scrolled. showIn() shows it over the area of the views of the main
/// window (or over another window, e.g. the sky browser); Back closes it.
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroPage : public QWidget
{
  Q_OBJECT
  Q_PROPERTY(QString title READ title WRITE setTitle)
  Q_PROPERTY(QString subtitle READ subtitle WRITE setSubtitle)

public:
  explicit qSlicerAstroPage(QWidget* parent = nullptr);
  ~qSlicerAstroPage() override;

  QString title() const;
  void setTitle(const QString& title);
  QString subtitle() const;
  void setSubtitle(const QString& subtitle);
  /// The text of the button that closes the page (default: Back)
  void setBackText(const QString& text);

  /// The column of the content (widgets are added to its layout)
  QWidget* content() const;
  QVBoxLayout* contentLayout() const;
  /// Maximum width of the column of the content (default 820)
  void setContentWidth(int width);

  /// Show the page in the window of a widget (the main window: in place of
  /// its views; nullptr: the main window)
  Q_INVOKABLE void showIn(QWidget* widget = nullptr);
  /// The widget the page covers (nullptr: not shown in a window yet)
  Q_INVOKABLE QWidget* overlayTarget() const;
  /// The page shown in the main window
  Q_INVOKABLE bool isInMainWindow() const;

  /// A card of the content: a rounded panel with a title (and an icon of the
  /// theme) and its layout for the rows
  QWidget* addCard(const QString& title, const QString& iconName, const QString& description = QString());
  QVBoxLayout* cardLayout(QWidget* card) const;
  /// A row of a card: a label with an explanation under it, the control on
  /// the right
  QWidget* addRow(QWidget* card, const QString& label, const QString& help, QWidget* control);

  /// The area a page covers in the window of a widget: the central widget of
  /// a main window, otherwise the window
  static QWidget* targetFor(QWidget* widget);

public slots:
  /// Close the page (Back)
  void closePage();

signals:
  void closed();

protected:
  bool eventFilter(QObject* watched, QEvent* event) override;
  void setOverlayTarget(QWidget* target);

  QScopedPointer<qSlicerAstroPagePrivate> d_ptr;

private:
  Q_DECLARE_PRIVATE(qSlicerAstroPage);
  Q_DISABLE_COPY(qSlicerAstroPage);
};

#endif
