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

==============================================================================*/

// Qt includes
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHash>
#include <QHeaderView>
#include <QIcon>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QListWidget>
#include <QLocale>
#include <QMainWindow>
#include <QMenu>
#include <QMessageBox>
#include <QPixmap>
#include <QPixmapCache>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSet>
#include <QSettings>
#include <QSignalBlocker>
#include <QSplitter>
#include <QSqlQuery>
#include <QSqlQueryModel>
#include <QSqlRecord>
#include <QStackedWidget>
#include <QTableView>
#include <QTableWidget>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

// Slicer includes
#include <qSlicerApplication.h>
#include <qSlicerCoreApplication.h>
#include <qSlicerCoreIOManager.h>
#include <qSlicerPythonManager.h>

// MRML includes
#include <vtkMRMLNode.h>
#include <vtkMRMLScene.h>
#include <vtkMRMLStorageNode.h>

// VTK includes
#include <vtkCollection.h>
#include <vtkNew.h>
#include <vtkSmartPointer.h>

// STD includes
#include <cmath>
#include <functional>

// AstroVolume includes
#include <qSlicerAstroMessageWidget.h>
#include <qSlicerAstroSettingsDialog.h>
#include <qSlicerAstroTheme.h>
#include <qSlicerAstroValueField.h>

#include "qSlicerAstroVOBrowser.h"
#include "qSlicerAstroVODatabase.h"
#include "qSlicerAstroVOJobManager.h"

namespace
{
const double SpeedOfLight = 299792.458; // km/s
const double HIRestWavelength = 0.21106114054160; // m
const char* GeometryKey = "SlicerAstro/VOBrowserGeometry";
const char* ImportKey = "SlicerAstro/VOImportWhenDownloaded";
const int MaximumRows = 1000;
const int QueryTimeout = 120;

QPointer<qSlicerAstroVOBrowser> Instance;
QString PythonPath;

QString Tr(const char* text)
{
  return qSlicerAstroVOBrowser::tr(text);
}

/// The choices of the window (size, view) are kept, except in the tests
bool KeepChoices()
{
  qSlicerApplication* app = qSlicerApplication::application();
  return !app || !app->testAttribute(qSlicerCoreApplication::AA_EnableTesting);
}

QString Number(double value, int digits = 4)
{
  return QString::number(value, 'g', digits).replace('-', QChar(0x2212));
}

QString AngleText(double degrees)
{
  if (!std::isfinite(degrees))
    {
    return QString();
    }
  if (std::fabs(degrees) < 1. / 60.)
    {
    return Number(degrees * 3600., 3) + "″";
    }
  if (std::fabs(degrees) < 1.)
    {
    return Number(degrees * 60., 3) + "′";
    }
  return Number(degrees, 3) + "°";
}

QString SizeText(double bytes)
{
  if (bytes <= 0.)
    {
    return QString();
    }
  if (bytes >= 1.e12)
    {
    return QString("%1 TB").arg(bytes / 1.e12, 0, 'f', 1);
    }
  if (bytes >= 1.e9)
    {
    return QString("%1 GB").arg(bytes / 1.e9, 0, 'f', 1);
    }
  if (bytes >= 1.e6)
    {
    return QString("%1 MB").arg(bytes / 1.e6, 0, 'f', 1);
    }
  return QString("%1 kB").arg(std::max(1., bytes / 1.e3), 0, 'f', 0);
}

bool IsHI(double emMinimum, double emMaximum)
{
  return emMinimum > 0.19 && emMaximum < 0.25;
}

double VelocityOfWavelength(double wavelength)
{
  return SpeedOfLight * (wavelength / HIRestWavelength - 1.);
}

double WavelengthOfVelocity(double velocity)
{
  return HIRestWavelength * (1. + velocity / SpeedOfLight);
}

/// A spectral range in the unit of its domain: frequency for radio and
/// (sub)millimetre (longer than 100 µm, below 3 THz), wavelength otherwise
QString SpectralText(const QVariant& minimum, const QVariant& maximum, bool velocities = false)
{
  if (minimum.isNull() || maximum.isNull())
    {
    return QString();
    }
  const double low = minimum.toDouble();
  const double high = maximum.toDouble();
  if (low <= 0. || high <= 0.)
    {
    return QString();
    }
  QString text;
  const QString dash = QString(" – ");
  if (low >= 1.e-4)
    {
    const double frequencyHigh = SpeedOfLight * 1.e3 / low;
    const double frequencyLow = SpeedOfLight * 1.e3 / high;
    if (frequencyHigh >= 1.e9)
      {
      text = Number(frequencyLow / 1.e9, 5) + dash + Number(frequencyHigh / 1.e9, 5) + " GHz";
      }
    else
      {
      text = Number(frequencyLow / 1.e6, 5) + dash + Number(frequencyHigh / 1.e6, 5) + " MHz";
      }
    if (velocities && IsHI(low, high))
      {
      text += QString(" (HI %1%2%3 km/s)").arg(Number(VelocityOfWavelength(low), 5), dash,
                                               Number(VelocityOfWavelength(high), 5));
      }
    }
  else if (low >= 1.e-6)
    {
    text = Number(low * 1.e6, 4) + dash + Number(high * 1.e6, 4) + " µm";
    }
  else
    {
    text = Number(low * 1.e9, 4) + dash + Number(high * 1.e9, 4) + " nm";
    }
  return text;
}

QString SemanticsText(const QString& semantics)
{
  static const QHash<QString, QString> names = {
    {"#this", Tr("Data")}, {"#preview", Tr("Preview")}, {"#thumbnail", Tr("Thumbnail")},
    {"#cutout", Tr("Cutout service")}, {"#package", Tr("Package")}, {"#progenitor", Tr("Raw data")},
    {"#auxiliary", Tr("Auxiliary")}, {"#calibration", Tr("Calibration")}, {"#documentation", Tr("Documentation")},
    {"#derivation", Tr("Derived data")}, {"#coderived", Tr("Co-derived data")}, {"#counterpart", Tr("Counterpart")}};
  if (names.contains(semantics))
    {
    return names.value(semantics);
    }
  QString text = semantics;
  text.remove('#');
  return text;
}

/// A short name of a media type (e.g. FITS, DataLink, PNG)
QString FormatText(const QString& contentType)
{
  const QString type = contentType.toLower();
  if (type.contains("datalink"))
    {
    return "DataLink";
    }
  if (type.contains("votable"))
    {
    return "VOTable";
    }
  if (type.contains("fits"))
    {
    return "FITS";
    }
  static const QHash<QString, QString> names = {
    {"image/png", "PNG"}, {"image/jpeg", "JPEG"}, {"image/gif", "GIF"}, {"application/x-tar", "tar"},
    {"application/tar", "tar"}, {"application/gzip", "gzip"}, {"application/x-gzip", "gzip"},
    {"application/zip", "zip"}, {"application/pdf", "PDF"}, {"text/plain", "text"}, {"text/html", "HTML"},
    {"text/csv", "CSV"}, {"application/json", "JSON"}};
  const QString base = type.section(';', 0, 0).trimmed();
  return names.value(base, base.section('/', -1));
}

bool IsFITSName(const QString& name)
{
  const QString lower = name.toLower();
  return lower.endsWith(".fits") || lower.endsWith(".fit") || lower.endsWith(".fts") || lower.endsWith(".fits.gz") ||
         lower.endsWith(".fit.gz") || lower.endsWith(".fz") || lower.endsWith(".fits.fz");
}

bool IsFITSType(const QString& contentType)
{
  const QString lower = contentType.toLower();
  return lower.contains("fits");
}

QString SafeName(const QString& name)
{
  QString safe = name;
  safe.replace(QRegularExpression("[^A-Za-z0-9._+-]+"), "_");
  while (safe.startsWith('.') || safe.startsWith('_'))
    {
    safe.remove(0, 1);
    }
  return safe.left(150);
}

QString UniquePath(const QString& path)
{
  if (!QFileInfo::exists(path) && !QFileInfo::exists(path + ".part"))
    {
    return path;
    }
  const QFileInfo info(path);
  QString base = info.fileName();
  QString suffix;
  const QStringList multiple = {".fits.gz", ".fits.fz", ".fit.gz"};
  for (const QString& extension : multiple)
    {
    if (base.toLower().endsWith(extension))
      {
      suffix = base.right(extension.size());
      base.chop(extension.size());
      }
    }
  if (suffix.isEmpty() && base.contains('.'))
    {
    suffix = base.mid(base.lastIndexOf('.'));
    base = base.left(base.lastIndexOf('.'));
    }
  for (int index = 2; index < 10000; ++index)
    {
    const QString candidate = info.dir().absoluteFilePath(QString("%1-%2%3").arg(base).arg(index).arg(suffix));
    if (!QFileInfo::exists(candidate) && !QFileInfo::exists(candidate + ".part"))
      {
      return candidate;
      }
    }
  return path;
}

QLabel* Overline(const QString& text, QWidget* parent)
{
  QLabel* label = new QLabel(text, parent);
  qSlicerAstroTheme::setLabelRole(label, "overline");
  return label;
}

QLabel* Note(const QString& text, QWidget* parent)
{
  QLabel* label = new QLabel(text, parent);
  label->setProperty("astroRole", "label");
  label->setWordWrap(true);
  return label;
}

//-----------------------------------------------------------------------------
/// A model of a query with the values of a row by column name.
/// QSqlQueryModel::record(row) reads them through data(), which the models
/// override (and they show fewer columns than the query has).
class QueryModel : public QSqlQueryModel
{
public:
  explicit QueryModel(QObject* parent)
    : QSqlQueryModel(parent)
  {
  }
  /// No query on the connection of the VO folder (closed or reopened).
  /// clear() keeps a result of the driver of the connection: a later clear()
  /// would use the driver after the connection is removed.
  void detach()
  {
    this->setQuery(QSqlQuery());
  }
  QSqlRecord rowRecord(int row) const
  {
    QSqlRecord record = this->QSqlQueryModel::record();
    for (int column = 0; column < record.count(); ++column)
      {
      record.setValue(column, this->QSqlQueryModel::data(this->createIndex(row, column), Qt::DisplayRole));
      }
    return record;
  }
};

//-----------------------------------------------------------------------------
/// The searches, newest first
class SearchesModel : public QueryModel
{
public:
  explicit SearchesModel(QObject* parent)
    : QueryModel(parent)
  {
  }
  void refresh(const QSqlDatabase& database)
  {
    if (!database.isOpen())
      {
      this->detach();
      return;
      }
    this->setQuery("SELECT s.id, s.target, s.created, s.status, s.spectral, s.product_type, s.radius, "
                   "(SELECT COUNT(*) FROM results r WHERE r.search_id = s.id) AS results "
                   "FROM searches s ORDER BY s.id DESC", database);
    while (this->canFetchMore())
      {
      this->fetchMore();
      }
  }
  int columnCount(const QModelIndex& parent = QModelIndex()) const override
  {
    return parent.isValid() ? 0 : 1;
  }
  QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override
  {
    if (!index.isValid())
      {
      return QVariant();
      }
    const QSqlRecord record = this->rowRecord(index.row());
    if (role == Qt::UserRole)
      {
      return record.value("id");
      }
    const QString status = record.value("status").toString();
    const int results = record.value("results").toInt();
    const QDateTime created = QDateTime::fromString(record.value("created").toString(), Qt::ISODate);
    QString when = created.isValid() ? QLocale().toString(created.toLocalTime(), QLocale::ShortFormat) : QString();
    if (role == Qt::DisplayRole)
      {
      QString second = status == "running" ? Tr("searching...") :
                                             (results == 1 ? Tr("1 result") : Tr("%1 results").arg(results));
      if (status == "failed")
        {
        second = Tr("failed");
        }
      return QString("%1\n%2 · %3").arg(record.value("target").toString(), second, when);
      }
    if (role == Qt::ToolTipRole)
      {
      QStringList lines;
      lines << record.value("target").toString();
      lines << Tr("Within %1").arg(AngleText(record.value("radius").toDouble()));
      const QString type = record.value("product_type").toString();
      lines << (type.isEmpty() ? Tr("All types of data") : Tr("Type: %1").arg(type));
      if (!record.value("spectral").toString().isEmpty())
        {
        lines << record.value("spectral").toString();
        }
      lines << when;
      return lines.join('\n');
      }
    return QVariant();
  }
};

//-----------------------------------------------------------------------------
/// The results of a search, paged from the database
class ResultsModel : public QueryModel
{
public:
  enum Columns
  {
    CollectionColumn = 0,
    FacilityColumn,
    TargetColumn,
    TypeColumn,
    SpectralColumn,
    ResolutionColumn,
    SizeColumn,
    DistanceColumn,
    ArchiveColumn,
    CardColumn,
    ColumnCount
  };

  explicit ResultsModel(QObject* parent)
    : QueryModel(parent)
  {
  }

  qSlicerAstroVODatabase* Database{nullptr};
  int Search{-1};
  int SortColumn{DistanceColumn};
  Qt::SortOrder Order{Qt::AscendingOrder};
  QSet<int> Requested;
  QHash<int, QString> Thumbnails;
  std::function<void(int)> ThumbnailNeeded;

