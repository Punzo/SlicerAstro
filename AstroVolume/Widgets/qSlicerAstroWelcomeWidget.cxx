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

// Qt includes
#include <QAction>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QMainWindow>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QSettings>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

// CTK includes
#include <ctkSettingsDialog.h>

// Slicer includes
#include "vtkSlicerConfigure.h"
#include "qSlicerAbstractCoreModule.h"
#include "qSlicerApplication.h"
#include "qSlicerIO.h"
#include "qSlicerIOManager.h"
#include "qSlicerLayoutManager.h"
#include "qSlicerModuleManager.h"
#ifdef Slicer_USE_PYTHONQT
#include "qSlicerPythonManager.h"
#endif

// AstroVolume includes
#include "qSlicerAstroSegmentedButton.h"
#include "qSlicerAstroSettingsPage.h"
#include "qSlicerAstroTheme.h"
#include "qSlicerAstroWelcomeWidget.h"

// MRML includes
#include <vtkCacheManager.h>
#include <vtkMRMLScene.h>

// STD includes
#include <algorithm>
#include <functional>

namespace
{
//-----------------------------------------------------------------------------
QString Tr(const char* text)
{
  return qSlicerAstroWelcomeWidget::tr(text);
}

//-----------------------------------------------------------------------------
QLabel* Overline(const QString& text, QWidget* parent)
{
  QLabel* label = new QLabel(text, parent);
  qSlicerAstroTheme::setLabelRole(label, "overline");
  return label;
}

//-----------------------------------------------------------------------------
/// When a recent file was opened, for its row: "Today 15:09", "Yesterday
/// 00:31", the weekday in the last week, then the date
QString RelativeTime(const QDateTime& time)
{
  const QLocale locale;
  const QDate today = QDate::currentDate();
  const QDate date = time.date();
  const QString clock = locale.toString(time.time(), QLocale::ShortFormat);
  if (date == today)
    {
    return Tr("Today %1").arg(clock);
    }
  if (date == today.addDays(-1))
    {
    return Tr("Yesterday %1").arg(clock);
    }
  if (date > today.addDays(-7))
    {
    return QString("%1 %2").arg(locale.toString(date, "ddd"), clock);
    }
  return locale.toString(date, date.year() == today.year() ? "d MMM" : "d MMM yyyy");
}

//-----------------------------------------------------------------------------
/// The folder of a recent file, for its row: the downloads of the sample
/// data by name, the home folder as ~
QString RecentLocation(const QString& folder)
{
  qSlicerApplication* app = qSlicerApplication::application();
  vtkMRMLScene* scene = app ? app->mrmlScene() : nullptr;
  if (scene && scene->GetCacheManager() && scene->GetCacheManager()->GetRemoteCacheDirectory())
    {
    const QString cache = QString::fromUtf8(scene->GetCacheManager()->GetRemoteCacheDirectory());
    if (!cache.isEmpty() && QDir(cache) == QDir(folder))
      {
      return Tr("Sample data");
      }
    }
  const QString home = QDir::homePath();
  if (folder == home || folder.startsWith(home + "/"))
    {
    return QDir::toNativeSeparators("~" + folder.mid(home.size()));
    }
  return QDir::toNativeSeparators(folder);
}

//-----------------------------------------------------------------------------
/// The kind of a recent file (its chip) and the icon of its badge
void RecentKind(const QString& path, QString& kind, QString& iconName)
{
  const QFileInfo info(path);
  const QString name = info.fileName().toLower();
  if (info.isDir())
    {
    kind = Tr("Folder");
    iconName = "folder";
    }
  else if (name.endsWith(".fits") || name.endsWith(".fit") || name.endsWith(".fts") || name.endsWith(".fits.gz")
           || name.endsWith(".fz"))
    {
    kind = "FITS";
    iconName = "cube3d";
    }
  else if (name.endsWith(".txt") || name.endsWith(".csv") || name.endsWith(".tsv") || name.endsWith(".ecsv")
           || name.endsWith(".vot") || name.endsWith(".xml"))
    {
    kind = Tr("Table");
    iconName = "table";
    }
  else if (name.endsWith(".mrb") || name.endsWith(".mrml") || name.endsWith(".zip"))
    {
    kind = Tr("Scene");
    iconName = "archive";
    }
  else
    {
    kind = info.suffix().toUpper();
    iconName = "fileData";
    }
}

//-----------------------------------------------------------------------------
/// The image scaled into width x height (aspect kept) with rounded corners
QPixmap RoundedThumbnail(const QString& path, int width, int height, double radius, double ratio)
{
  QPixmap source(path);
  if (source.isNull())
    {
    return QPixmap();
    }
  const QPixmap scaled = source.scaled(static_cast<int>(width * ratio), static_cast<int>(height * ratio),
                                       Qt::KeepAspectRatio, Qt::SmoothTransformation);
  QPixmap rounded(scaled.size());
  rounded.fill(Qt::transparent);
  QPainter painter(&rounded);
  painter.setRenderHint(QPainter::Antialiasing);
  QPainterPath clip;
  clip.addRoundedRect(QRectF(rounded.rect()), radius * ratio, radius * ratio);
  painter.setClipPath(clip);
  painter.drawPixmap(0, 0, scaled);
  painter.end();
  rounded.setDevicePixelRatio(ratio);
  return rounded;
}

//-----------------------------------------------------------------------------
QVariant RunPython(const QString& code, bool evaluate)
{
#ifdef Slicer_USE_PYTHONQT
  qSlicerApplication* app = qSlicerApplication::application();
  if (app && app->pythonManager())
    {
    return app->pythonManager()->executeString(code, evaluate ? ctkAbstractPythonManager::EvalInput :
                                                                ctkAbstractPythonManager::FileInput);
    }
#else
  Q_UNUSED(code);
  Q_UNUSED(evaluate);
#endif
  return QVariant();
}

//-----------------------------------------------------------------------------
/// Remove the items of a layout without deleting their widgets
void ClearLayout(QLayout* layout)
{
  while (QLayoutItem* item = layout->takeAt(0))
    {
    delete item;
    }
}
} // end of anonymous namespace

//-----------------------------------------------------------------------------
/// A recently loaded file (File > Recent) or a recently saved or opened
/// scene
struct RecentEntry
{
  bool Scene{false};
  QString Name;
  QString Path;     ///< file, or folder of the scene
  QString Preview;  ///< picture of the views of a scene
  QString Detail;
  QString Time;     ///< ISO date and time (empty: unknown)
};

//-----------------------------------------------------------------------------
const char* LoadTimesKey = "SlicerAstro/Welcome/LoadTimes";
/// scenes saved or opened before are not in the history any more
const char* HistoryClearedKey = "SlicerAstro/Welcome/HistoryCleared";
/// the most files and scenes listed (3D Slicer keeps up to 50 recent files:
/// RecentlyLoadedFiles/NumberToKeep, 50 in SlicerAstroApp)
const int MaximumRecentEntries = 50;

//-----------------------------------------------------------------------------
class qSlicerAstroWelcomeWidgetPrivate
{
  Q_DECLARE_PUBLIC(qSlicerAstroWelcomeWidget);
protected:
  qSlicerAstroWelcomeWidget* const q_ptr;
public:
  qSlicerAstroWelcomeWidgetPrivate(qSlicerAstroWelcomeWidget& object);
  void init();
  QFrame* addCard(const QString& objectName, const QString& iconName, const QString& title, const QString& text,
                  const QString& toolTip, const std::function<void()>& action);
  void makeClickable(QFrame* card, const std::function<void()>& action, const QString& role = "actionCard");
  QFrame* addLinkCard(const QString& objectName, const QString& iconName, const QString& title, const QString& text,
                      const QString& toolTip, const std::function<void()>& action);
  void arrange();
  void layoutSamples();
  void updateSamples();
  void updateSampleThumbnail(int index);
  void updateRecent();
  void fitRecent();
  void updateBackground();
  QMenu* recentMenu() const;
  QList<QAction*> recentActions() const;