  void refresh()
  {
    if (!this->Database || !this->Database->isOpen() || this->Search < 0)
      {
      this->detach();
      return;
      }
    static const char* orders[ColumnCount] = {
      "results.obs_collection COLLATE NOCASE", "results.facility_name COLLATE NOCASE, results.instrument_name",
      "results.target_name COLLATE NOCASE", "results.dataproduct_type", "results.em_min", "results.s_resolution",
      "results.access_estsize", "results.separation", "services.name COLLATE NOCASE", "results.separation"};
    const QString order = QString("%1 %2, results.id").arg(orders[this->SortColumn],
                                                           this->Order == Qt::AscendingOrder ? "ASC" : "DESC");
    this->setQuery(QString("SELECT results.id, results.obs_collection, results.facility_name, results.instrument_name, "
                           "results.target_name, results.dataproduct_type, results.em_min, results.em_max, "
                           "results.s_resolution, results.access_estsize, results.separation, results.thumbnail, "
                           "results.calib_level, results.obs_publisher_did, services.name AS service "
                           "FROM results JOIN services ON services.id = results.service_id "
                           "WHERE results.search_id = %1 ORDER BY %2").arg(this->Search).arg(order),
                   this->Database->database());
  }

  int resultId(int row) const
  {
    return this->rowRecord(row).value("id").toInt();
  }

  int rowOfResult(int id)
  {
    for (int row = 0; row < this->rowCount(); ++row)
      {
      if (this->resultId(row) == id)
        {
        return row;
        }
      }
    return -1;
  }

  QString thumbnailFile(int id)
  {
    if (this->Thumbnails.contains(id))
      {
      return this->Thumbnails.value(id);
      }
    QString found;
    if (this->Database)
      {
      const QDir folder(this->Database->thumbnailsDirectory());
      const QStringList extensions = {"jpg", "png", "gif"};
      for (const QString& extension : extensions)
        {
        const QString path = folder.absoluteFilePath(QString("%1.%2").arg(id).arg(extension));
        if (QFileInfo::exists(path))
          {
          found = path;
          break;
          }
        }
      }
    this->Thumbnails.insert(id, found);
    return found;
  }

  void thumbnailChanged(int id)
  {
    this->Thumbnails.remove(id);
    const int row = this->rowOfResult(id);
    if (row >= 0)
      {
      emit this->dataChanged(this->index(row, 0), this->index(row, ColumnCount - 1));
      }
  }

  int columnCount(const QModelIndex& parent = QModelIndex()) const override
  {
    return parent.isValid() ? 0 : ColumnCount;
  }

  QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override
  {
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
      {
      return QVariant();
      }
    switch (section)
      {
      case CollectionColumn: return Tr("Collection");
      case FacilityColumn: return Tr("Telescope");
      case TargetColumn: return Tr("Target");
      case TypeColumn: return Tr("Type");
      case SpectralColumn: return Tr("Spectral range");
      case ResolutionColumn: return Tr("Resolution");
      case SizeColumn: return Tr("Size");
      case DistanceColumn: return Tr("Distance");
      case ArchiveColumn: return Tr("Archive");
      case CardColumn: return Tr("Card");
      default: return QVariant();
      }
  }

  void sort(int column, Qt::SortOrder order) override
  {
    if (column < 0 || column >= ColumnCount)
      {
      return;
      }
    this->SortColumn = column;
    this->Order = order;
    this->refresh();
  }

  QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override
  {
    if (!index.isValid())
      {
      return QVariant();
      }
    ResultsModel* self = const_cast<ResultsModel*>(this);
    const QSqlRecord record = this->rowRecord(index.row());
    const int id = record.value("id").toInt();
    if (role == Qt::UserRole)
      {
      return id;
      }
    const QString facility = record.value("facility_name").toString();
    const QString instrument = record.value("instrument_name").toString();
    QString telescope = facility;
    if (!instrument.isEmpty() && instrument != facility)
      {
      telescope = facility.isEmpty() ? instrument : QString("%1 · %2").arg(facility, instrument);
      }
    const QString collection = record.value("obs_collection").toString();
    const QString target = record.value("target_name").toString();
    if (role == Qt::DecorationRole && (index.column() == CollectionColumn || index.column() == CardColumn))
      {
      const QString path = self->thumbnailFile(id);
      if (path.isEmpty())
        {
        if (record.value("thumbnail").isNull() && !self->Requested.contains(id) && self->ThumbnailNeeded)
          {
          self->Requested.insert(id);
          self->ThumbnailNeeded(id);
          }
        return qSlicerAstroTheme::instance()->icon("telescope", "subtle");
        }
      QPixmap pixmap;
      const QString key = QString("astrovo:%1").arg(path);
      if (!QPixmapCache::find(key, &pixmap))
        {
        pixmap.load(path);
        if (!pixmap.isNull())
          {
          pixmap = pixmap.scaled(160, 160, Qt::KeepAspectRatio, Qt::SmoothTransformation);
          QPixmapCache::insert(key, pixmap);
          }
        }
      return pixmap.isNull() ? QVariant(qSlicerAstroTheme::instance()->icon("telescope", "subtle")) :
                               QVariant(QIcon(pixmap));
      }
    if (role == Qt::ToolTipRole)
      {
      QStringList lines;
      lines << (collection.isEmpty() ? record.value("service").toString() : collection);
      if (!telescope.isEmpty())
        {
        lines << telescope;
        }
      if (!target.isEmpty())
        {
        lines << Tr("Target: %1").arg(target);
        }
      const QString spectral = SpectralText(record.value("em_min"), record.value("em_max"), true);
      if (!spectral.isEmpty())
        {
        lines << spectral;
        }
      lines << record.value("obs_publisher_did").toString();
      return lines.join('\n');
      }
    if (role == Qt::TextAlignmentRole && (index.column() == ResolutionColumn || index.column() == SizeColumn ||
                                          index.column() == DistanceColumn))
      {
      return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);
      }
    if (role != Qt::DisplayRole)
      {
      return QVariant();
      }
    switch (index.column())
      {
      case CollectionColumn:
        return collection.isEmpty() ? record.value("service").toString() : collection;
      case FacilityColumn:
        return telescope;
      case TargetColumn:
        return target;
      case TypeColumn:
        return record.value("dataproduct_type");
      case SpectralColumn:
        return SpectralText(record.value("em_min"), record.value("em_max"));
      case ResolutionColumn:
        return record.value("s_resolution").isNull() ? QString() :
                                                         AngleText(record.value("s_resolution").toDouble() / 3600.);
      case SizeColumn:
        return record.value("access_estsize").isNull() ? QString() :
                                                           SizeText(record.value("access_estsize").toDouble() * 1.e3);
      case DistanceColumn:
        return record.value("separation").isNull() ? QString() : AngleText(record.value("separation").toDouble());
      case ArchiveColumn:
        return record.value("service");
      case CardColumn:
        {
        QString second = target.isEmpty() ? telescope : target;
        return QString("%1\n%2").arg(collection.isEmpty() ? record.value("service").toString() : collection, second);
        }
      default:
        return QVariant();
      }
  }
};
} // end of anonymous namespace

//-----------------------------------------------------------------------------
class qSlicerAstroVOBrowserPrivate
{
  Q_DECLARE_PUBLIC(qSlicerAstroVOBrowser);

protected:
  qSlicerAstroVOBrowser* const q_ptr;

public:
  qSlicerAstroVOBrowserPrivate(qSlicerAstroVOBrowser& object);
  void init();
  QWidget* createSearchBar();
  QWidget* createDetails();
  QWidget* createJobsPanel();
  void updateSpectralFields();
  void updateServicesMenu();
  void updateSearchStatus();
  void updateDetails();
  void updateProducts();
  void updateFiles();
  void updateCutout();
  void updateStatusBar();
  void scheduleResultsRefresh();
  void refreshResults();
  void startQueries(int search);
  void queryFinished(int search);
  void requestThumbnail(int result);
  void downloadFinished(int resultId, int productId, const QVariantMap& download, const QString& cutout, bool import);
  QStringList keptFiles() const;
  int selectedProduct() const;
  QVariantMap sodaService(int result) const;
  void showPackagesMessage(const QStringList& packages);

  qSlicerAstroVODatabase* Database{nullptr};
  qSlicerAstroVOJobManager* Jobs{nullptr};
  SearchesModel* Searches{nullptr};
  ResultsModel* Results{nullptr};
  int CurrentSearch{-1};
  int CurrentResult{-1};
  QHash<int, int> PendingQueries;
  QHash<int, QList<int>> SearchJobs;
  QSet<int> ProductsRequested;
  /// The VO folder of the settings when the database was last opened from them
  QString SettingsDirectory;
  QTimer* ResultsTimer{nullptr};
  QTimer* SearchesTimer{nullptr};

  // search bar
  QLineEdit* TargetEdit{nullptr};
  qSlicerAstroValueField* RadiusField{nullptr};
  QComboBox* TypeCombo{nullptr};
  QComboBox* SpectralCombo{nullptr};
  qSlicerAstroValueField* SpectralMinimumField{nullptr};
  qSlicerAstroValueField* SpectralMaximumField{nullptr};
  QPushButton* SearchButton{nullptr};
  QPushButton* StopButton{nullptr};
  QToolButton* ServicesButton{nullptr};
  QMenu* ServicesMenu{nullptr};
  qSlicerAstroMessageWidget* SearchMessage{nullptr};

  // searches and results
  QListView* SearchesView{nullptr};
  QLabel* SearchTitle{nullptr};
  QLabel* SearchStatus{nullptr};
  QStackedWidget* ResultsStack{nullptr};
  QTableView* ResultsTable{nullptr};
  QListView* ResultsCards{nullptr};
  QToolButton* TableButton{nullptr};
  QToolButton* CardsButton{nullptr};

  // details
  QWidget* Details{nullptr};
  QLabel* DetailsEmpty{nullptr};
  QLabel* DetailsPicture{nullptr};
  QLabel* DetailsPictureNote{nullptr};
  QLabel* DetailsTitle{nullptr};
  QLabel* DetailsFields{nullptr};
  qSlicerAstroMessageWidget* DetailsMessage{nullptr};
  QTableWidget* ProductsTable{nullptr};
  QPushButton* DownloadButton{nullptr};
  QFrame* CutoutFrame{nullptr};
  qSlicerAstroValueField* CutoutRAField{nullptr};
  qSlicerAstroValueField* CutoutDecField{nullptr};
  qSlicerAstroValueField* CutoutRadiusField{nullptr};
  QCheckBox* CutoutSpectralCheckBox{nullptr};
  qSlicerAstroValueField* CutoutMinimumField{nullptr};
  qSlicerAstroValueField* CutoutMaximumField{nullptr};
  QString CutoutSpectralUnit;
  QPushButton* CutoutButton{nullptr};
  QListWidget* FilesList{nullptr};
  QPushButton* ImportButton{nullptr};
  QPushButton* FolderButton{nullptr};
  QPushButton* RemoveFileButton{nullptr};
  QCheckBox* ImportCheckBox{nullptr};

  // jobs
  QWidget* JobsPanel{nullptr};
  QTableView* JobsView{nullptr};
  QToolButton* JobsButton{nullptr};
  QLabel* StatusLabel{nullptr};
};