  bool Wide{false};
  bool WorkbenchMode{false};
  QPointer<QWidget> OverlayTarget;
  QHash<QObject*, std::function<void()> > Actions;

  QVBoxLayout* RootLayout{nullptr};
  QScrollArea* ScrollArea{nullptr};
  QWidget* Content{nullptr};
  QVBoxLayout* ContentLayout{nullptr};
  QWidget* Top{nullptr};
  QHBoxLayout* TopLayout{nullptr};
  QWidget* Hero{nullptr};
  QLabel* Logo{nullptr};
  QLabel* Title{nullptr};
  QWidget* ThemeRow{nullptr};
  qSlicerAstroSegmentedButton* ThemeButton{nullptr};
  QWidget* Cards{nullptr};
  QGridLayout* CardsLayout{nullptr};
  QFrame* OpenDataCard{nullptr};
  QFrame* WorkbenchCard{nullptr};
  QFrame* ScenesCard{nullptr};
  QFrame* SkyCard{nullptr};
  QFrame* LearnCard{nullptr};
  QWidget* Columns{nullptr};
  QHBoxLayout* ColumnsLayout{nullptr};
  QWidget* LeftColumn{nullptr};
  QVBoxLayout* LeftColumnLayout{nullptr};
  QFrame* Recent{nullptr};
  QVBoxLayout* RecentLayout{nullptr};
  QScrollArea* RecentScroll{nullptr};
  QWidget* RecentList{nullptr};
  QVBoxLayout* RecentRows{nullptr};
  QLabel* RecentCount{nullptr};
  QWidget* RecentEmpty{nullptr};
  QLabel* RecentEmptyText{nullptr};
  QPushButton* ClearRecentButton{nullptr};
  QWidget* SamplesSection{nullptr};
  QWidget* Samples{nullptr};
  QGridLayout* SamplesLayout{nullptr};
  QList<QFrame*> SampleCards;
  QList<QLabel*> SampleThumbnails;
  QStringList SampleNames;
  QStringList SampleThumbnailPaths;
  QList<QPixmap> SamplePixmaps;  ///< thumbnails at the size of the grid
  /// sample being downloaded and loaded (or that failed), and its progress
  QString ProgressSample;
  QString ProgressStage;
  double ProgressFraction{0.};
  /// cards double-clicked: the second release does not activate them again
  QSet<QObject*> DoubleClicked;
  int SampleColumns{0};
  int SampleThumbnailWidth{0};
  QWidget* Footer{nullptr};
  QList<RecentEntry> RecentEntries;
};