//-----------------------------------------------------------------------------
qSlicerAstroVOBrowserPrivate::qSlicerAstroVOBrowserPrivate(qSlicerAstroVOBrowser& object)
  : q_ptr(&object)
{
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::init()
{
  Q_Q(qSlicerAstroVOBrowser);
  q->setObjectName("AstroVOBrowser");
  q->setWindowTitle(Tr("SlicerAstro – Sky search"));
  q->setWindowIcon(qSlicerAstroTheme::instance()->icon("module-sky-search-vo", "accent"));
  q->setMinimumSize(900, 560);

  this->Database = new qSlicerAstroVODatabase(q);
  this->Jobs = new qSlicerAstroVOJobManager(q);
  this->Jobs->setDatabase(this->Database);
  this->Jobs->setPythonPath(PythonPath);
  this->Searches = new SearchesModel(q);
  this->Results = new ResultsModel(q);
  this->Results->Database = this->Database;
  this->Results->ThumbnailNeeded = [this](int id) { this->requestThumbnail(id); };
  this->ResultsTimer = new QTimer(q);
  this->ResultsTimer->setSingleShot(true);
  this->ResultsTimer->setInterval(300);
  QObject::connect(this->ResultsTimer, &QTimer::timeout, q, [this]() { this->refreshResults(); });
  this->SearchesTimer = new QTimer(q);
  this->SearchesTimer->setSingleShot(true);
  this->SearchesTimer->setInterval(200);
  QObject::connect(this->SearchesTimer, &QTimer::timeout, q, [this]()
    {
    const int current = this->CurrentSearch;
    this->Searches->refresh(this->Database->database());
    for (int row = 0; row < this->Searches->rowCount(); ++row)
      {
      if (this->Searches->index(row, 0).data(Qt::UserRole).toInt() == current)
        {
        const QSignalBlocker blocker(this->SearchesView->selectionModel());
        this->SearchesView->setCurrentIndex(this->Searches->index(row, 0));
        }
      }
    this->updateSearchStatus();
    });

  QVBoxLayout* layout = new QVBoxLayout(q);
  layout->setContentsMargins(16, 14, 16, 10);
  layout->setSpacing(10);
  layout->addWidget(this->createSearchBar());

  QSplitter* splitter = new QSplitter(Qt::Horizontal, q);
  splitter->setObjectName("AstroVOSplitter");
  splitter->setChildrenCollapsible(false);

  // searches
  QWidget* history = new QWidget(splitter);
  QVBoxLayout* historyLayout = new QVBoxLayout(history);
  historyLayout->setContentsMargins(0, 0, 0, 0);
  historyLayout->setSpacing(6);
  historyLayout->addWidget(Overline(Tr("Searches"), history));
  this->SearchesView = new QListView(history);
  this->SearchesView->setObjectName("AstroVOSearchesView");
  this->SearchesView->setModel(this->Searches);
  this->SearchesView->setEditTriggers(QAbstractItemView::NoEditTriggers);
  this->SearchesView->setContextMenuPolicy(Qt::CustomContextMenu);
  this->SearchesView->setSpacing(2);
  historyLayout->addWidget(this->SearchesView, 1);
  history->setMinimumWidth(170);

  // results
  QWidget* results = new QWidget(splitter);
  QVBoxLayout* resultsLayout = new QVBoxLayout(results);
  resultsLayout->setContentsMargins(0, 0, 0, 0);
  resultsLayout->setSpacing(6);
  QHBoxLayout* resultsHeader = new QHBoxLayout();
  this->SearchTitle = new QLabel(results);
  qSlicerAstroTheme::setLabelRole(this->SearchTitle, "section");
  this->SearchTitle->setObjectName("AstroVOSearchTitle");
  resultsHeader->addWidget(this->SearchTitle, 1);
  this->TableButton = new QToolButton(results);
  this->TableButton->setObjectName("AstroVOTableButton");
  this->TableButton->setIcon(qSlicerAstroTheme::instance()->icon("table", "text"));
  this->TableButton->setToolTip(Tr("Results as a table"));
  this->TableButton->setCheckable(true);
  this->CardsButton = new QToolButton(results);
  this->CardsButton->setObjectName("AstroVOCardsButton");
  this->CardsButton->setIcon(qSlicerAstroTheme::instance()->icon("grid", "text"));
  this->CardsButton->setToolTip(Tr("Results as cards with their pictures"));
  this->CardsButton->setCheckable(true);
  resultsHeader->addWidget(this->TableButton);
  resultsHeader->addWidget(this->CardsButton);
  resultsLayout->addLayout(resultsHeader);
  this->SearchStatus = Note(QString(), results);
  this->SearchStatus->setObjectName("AstroVOSearchStatus");
  this->SearchStatus->setTextFormat(Qt::RichText);
  resultsLayout->addWidget(this->SearchStatus);
  this->ResultsStack = new QStackedWidget(results);
  this->ResultsTable = new QTableView(this->ResultsStack);
  this->ResultsTable->setObjectName("AstroVOResultsTable");
  this->ResultsTable->setModel(this->Results);
  this->ResultsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
  this->ResultsTable->setSelectionMode(QAbstractItemView::SingleSelection);
  this->ResultsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
  this->ResultsTable->setSortingEnabled(true);
  this->ResultsTable->sortByColumn(ResultsModel::DistanceColumn, Qt::AscendingOrder);
  this->ResultsTable->setIconSize(QSize(32, 32));
  this->ResultsTable->verticalHeader()->setVisible(false);
  this->ResultsTable->verticalHeader()->setDefaultSectionSize(38);
  this->ResultsTable->horizontalHeader()->setStretchLastSection(true);
  this->ResultsTable->setColumnHidden(ResultsModel::CardColumn, true);
  const int widths[ResultsModel::CardColumn] = {170, 170, 130, 70, 200, 90, 80, 80, 80};
  for (int column = 0; column < ResultsModel::CardColumn; ++column)
    {
    this->ResultsTable->horizontalHeader()->resizeSection(column, widths[column]);
    }
  this->ResultsTable->setWordWrap(false);
  this->ResultsCards = new QListView(this->ResultsStack);
  this->ResultsCards->setObjectName("AstroVOResultsCards");
  this->ResultsCards->setModel(this->Results);
  this->ResultsCards->setModelColumn(ResultsModel::CardColumn);
  this->ResultsCards->setViewMode(QListView::IconMode);
  this->ResultsCards->setResizeMode(QListView::Adjust);
  this->ResultsCards->setMovement(QListView::Static);
  this->ResultsCards->setIconSize(QSize(150, 150));
  this->ResultsCards->setGridSize(QSize(176, 206));
  this->ResultsCards->setUniformItemSizes(true);
  this->ResultsCards->setWordWrap(true);
  this->ResultsCards->setSpacing(6);
  this->ResultsCards->setEditTriggers(QAbstractItemView::NoEditTriggers);
  this->ResultsCards->setSelectionModel(this->ResultsTable->selectionModel());
  this->ResultsStack->addWidget(this->ResultsTable);
  this->ResultsStack->addWidget(this->ResultsCards);
  resultsLayout->addWidget(this->ResultsStack, 1);

  QScrollArea* detailsArea = new QScrollArea(splitter);
  detailsArea->setObjectName("AstroVODetailsArea");
  detailsArea->setWidgetResizable(true);
  detailsArea->setFrameShape(QFrame::NoFrame);
  detailsArea->setWidget(this->createDetails());
  detailsArea->setMinimumWidth(320);

  splitter->addWidget(history);
  splitter->addWidget(results);
  splitter->addWidget(detailsArea);
  splitter->setStretchFactor(0, 0);
  splitter->setStretchFactor(1, 1);
  splitter->setStretchFactor(2, 0);
  splitter->setSizes(QList<int>() << 220 << 700 << 360);
  layout->addWidget(splitter, 1);
  layout->addWidget(this->createJobsPanel());

  // status bar
  QHBoxLayout* status = new QHBoxLayout();
  status->setSpacing(8);
  this->StatusLabel = Note(QString(), q);
  this->StatusLabel->setObjectName("AstroVOStatusLabel");
  this->StatusLabel->setWordWrap(false);
  this->StatusLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
  status->addWidget(this->StatusLabel, 1);
  QPushButton* settings = new QPushButton(qSlicerAstroTheme::instance()->icon("settings", "text"), Tr("Settings"), q);
  settings->setObjectName("AstroVOSettingsButton");
  settings->setToolTip(Tr("Settings of SlicerAstro: VO folder, its maximum size, parallel queries"));
  status->addWidget(settings);
  this->JobsButton = new QToolButton(q);
  this->JobsButton->setObjectName("AstroVOJobsButton");
  this->JobsButton->setCheckable(true);
  this->JobsButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  this->JobsButton->setIcon(qSlicerAstroTheme::instance()->icon("list", "text"));
  this->JobsButton->setText(Tr("Jobs"));
  this->JobsButton->setToolTip(Tr("Show the jobs: searches, products, downloads"));
  status->addWidget(this->JobsButton);
  layout->addLayout(status);

  // connections
  QObject::connect(this->SearchesView->selectionModel(), &QItemSelectionModel::currentChanged, q,
                   [this](const QModelIndex& current, const QModelIndex&)
    {
    Q_Q(qSlicerAstroVOBrowser);
    if (current.isValid())
      {
      q->showSearch(current.data(Qt::UserRole).toInt());
      }
    });
  QObject::connect(this->SearchesView, &QListView::customContextMenuRequested, q, [this](const QPoint& point)
    {
    Q_Q(qSlicerAstroVOBrowser);
    const QModelIndex index = this->SearchesView->indexAt(point);
    if (!index.isValid())
      {
      return;
      }
    const int id = index.data(Qt::UserRole).toInt();
    QMenu menu(q);
    QAction* again = menu.addAction(qSlicerAstroTheme::instance()->icon("reset", "text"), Tr("Search again"));
    QAction* remove = menu.addAction(qSlicerAstroTheme::instance()->icon("trash", "text"), Tr("Remove the search"));
    QAction* chosen = menu.exec(this->SearchesView->viewport()->mapToGlobal(point));
    if (chosen == remove)
      {
      const QList<int> jobs = this->SearchJobs.value(id);
      for (int job : jobs)
        {
        this->Jobs->cancel(job);
        }
      this->Database->removeSearch(id);
      if (this->CurrentSearch == id)
        {
        this->CurrentSearch = -1;
        this->CurrentResult = -1;
        this->refreshResults();
        this->updateDetails();
        }
      }
    else if (chosen == again)
      {
      const QVariantMap search = this->Database->search(id);
      q->search(search.value("target").toString(), search.value("radius").toDouble() * 60.,
                search.value("product_type").toString(),
                search.value("em_min").isNull() ? -1. : search.value("em_min").toDouble(),
                search.value("em_max").isNull() ? -1. : search.value("em_max").toDouble(),
                search.value("spectral").toString());
      }
    });
  QObject::connect(this->ResultsTable->selectionModel(), &QItemSelectionModel::currentRowChanged, q,
                   [this](const QModelIndex& current, const QModelIndex&)
    {
    Q_Q(qSlicerAstroVOBrowser);
    q->selectResult(current.isValid() ? this->Results->resultId(current.row()) : -1);
    });
  QObject::connect(this->TableButton, &QToolButton::clicked, q, [q]()
    {
    q->setResultsView("table");
    if (KeepChoices())
      {
      QSettings().setValue("SlicerAstro/VOResultsView", "table");
      }
    });
  QObject::connect(this->CardsButton, &QToolButton::clicked, q, [q]()
    {
    q->setResultsView("cards");
    if (KeepChoices())
      {
      QSettings().setValue("SlicerAstro/VOResultsView", "cards");
      }
    });
  QObject::connect(this->JobsButton, &QToolButton::toggled, this->JobsPanel, &QWidget::setVisible);
  QObject::connect(settings, &QPushButton::clicked, q, [this]()
    {
    Q_Q(qSlicerAstroVOBrowser);
    qSlicerAstroSettingsDialog::showSettings(q);
    this->Jobs->setMaximumWorkers(qSlicerAstroSettingsDialog::voWorkers());
    if (QDir(qSlicerAstroSettingsDialog::voDirectory()).absolutePath() != this->SettingsDirectory)
      {
      q->openDatabase();
      }
    this->updateStatusBar();
    });
  QObject::connect(this->Database, &qSlicerAstroVODatabase::aboutToClose, q, [this]()
    {
    // the queries of the models use the connection
    this->ResultsTimer->stop();
    this->SearchesTimer->stop();
    this->Results->detach();
    this->Searches->detach();
    });
  QObject::connect(this->Database, &qSlicerAstroVODatabase::searchesChanged, q, [this]() { this->SearchesTimer->start(); });
  QObject::connect(this->Database, &qSlicerAstroVODatabase::resultsChanged, q, [this](int search)
    {
    if (search == this->CurrentSearch)
      {
      this->scheduleResultsRefresh();
      }
    });
  QObject::connect(this->Database, &qSlicerAstroVODatabase::thumbnailChanged, q, [this](int result)
    {
    this->Results->thumbnailChanged(result);
    if (result == this->CurrentResult)
      {
      this->updateDetails();
      }
    });
  QObject::connect(this->Database, &qSlicerAstroVODatabase::productsChanged, q, [this](int result)
    {
    if (result == this->CurrentResult)
      {
      this->updateDetails();
      }
    });
  QObject::connect(this->Database, &qSlicerAstroVODatabase::filesChanged, q, [this]()
    {
    this->updateFiles();
    this->updateStatusBar();
    });
  QObject::connect(this->Jobs, &qSlicerAstroVOJobManager::activityChanged, q, [this]()
    {
    this->updateStatusBar();
    this->updateSearchStatus();
    });
  QObject::connect(this->Jobs, &qSlicerAstroVOJobManager::packagesMissing, q,
                   [this](const QStringList& packages) { this->showPackagesMessage(packages); });

  this->JobsPanel->setVisible(false);
  q->setResultsView(QSettings().value("SlicerAstro/VOResultsView", "table").toString());
  qSlicerAstroTheme::instance()->applyTo(q);
  q->resize(1320, 820);
  const QByteArray geometry = KeepChoices() ? QSettings().value(GeometryKey).toByteArray() : QByteArray();
  if (!geometry.isEmpty())
    {
    q->restoreGeometry(geometry);
    }
}

//-----------------------------------------------------------------------------
QWidget* qSlicerAstroVOBrowserPrivate::createSearchBar()
{
  Q_Q(qSlicerAstroVOBrowser);
  QFrame* bar = new QFrame(q);
  bar->setObjectName("AstroVOSearchBar");
  bar->setProperty("astroRole", "card");
  QVBoxLayout* layout = new QVBoxLayout(bar);
  layout->setContentsMargins(14, 12, 14, 12);
  layout->setSpacing(8);

  QHBoxLayout* titleRow = new QHBoxLayout();
  QLabel* icon = new QLabel(bar);
  icon->setPixmap(qSlicerAstroTheme::instance()->icon("module-sky-search-vo", "accent").pixmap(22, 22));
  titleRow->addWidget(icon);
  QLabel* title = new QLabel(Tr("Sky search"), bar);
  qSlicerAstroTheme::setLabelRole(title, "section");
  titleRow->addWidget(title);
  QLabel* subtitle = Note(Tr("Data of the Virtual Observatory archives (IVOA ObsCore): cubes, images and spectra "
                             "around an object or a position."), bar);
  subtitle->setWordWrap(false);
  titleRow->addWidget(subtitle, 1);
  this->ServicesButton = new QToolButton(bar);
  this->ServicesButton->setObjectName("AstroVOServicesButton");
  this->ServicesButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  this->ServicesButton->setIcon(qSlicerAstroTheme::instance()->icon("dish", "text"));
  this->ServicesButton->setText(Tr("Archives"));
  this->ServicesButton->setToolTip(Tr("The archives searched (TAP services with an ObsCore table)"));
  this->ServicesButton->setPopupMode(QToolButton::InstantPopup);
  this->ServicesMenu = new QMenu(this->ServicesButton);
  this->ServicesButton->setMenu(this->ServicesMenu);
  QObject::connect(this->ServicesMenu, &QMenu::aboutToShow, q, [this]() { this->updateServicesMenu(); });
  titleRow->addWidget(this->ServicesButton);
  layout->addLayout(titleRow);

  QGridLayout* grid = new QGridLayout();
  grid->setHorizontalSpacing(10);
  grid->setVerticalSpacing(4);
  this->TargetEdit = new QLineEdit(bar);
  this->TargetEdit->setObjectName("AstroVOTargetEdit");
  this->TargetEdit->setPlaceholderText(Tr("Object name or coordinates, e.g. NGC 4636 or 190.708 2.688"));
  this->TargetEdit->setClearButtonEnabled(true);
  this->TargetEdit->setToolTip(Tr(
    "A name (resolved by Sesame: SIMBAD, NED, VizieR; then NED) or ICRS coordinates: degrees (190.708 2.688) or "
    "sexagesimal (12:42:49.8 +02:41:16)."));
  this->RadiusField = new qSlicerAstroValueField(bar);
  this->RadiusField->setObjectName("AstroVORadiusField");
  this->RadiusField->setUnit("arcmin");
  this->RadiusField->setDecimals(1);
  this->RadiusField->setRange(0.1, 600.);
  this->RadiusField->setSingleStep(5.);
  this->RadiusField->setValue(QSettings().value("SlicerAstro/VOSearchRadius", 10.).toDouble());
  this->RadiusField->setToolTip(Tr("Data whose field touches the circle of this radius around the position."));
  this->TypeCombo = new QComboBox(bar);
  this->TypeCombo->setObjectName("AstroVOTypeCombo");
  this->TypeCombo->addItem(Tr("Cubes"), "cube");
  this->TypeCombo->addItem(Tr("Images"), "image");
  this->TypeCombo->addItem(Tr("Spectra"), "spectrum");
  this->TypeCombo->addItem(Tr("All types"), "");
  this->TypeCombo->setToolTip(Tr("Type of data (dataproduct_type of ObsCore)."));
  this->SpectralCombo = new QComboBox(bar);
  this->SpectralCombo->setObjectName("AstroVOSpectralCombo");
  this->SpectralCombo->addItem(Tr("Any spectral range"), "any");
  this->SpectralCombo->addItem(Tr("HI 21 cm, velocities"), "hi");
  this->SpectralCombo->addItem(Tr("Frequencies (GHz)"), "frequency");
  this->SpectralCombo->addItem(Tr("Wavelengths (µm)"), "wavelength");
  this->SpectralCombo->setToolTip(Tr(
    "Data covering a spectral range: the HI line at a range of velocities (cz, optical convention), a range of "
    "frequencies or of wavelengths."));
  this->SpectralMinimumField = new qSlicerAstroValueField(bar);
  this->SpectralMinimumField->setObjectName("AstroVOSpectralMinimumField");
  this->SpectralMaximumField = new qSlicerAstroValueField(bar);
  this->SpectralMaximumField->setObjectName("AstroVOSpectralMaximumField");
  this->SearchButton = new QPushButton(qSlicerAstroTheme::instance()->icon("search", "on-accent"), Tr("Search"), bar);
  this->SearchButton->setObjectName("AstroVOSearchButton");
  this->SearchButton->setProperty("astroRole", "primary");
  this->SearchButton->setDefault(true);
  this->SearchButton->setToolTip(Tr("Search the archives (in parallel; the results come in as they answer)."));
  this->StopButton = new QPushButton(qSlicerAstroTheme::instance()->icon("stop", "text"), Tr("Stop"), bar);
  this->StopButton->setObjectName("AstroVOStopButton");
  this->StopButton->setToolTip(Tr("Stop the queries of the search shown."));
  this->StopButton->setEnabled(false);
  grid->addWidget(Overline(Tr("Object or position"), bar), 0, 0);
  grid->addWidget(Overline(Tr("Radius"), bar), 0, 1);
  grid->addWidget(Overline(Tr("Data"), bar), 0, 2);
  grid->addWidget(Overline(Tr("Spectral range"), bar), 0, 3, 1, 3);
  grid->addWidget(this->TargetEdit, 1, 0);
  grid->addWidget(this->RadiusField, 1, 1);
  grid->addWidget(this->TypeCombo, 1, 2);
  grid->addWidget(this->SpectralCombo, 1, 3);
  grid->addWidget(this->SpectralMinimumField, 1, 4);
  grid->addWidget(this->SpectralMaximumField, 1, 5);
  grid->addWidget(this->SearchButton, 1, 6);
  grid->addWidget(this->StopButton, 1, 7);
  grid->setColumnStretch(0, 3);
  grid->setColumnStretch(3, 1);
  layout->addLayout(grid);
  this->SearchMessage = new qSlicerAstroMessageWidget(bar);
  this->SearchMessage->setObjectName("AstroVOSearchMessage");
  layout->addWidget(this->SearchMessage);

  QObject::connect(this->SpectralCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), q,
                   [this](int) { this->updateSpectralFields(); });
  QObject::connect(this->TargetEdit, &QLineEdit::returnPressed, this->SearchButton, &QPushButton::click);
  QObject::connect(this->SearchButton, &QPushButton::clicked, q, [this]()
    {
    Q_Q(qSlicerAstroVOBrowser);
    const QString mode = this->SpectralCombo->currentData().toString();
    double emMinimum = -1.;
    double emMaximum = -1.;
    QString spectral;
    const double low = std::min(this->SpectralMinimumField->value(), this->SpectralMaximumField->value());
    const double high = std::max(this->SpectralMinimumField->value(), this->SpectralMaximumField->value());
    if (mode == "hi")
      {
      emMinimum = WavelengthOfVelocity(low);
      emMaximum = WavelengthOfVelocity(high);
      spectral = Tr("HI 21 cm, %1 – %2 km/s").arg(Number(low, 6), Number(high, 6));
      }
    else if (mode == "frequency" && low > 0.)
      {
      emMinimum = SpeedOfLight * 1.e3 / (high * 1.e9);
      emMaximum = SpeedOfLight * 1.e3 / (low * 1.e9);
      spectral = Tr("%1 – %2 GHz").arg(Number(low, 6), Number(high, 6));
      }
    else if (mode == "wavelength" && low > 0.)
      {
      emMinimum = low * 1.e-6;
      emMaximum = high * 1.e-6;
      spectral = Tr("%1 – %2 µm").arg(Number(low, 6), Number(high, 6));
      }
    if (KeepChoices())
      {
      QSettings().setValue("SlicerAstro/VOSearchRadius", this->RadiusField->value());
      }
    q->search(this->TargetEdit->text(), this->RadiusField->value(), this->TypeCombo->currentData().toString(),
              emMinimum, emMaximum, spectral);
    });
  QObject::connect(this->StopButton, &QPushButton::clicked, q, [this]()
    {
    const QList<int> jobs = this->SearchJobs.value(this->CurrentSearch);
    for (int job : jobs)
      {
      this->Jobs->cancel(job);
      }
    });
  this->updateSpectralFields();
  return bar;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::updateSpectralFields()
{
  const QString mode = this->SpectralCombo->currentData().toString();
  const bool visible = mode != "any";
  this->SpectralMinimumField->setVisible(visible);
  this->SpectralMaximumField->setVisible(visible);
  QSignalBlocker minimumBlocker(this->SpectralMinimumField);
  QSignalBlocker maximumBlocker(this->SpectralMaximumField);
  if (mode == "hi")
    {
    this->SpectralMinimumField->setUnit("km/s");
    this->SpectralMaximumField->setUnit("km/s");
    this->SpectralMinimumField->setDecimals(0);
    this->SpectralMaximumField->setDecimals(0);
    this->SpectralMinimumField->setRange(-5000., 300000.);
    this->SpectralMaximumField->setRange(-5000., 300000.);
    this->SpectralMinimumField->setSingleStep(100.);
    this->SpectralMaximumField->setSingleStep(100.);
    this->SpectralMinimumField->setValue(0.);
    this->SpectralMaximumField->setValue(3000.);
    this->SpectralMinimumField->setToolTip(Tr("Lowest velocity (cz, optical convention, barycentric)"));
    this->SpectralMaximumField->setToolTip(Tr("Highest velocity"));
    }
  else if (mode == "frequency")
    {
    this->SpectralMinimumField->setUnit("GHz");
    this->SpectralMaximumField->setUnit("GHz");
    this->SpectralMinimumField->setDecimals(4);
    this->SpectralMaximumField->setDecimals(4);
    this->SpectralMinimumField->setRange(0.001, 10000.);
    this->SpectralMaximumField->setRange(0.001, 10000.);
    this->SpectralMinimumField->setSingleStep(1.);
    this->SpectralMaximumField->setSingleStep(1.);
    this->SpectralMinimumField->setValue(114.);
    this->SpectralMaximumField->setValue(116.);
    this->SpectralMinimumField->setToolTip(Tr("Lowest frequency"));
    this->SpectralMaximumField->setToolTip(Tr("Highest frequency"));
    }
  else if (mode == "wavelength")
    {
    this->SpectralMinimumField->setUnit("µm");
    this->SpectralMaximumField->setUnit("µm");
    this->SpectralMinimumField->setDecimals(3);
    this->SpectralMaximumField->setDecimals(3);
    this->SpectralMinimumField->setRange(0.001, 100000.);
    this->SpectralMaximumField->setRange(0.001, 100000.);
    this->SpectralMinimumField->setSingleStep(0.1);
    this->SpectralMaximumField->setSingleStep(0.1);
    this->SpectralMinimumField->setValue(0.47);
    this->SpectralMaximumField->setValue(0.93);
    this->SpectralMinimumField->setToolTip(Tr("Shortest wavelength"));
    this->SpectralMaximumField->setToolTip(Tr("Longest wavelength"));
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::updateServicesMenu()
{
  Q_Q(qSlicerAstroVOBrowser);
  this->ServicesMenu->clear();
  const QVariantList services = this->Database->services();
  QList<QVariantMap> custom;
  for (const QVariant& value : services)
    {
    const QVariantMap service = value.toMap();
    QAction* action = this->ServicesMenu->addAction(
      QString("%1 – %2").arg(service.value("name").toString(), service.value("title").toString()));
    action->setCheckable(true);
    action->setChecked(service.value("enabled").toInt() != 0);
    QStringList tip;
    tip << service.value("url").toString();
    if (!service.value("note").toString().isEmpty())
      {
      tip << service.value("note").toString();
      }
    if (service.value("status").toString() == "error")
      {
      tip << Tr("Last query: %1").arg(service.value("status_message").toString());
      }
    action->setToolTip(tip.join('\n'));
    const int id = service.value("id").toInt();
    QObject::connect(action, &QAction::toggled, q, [this, id](bool checked)
      {
      this->Database->setServiceEnabled(id, checked);
      });
    if (service.value("builtin").toInt() == 0)
      {
      custom.append(service);
      }
    }
  this->ServicesMenu->setToolTipsVisible(true);
  this->ServicesMenu->addSeparator();
  QAction* add = this->ServicesMenu->addAction(qSlicerAstroTheme::instance()->icon("plus", "text"),
                                               Tr("Add a TAP service..."));
  QObject::connect(add, &QAction::triggered, q, [this]()
    {
    Q_Q(qSlicerAstroVOBrowser);
    bool ok = false;
    const QString url = QInputDialog::getText(
      q, Tr("Add a TAP service"),
      Tr("Address of a TAP service with an ObsCore table (ivoa.obscore), e.g. https://example.org/tap"),
      QLineEdit::Normal, QString(), &ok);
    if (ok && !url.trimmed().isEmpty() && this->Database->addService(QString(), url) < 0)
      {
      this->SearchMessage->showMessage("error", this->Database->lastError());
      }
    });
  if (!custom.isEmpty())
    {
    QMenu* remove = this->ServicesMenu->addMenu(qSlicerAstroTheme::instance()->icon("trash", "text"),
                                                Tr("Remove a service added"));
    for (const QVariantMap& service : custom)
      {
      QAction* action = remove->addAction(service.value("name").toString());
      const int id = service.value("id").toInt();
      QObject::connect(action, &QAction::triggered, q, [this, id]() { this->Database->removeService(id); });
      }
    }
}

//-----------------------------------------------------------------------------
QWidget* qSlicerAstroVOBrowserPrivate::createDetails()
{
  Q_Q(qSlicerAstroVOBrowser);
  this->Details = new QWidget(q);
  this->Details->setObjectName("AstroVODetails");
  QVBoxLayout* layout = new QVBoxLayout(this->Details);
  layout->setContentsMargins(4, 0, 4, 0);
  layout->setSpacing(8);
  this->DetailsEmpty = Note(Tr("Search the archives, then choose a result: its details, its products and the "
                               "data to retrieve are shown here."), this->Details);
  layout->addWidget(this->DetailsEmpty);
  this->DetailsPicture = new QLabel(this->Details);
  this->DetailsPicture->setObjectName("AstroVODetailsPicture");
  this->DetailsPicture->setAlignment(Qt::AlignCenter);
  this->DetailsPicture->setMinimumHeight(180);
  layout->addWidget(this->DetailsPicture);
  this->DetailsPictureNote = Note(QString(), this->Details);
  this->DetailsPictureNote->setAlignment(Qt::AlignCenter);
  layout->addWidget(this->DetailsPictureNote);
  this->DetailsTitle = new QLabel(this->Details);
  this->DetailsTitle->setObjectName("AstroVODetailsTitle");
  qSlicerAstroTheme::setLabelRole(this->DetailsTitle, "section");
  this->DetailsTitle->setWordWrap(true);
  layout->addWidget(this->DetailsTitle);
  this->DetailsFields = new QLabel(this->Details);
  this->DetailsFields->setObjectName("AstroVODetailsFields");
  this->DetailsFields->setTextFormat(Qt::RichText);
  this->DetailsFields->setWordWrap(true);
  this->DetailsFields->setTextInteractionFlags(Qt::TextSelectableByMouse);
  layout->addWidget(this->DetailsFields);
  this->DetailsMessage = new qSlicerAstroMessageWidget(this->Details);
  this->DetailsMessage->setObjectName("AstroVODetailsMessage");
  layout->addWidget(this->DetailsMessage);

  // products
  layout->addWidget(Overline(Tr("Products"), this->Details));
  this->ProductsTable = new QTableWidget(0, 3, this->Details);
  this->ProductsTable->setObjectName("AstroVOProductsTable");
  this->ProductsTable->setHorizontalHeaderLabels(QStringList() << Tr("Product") << Tr("Format") << Tr("Size"));
  this->ProductsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
  this->ProductsTable->setSelectionMode(QAbstractItemView::SingleSelection);
  this->ProductsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
  this->ProductsTable->verticalHeader()->setVisible(false);
  this->ProductsTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
  this->ProductsTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  this->ProductsTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
  this->ProductsTable->setMinimumHeight(120);
  this->ProductsTable->setWordWrap(false);
  layout->addWidget(this->ProductsTable);
  QHBoxLayout* productButtons = new QHBoxLayout();
  this->DownloadButton = new QPushButton(qSlicerAstroTheme::instance()->icon("download", "on-accent"),
                                         Tr("Download"), this->Details);
  this->DownloadButton->setObjectName("AstroVODownloadButton");
  this->DownloadButton->setProperty("astroRole", "primary");
  this->DownloadButton->setToolTip(Tr("Download the product chosen into the VO folder."));
  productButtons->addWidget(this->DownloadButton);
  productButtons->addStretch(1);
  layout->addLayout(productButtons);
  this->ImportCheckBox = new QCheckBox(Tr("Import into the scene when downloaded"), this->Details);
  this->ImportCheckBox->setObjectName("AstroVOImportCheckBox");
  this->ImportCheckBox->setChecked(QSettings().value(ImportKey, true).toBool());
  layout->addWidget(this->ImportCheckBox);

  // cutout
  this->CutoutFrame = new QFrame(this->Details);
  this->CutoutFrame->setObjectName("AstroVOCutoutFrame");
  this->CutoutFrame->setProperty("astroRole", "card");
  QGridLayout* cutout = new QGridLayout(this->CutoutFrame);
  cutout->setContentsMargins(10, 8, 10, 10);
  cutout->setHorizontalSpacing(8);
  cutout->setVerticalSpacing(4);
  cutout->addWidget(Overline(Tr("Cutout"), this->CutoutFrame), 0, 0, 1, 2);
  cutout->addWidget(Note(Tr("Only the part of the data around a position (and in a spectral range) is cut out by "
                            "the archive: much smaller than the whole data."), this->CutoutFrame), 1, 0, 1, 2);
  this->CutoutRAField = new qSlicerAstroValueField(this->CutoutFrame);
  this->CutoutRAField->setObjectName("AstroVOCutoutRAField");
  this->CutoutRAField->setLeadingText("RA");
  this->CutoutRAField->setUnit("°");
  this->CutoutRAField->setDecimals(5);
  this->CutoutRAField->setRange(0., 360.);
  this->CutoutDecField = new qSlicerAstroValueField(this->CutoutFrame);
  this->CutoutDecField->setObjectName("AstroVOCutoutDecField");
  this->CutoutDecField->setLeadingText("Dec");
  this->CutoutDecField->setUnit("°");
  this->CutoutDecField->setDecimals(5);
  this->CutoutDecField->setRange(-90., 90.);
  this->CutoutRadiusField = new qSlicerAstroValueField(this->CutoutFrame);
  this->CutoutRadiusField->setObjectName("AstroVOCutoutRadiusField");
  this->CutoutRadiusField->setLeadingText(Tr("Radius"));
  this->CutoutRadiusField->setUnit("arcmin");
  this->CutoutRadiusField->setDecimals(1);
  this->CutoutRadiusField->setRange(0.1, 600.);
  this->CutoutSpectralCheckBox = new QCheckBox(Tr("Spectral range"), this->CutoutFrame);
  this->CutoutSpectralCheckBox->setObjectName("AstroVOCutoutSpectralCheckBox");
  this->CutoutMinimumField = new qSlicerAstroValueField(this->CutoutFrame);
  this->CutoutMinimumField->setObjectName("AstroVOCutoutMinimumField");
  this->CutoutMaximumField = new qSlicerAstroValueField(this->CutoutFrame);
  this->CutoutMaximumField->setObjectName("AstroVOCutoutMaximumField");
  this->CutoutButton = new QPushButton(qSlicerAstroTheme::instance()->icon("crop", "text"), Tr("Download the cutout"),
                                       this->CutoutFrame);
  this->CutoutButton->setObjectName("AstroVOCutoutButton");
  cutout->addWidget(this->CutoutRAField, 2, 0);
  cutout->addWidget(this->CutoutDecField, 2, 1);
  cutout->addWidget(this->CutoutRadiusField, 3, 0, 1, 2);
  cutout->addWidget(this->CutoutSpectralCheckBox, 4, 0, 1, 2);
  cutout->addWidget(this->CutoutMinimumField, 5, 0);
  cutout->addWidget(this->CutoutMaximumField, 5, 1);
  cutout->addWidget(this->CutoutButton, 6, 0, 1, 2);
  layout->addWidget(this->CutoutFrame);

  // retrieved files
  layout->addWidget(Overline(Tr("Retrieved"), this->Details));
  this->FilesList = new QListWidget(this->Details);
  this->FilesList->setObjectName("AstroVOFilesList");
  this->FilesList->setMinimumHeight(70);
  layout->addWidget(this->FilesList);
  QHBoxLayout* fileButtons = new QHBoxLayout();
  this->ImportButton = new QPushButton(qSlicerAstroTheme::instance()->icon("fileData", "text"),
                                       Tr("Import into the scene"), this->Details);
  this->ImportButton->setObjectName("AstroVOImportButton");
  this->FolderButton = new QPushButton(qSlicerAstroTheme::instance()->icon("folder", "text"), QString(), this->Details);
  this->FolderButton->setObjectName("AstroVOFolderButton");
  this->FolderButton->setToolTip(Tr("Show the folder of the file"));
  this->RemoveFileButton = new QPushButton(qSlicerAstroTheme::instance()->icon("trash", "text"), QString(),
                                           this->Details);
  this->RemoveFileButton->setObjectName("AstroVORemoveFileButton");
  this->RemoveFileButton->setToolTip(Tr("Remove the file from the VO folder"));
  fileButtons->addWidget(this->ImportButton, 1);
  fileButtons->addWidget(this->FolderButton);
  fileButtons->addWidget(this->RemoveFileButton);
  layout->addLayout(fileButtons);
  layout->addStretch(1);

  QObject::connect(this->ProductsTable, &QTableWidget::itemSelectionChanged, q, [this]() { this->updateProducts(); });
  QObject::connect(this->ImportCheckBox, &QCheckBox::toggled, q, [](bool checked)
    {
    if (KeepChoices())
      {
      QSettings().setValue(ImportKey, checked);
      }
    });
  QObject::connect(this->DownloadButton, &QPushButton::clicked, q, [this]()
    {
    Q_Q(qSlicerAstroVOBrowser);
    const int product = this->selectedProduct();
    if (product < 0)
      {
      return;
      }
    const QVariantMap row = this->Database->product(product);
    const qint64 length = row.value("content_length").toLongLong();
    if (length > 4LL * 1000 * 1000 * 1000)
      {
      const QMessageBox::StandardButton answer = QMessageBox::question(
        q, Tr("Large download"),
        Tr("The data are %1: the download takes long and fills the VO folder. A cutout (only the part around the "
           "position) is much smaller, when the archive offers it. Download the whole data?").arg(SizeText(length)),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
      if (answer != QMessageBox::Yes)
        {
        return;
        }
      }
    q->downloadProduct(product, this->ImportCheckBox->isChecked());
    });
  QObject::connect(this->CutoutButton, &QPushButton::clicked, q, [this]()
    {
    Q_Q(qSlicerAstroVOBrowser);
    double emMinimum = -1.;
    double emMaximum = -1.;
    if (this->CutoutSpectralCheckBox->isChecked())
      {
      const double low = std::min(this->CutoutMinimumField->value(), this->CutoutMaximumField->value());
      const double high = std::max(this->CutoutMinimumField->value(), this->CutoutMaximumField->value());
      if (this->CutoutSpectralUnit == "km/s")
        {
        emMinimum = WavelengthOfVelocity(low);
        emMaximum = WavelengthOfVelocity(high);
        }
      else if (this->CutoutSpectralUnit == "GHz")
        {
        emMinimum = SpeedOfLight * 1.e3 / (high * 1.e9);
        emMaximum = SpeedOfLight * 1.e3 / (low * 1.e9);
        }
      else
        {
        emMinimum = low * 1.e-6;
        emMaximum = high * 1.e-6;
        }
      }
    int product = this->selectedProduct();
    if (product < 0)
      {
      const QVariantList products = this->Database->products(this->CurrentResult);
      if (!products.isEmpty())
        {
        product = products.first().toMap().value("id").toInt();
        }
      }
    q->downloadCutout(product, this->CutoutRAField->value(), this->CutoutDecField->value(),
                      this->CutoutRadiusField->value() / 60., emMinimum, emMaximum, this->ImportCheckBox->isChecked());
    });
  QObject::connect(this->CutoutSpectralCheckBox, &QCheckBox::toggled, q, [this](bool checked)
    {
    this->CutoutMinimumField->setEnabled(checked);
    this->CutoutMaximumField->setEnabled(checked);
    });
  QObject::connect(this->FilesList, &QListWidget::itemSelectionChanged, q, [this]()
    {
    const bool selected = this->FilesList->currentItem() != nullptr;
    this->ImportButton->setEnabled(selected);
    this->FolderButton->setEnabled(selected);
    this->RemoveFileButton->setEnabled(selected);
    });
  QObject::connect(this->FilesList, &QListWidget::itemDoubleClicked, this->ImportButton, &QPushButton::click);
  QObject::connect(this->ImportButton, &QPushButton::clicked, q, [this]()
    {
    Q_Q(qSlicerAstroVOBrowser);
    if (this->FilesList->currentItem())
      {
      q->importFile(this->FilesList->currentItem()->data(Qt::UserRole).toInt());
      }
    });
  QObject::connect(this->FolderButton, &QPushButton::clicked, q, [this]()
    {
    if (this->FilesList->currentItem())
      {
      const QVariantMap file = this->Database->file(this->FilesList->currentItem()->data(Qt::UserRole).toInt());
      QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(file.value("absolute_path").toString()).absolutePath()));
      }
    });
  QObject::connect(this->RemoveFileButton, &QPushButton::clicked, q, [this]()
    {
    if (this->FilesList->currentItem())
      {
      this->Database->removeFile(this->FilesList->currentItem()->data(Qt::UserRole).toInt());
      }
    });
  return this->Details;
}

//-----------------------------------------------------------------------------
QWidget* qSlicerAstroVOBrowserPrivate::createJobsPanel()
{
  Q_Q(qSlicerAstroVOBrowser);
  this->JobsPanel = new QWidget(q);
  this->JobsPanel->setObjectName("AstroVOJobsPanel");
  QVBoxLayout* layout = new QVBoxLayout(this->JobsPanel);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(4);
  QHBoxLayout* header = new QHBoxLayout();
  header->addWidget(Overline(Tr("Jobs"), this->JobsPanel), 1);
  QPushButton* cancel = new QPushButton(qSlicerAstroTheme::instance()->icon("stop", "text"), Tr("Cancel"),
                                        this->JobsPanel);
  cancel->setObjectName("AstroVOJobsCancelButton");
  QPushButton* retry = new QPushButton(qSlicerAstroTheme::instance()->icon("reset", "text"), Tr("Retry"),
                                       this->JobsPanel);
  retry->setObjectName("AstroVOJobsRetryButton");
  QPushButton* clear = new QPushButton(qSlicerAstroTheme::instance()->icon("trash", "text"), Tr("Clear finished"),
                                       this->JobsPanel);
  clear->setObjectName("AstroVOJobsClearButton");
  header->addWidget(cancel);
  header->addWidget(retry);
  header->addWidget(clear);
  layout->addLayout(header);
  this->JobsView = new QTableView(this->JobsPanel);
  this->JobsView->setObjectName("AstroVOJobsView");
  this->JobsView->setModel(this->Jobs);
  this->JobsView->setSelectionBehavior(QAbstractItemView::SelectRows);
  this->JobsView->setSelectionMode(QAbstractItemView::ExtendedSelection);
  this->JobsView->verticalHeader()->setVisible(false);
  this->JobsView->horizontalHeader()->setStretchLastSection(true);
  this->JobsView->setColumnWidth(0, 360);
  this->JobsView->setColumnWidth(1, 110);
  this->JobsView->setMaximumHeight(170);
  layout->addWidget(this->JobsView);
  QObject::connect(this->Jobs, &QAbstractItemModel::rowsInserted, this->JobsView, &QTableView::scrollToBottom);
  QObject::connect(cancel, &QPushButton::clicked, q, [this]()
    {
    const QModelIndexList rows = this->JobsView->selectionModel()->selectedRows();
    for (const QModelIndex& index : rows)
      {
      this->Jobs->cancel(index.data(qSlicerAstroVOJobManager::IdRole).toInt());
      }
    });
  QObject::connect(retry, &QPushButton::clicked, q, [this]()
    {
    const QModelIndexList rows = this->JobsView->selectionModel()->selectedRows();
    for (const QModelIndex& index : rows)
      {
      this->Jobs->retry(index.data(qSlicerAstroVOJobManager::IdRole).toInt());
      }
    });
  QObject::connect(clear, &QPushButton::clicked, this->Jobs, &qSlicerAstroVOJobManager::clearFinished);
  return this->JobsPanel;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::updateStatusBar()
{
  if (!this->Database->isOpen())
    {
    this->StatusLabel->setText(this->Database->lastError().isEmpty() ? Tr("No VO folder") :
                                                                       this->Database->lastError());
    }
  else
    {
    this->StatusLabel->setText(Tr("VO folder %1 · retrieved data %2 of %3")
                                 .arg(QDir::toNativeSeparators(this->Database->directory()),
                                      SizeText(static_cast<double>(this->Database->filesSize())).isEmpty() ?
                                        QString("0 kB") :
                                        SizeText(static_cast<double>(this->Database->filesSize())),
                                      SizeText(qSlicerAstroSettingsDialog::voMaximumGigabytes() * 1.e9)));
    }
  const int active = this->Jobs->activeForegroundJobs();
  this->JobsButton->setText(active > 0 ? Tr("Jobs (%1)").arg(active) : Tr("Jobs"));
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::scheduleResultsRefresh()
{
  this->ResultsTimer->start();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::refreshResults()
{
  const int selected = this->CurrentResult;
  this->Results->Search = this->CurrentSearch;
  this->Results->Thumbnails.clear();
  this->Results->refresh();
  const QVariantMap search = this->Database->search(this->CurrentSearch);
  if (search.isEmpty())
    {
    this->SearchTitle->setText(Tr("No search yet"));
    }
  else
    {
    QString title = search.value("target").toString();
    if (!search.value("ra").isNull())
      {
      title += QString("  ·  %1°, %2°").arg(search.value("ra").toDouble(), 0, 'f', 4)
                 .arg(search.value("dec").toDouble(), 0, 'f', 4);
      }
    this->SearchTitle->setText(title);
    }
  if (selected >= 0)
    {
    while (this->Results->canFetchMore() && this->Results->rowOfResult(selected) < 0 &&
           this->Results->rowCount() < MaximumRows * 8)
      {
      this->Results->fetchMore();
      }
    const int row = this->Results->rowOfResult(selected);
    if (row >= 0)
      {
      const QSignalBlocker blocker(this->ResultsTable->selectionModel());
      this->ResultsTable->selectRow(row);
      }
    }
  this->updateSearchStatus();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::updateSearchStatus()
{
  const QVariantMap search = this->Database->search(this->CurrentSearch);
  const bool running = search.value("status").toString() == "running" && !this->SearchJobs.value(this->CurrentSearch).isEmpty();
  this->StopButton->setEnabled(running);
  if (search.isEmpty())
    {
    this->SearchStatus->setText(QString());
    return;
    }
  QStringList parts;
  const QVariantList services = this->Database->searchServices(this->CurrentSearch);
  const QColor ok = qSlicerAstroTheme::instance()->color("ok");
  const QColor error = qSlicerAstroTheme::instance()->color("err");
  const QColor muted = qSlicerAstroTheme::instance()->color("muted");
  for (const QVariant& value : services)
    {
    const QVariantMap service = value.toMap();
    const QString status = service.value("status").toString();
    const QString name = service.value("name").toString().toHtmlEscaped();
    if (status == "done")
      {
      const int rows = service.value("rows").toInt();
      QString text = QString("<span style=\"color:%1\">●</span> %2 %3").arg(ok.name(), name).arg(rows);
      if (service.value("truncated").toInt() != 0)
        {
        text += "+";
        }
      parts << text;
      }
    else if (status == "failed")
      {
      parts << QString("<span style=\"color:%1\" title=\"%3\">● %2: %3</span>")
                 .arg(error.name(), name, service.value("message").toString().toHtmlEscaped());
      }
    else if (status == "cancelled")
      {
      parts << QString("<span style=\"color:%1\">○ %2 %3</span>").arg(muted.name(), name, Tr("stopped"));
      }
    else
      {
      parts << QString("<span style=\"color:%1\">○ %2 …</span>").arg(muted.name(), name);
      }
    }
  if (parts.isEmpty() && search.value("status").toString() == "running")
    {
    parts << Tr("Resolving the position…");
    }
  this->SearchStatus->setText(parts.join("&nbsp;&nbsp;&nbsp;"));
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::startQueries(int search)
{
  Q_Q(qSlicerAstroVOBrowser);
  const QList<int> services = this->Database->enabledServices();
  if (services.isEmpty())
    {
    this->Database->setSearchStatus(search, "failed");
    this->SearchMessage->showMessage("warning", Tr("No archive is chosen: turn one on in Archives."));
    return;
    }
  this->PendingQueries.insert(search, services.size());
  for (int service : services)
    {
    const QVariantMap row = this->Database->service(service);
    this->Database->setSearchServiceStatus(search, service, "queued");
    QVariantMap parameters;
    parameters.insert("search", search);
    parameters.insert("service", service);
    parameters.insert("maximumRows", MaximumRows);
    parameters.insert("timeout", QueryTimeout);
    const QString title = Tr("Search %1 in %2").arg(this->Database->search(search).value("target").toString(),
                                                    row.value("name").toString());
    const int job = this->Jobs->submit(
      "query", title, parameters,
      [this, search](const QVariantMap&)
      {
        this->Database->notifyResultsChanged(search);
        this->queryFinished(search);
      },
      [this, search, service](const QString& message, const QString& kind)
      {
        if (kind == "cancelled")
          {
          this->Database->setSearchServiceStatus(search, service, "cancelled");
          }
        else if (kind == "packages" || kind == "internal")
          {
          this->Database->setSearchServiceStatus(search, service, "failed", message);
          }
        this->Database->notifyResultsChanged(search);
        this->queryFinished(search);
      });
    this->SearchJobs[search].append(job);
    }
  Q_UNUSED(q);
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::queryFinished(int search)
{
  Q_Q(qSlicerAstroVOBrowser);
  const int pending = this->PendingQueries.value(search, 0) - 1;
  if (pending > 0)
    {
    this->PendingQueries.insert(search, pending);
    return;
    }
  this->PendingQueries.remove(search);
  this->SearchJobs.remove(search);
  const QVariantList services = this->Database->searchServices(search);
  bool anyDone = false;
  for (const QVariant& value : services)
    {
    if (value.toMap().value("status").toString() == "done")
      {
      anyDone = true;
      }
    }
  this->Database->setSearchStatus(search, anyDone ? "done" : "failed");
  if (search == this->CurrentSearch)
    {
    this->updateSearchStatus();
    if (anyDone && this->Database->resultCount(search) == 0)
      {
      this->SearchMessage->showMessage("info", Tr("No data found: a larger radius, other types of data or another "
                                                  "spectral range may find some."));
      }
    }
  emit q->searchFinished(search);
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::requestThumbnail(int result)
{
  QVariantMap parameters;
  parameters.insert("result", result);
  parameters.insert("timeout", 30);
  this->Jobs->submit(
    "thumbnail", Tr("Picture of a result"), parameters,
    [this, result](const QVariantMap&)
    {
      this->Database->notifyThumbnailChanged(result);
      this->Database->notifyProductsChanged(result);
    },
    [this, result](const QString&, const QString&)
    {
      // tried again when the results are shown again
      this->Results->Requested.remove(result);
    },
    true);
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::updateDetails()
{
  Q_Q(qSlicerAstroVOBrowser);
  const QVariantMap result = this->Database->result(this->CurrentResult);
  const bool shown = !result.isEmpty();
  this->DetailsEmpty->setVisible(!shown);
  const QList<QWidget*> widgets = this->Details->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly);
  for (QWidget* widget : widgets)
    {
    if (widget != this->DetailsEmpty)
      {
      widget->setVisible(shown);
      }
    }
  if (!shown)
    {
    return;
    }
  this->DetailsMessage->clearMessage();
  // picture
  const QString picture = this->Database->thumbnailPath(this->CurrentResult);
  QPixmap pixmap;
  if (!picture.isEmpty() && pixmap.load(picture))
    {
    this->DetailsPicture->setPixmap(pixmap.scaled(300, 260, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    this->DetailsPictureNote->setText(result.value("thumbnail_kind").toString() == "sky" ?
                                        Tr("The sky at the position (DSS2 colour, CDS hips2fits)") :
                                        Tr("Preview of the archive"));
    }
  else
    {
    this->DetailsPicture->setPixmap(qSlicerAstroTheme::instance()->icon("telescope", "subtle").pixmap(96, 96));
    this->DetailsPictureNote->setText(result.value("thumbnail").isNull() ? Tr("Picture coming…") : QString());
    }
  const QString collection = result.value("obs_collection").toString();
  this->DetailsTitle->setText(collection.isEmpty() ? result.value("service").toString() : collection);
  // fields
  QStringList rows;
  const QColor muted = qSlicerAstroTheme::instance()->color("muted");
  std::function<void(const QString&, const QString&)> add = [&rows, &muted](const QString& name, const QString& value)
    {
    if (!value.trimmed().isEmpty())
      {
      rows << QString("<tr><td style=\"color:%1; padding-right:10px\">%2</td><td>%3</td></tr>")
                .arg(muted.name(), name.toHtmlEscaped(), value.toHtmlEscaped());
      }
    };
  add(Tr("Archive"), result.value("service").toString());
  add(Tr("Target"), result.value("target_name").toString());
  add(Tr("Telescope"), result.value("facility_name").toString());
  add(Tr("Instrument"), result.value("instrument_name").toString());
  add(Tr("Type"), result.value("dataproduct_type").toString() +
                    (result.value("calib_level").isNull() ? QString() :
                                                            Tr(" (calibration level %1)").arg(result.value("calib_level").toInt())));
  if (!result.value("s_ra").isNull())
    {
    add(Tr("Position"), QString("%1°, %2°").arg(result.value("s_ra").toDouble(), 0, 'f', 5)
                          .arg(result.value("s_dec").toDouble(), 0, 'f', 5));
    }
  if (!result.value("s_fov").isNull())
    {
    add(Tr("Field"), AngleText(result.value("s_fov").toDouble()));
    }
  if (!result.value("s_resolution").isNull())
    {
    add(Tr("Resolution"), AngleText(result.value("s_resolution").toDouble() / 3600.));
    }
  add(Tr("Spectral range"), SpectralText(result.value("em_min"), result.value("em_max"), true));
  if (!result.value("em_res_power").isNull())
    {
    add(Tr("Resolving power"), Number(result.value("em_res_power").toDouble(), 4));
    }
  if (!result.value("t_exptime").isNull())
    {
    add(Tr("Exposure"), QString("%1 s").arg(Number(result.value("t_exptime").toDouble(), 5)));
    }
  if (!result.value("access_estsize").isNull())
    {
    add(Tr("Size"), SizeText(result.value("access_estsize").toDouble() * 1.e3));
    }
  add(Tr("Identifier"), result.value("obs_publisher_did").toString());
  this->DetailsFields->setText(QString("<table>%1</table>").arg(rows.join(QString())));

  // products
  const QString status = result.value("products_status").toString();
  if (result.value("products_status").isNull() && !this->ProductsRequested.contains(this->CurrentResult))
    {
    this->ProductsRequested.insert(this->CurrentResult);
    QVariantMap parameters;
    parameters.insert("result", this->CurrentResult);
    parameters.insert("timeout", 60);
    const int id = this->CurrentResult;
    this->Jobs->submit(
      "datalink", Tr("Products of %1").arg(this->DetailsTitle->text()), parameters,
      [this, id](const QVariantMap&) { this->Database->notifyProductsChanged(id); },
      [this, id](const QString&, const QString&)
      {
        this->ProductsRequested.remove(id);
        this->Database->notifyProductsChanged(id);
      });
    }
  if (status == "failed")
    {
    this->DetailsMessage->showMessage("warning", result.value("products_message").toString());
    }
  QTableWidget* table = this->ProductsTable;
  const QSignalBlocker blocker(table);
  const int previous = this->selectedProduct();
  table->setRowCount(0);
  const QVariantList products = this->Database->products(this->CurrentResult);
  int preferred = -1;
  for (const QVariant& value : products)
    {
    const QVariantMap product = value.toMap();
    const int row = table->rowCount();
    table->insertRow(row);
    QString name = SemanticsText(product.value("semantics").toString());
    const QString description = product.value("description").toString();
    QTableWidgetItem* item = new QTableWidgetItem(name);
    item->setData(Qt::UserRole, product.value("id"));
    QString tip = description;
    if (!product.value("access_url").toString().isEmpty())
      {
      tip += (tip.isEmpty() ? QString() : QString("\n")) + product.value("access_url").toString();
      }
    if (!product.value("error_message").toString().isEmpty())
      {
      tip += "\n" + product.value("error_message").toString();
      item->setForeground(qSlicerAstroTheme::instance()->color("muted"));
      }
    item->setToolTip(tip);
    table->setItem(row, 0, item);
    QTableWidgetItem* format = new QTableWidgetItem(FormatText(product.value("content_type").toString()));
    format->setToolTip(product.value("content_type").toString());
    table->setItem(row, 1, format);
    const qint64 length = product.value("content_length").toLongLong();
    QTableWidgetItem* size = new QTableWidgetItem(SizeText(static_cast<double>(length)));
    size->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    table->setItem(row, 2, size);
    const int id = product.value("id").toInt();
    if (id == previous)
      {
      preferred = row;
      }
    else if (preferred < 0 && product.value("semantics").toString() == "#this" &&
             IsFITSType(product.value("content_type").toString()))
      {
      preferred = row;
      }
    }
  if (preferred < 0 && table->rowCount() > 0)
    {
    preferred = 0;
    }
  if (preferred >= 0)
    {
    table->selectRow(preferred);
    }
  if (products.isEmpty())
    {
    this->DetailsMessage->showMessage(status == "failed" ? "warning" : "info",
                                      status == "failed" ? result.value("products_message").toString() :
                                                           (status.isEmpty() ? Tr("Reading the products…") :
                                                                               Tr("The archive lists no products.")));
    }
  this->updateProducts();
  this->updateCutout();
  this->updateFiles();
  Q_UNUSED(q);
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOBrowserPrivate::selectedProduct() const
{
  const QList<QTableWidgetItem*> items = this->ProductsTable->selectedItems();
  for (QTableWidgetItem* item : items)
    {
    if (item->column() == 0)
      {
      return item->data(Qt::UserRole).toInt();
      }
    }
  return -1;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::updateProducts()
{
  const QVariantMap product = this->Database->product(this->selectedProduct());
  const bool downloadable = !product.isEmpty() && !product.value("access_url").toString().isEmpty() &&
                            product.value("service_def").toString().isEmpty() &&
                            product.value("error_message").toString().isEmpty();
  this->DownloadButton->setEnabled(downloadable);
  QString tip = Tr("Download the product chosen into the VO folder.");
  if (!product.isEmpty() && !downloadable)
    {
    tip = product.value("service_def").toString().isEmpty() ? Tr("This product cannot be downloaded.") :
                                                              Tr("A service of the archive (see Cutout).");
    }
  this->DownloadButton->setToolTip(tip);
}

//-----------------------------------------------------------------------------
QVariantMap qSlicerAstroVOBrowserPrivate::sodaService(int result) const
{
  const QVariantList products = this->Database->products(result);
  for (const QVariant& value : products)
    {
    const QString text = value.toMap().value("service").toString();
    if (text.isEmpty())
      {
      continue;
      }
    const QVariantMap service = QJsonDocument::fromJson(text.toUtf8()).object().toVariantMap();
    if (service.value("standardID").toString().toLower().startsWith("ivo://ivoa.net/std/soda#sync"))
      {
      return service;
      }
    }
  return QVariantMap();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::updateCutout()
{
  const QVariantMap service = this->sodaService(this->CurrentResult);
  this->CutoutFrame->setVisible(!service.isEmpty());
  if (service.isEmpty())
    {
    return;
    }
  const QVariantMap result = this->Database->result(this->CurrentResult);
  const QVariantMap search = this->Database->search(result.value("search_id").toInt());
  QVariantMap circle;
  QVariantMap band;
  const QVariantList parameters = service.value("parameters").toList();
  for (const QVariant& value : parameters)
    {
    const QVariantMap parameter = value.toMap();
    if (parameter.value("name").toString().toUpper() == "CIRCLE")
      {
      circle = parameter;
      }
    if (parameter.value("name").toString().toUpper() == "BAND")
      {
      band = parameter;
      }
    }
  // the position searched, inside the data; the radius of the search
  double ra = search.value("ra").toDouble();
  double dec = search.value("dec").toDouble();
  if (search.value("ra").isNull())
    {
    ra = result.value("s_ra").toDouble();
    dec = result.value("s_dec").toDouble();
    }
  this->CutoutRAField->setValue(ra);
  this->CutoutDecField->setValue(dec);
  this->CutoutRadiusField->setValue(std::max(0.1, search.value("radius", 0.1).toDouble() * 60.));
  this->CutoutRAField->setEnabled(!circle.isEmpty());
  this->CutoutDecField->setEnabled(!circle.isEmpty());
  this->CutoutRadiusField->setEnabled(!circle.isEmpty());
  // spectral range: velocities for HI, frequencies for radio, else wavelengths
  double emMinimum = result.value("em_min").toDouble();
  double emMaximum = result.value("em_max").toDouble();
  const QVariantList range = band.value("maximum").toList();
  QVariantList bandMinimum = band.value("minimum").toList();
  if (!band.value("minimum").isNull() && bandMinimum.isEmpty())
    {
    bandMinimum << band.value("minimum");
    }
  if (!band.value("maximum").isNull() && range.isEmpty() && !bandMinimum.isEmpty())
    {
    emMinimum = bandMinimum.first().toDouble();
    emMaximum = band.value("maximum").toDouble();
    }
  double low = emMinimum;
  double high = emMaximum;
  if (!search.value("em_min").isNull())
    {
    // the range searched, inside the data
    low = std::max(emMinimum, search.value("em_min").toDouble());
    high = std::min(emMaximum, search.value("em_max").toDouble());
    if (low >= high)
      {
      low = emMinimum;
      high = emMaximum;
      }
    }
  QStringList units;
  if (IsHI(emMinimum, emMaximum))
    {
    this->CutoutSpectralUnit = "km/s";
    this->CutoutMinimumField->setDecimals(0);
    this->CutoutMaximumField->setDecimals(0);
    this->CutoutMinimumField->setRange(-1.e5, 1.e6);
    this->CutoutMaximumField->setRange(-1.e5, 1.e6);
    this->CutoutMinimumField->setValue(VelocityOfWavelength(low));
    this->CutoutMaximumField->setValue(VelocityOfWavelength(high));
    }
  else if (emMinimum >= 1.e-4)
    {
    this->CutoutSpectralUnit = "GHz";
    this->CutoutMinimumField->setDecimals(5);
    this->CutoutMaximumField->setDecimals(5);
    this->CutoutMinimumField->setRange(1.e-4, 1.e5);
    this->CutoutMaximumField->setRange(1.e-4, 1.e5);
    this->CutoutMinimumField->setValue(SpeedOfLight * 1.e3 / high / 1.e9);
    this->CutoutMaximumField->setValue(SpeedOfLight * 1.e3 / low / 1.e9);
    }
  else
    {
    this->CutoutSpectralUnit = "µm";
    this->CutoutMinimumField->setDecimals(4);
    this->CutoutMaximumField->setDecimals(4);
    this->CutoutMinimumField->setRange(1.e-4, 1.e6);
    this->CutoutMaximumField->setRange(1.e-4, 1.e6);
    this->CutoutMinimumField->setValue(low * 1.e6);
    this->CutoutMaximumField->setValue(high * 1.e6);
    }
  this->CutoutMinimumField->setUnit(this->CutoutSpectralUnit);
  this->CutoutMaximumField->setUnit(this->CutoutSpectralUnit);
  this->CutoutSpectralCheckBox->setVisible(!band.isEmpty());
  this->CutoutMinimumField->setVisible(!band.isEmpty());
  this->CutoutMaximumField->setVisible(!band.isEmpty());
  this->CutoutSpectralCheckBox->setChecked(!band.isEmpty() && !search.value("em_min").isNull());
  this->CutoutMinimumField->setEnabled(this->CutoutSpectralCheckBox->isChecked());
  this->CutoutMaximumField->setEnabled(this->CutoutSpectralCheckBox->isChecked());
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::updateFiles()
{
  const int previous = this->FilesList->currentItem() ? this->FilesList->currentItem()->data(Qt::UserRole).toInt() : -1;
  this->FilesList->clear();
  const QVariantList files = this->Database->files(this->CurrentResult);
  for (const QVariant& value : files)
    {
    const QVariantMap file = value.toMap();
    const QString path = file.value("absolute_path").toString();
    QString text = QFileInfo(path).fileName();
    const QString size = SizeText(file.value("size").toDouble());
    if (!size.isEmpty())
      {
      text += QString(" · %1").arg(size);
      }
    if (!file.value("cutout").isNull())
      {
      text += QString(" · %1").arg(Tr("cutout"));
      }
    QListWidgetItem* item = new QListWidgetItem(qSlicerAstroTheme::instance()->icon(IsFITSName(path) ? "fileData" : "file",
                                                                                     "text"), text, this->FilesList);
    item->setData(Qt::UserRole, file.value("id"));
    item->setToolTip(QDir::toNativeSeparators(path));
    if (file.value("id").toInt() == previous)
      {
      this->FilesList->setCurrentItem(item);
      }
    }
  if (!this->FilesList->currentItem() && this->FilesList->count() > 0)
    {
    this->FilesList->setCurrentRow(0);
    }
  const bool selected = this->FilesList->currentItem() != nullptr;
  this->ImportButton->setEnabled(selected);
  this->FolderButton->setEnabled(selected);
  this->RemoveFileButton->setEnabled(selected);
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroVOBrowserPrivate::keptFiles() const
{
  QStringList files;
  qSlicerApplication* app = qSlicerApplication::application();
  vtkMRMLScene* scene = app ? app->mrmlScene() : nullptr;
  if (!scene)
    {
    return files;
    }
  std::vector<vtkMRMLNode*> nodes;
  scene->GetNodesByClass("vtkMRMLStorageNode", nodes);
  for (vtkMRMLNode* node : nodes)
    {
    vtkMRMLStorageNode* storage = vtkMRMLStorageNode::SafeDownCast(node);
    if (storage && storage->GetFileName())
      {
      files << QString::fromUtf8(storage->GetFileName());
      }
    }
  return files;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::downloadFinished(int resultId, int productId, const QVariantMap& download,
                                                    const QString& cutout, bool import)
{
  Q_Q(qSlicerAstroVOBrowser);
  QString path = download.value("path").toString();
  // the name given by the archive (whole files: cutouts keep the name of the data)
  const QString filename = SafeName(download.value("filename").toString());
  if (cutout.isEmpty() && !filename.isEmpty() && filename != QFileInfo(path).fileName())
    {
    const QString renamed = UniquePath(QFileInfo(path).dir().absoluteFilePath(filename));
    if (QFile::rename(path, renamed))
      {
      path = renamed;
      }
    }
  // a FITS file without the extension
  if (!IsFITSName(path) && IsFITSType(download.value("contentType").toString()))
    {
    const QString renamed = UniquePath(path + ".fits");
    if (QFile::rename(path, renamed))
      {
      path = renamed;
      }
    }
  const QVariantMap result = this->Database->result(resultId);
  QVariantMap file;
  file.insert("result_id", resultId);
  if (productId > 0)
    {
    file.insert("product_id", productId);
    }
  file.insert("path", path);
  file.insert("url", download.value("url"));
  file.insert("size", QFileInfo(path).size());
  if (!cutout.isEmpty())
    {
    file.insert("cutout", cutout);
    }
  file.insert("did", result.value("obs_publisher_did"));
  file.insert("service", result.value("service"));
  file.insert("collection", result.value("obs_collection"));
  const int fileId = this->Database->addFile(file);
  // the VO folder within its maximum size (not the data of the scene, not this file)
  QStringList kept = this->keptFiles();
  kept << path;
  this->Database->trimFiles(static_cast<qint64>(qSlicerAstroSettingsDialog::voMaximumGigabytes() * 1.e9), kept);
  if (import && fileId > 0)
    {
    if (IsFITSName(path))
      {
      q->importFile(fileId);
      }
    else if (resultId == this->CurrentResult)
      {
      this->DetailsMessage->showMessage("info", Tr("%1 is not FITS data: it stays in the VO folder.")
                                                  .arg(QFileInfo(path).fileName()));
      }
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::showPackagesMessage(const QStringList& packages)
{
  Q_Q(qSlicerAstroVOBrowser);
  this->SearchMessage->showMessage("warning", Tr("The sky search needs the Python packages %1 (not installed in this "
                                                 "3D Slicer). Install them now (from the Python Package Index)?")
                                                .arg(packages.join(", ")));
  QPushButton* install = this->SearchMessage->addAction("install", Tr("Install"), true);
  Q_UNUSED(install);
  QObject::connect(this->SearchMessage, &qSlicerAstroMessageWidget::actionTriggered, q,
                   [this](const QString& name)
    {
    if (name != "install")
      {
      return;
      }
    qSlicerApplication* app = qSlicerApplication::application();
    if (!app || !app->pythonManager())
      {
      return;
      }
    this->SearchMessage->showMessage("info", Tr("Installing the Python packages…"));
    QApplication::setOverrideCursor(Qt::WaitCursor);
    app->pythonManager()->executeString("slicer.util.pip_install('pyvo astropy')");
    QApplication::restoreOverrideCursor();
    this->SearchMessage->showMessage("success", Tr("Installed: search again."));
    this->Jobs->restartWorkers();
    }, Qt::UniqueConnection);
}

//-----------------------------------------------------------------------------
qSlicerAstroVOBrowser::qSlicerAstroVOBrowser(QWidget* parent)
  : Superclass(parent)
  , d_ptr(new qSlicerAstroVOBrowserPrivate(*this))
{
  Q_D(qSlicerAstroVOBrowser);
  d->init();
  this->openDatabase();
}

//-----------------------------------------------------------------------------
qSlicerAstroVOBrowser::~qSlicerAstroVOBrowser()
{
  Q_D(qSlicerAstroVOBrowser);
  // the models let the connection go before the database closes it
  d->Jobs->cancelAll();
  d->Database->close();
}

//-----------------------------------------------------------------------------
qSlicerAstroVOBrowser* qSlicerAstroVOBrowser::instance()
{
  if (!Instance)
    {
    qSlicerApplication* app = qSlicerApplication::application();
    QWidget* window = app ? static_cast<QWidget*>(app->mainWindow()) : nullptr;
    Instance = new qSlicerAstroVOBrowser(window);
    Instance->setWindowFlags(Qt::Window);
    }
  return Instance;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowser::setPythonPath(const QString& folder)
{
  PythonPath = folder;
  if (Instance)
    {
    Instance->jobManager()->setPythonPath(folder);
    }
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVOBrowser::pythonPath()
{
  return PythonPath;
}

//-----------------------------------------------------------------------------
qSlicerAstroVODatabase* qSlicerAstroVOBrowser::database() const
{
  Q_D(const qSlicerAstroVOBrowser);
  return d->Database;
}

//-----------------------------------------------------------------------------
qSlicerAstroVOJobManager* qSlicerAstroVOBrowser::jobManager() const
{
  Q_D(const qSlicerAstroVOBrowser);
  return d->Jobs;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVOBrowser::openDatabase(const QString& directory)
{
  Q_D(qSlicerAstroVOBrowser);
  d->Jobs->setMaximumWorkers(qSlicerAstroSettingsDialog::voWorkers());
  if (directory.isEmpty())
    {
    d->SettingsDirectory = QDir(qSlicerAstroSettingsDialog::voDirectory()).absolutePath();
    }
  const bool opened = d->Database->open(directory.isEmpty() ? d->SettingsDirectory : directory);
  d->CurrentResult = -1;
  d->CurrentSearch = -1;
  d->PendingQueries.clear();
  d->SearchJobs.clear();
  d->ProductsRequested.clear();
  d->Results->Requested.clear();
  d->Searches->refresh(d->Database->database());
  if (!opened)
    {
    d->SearchMessage->showMessage("error", d->Database->lastError());
    }
  else
    {
    d->SearchMessage->clearMessage();
    if (!qSlicerAstroVOJobManager::supportsHttps())
      {
      d->SearchMessage->showMessage("warning", tr("Downloads over HTTPS are not possible: Qt has no TLS backend "
                                                  "(the searches work, the downloads from https:// fail)."));
      }
    if (d->Searches->rowCount() > 0)
      {
      this->showSearch(d->Searches->index(0, 0).data(Qt::UserRole).toInt());
      }
    }
  d->refreshResults();
  d->updateDetails();
  d->updateStatusBar();
  return opened;
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOBrowser::search(const QString& target, double radiusArcmin, const QString& productType,
                                  double emMinimum, double emMaximum, const QString& spectral)
{
  Q_D(qSlicerAstroVOBrowser);
  d->SearchMessage->clearMessage();
  if (target.trimmed().isEmpty())
    {
    d->SearchMessage->showMessage("warning", tr("Type a name (e.g. NGC 4636) or coordinates (e.g. 190.708 2.688)."));
    d->TargetEdit->setFocus();
    return -1;
    }
  if (!d->Database->isOpen() && !this->openDatabase())
    {
    return -1;
    }
  QVariantMap search;
  search.insert("target", target.trimmed());
  search.insert("radius", std::max(0.001, radiusArcmin) / 60.);
  search.insert("product_type", productType);
  if (emMinimum > 0. && emMaximum > 0.)
    {
    search.insert("em_min", std::min(emMinimum, emMaximum));
    search.insert("em_max", std::max(emMinimum, emMaximum));
    }
  search.insert("spectral", spectral);
  const int id = d->Database->createSearch(search);
  if (id < 0)
    {
    d->SearchMessage->showMessage("error", d->Database->lastError());
    return -1;
    }
  this->showSearch(id);
  QVariantMap parameters;
  parameters.insert("target", target.trimmed());
  parameters.insert("timeout", 30);
  const int job = d->Jobs->submit(
    "resolve", tr("Position of %1").arg(target.trimmed()), parameters,
    [d, id](const QVariantMap& result)
    {
      d->Database->setSearchPosition(id, result.value("ra").toDouble(), result.value("dec").toDouble());
      d->SearchJobs.remove(id);
      if (id == d->CurrentSearch)
        {
        d->refreshResults();
        }
      d->startQueries(id);
    },
    [this, d, id](const QString& message, const QString& kind)
    {
      d->SearchJobs.remove(id);
      d->Database->setSearchStatus(id, kind == "cancelled" ? "cancelled" : "failed");
      if (id == d->CurrentSearch && kind != "cancelled")
        {
        d->SearchMessage->showMessage(kind == "packages" ? "warning" : "error", message);
        if (kind == "packages")
          {
          d->showPackagesMessage(d->Jobs->missingPackages());
          }
        }
      emit this->searchFinished(id);
    });
  d->SearchJobs[id].append(job);
  d->updateSearchStatus();
  return id;
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOBrowser::currentSearch() const
{
  Q_D(const qSlicerAstroVOBrowser);
  return d->CurrentSearch;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowser::showSearch(int id)
{
  Q_D(qSlicerAstroVOBrowser);
  if (id == d->CurrentSearch)
    {
    return;
    }
  d->CurrentSearch = id;
  d->CurrentResult = -1;
  d->Searches->refresh(d->Database->database());
  for (int row = 0; row < d->Searches->rowCount(); ++row)
    {
    if (d->Searches->index(row, 0).data(Qt::UserRole).toInt() == id)
      {
      const QSignalBlocker blocker(d->SearchesView->selectionModel());
      d->SearchesView->setCurrentIndex(d->Searches->index(row, 0));
      }
    }
  d->refreshResults();
  d->updateDetails();
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOBrowser::currentResult() const
{
  Q_D(const qSlicerAstroVOBrowser);
  return d->CurrentResult;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowser::selectResult(int id)
{
  Q_D(qSlicerAstroVOBrowser);
  d->CurrentResult = id;
  const int row = d->Results->rowOfResult(id);
  if (row >= 0 && d->ResultsTable->currentIndex().row() != row)
    {
    const QSignalBlocker blocker(d->ResultsTable->selectionModel());
    d->ResultsTable->selectRow(row);
    }
  d->updateDetails();
}

//-----------------------------------------------------------------------------
QList<int> qSlicerAstroVOBrowser::resultIds() const
{
  Q_D(const qSlicerAstroVOBrowser);
  QList<int> ids;
  if (d->ResultsTimer->isActive())
    {
    // results written meanwhile
    d->ResultsTimer->stop();
    const_cast<qSlicerAstroVOBrowserPrivate*>(d)->refreshResults();
    }
  while (d->Results->canFetchMore())
    {
    d->Results->fetchMore();
    }
  for (int row = 0; row < d->Results->rowCount(); ++row)
    {
    ids.append(d->Results->resultId(row));
    }
  return ids;
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOBrowser::downloadProduct(int productId, bool import)
{
  Q_D(qSlicerAstroVOBrowser);
  const QVariantMap product = d->Database->product(productId);
  if (product.isEmpty() || product.value("access_url").toString().isEmpty())
    {
    return -1;
    }
  const int resultId = product.value("result_id").toInt();
  const QVariantMap result = d->Database->result(resultId);
  const QUrl url(product.value("access_url").toString());
  QString name = SafeName(QFileInfo(url.path()).fileName());
  if (name.isEmpty())
    {
    name = QString("result-%1").arg(resultId);
    }
  const QString folder = QDir(d->Database->dataDirectory()).absoluteFilePath(SafeName(result.value("service").toString()));
  const QString path = UniquePath(QDir(folder).absoluteFilePath(name));
  const QString title = tr("Download %1").arg(QFileInfo(path).fileName());
  return d->Jobs->download(
    url, path, title,
    [d, resultId, productId, import](const QVariantMap& download)
    {
      d->downloadFinished(resultId, productId, download, QString(), import);
    },
    [d, resultId](const QString& message, const QString& kind)
    {
      if (resultId == d->CurrentResult && kind != "cancelled")
        {
        d->DetailsMessage->showMessage("error", message);
        }
    });
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOBrowser::downloadCutout(int productId, double ra, double dec, double radius, double emMinimum,
                                          double emMaximum, bool import)
{
  Q_D(qSlicerAstroVOBrowser);
  const QVariantMap product = d->Database->product(productId);
  if (product.isEmpty())
    {
    return -1;
    }
  const int resultId = product.value("result_id").toInt();
  QVariantMap parameters;
  parameters.insert("product", productId);
  parameters.insert("circle", QVariantList() << ra << dec << radius);
  if (emMinimum > 0. && emMaximum > 0.)
    {
    parameters.insert("band", QVariantList() << std::min(emMinimum, emMaximum) << std::max(emMinimum, emMaximum));
    }
  const QVariantMap result = d->Database->result(resultId);
  const QString name = result.value("obs_collection").toString().isEmpty() ? result.value("service").toString() :
                                                                               result.value("obs_collection").toString();
  // the file: the name of the data with "-cutout" (the names the archives
  // give to cutouts list the cut, e.g. 0__2_15_2_15___1__...)
  QString base = SafeName(QFileInfo(QUrl(product.value("access_url").toString()).path()).fileName());
  const QStringList extensions = {".fits.gz", ".fits.fz", ".fits", ".fit", ".fts", ".fz"};
  for (const QString& extension : extensions)
    {
    if (base.toLower().endsWith(extension))
      {
      base.chop(extension.size());
      break;
      }
    }
  if (base.isEmpty())
    {
    base = SafeName(name);
    }
  return d->Jobs->submit(
    "cutout", tr("Cutout of %1").arg(name), parameters,
    [this, d, resultId, productId, import, name, base](const QVariantMap& answer)
    {
      const QString cutout = QString::fromUtf8(
        QJsonDocument(QJsonObject::fromVariantMap(answer.value("cutout").toMap())).toJson(QJsonDocument::Compact));
      const QString folder = QDir(d->Database->dataDirectory())
                               .absoluteFilePath(SafeName(d->Database->result(resultId).value("service").toString()) +
                                                 "/cutouts");
      const QString path = UniquePath(QDir(folder).absoluteFilePath(base + "-cutout.fits"));
      d->Jobs->download(
        QUrl(answer.value("url").toString()), path, tr("Download the cutout of %1").arg(name),
        [d, resultId, productId, import, cutout](const QVariantMap& download)
        {
          d->downloadFinished(resultId, productId, download, cutout, import);
        },
        [d, resultId](const QString& message, const QString& kind)
        {
          if (resultId == d->CurrentResult && kind != "cancelled")
            {
            d->DetailsMessage->showMessage("error", message);
            }
        });
      Q_UNUSED(this);
    },
    [d, resultId](const QString& message, const QString& kind)
    {
      if (resultId == d->CurrentResult && kind != "cancelled")
        {
        d->DetailsMessage->showMessage("error", message);
        }
    });
}

//-----------------------------------------------------------------------------
QStringList qSlicerAstroVOBrowser::importFile(int fileId)
{
  Q_D(qSlicerAstroVOBrowser);
  QStringList ids;
  const QVariantMap file = d->Database->file(fileId);
  const QString path = file.value("absolute_path").toString();
  if (file.isEmpty() || !QFileInfo::exists(path))
    {
    d->DetailsMessage->showMessage("error", tr("The file is no longer in the VO folder."));
    return ids;
    }
  if (!IsFITSName(path))
    {
    d->DetailsMessage->showMessage("info", tr("%1 is not FITS data: it stays in the VO folder.")
                                             .arg(QFileInfo(path).fileName()));
    return ids;
    }
  qSlicerApplication* app = qSlicerApplication::application();
  if (!app || !app->coreIOManager())
    {
    return ids;
    }
  QVariantMap properties;
  properties.insert("fileName", path);
  vtkNew<vtkCollection> loaded;
  if (!app->coreIOManager()->loadNodes("AstroVolumeFile", properties, loaded.GetPointer()))
    {
    d->DetailsMessage->showMessage("error", tr("%1 could not be loaded (see the error log).")
                                              .arg(QFileInfo(path).fileName()));
    return ids;
    }
  for (int index = 0; index < loaded->GetNumberOfItems(); ++index)
    {
    vtkMRMLNode* node = vtkMRMLNode::SafeDownCast(loaded->GetItemAsObject(index));
    if (!node)
      {
      continue;
      }
    node->SetAttribute("SlicerAstro.VO.DID", file.value("did").toString().toUtf8().constData());
    node->SetAttribute("SlicerAstro.VO.Service", file.value("service").toString().toUtf8().constData());
    node->SetAttribute("SlicerAstro.VO.Collection", file.value("collection").toString().toUtf8().constData());
    node->SetAttribute("SlicerAstro.VO.URL", file.value("url").toString().toUtf8().constData());
    node->SetAttribute("SlicerAstro.VO.Retrieved", file.value("created").toString().toUtf8().constData());
    if (!file.value("cutout").isNull())
      {
      node->SetAttribute("SlicerAstro.VO.Cutout", file.value("cutout").toString().toUtf8().constData());
      }
    if (node->GetID())
      {
      ids << QString::fromUtf8(node->GetID());
      }
    }
  d->Database->setFileUsed(fileId);
  emit this->fileImported(fileId, ids);
  return ids;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowser::setResultsView(const QString& view)
{
  Q_D(qSlicerAstroVOBrowser);
  const bool cards = view == "cards";
  d->ResultsStack->setCurrentWidget(cards ? static_cast<QWidget*>(d->ResultsCards) :
                                            static_cast<QWidget*>(d->ResultsTable));
  d->TableButton->setChecked(!cards);
  d->CardsButton->setChecked(cards);
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVOBrowser::resultsView() const
{
  Q_D(const qSlicerAstroVOBrowser);
  return d->ResultsStack->currentWidget() == d->ResultsCards ? QString("cards") : QString("table");
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowser::showBrowser()
{
  Q_D(qSlicerAstroVOBrowser);
  // the VO folder of the settings changed (not a folder opened by a script)
  if (!d->Database->isOpen() ||
      QDir(qSlicerAstroSettingsDialog::voDirectory()).absolutePath() != d->SettingsDirectory)
    {
    this->openDatabase();
    }
  d->Jobs->setMaximumWorkers(qSlicerAstroSettingsDialog::voWorkers());
  this->show();
  this->raise();
  this->activateWindow();
  d->TargetEdit->setFocus();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowser::closeEvent(QCloseEvent* event)
{
  // hidden: the jobs go on
  if (KeepChoices())
    {
    QSettings().setValue(GeometryKey, this->saveGeometry());
    }
  event->accept();
}