//-----------------------------------------------------------------------------
qSlicerAstroWelcomeWidgetPrivate::qSlicerAstroWelcomeWidgetPrivate(qSlicerAstroWelcomeWidget& object)
  : q_ptr(&object)
{
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidgetPrivate::makeClickable(QFrame* card, const std::function<void()>& action,
                                                     const QString& role)
{
  Q_Q(qSlicerAstroWelcomeWidget);
  card->setProperty("astroRole", role);
  card->setCursor(Qt::PointingHandCursor);
  card->setFocusPolicy(Qt::StrongFocus);
  card->setAttribute(Qt::WA_Hover);
  for (QWidget* child : card->findChildren<QWidget*>())
    {
    child->setAttribute(Qt::WA_TransparentForMouseEvents);
    }
  card->installEventFilter(q);
  this->Actions[card] = action;
}

//-----------------------------------------------------------------------------
QFrame* qSlicerAstroWelcomeWidgetPrivate::addCard(const QString& objectName, const QString& iconName,
  const QString& title, const QString& text, const QString& toolTip, const std::function<void()>& action)
{
  QFrame* card = new QFrame(this->Cards);
  card->setObjectName(objectName);
  card->setToolTip(toolTip);
  QVBoxLayout* layout = new QVBoxLayout(card);
  layout->setContentsMargins(16, 16, 16, 16);
  layout->setSpacing(8);
  QLabel* icon = new QLabel(card);
  icon->setPixmap(qSlicerAstroTheme::instance()->icon(iconName, "accent").pixmap(24, 24));
  layout->addWidget(icon);
  QLabel* titleLabel = new QLabel(title, card);
  QFont font = titleLabel->font();
  font.setBold(true);
  titleLabel->setFont(font);
  layout->addWidget(titleLabel);
  QLabel* textLabel = new QLabel(text, card);
  textLabel->setProperty("astroRole", "label");
  textLabel->setWordWrap(true);
  layout->addWidget(textLabel);
  layout->addStretch(1);
  this->makeClickable(card, action);
  return card;
}

//-----------------------------------------------------------------------------
QFrame* qSlicerAstroWelcomeWidgetPrivate::addLinkCard(const QString& objectName, const QString& iconName,
  const QString& title, const QString& text, const QString& toolTip, const std::function<void()>& action)
{
  // a compact card: badge, title and one line, chevron
  QFrame* card = new QFrame(this->Footer);
  card->setObjectName(objectName);
  card->setToolTip(toolTip);
  QHBoxLayout* layout = new QHBoxLayout(card);
  layout->setContentsMargins(12, 10, 12, 10);
  layout->setSpacing(12);
  QLabel* badge = new QLabel(card);
  badge->setProperty("astroRole", "welcomeBadge");
  badge->setFixedSize(34, 34);
  badge->setAlignment(Qt::AlignCenter);
  badge->setPixmap(qSlicerAstroTheme::instance()->icon(iconName, "accent").pixmap(18, 18));
  layout->addWidget(badge);
  QVBoxLayout* texts = new QVBoxLayout();
  texts->setSpacing(1);
  QLabel* titleLabel = new QLabel(title, card);
  titleLabel->setProperty("astroRole", "welcomeName");
  texts->addWidget(titleLabel);
  QLabel* textLabel = new QLabel(text, card);
  textLabel->setProperty("astroRole", "label");
  texts->addWidget(textLabel);
  layout->addLayout(texts, 1);
  QLabel* chevron = new QLabel(card);
  chevron->setPixmap(qSlicerAstroTheme::instance()->icon("chevronRight", "subtle").pixmap(16, 16));
  layout->addWidget(chevron);
  this->makeClickable(card, action);
  return card;
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidgetPrivate::init()
{
  Q_Q(qSlicerAstroWelcomeWidget);
  qSlicerAstroTheme* theme = qSlicerAstroTheme::instance();
  q->setObjectName("WelcomeWidget");
  this->RootLayout = new QVBoxLayout(q);
  this->RootLayout->setContentsMargins(0, 0, 0, 0);
  this->RootLayout->setSpacing(0);
  this->Content = new QWidget(q);
  this->Content->setObjectName("WelcomeContent");
  this->ContentLayout = new QVBoxLayout(this->Content);
  this->RootLayout->addWidget(this->Content);

  // wide: the hero and the theme on one row
  this->Top = new QWidget(this->Content);
  this->TopLayout = new QHBoxLayout(this->Top);
  this->TopLayout->setContentsMargins(0, 0, 0, 0);
  this->TopLayout->setSpacing(20);

  // --- what SlicerAstro is
  this->Hero = new QWidget(this->Content);
  QHBoxLayout* hero = new QHBoxLayout(this->Hero);
  hero->setContentsMargins(0, 0, 0, 0);
  hero->setSpacing(14);
  this->Logo = new QLabel(this->Hero);
  this->Logo->setObjectName("WelcomeLogo");
  this->Logo->setToolTip(Tr("SlicerAstro"));
  hero->addWidget(this->Logo, 0, Qt::AlignVCenter);
  QVBoxLayout* heroText = new QVBoxLayout();
  heroText->setSpacing(4);
  heroText->addStretch(1);
  this->Title = new QLabel(Tr("Welcome to SlicerAstro"), this->Hero);
  this->Title->setObjectName("WelcomeTitle");
  this->Title->setWordWrap(true);
  heroText->addWidget(this->Title);
  QLabel* subtitle = new QLabel(Tr("Visualise, analyse and model 3D spectral data cubes: HI, CO, optical IFU."),
                                this->Hero);
  subtitle->setObjectName("WelcomeSubtitle");
  subtitle->setProperty("astroRole", "label");
  subtitle->setWordWrap(true);
  heroText->addWidget(subtitle);
  heroText->addStretch(1);
  hero->addLayout(heroText, 1);

  // --- theme
  this->ThemeRow = new QWidget(this->Content);
  QHBoxLayout* themeRow = new QHBoxLayout(this->ThemeRow);
  themeRow->setContentsMargins(0, 0, 0, 0);
  themeRow->setSpacing(8);
  QLabel* themeLabel = new QLabel(Tr("Theme"), this->ThemeRow);
  themeLabel->setProperty("astroRole", "label");
  themeLabel->setToolTip(Tr("Colours of the SlicerAstro panels and of the AstroWorkbench."));
  themeRow->addWidget(themeLabel);
  this->ThemeButton = new qSlicerAstroSegmentedButton(this->ThemeRow);
  this->ThemeButton->setObjectName("ThemeButton");
  this->ThemeButton->setToolTip(themeLabel->toolTip());
  // the default: dark in SlicerAstroApp, as 3D Slicer in the extension
  const bool darkByDefault = qSlicerAstroTheme::defaultMode() == "dark";
  this->ThemeButton->addButton(Tr("Dark"), darkByDefault ? Tr("Observatory: dark, for long sessions with the data (default).")
                                             : Tr("Observatory: dark, for long sessions with the data."));
  this->ThemeButton->addButton(Tr("Light"), Tr("Daylight: light."));
  this->ThemeButton->addButton(Tr("System"), darkByDefault ? Tr("Dark or light as the operating system.")
                                               : Tr("Dark or light as 3D Slicer (its style: Edit > Application "
                                                    "Settings > Appearance) (default)."));
  themeRow->addWidget(this->ThemeButton, 1);

  // --- quick actions
  this->Cards = new QWidget(this->Content);
  this->Cards->setObjectName("WelcomeCards");
  this->CardsLayout = new QGridLayout(this->Cards);
  this->CardsLayout->setContentsMargins(0, 0, 0, 0);
  this->CardsLayout->setSpacing(10);
  this->OpenDataCard = this->addCard("OpenDataCard", "layers", Tr("Open data"),
    Tr(".fits, .fits.gz and .fz; masks open as segmentations."),
    Tr("Open FITS cubes, images and masks, catalogues or a saved scene (Add data dialog)."),
    [q]() { q->openData(); });
  this->WorkbenchCard = this->addCard("WorkbenchCard", "module-workbench", Tr("Open the Workbench"),
    Tr("Datasets, views and the processing pipeline in one window."),
    Tr("The AstroWorkbench: a focused viewer for data cubes (Ctrl+Shift+W)."),
    [q]() { q->openWorkbench(); });
  this->ScenesCard = this->addCard("ScenesCard", "archive", Tr("Scenes"),
    Tr("Continue where you left off: saved scenes with a picture of the views."),
    Tr("The saved scenes (Scenes in the rail): open one, or save the current one."),
    [q]() { emit q->scenesRequested(); });
  this->SkyCard = this->addCard("SkySearchCard", "globe", Tr("Search the sky"),
    Tr("Cubes, images and spectra of the Virtual Observatory archives."),
    Tr("The sky browser: search the Virtual Observatory archives (CADC, CASDA, ALMA, ESO, ...) by object or "
       "position, download the data or a cutout and import them."),
    [q]() { q->openSkySearch(); });
  this->LearnCard = this->addCard("LearnCard", "help", Tr("Learn"),
    Tr("Guides for every module, methods, and how to cite."),
    Tr("The SlicerAstro documentation, in the web browser."),
    [q]() { q->openDocumentation(); });

  // --- recent files
  // a panel: title, count and clear, then a row for each file or scene
  this->Recent = new QFrame(this->Content);
  this->Recent->setObjectName("RecentFiles");
  this->Recent->setProperty("astroRole", "recentPanel");
  this->RecentLayout = new QVBoxLayout(this->Recent);
  this->RecentLayout->setContentsMargins(12, 10, 12, 12);
  this->RecentLayout->setSpacing(6);
  QHBoxLayout* recentTitle = new QHBoxLayout();
  recentTitle->setContentsMargins(4, 0, 0, 0);
  recentTitle->setSpacing(8);
  recentTitle->addWidget(Overline(Tr("Recent"), this->Recent));
  this->RecentCount = new QLabel(this->Recent);
  this->RecentCount->setProperty("astroRole", "chip");
  recentTitle->addWidget(this->RecentCount);
  recentTitle->addStretch(1);
  this->ClearRecentButton = new QPushButton(qSlicerAstroTheme::instance()->icon("clock", "muted"), Tr("Clear history"),
                                            this->Recent);
  this->ClearRecentButton->setObjectName("ClearRecentButton");
  this->ClearRecentButton->setProperty("astroRole", "ghost");
  this->ClearRecentButton->setToolTip(Tr("Clear the history of the recent files and saved scenes: the list below and "
                                         "File > Recent are emptied. No file is deleted; the saved scenes are kept."));
  QObject::connect(this->ClearRecentButton, SIGNAL(clicked()), q, SLOT(clearRecentFiles()));
  recentTitle->addWidget(this->ClearRecentButton);
  this->RecentLayout->addLayout(recentTitle);
  // empty: an icon and a line, centred
  this->RecentEmpty = new QWidget(this->Recent);
  this->RecentEmpty->setObjectName("RecentEmpty");
  this->RecentEmpty->setToolTip(Tr("The recently loaded files of Slicer (File > Recent)."));
  QVBoxLayout* empty = new QVBoxLayout(this->RecentEmpty);
  empty->setContentsMargins(8, 18, 8, 18);
  empty->setSpacing(8);
  QLabel* emptyIcon = new QLabel(this->RecentEmpty);
  emptyIcon->setPixmap(qSlicerAstroTheme::instance()->icon("clock", "subtle").pixmap(28, 28));
  emptyIcon->setAlignment(Qt::AlignCenter);
  empty->addWidget(emptyIcon);
  this->RecentEmptyText = new QLabel(Tr("Files you open are listed here."), this->RecentEmpty);
  this->RecentEmptyText->setProperty("astroRole", "label");
  this->RecentEmptyText->setAlignment(Qt::AlignCenter);
  this->RecentEmptyText->setWordWrap(true);
  empty->addWidget(this->RecentEmptyText);
  this->RecentLayout->addWidget(this->RecentEmpty);
  // the rows scroll in the panel when they do not fit (fitRecent())
  this->RecentScroll = new QScrollArea(this->Recent);
  this->RecentScroll->setObjectName("RecentScroll");
  this->RecentScroll->setFrameShape(QFrame::NoFrame);
  this->RecentScroll->setWidgetResizable(true);
  this->RecentScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  this->RecentScroll->viewport()->setAutoFillBackground(false);
  this->RecentList = new QWidget();
  this->RecentList->setObjectName("RecentList");
  this->RecentList->setAutoFillBackground(false);
  this->RecentRows = new QVBoxLayout(this->RecentList);
  this->RecentRows->setContentsMargins(0, 0, 0, 0);
  this->RecentRows->setSpacing(2);
  this->RecentScroll->setWidget(this->RecentList);
  this->RecentLayout->addWidget(this->RecentScroll);

  // --- sample data
  this->SamplesSection = new QWidget(this->Content);
  QVBoxLayout* samplesLayout = new QVBoxLayout(this->SamplesSection);
  samplesLayout->setContentsMargins(0, 0, 0, 0);
  samplesLayout->setSpacing(8);
  QHBoxLayout* samplesTitle = new QHBoxLayout();
  samplesTitle->addWidget(Overline(Tr("Sample data"), this->SamplesSection));
  QLabel* cached = new QLabel(Tr("downloaded once, then cached"), this->SamplesSection);
  cached->setProperty("astroRole", "label");
  cached->setToolTip(Tr("Public data sets hosted with SlicerAstro, with their references (About)."));
  samplesTitle->addWidget(cached, 1);
  samplesLayout->addLayout(samplesTitle);
  this->Samples = new QWidget(this->SamplesSection);
  this->Samples->setObjectName("Samples");
  this->Samples->installEventFilter(q);
  this->SamplesLayout = new QGridLayout(this->Samples);
  this->SamplesLayout->setContentsMargins(0, 0, 0, 0);
  this->SamplesLayout->setSpacing(10);
  samplesLayout->addWidget(this->Samples);
  samplesLayout->addStretch(1);

  // --- about and settings
  this->Footer = new QWidget(this->Content);
  QHBoxLayout* footer = new QHBoxLayout(this->Footer);
  footer->setContentsMargins(0, 0, 0, 0);
  footer->setSpacing(10);
  QFrame* about = this->addLinkCard("AboutButton", "info", Tr("About SlicerAstro"),
                                    Tr("Versions, shortcuts, how to cite"),
                                    Tr("Versions, shortcuts, credits and how to cite SlicerAstro (F1)."),
                                    [q]() { q->showAbout(); });
  QFrame* settings = this->addLinkCard("SettingsButton", "settings", Tr("Settings"),
                                       Tr("Theme, saving, 3D views, loading"),
                                       Tr("Settings of SlicerAstro: theme, saving, 3D views, loading."),
                                       [q]() { q->editApplicationSettings(); });
  footer->addWidget(about, 1);
  footer->addWidget(settings, 1);

  // wide: recent files and footer beside the samples
  this->Columns = new QWidget(this->Content);
  this->ColumnsLayout = new QHBoxLayout(this->Columns);
  this->ColumnsLayout->setContentsMargins(0, 0, 0, 0);
  this->ColumnsLayout->setSpacing(28);
  this->LeftColumn = new QWidget(this->Columns);
  this->LeftColumnLayout = new QVBoxLayout(this->LeftColumn);
  this->LeftColumnLayout->setContentsMargins(0, 0, 0, 0);
  this->LeftColumnLayout->setSpacing(16);

  QObject::connect(this->ThemeButton, &qSlicerAstroSegmentedButton::currentIndexChanged, q, [](int index)
    {
    const char* modes[3] = {"dark", "light", "system"};
    if (index >= 0 && index < 3)
      {
      // (the wait cursor first: the click returns before the switch)
      qSlicerAstroTheme::instance()->switchMode(modes[index]);
      }
    });
  QObject::connect(theme, &qSlicerAstroTheme::themeChanged, q, [this, theme]()
    {
    const QString mode = theme->mode();
    const QSignalBlocker blocker(this->ThemeButton);
    this->ThemeButton->setCurrentIndex(mode == "light" ? 1 : (mode == "system" ? 2 : 0));
    this->updateBackground();
    });
  {
  const QString mode = theme->mode();
  const QSignalBlocker blocker(this->ThemeButton);
  this->ThemeButton->setCurrentIndex(mode == "light" ? 1 : (mode == "system" ? 2 : 0));
  }
  // the recent files change when a file is loaded
  qSlicerApplication* app = qSlicerApplication::application();
  if (app && app->ioManager())
    {
    QObject::connect(app->ioManager(), &qSlicerIOManager::newFileLoaded, q,
      [this, q](const qSlicerIO::IOProperties& properties)
      {
      // when each file was loaded (the order of the recent files and scenes)
      const QString fileName = properties.value("fileName").toString();
      if (!fileName.isEmpty())
        {
        QSettings settings;
        QVariantMap times = settings.value(LoadTimesKey).toMap();
        times[fileName] = QDateTime::currentDateTime().toString(Qt::ISODate);
        while (times.size() > 50)
          {
          QVariantMap::iterator oldest = times.begin();
          for (QVariantMap::iterator it = times.begin(); it != times.end(); ++it)
            {
            if (it.value().toString() < oldest.value().toString())
              {
              oldest = it;
              }
            }
          times.erase(oldest);
          }
        settings.setValue(LoadTimesKey, times);
        }
      QTimer::singleShot(0, q, [this]() { this->updateRecent(); });
      if (q->isVisible())
        {
        emit q->dataLoaded();
        }
      });
    }
  this->arrange();
  theme->applyTo(q);
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidgetPrivate::arrange()
{
  Q_Q(qSlicerAstroWelcomeWidget);
  // the page in a scroll area of its own when wide (dashboard)
  if (this->Wide && !this->ScrollArea)
    {
    this->RootLayout->removeWidget(this->Content);
    this->ScrollArea = new QScrollArea(q);
    this->ScrollArea->setObjectName("WelcomeScrollArea");
    this->ScrollArea->setFrameShape(QFrame::NoFrame);
    this->ScrollArea->setWidgetResizable(true);
    this->ScrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    this->ScrollArea->setWidget(this->Content);
    this->ScrollArea->viewport()->installEventFilter(q);
    this->ScrollArea->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    this->RootLayout->addWidget(this->ScrollArea);
    }
  else if (!this->Wide && this->ScrollArea)
    {
    this->RootLayout->removeWidget(this->ScrollArea);
    this->ScrollArea->takeWidget();
    this->ScrollArea->deleteLater();
    this->ScrollArea = nullptr;
    this->Content->setParent(q);
    this->RootLayout->addWidget(this->Content);
    this->Content->show();
    }
  this->ContentLayout->setContentsMargins(this->Wide ? 32 : 14, this->Wide ? 32 : 16, this->Wide ? 32 : 14,
                                          this->Wide ? 36 : 16);
  this->ContentLayout->setSpacing(this->Wide ? 26 : 16);

  // hero: larger on the dashboard
  // (a style sheet of its own: the theme sets the font size of the labels)
  this->Title->setStyleSheet(QString("font-size: %1px; font-weight: 700;").arg(this->Wide ? 28 : 17));
  this->Logo->setPixmap(QIcon(":/AstroTheme/Logo/SlicerAstroLogo.svg").pixmap(this->Wide ? 84 : 56,
                                                                             this->Wide ? 84 : 56));

  // cards: one row (wide) or two columns
  ClearLayout(this->CardsLayout);
  QList<QFrame*> cards;
  cards << this->OpenDataCard << (this->WorkbenchMode ? this->ScenesCard : this->WorkbenchCard)
        << this->SkyCard << this->LearnCard;
  this->WorkbenchCard->setVisible(!this->WorkbenchMode);
  this->ScenesCard->setVisible(this->WorkbenchMode);
  const int cardColumns = this->Wide ? 4 : 2;
  for (int index = 0; index < cards.size(); index++)
    {
    this->CardsLayout->addWidget(cards[index], index / cardColumns, index % cardColumns);
    }
  for (int column = 0; column < 4; column++)
    {
    this->CardsLayout->setColumnStretch(column, column < cardColumns ? 1 : 0);
    }

  // sections
  ClearLayout(this->ContentLayout);
  ClearLayout(this->LeftColumnLayout);
  ClearLayout(this->ColumnsLayout);
  ClearLayout(this->TopLayout);
  // about and settings: side by side on the dashboard, one above the other in
  // the panel (their lines do not wrap: side by side they made the panel wider
  // than the module panel of 3D Slicer allows, 500 px)
  if (QBoxLayout* footer = qobject_cast<QBoxLayout*>(this->Footer->layout()))
    {
    footer->setDirection(this->Wide ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
    footer->setSpacing(this->Wide ? 10 : 8);
    }
  if (this->Wide)
    {
    this->TopLayout->addWidget(this->Hero, 1);
    this->TopLayout->addWidget(this->ThemeRow, 0, Qt::AlignTop);
    this->ThemeRow->setMinimumWidth(300);
    this->ContentLayout->addWidget(this->Top);
    this->Top->show();
    this->ContentLayout->addWidget(this->Cards);
    this->LeftColumnLayout->addWidget(this->Recent);
    this->LeftColumnLayout->addWidget(this->Footer);
    this->LeftColumnLayout->addStretch(1);
    this->ColumnsLayout->addWidget(this->LeftColumn, 1);
    this->ColumnsLayout->addWidget(this->SamplesSection, 2);
    this->ContentLayout->addWidget(this->Columns, 1);
    this->Columns->show();
    }
  else
    {
    this->ThemeRow->setMinimumWidth(0);
    this->ContentLayout->addWidget(this->Hero);
    this->ContentLayout->addWidget(this->ThemeRow);
    this->ContentLayout->addWidget(this->Cards);
    this->ContentLayout->addWidget(this->Recent);
    this->ContentLayout->addWidget(this->SamplesSection);
    this->ContentLayout->addWidget(this->Footer);
    this->ContentLayout->addStretch(1);
    this->Columns->hide();
    this->Top->hide();
    }

  // samples: columns and thumbnails for the width (dashboard)
  this->layoutSamples();
  this->updateBackground();
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidgetPrivate::layoutSamples()
{
  Q_Q(qSlicerAstroWelcomeWidget);
  // dashboard: as many columns of about 260 px as the width allows (3 to 6),
  // thumbnails as wide as the cards; panel: two columns
  int columns = 2;
  int thumbnailWidth = 148;
  if (this->Wide)
    {
    const int width = std::max(600, this->Samples->width());
    columns = std::max(3, std::min(6, width / 260));
    thumbnailWidth = std::min(360, std::max(180, (width - 10 * (columns - 1)) / columns - 24));
    }
  const int thumbnailHeight = static_cast<int>(thumbnailWidth * 0.56);
  if (columns == this->SampleColumns && thumbnailWidth == this->SampleThumbnailWidth &&
      this->SamplesLayout->count() == this->SampleCards.size())
    {
    return;
    }
  this->SampleColumns = columns;
  this->SampleThumbnailWidth = thumbnailWidth;
  ClearLayout(this->SamplesLayout);
  this->SamplePixmaps.clear();
  for (int index = 0; index < this->SampleCards.size(); index++)
    {
    this->SamplesLayout->addWidget(this->SampleCards[index], index / columns, index % columns);
    this->SampleThumbnails[index]->setMinimumHeight(thumbnailHeight);
    this->SamplePixmaps << RoundedThumbnail(this->SampleThumbnailPaths[index],
      thumbnailWidth, thumbnailHeight, 8., q->devicePixelRatioF());
    this->updateSampleThumbnail(index);
    }
  for (int column = 0; column < 6; column++)
    {
    this->SamplesLayout->setColumnStretch(column, column < columns ? 1 : 0);
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidgetPrivate::updateSampleThumbnail(int index)
{
  if (index < 0 || index >= this->SamplePixmaps.size() || index >= this->SampleThumbnails.size())
    {
    return;
    }
  const QPixmap& base = this->SamplePixmaps[index];
  if (this->ProgressSample != this->SampleNames.value(index) || this->ProgressStage.isEmpty() || base.isNull())
    {
    this->SampleThumbnails[index]->setPixmap(base);
    return;
    }
  // the thumbnail dimmed, the stage and a bar at the bottom
  qSlicerAstroTheme* theme = qSlicerAstroTheme::instance();
  QPixmap pixmap = base.copy();
  pixmap.setDevicePixelRatio(base.devicePixelRatio());
  const QRectF rect(QPointF(0., 0.), QSizeF(base.size()) / base.devicePixelRatio());
  QPainter painter(&pixmap);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setCompositionMode(QPainter::CompositionMode_SourceAtop);
  QColor scrim = theme->color("bg");
  scrim.setAlpha(170);
  painter.fillRect(rect, scrim);
  painter.setCompositionMode(QPainter::CompositionMode_SourceOver);

  const bool failed = this->ProgressStage == "failed";
  const bool download = this->ProgressStage == "download";
  // two lines (the thumbnails may be narrow): the percent or the state, and
  // what happens
  QString title;
  QString caption;
  if (failed)
    {
    title = Tr("Not loaded");
    caption = Tr("Click to retry");
    }
  else if (download)
    {
    title = QString("%1%").arg(static_cast<int>(this->ProgressFraction * 100.));
    caption = Tr("Downloading");
    }
  else
    {
    title = Tr("Loading…");
    }
  const double margin = std::min(10., rect.width() / 10.);
  const double barHeight = 5.;
  const QRectF track(margin, rect.height() - margin - barHeight, rect.width() - 2. * margin, barHeight);
  const int textWidth = static_cast<int>(rect.width() - 2. * margin);
  QFont titleFont = this->SampleThumbnails[index]->font();
  titleFont.setBold(true);
  if (titleFont.pointSizeF() > 0.)
    {
    titleFont.setPointSizeF(titleFont.pointSizeF() * 1.15);
    }
  QFont captionFont = this->SampleThumbnails[index]->font();
  if (captionFont.pointSizeF() > 0.)
    {
    captionFont.setPointSizeF(captionFont.pointSizeF() * 0.9);
    }
  const QFontMetricsF titleMetrics(titleFont);
  const QFontMetricsF captionMetrics(captionFont);
  const double blockHeight = titleMetrics.height() + (caption.isEmpty() ? 0. : captionMetrics.height());
  // the text centred in the thumbnail above the bar
  const double bottom = failed ? rect.height() : track.top() - 2.;
  double top = std::max(0., (bottom - blockHeight) / 2.);
  painter.setFont(titleFont);
  painter.setPen(theme->color(failed ? "err" : "text"));
  painter.drawText(QRectF(margin, top, textWidth, titleMetrics.height()), Qt::AlignCenter,
                   titleMetrics.elidedText(title, Qt::ElideRight, textWidth));
  if (!caption.isEmpty())
    {
    top += titleMetrics.height();
    painter.setFont(captionFont);
    painter.setPen(theme->color("muted"));
    painter.drawText(QRectF(margin, top, textWidth, captionMetrics.height()), Qt::AlignCenter,
                     captionMetrics.elidedText(caption, Qt::ElideRight, textWidth));
    }
  if (!failed)
    {
    QColor trackColor = theme->color("text");
    trackColor.setAlpha(60);
    painter.setPen(Qt::NoPen);
    painter.setBrush(trackColor);
    painter.drawRoundedRect(track, barHeight / 2., barHeight / 2.);
    const double fraction = std::min(1., std::max(0., this->ProgressFraction));
    if (fraction > 0.)
      {
      QRectF bar = track;
      bar.setWidth(std::max(barHeight, track.width() * fraction));
      painter.setBrush(theme->color("accent"));
      painter.drawRoundedRect(bar, barHeight / 2., barHeight / 2.);
      }
    }
  painter.end();
  this->SampleThumbnails[index]->setPixmap(pixmap);
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidgetPrivate::updateBackground()
{
  Q_Q(qSlicerAstroWelcomeWidget);
  // an overlay (dashboard) is opaque, in the background colour of the theme
  const bool opaque = !this->OverlayTarget.isNull();
  q->setAutoFillBackground(opaque);
  QPalette palette = q->palette();
  palette.setColor(QPalette::Window, qSlicerAstroTheme::instance()->color("bg"));
  q->setPalette(palette);
  if (this->ScrollArea)
    {
    this->ScrollArea->viewport()->setAutoFillBackground(false);
    this->ScrollArea->setAutoFillBackground(false);
    this->ScrollArea->setStyleSheet("QScrollArea, QScrollArea > QWidget > QWidget#WelcomeContent "
                                    "{ background: transparent; }");
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidgetPrivate::updateSamples()
{
  Q_Q(qSlicerAstroWelcomeWidget);
  if (!this->SampleNames.isEmpty())
    {
    return;
    }
  const QVariant result = RunPython("__import__('AstroSampleData').samplesJSON()", true);
  const QJsonArray samples = QJsonDocument::fromJson(result.toString().toUtf8()).array();
  for (int index = 0; index < samples.size(); index++)
    {
    const QJsonObject sample = samples[index].toObject();
    const QString name = sample.value("name").toString();
    QFrame* card = new QFrame(this->Samples);
    card->setObjectName("Sample_" + name);
    card->setToolTip(sample.value("description").toString() + "\n\n" + Tr("Click to download (once) and load it."));
    QVBoxLayout* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(8, 8, 8, 10);
    cardLayout->setSpacing(4);
    QLabel* thumbnail = new QLabel(card);
    thumbnail->setAlignment(Qt::AlignCenter);
    // the grid sets the size of the thumbnails (they may shrink with the page)
    thumbnail->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    QLabel* nameLabel = new QLabel(name, card);
    QFont font = nameLabel->font();
    font.setBold(true);
    nameLabel->setFont(font);
    QLabel* titleLabel = new QLabel(sample.value("title").toString(), card);
    titleLabel->setProperty("astroRole", "label");
    titleLabel->setWordWrap(true);
    cardLayout->addWidget(thumbnail);
    cardLayout->addWidget(nameLabel);
    cardLayout->addWidget(titleLabel);
    cardLayout->addStretch(1);
    this->makeClickable(card, [q, name]() { q->loadSample(name); });
    this->SampleCards << card;
    this->SampleThumbnails << thumbnail;
    this->SampleThumbnailPaths << sample.value("thumbnail").toString();
    this->SampleNames << name;
    }
  this->arrange();
  qSlicerAstroTheme::instance()->applyTo(q);
}

//-----------------------------------------------------------------------------
QMenu* qSlicerAstroWelcomeWidgetPrivate::recentMenu() const
{
  qSlicerApplication* app = qSlicerApplication::application();
  QMainWindow* mainWindow = app ? app->mainWindow() : nullptr;
  return mainWindow ? mainWindow->findChild<QMenu*>("RecentlyLoadedMenu") : nullptr;
}

//-----------------------------------------------------------------------------
QList<QAction*> qSlicerAstroWelcomeWidgetPrivate::recentActions() const
{
  QList<QAction*> actions;
  QMenu* menu = this->recentMenu();
  if (!menu)
    {
    return actions;
    }
  for (QAction* action : menu->actions())
    {
    if (action->property("fileParameters").isValid() && action->isEnabled())
      {
      actions << action;
      }
    }
  return actions;
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidgetPrivate::updateRecent()
{
  Q_Q(qSlicerAstroWelcomeWidget);
  // the rows of before
  while (QLayoutItem* item = this->RecentRows->takeAt(0))
    {
    if (QWidget* widget = item->widget())
      {
      this->Actions.remove(widget);
      this->DoubleClicked.remove(widget);
      widget->hide();
      widget->deleteLater();
      }
    delete item;
    }

  // the recent files (File > Recent, with the time they were loaded) and
  // the recent scenes, newest first
  QList<RecentEntry> entries;
  const QVariantMap times = QSettings().value(LoadTimesKey).toMap();
  const QString cleared = QSettings().value(HistoryClearedKey).toString();
  for (QAction* action : this->recentActions())
    {
    RecentEntry entry;
    entry.Path = action->property("fileParameters").toMap().value("fileName").toString();
    const QFileInfo info(entry.Path);
    // the scene file of a saved scene: listed as the saved scene
    if (QFileInfo::exists(info.absoluteDir().filePath("scene.json")))
      {
      continue;
      }
    entry.Name = info.fileName();
    entry.Detail = QDir::toNativeSeparators(info.absolutePath());
    entry.Time = times.value(entry.Path).toString();
    entries << entry;
    }
  const QVariant scenes = RunPython(
    QString("__import__('AstroWorkbenchLib.Scenes', fromlist=['recentJSON']).recentJSON(%1)")
      .arg(MaximumRecentEntries), true);
  for (const QJsonValue& value : QJsonDocument::fromJson(scenes.toString().toUtf8()).array())
    {
    const QJsonObject scene = value.toObject();
    if (scene.value("time").toString() <= cleared)
      {
      continue;
      }
    RecentEntry entry;
    entry.Scene = true;
    entry.Name = scene.value("name").toString();
    entry.Path = scene.value("folder").toString();
    entry.Preview = scene.value("preview").toString();
    entry.Time = scene.value("time").toString();
    QStringList datasets;
    for (const QJsonValue& dataset : scene.value("datasets").toArray())
      {
      datasets << dataset.toString();
      }
    entry.Detail = Tr("Scene") + (datasets.isEmpty() ? QString() : QString::fromUtf8(" · ") + datasets.join(", "));
    entries << entry;
    }
  // known times first (newest first), then the files of unknown time in
  // the order of File > Recent
  std::stable_sort(entries.begin(), entries.end(), [](const RecentEntry& a, const RecentEntry& b)
    {
    if (a.Time.isEmpty() != b.Time.isEmpty())
      {
      return !a.Time.isEmpty();
      }
    return a.Time > b.Time;
    });
  while (entries.size() > MaximumRecentEntries)
    {
    entries.removeLast();
    }

  // a row for each: badge (the picture of a scene), name and folder, kind
  // and when it was opened
  qSlicerAstroTheme* theme = qSlicerAstroTheme::instance();
  const int textWidth = this->Wide ? 300 : 230;
  for (int index = 0; index < entries.size(); index++)
    {
    const RecentEntry& entry = entries[index];
    QFrame* row = new QFrame(this->RecentList);
    row->setObjectName(QString("RecentEntry%1").arg(index));
    row->setProperty("recentKind", entry.Scene ? "scene" : "file");
    row->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    QHBoxLayout* layout = new QHBoxLayout(row);
    layout->setContentsMargins(8, 7, 10, 7);
    layout->setSpacing(12);

    QString kind;
    QString iconName;
    QLabel* badge = new QLabel(row);
    badge->setAlignment(Qt::AlignCenter);
    if (entry.Scene)
      {
      kind = Tr("Scene");
      const QPixmap preview = RoundedThumbnail(entry.Preview, 60, 34, 6., q->devicePixelRatioF());
      if (preview.isNull())
        {
        badge->setProperty("astroRole", "welcomeBadge");
        badge->setPixmap(theme->icon("archive", "accent").pixmap(18, 18));
        }
      else
        {
        badge->setPixmap(preview);
        }
      badge->setFixedSize(preview.isNull() ? QSize(34, 34) : QSize(60, 34));
      }
    else
      {
      RecentKind(entry.Path, kind, iconName);
      badge->setProperty("astroRole", "welcomeBadge");
      badge->setPixmap(theme->icon(iconName, "accent").pixmap(18, 18));
      badge->setFixedSize(34, 34);
      }
    layout->addWidget(badge);

    QVBoxLayout* texts = new QVBoxLayout();
    texts->setSpacing(1);
    QLabel* name = new QLabel(row);
    name->setProperty("astroRole", "welcomeName");
    name->setText(name->fontMetrics().elidedText(entry.Name, Qt::ElideMiddle, textWidth));
    texts->addWidget(name);
    QLabel* detail = new QLabel(row);
    detail->setProperty("astroRole", "label");
    const QString where = entry.Scene ? entry.Detail.section(QString::fromUtf8(" · "), 1)
                                      : RecentLocation(entry.Detail);
    detail->setText(detail->fontMetrics().elidedText(where.isEmpty() ? entry.Detail : where, Qt::ElideMiddle,
                                                     textWidth));
    texts->addWidget(detail);
    layout->addLayout(texts, 1);

    if (!kind.isEmpty())
      {
      QLabel* chip = new QLabel(kind, row);
      chip->setProperty("astroRole", "chip");
      layout->addWidget(chip, 0, Qt::AlignVCenter);
      }
    const QDateTime time = QDateTime::fromString(entry.Time, Qt::ISODate);
    QLabel* when = new QLabel(time.isValid() ? RelativeTime(time.toLocalTime()) : QString(), row);
    when->setProperty("astroRole", "monoLabel");
    when->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    when->setMinimumWidth(when->fontMetrics().horizontalAdvance(Tr("Yesterday %1").arg("00:00 AM")));
    layout->addWidget(when);

    QString toolTip = entry.Scene ? Tr("Open the saved scene %1 (replaces the current scene)").arg(entry.Name) :
                                    Tr("Load %1").arg(QDir::toNativeSeparators(entry.Path));
    if (time.isValid())
      {
      toolTip += "\n" + Tr("Opened %1").arg(QLocale().toString(time.toLocalTime(), QLocale::LongFormat));
      }
    row->setToolTip(toolTip);
    this->makeClickable(row, [q, index]() { q->loadRecentFile(index); }, "recentRow");
    this->RecentRows->addWidget(row);
    }
  this->RecentRows->addStretch(1);
  this->RecentEntries = entries;
  this->RecentEmptyText->setText(Tr("Files and saved scenes you open are listed here."));
  this->RecentEmpty->setVisible(entries.isEmpty());
  this->RecentCount->setText(QString::number(entries.size()));
  this->RecentCount->setVisible(!entries.isEmpty());
  this->RecentScroll->setVisible(!entries.isEmpty());
  this->ClearRecentButton->setVisible(!entries.isEmpty());
  qSlicerAstroTheme::instance()->applyTo(this->Recent);
  QTimer::singleShot(0, q, [this]() { this->fitRecent(); });
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidgetPrivate::fitRecent()
{
  // the rows as tall as they are, at most down to the bottom of the page
  // shown (dashboard: the About and Settings cards still below the panel,
  // the rows scroll in the panel), at least three rows
  if (!this->RecentScroll || !this->RecentList)
    {
    return;
    }
  this->RecentList->adjustSize();
  const int content = this->RecentList->sizeHint().height();
  int available = 440;
  if (this->Wide && this->ScrollArea)
    {
    const int top = this->RecentScroll->mapTo(this->Content, QPoint(0, 0)).y();
    const int below = this->RecentLayout->contentsMargins().bottom() + 1 + this->LeftColumnLayout->spacing()
                      + this->Footer->sizeHint().height() + this->ContentLayout->contentsMargins().bottom();
    available = this->ScrollArea->viewport()->height() - top - below;
    }
  const int rowHeight = this->RecentRows->count() > 1 && this->RecentRows->itemAt(0)->widget() ?
                          this->RecentRows->itemAt(0)->widget()->sizeHint().height() : 50;
  const int height = std::min(content, std::max(3 * rowHeight, available));
  if (this->RecentScroll->height() != height || this->RecentScroll->minimumHeight() != height)
    {
    this->RecentScroll->setFixedHeight(height);
    }
}

//-----------------------------------------------------------------------------
qSlicerAstroWelcomeWidget::qSlicerAstroWelcomeWidget(QWidget* parent)
  : QWidget(parent)
  , d_ptr(new qSlicerAstroWelcomeWidgetPrivate(*this))
{
  Q_D(qSlicerAstroWelcomeWidget);
  d->init();
}

//-----------------------------------------------------------------------------
qSlicerAstroWelcomeWidget::~qSlicerAstroWelcomeWidget()
{
  Q_D(qSlicerAstroWelcomeWidget);
  if (d->OverlayTarget)
    {
    d->OverlayTarget->removeEventFilter(this);
    }
}

//-----------------------------------------------------------------------------
bool qSlicerAstroWelcomeWidget::isWide() const
{
  Q_D(const qSlicerAstroWelcomeWidget);
  return d->Wide;
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidget::setWide(bool wide)
{
  Q_D(qSlicerAstroWelcomeWidget);
  if (d->Wide == wide)
    {
    return;
    }
  d->Wide = wide;
  d->arrange();
  qSlicerAstroTheme::instance()->applyTo(this);
}

//-----------------------------------------------------------------------------
bool qSlicerAstroWelcomeWidget::workbenchMode() const
{
  Q_D(const qSlicerAstroWelcomeWidget);
  return d->WorkbenchMode;
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidget::setWorkbenchMode(bool workbench)
{
  Q_D(qSlicerAstroWelcomeWidget);
  d->WorkbenchMode = workbench;
  d->arrange();
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidget::setOverlayTarget(QWidget* target)
{
  Q_D(qSlicerAstroWelcomeWidget);
  if (d->OverlayTarget)
    {
    d->OverlayTarget->removeEventFilter(this);
    }
  d->OverlayTarget = target;
  if (target)
    {
    this->setParent(target);
    target->installEventFilter(this);
    this->setGeometry(target->rect());
    this->raise();
    }
  d->updateBackground();
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidget::showEvent(QShowEvent* event)
{
  Q_D(qSlicerAstroWelcomeWidget);
  this->QWidget::showEvent(event);
  d->updateSamples();
  d->updateRecent();
  if (d->OverlayTarget)
    {
    this->setGeometry(d->OverlayTarget->rect());
    this->raise();
    }
}

//-----------------------------------------------------------------------------
bool qSlicerAstroWelcomeWidget::eventFilter(QObject* watched, QEvent* event)
{
  Q_D(qSlicerAstroWelcomeWidget);
  if (watched == d->OverlayTarget && event->type() == QEvent::Resize)
    {
    this->setGeometry(d->OverlayTarget->rect());
    }
  if (d->ScrollArea && watched == d->ScrollArea->viewport() && event->type() == QEvent::Resize)
    {
    QTimer::singleShot(0, this, [d]() { d->fitRecent(); });
    }
  if (watched == d->Samples && event->type() == QEvent::Resize && d->Wide)
    {
    // after the resize (not while the layout is being set)
    QTimer::singleShot(0, this, [d]() { d->layoutSamples(); });
    }
  if (d->Actions.contains(watched))
    {
    QWidget* card = qobject_cast<QWidget*>(watched);
    bool activate = false;
    if (event->type() == QEvent::MouseButtonDblClick)
      {
      // the first click activated the card: not the release of the second
      // one (it would load a sample twice)
      d->DoubleClicked.insert(watched);
      return true;
      }
    if (event->type() == QEvent::MouseButtonRelease)
      {
      activate = !d->DoubleClicked.remove(watched);
      }
    else if (event->type() == QEvent::KeyPress)
      {
      const int key = static_cast<QKeyEvent*>(event)->key();
      activate = key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space;
      }
    if (activate && card && card->isEnabled() && d->Actions[watched])
      {
      // run after the event: the action may change the page
      std::function<void()> action = d->Actions[watched];
      QTimer::singleShot(0, this, [action]() { action(); });
      return true;
      }
    }
  return this->QWidget::eventFilter(watched, event);
}

//-----------------------------------------------------------------------------
int qSlicerAstroWelcomeWidget::recentFileCount() const
{
  Q_D(const qSlicerAstroWelcomeWidget);
  return d->RecentEntries.size();
}

//-----------------------------------------------------------------------------
int qSlicerAstroWelcomeWidget::sampleCount() const
{
  Q_D(const qSlicerAstroWelcomeWidget);
  return d->SampleNames.size();
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroWelcomeWidget::sampleNames() const
{
  Q_D(const qSlicerAstroWelcomeWidget);
  return d->SampleNames;
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidget::updateLists()
{
  Q_D(qSlicerAstroWelcomeWidget);
  d->updateSamples();
  d->updateRecent();
}

//-----------------------------------------------------------------------------
bool qSlicerAstroWelcomeWidget::loadRecentFile(int index)
{
  Q_D(qSlicerAstroWelcomeWidget);
  if (index < 0 || index >= d->RecentEntries.size())
    {
    return false;
    }
  const RecentEntry entry = d->RecentEntries[index];
  bool loaded = false;
  if (entry.Scene)
    {
    QString folder = entry.Path;
    folder.replace('\\', "\\\\").replace('\'', "\\'");
    loaded = RunPython(QString("__import__('AstroWorkbenchLib.Scenes', fromlist=['loadScene'])"
                               ".loadScene('%1')").arg(folder), true).toBool();
    }
  else
    {
    // as File > Recent (the same loading options)
    for (QAction* action : d->recentActions())
      {
      if (action->property("fileParameters").toMap().value("fileName").toString() == entry.Path)
        {
        action->trigger();
        loaded = true;
        break;
        }
      }
    }
  if (loaded)
    {
    emit this->dataLoaded();
    }
  d->updateRecent();
  return loaded;
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroWelcomeWidget::recentNames() const
{
  Q_D(const qSlicerAstroWelcomeWidget);
  QStringList names;
  for (const RecentEntry& entry : d->RecentEntries)
    {
    names << entry.Name;
    }
  return names;
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidget::clearRecentFiles()
{
  Q_D(qSlicerAstroWelcomeWidget);
  QMenu* menu = d->recentMenu();
  if (menu)
    {
    for (QAction* action : menu->actions())
      {
      if (action->property("clearMenu").toBool())
        {
        action->trigger();
        break;
        }
      }
    }
  // the recent saved scenes too (the saved scenes themselves are kept)
  QSettings settings;
  settings.setValue(HistoryClearedKey, QDateTime::currentDateTime().toString(Qt::ISODate));
  settings.remove(LoadTimesKey);
  d->updateRecent();
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidget::openData()
{
  qSlicerAstroPageHost::instance()->showOpen();
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidget::openWorkbench()
{
  qSlicerApplication* app = qSlicerApplication::application();
  qSlicerModuleManager* moduleManager = app ? app->moduleManager() : nullptr;
  if (moduleManager && moduleManager->module("AstroWorkbench") && app->layoutManager())
    {
    app->layoutManager()->setCurrentModule("AstroWorkbench");
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidget::openSkySearch()
{
  // the AstroVO module (not a dependency of AstroVolume): its showBrowser slot
  qSlicerApplication* app = qSlicerApplication::application();
  qSlicerModuleManager* moduleManager = app ? app->moduleManager() : nullptr;
  QObject* module = moduleManager ? moduleManager->module("AstroVO") : nullptr;
  if (module)
    {
    QMetaObject::invokeMethod(module, "showBrowser");
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidget::openDocumentation()
{
  QDesktopServices::openUrl(QUrl("https://www.davidepunzo.com/SlicerAstro/"));
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidget::showAbout()
{
  // the About window of the AstroWorkbench (one window for both)
  RunPython("from AstroWorkbenchLib import About\nAbout.showAbout()", false);
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidget::editApplicationSettings()
{
  // the settings of SlicerAstro
  qSlicerAstroSettingsPage::showSettings(this->window());
}

//-----------------------------------------------------------------------------
bool qSlicerAstroWelcomeWidget::loadSample(const QString& name)
{
  Q_D(qSlicerAstroWelcomeWidget);
  if (!d->ProgressSample.isEmpty() && d->ProgressStage != "failed")
    {
    // one sample at a time
    return false;
    }
  bool started = false;
#ifdef Slicer_USE_PYTHONQT
  QString safeName = name;
  safeName.remove('\'').remove('\\');
  qSlicerApplication* app = qSlicerApplication::application();
  if (app && app->pythonManager())
    {
    this->setSampleProgress(name, 0., "load");
    // downloaded without blocking the application (AstroSampleData
    // loadSampleInBackground): the progress and the end reported to this
    // widget (bound to the callbacks, then removed from the Python namespace)
    const QString widget = QString("_astroWelcomeWidget%1").arg(reinterpret_cast<quintptr>(this));
    app->pythonManager()->addObjectToPythonMain(widget, this);
    started = RunPython(QString("__import__('AstroSampleData').loadSampleInBackground('%1', "
                                "progress=lambda fraction, stage, widget=%2: "
                                "widget.setSampleProgress('%1', fraction, stage), "
                                "done=lambda node, widget=%2: widget.onSampleLoaded('%1', node is not None))")
                          .arg(safeName, widget), true).toBool();
    RunPython(QString("del %1").arg(widget), false);
    }
#endif
  if (!started)
    {
    this->onSampleLoaded(name, false);
    }
  return started;
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidget::onSampleLoaded(const QString& name, bool loaded)
{
  if (loaded)
    {
    this->setSampleProgress(name, 0., QString());
    emit this->sampleLoaded(name, true);
    emit this->dataLoaded();
    return;
    }
  // on the thumbnail for a while (no dialog), until the next click
  this->setSampleProgress(name, 0., "failed");
  emit this->sampleLoaded(name, false);
  QTimer::singleShot(5000, this, [this, name]() {
    Q_D(qSlicerAstroWelcomeWidget);
    if (d->ProgressSample == name && d->ProgressStage == "failed")
      {
      this->setSampleProgress(name, 0., QString());
      }
    });
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidget::setSampleProgress(const QString& name, double fraction, const QString& stage)
{
  Q_D(qSlicerAstroWelcomeWidget);
  const int previous = d->SampleNames.indexOf(d->ProgressSample);
  d->ProgressSample = stage.isEmpty() ? QString() : name;
  d->ProgressStage = stage;
  d->ProgressFraction = fraction;
  if (previous >= 0)
    {
    d->updateSampleThumbnail(previous);
    }
  const int index = d->SampleNames.indexOf(name);
  if (index < 0)
    {
    return;
    }
  if (index != previous)
    {
    d->updateSampleThumbnail(index);
    }
  if (stage == "load")
    {
    // the loading of the files blocks the event loop: the thumbnail painted
    // now (the download does not block it)
    d->SampleThumbnails[index]->repaint();
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroWelcomeWidget::setThemeMode(const QString& mode)
{
  qSlicerAstroTheme::instance()->setMode(mode);
}
