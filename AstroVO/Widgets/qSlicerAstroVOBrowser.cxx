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
#include <QAbstractListModel>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QEasingCurve>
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
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QListWidget>
#include <QLocale>
#include <QMainWindow>
#include <QMenu>
#include <QPixmap>
#include <QPixmapCache>
#include <QtMath>
#include <QStyledItemDelegate>
#include <QPainterPath>
#include <QPainter>
#include <QPaintEvent>
#include <QMouseEvent>
#include <QButtonGroup>
#include <QProgressBar>
#include <QFontMetricsF>
#include <QPointer>
#include <QProcess>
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
#include <QVariantAnimation>
#include <QUrlQuery>
#include <QVBoxLayout>

// Slicer includes
#include <qSlicerApplication.h>
#include <qSlicerCoreApplication.h>
#include <qSlicerCoreIOManager.h>

// MRML includes
#include <vtkMRMLNode.h>
#include <vtkMRMLScene.h>
#include <vtkMRMLStorageNode.h>

// VTK includes
#include <vtkCollection.h>
#include <vtkNew.h>
#include <vtkSmartPointer.h>

// STD includes
#include <climits>

// MRML and Slicer logic includes
#include <vtkMRMLSelectionNode.h>
#include <vtkSlicerApplicationLogic.h>
#include <algorithm>
#include <memory>
#include <cmath>
#include <functional>

// AstroVolume includes
#include <qSlicerAstroAnimation.h>
#include <qSlicerAstroExpander.h>
#include <qSlicerAstroMessageWidget.h>
#include <qSlicerAstroPackagePage.h>
#include <qSlicerAstroRowMenuButton.h>
#include <qSlicerAstroSettingsPage.h>
#include <qSlicerAstroSlidingSelection.h>
#include <qSlicerAstroSegmentedButton.h>
#include <qSlicerAstroTheme.h>
#include <qSlicerAstroValueField.h>

#include "qSlicerAstroVOBrowser.h"
#include "qSlicerAstroVODatabase.h"
#include "qSlicerAstroVOJobManager.h"
#include "qSlicerAstroVOSamp.h"
#include "qSlicerAstroVOSampPanel.h"
#include "qSlicerAstroVOServicesPage.h"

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
    // arcseconds with one decimal (e.g. 0.0″ for the position itself)
    return QString::number(degrees * 3600., 'f', 1).replace('-', QChar(0x2212)) + "″";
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
         lower.endsWith(".fit.gz") || lower.endsWith(".fts.gz") || lower.endsWith(".fz") || lower.endsWith(".fits.fz") ||
         lower.endsWith(".fits.z") || lower.endsWith(".fit.z") || lower.endsWith(".fts.z");
}

/// The name of the file of a product: the path of its URL, or its ID
/// parameter (as the DataLink and SODA services name the data)
QString ProductName(const QString& url)
{
  const QUrl address(url);
  const QString identifier = QUrlQuery(address).queryItemValue("ID", QUrl::FullyDecoded);
  const QString name = identifier.isEmpty() ? address.path() : identifier;
  return name.section('/', -1);
}

/// Pictures (imported as AstroVolumes: their 2D FITS images)
bool IsImageName(const QString& name)
{
  const QString lower = name.toLower();
  for (const char* extension : {".png", ".jpg", ".jpeg", ".gif", ".tif", ".tiff", ".bmp"})
    {
    if (lower.endsWith(extension))
      {
      return true;
      }
    }
  return false;
}

/// The data of a result, which its cutout service cuts: FITS, or the data
/// (#this) that are not a picture or a web page (not its previews,
/// thumbnails, pages)
bool IsCutoutData(const QVariantMap& product)
{
  const QString type = product.value("content_type").toString().toLower();
  const QString name = ProductName(product.value("access_url").toString());
  if (type.contains("fits") || IsFITSName(name))
    {
    return true;
    }
  return product.value("semantics").toString() == "#this" && !type.startsWith("image/") &&
         !type.startsWith("text/html") && !IsImageName(name);
}

/// Packages and compressed files unpacked before the import (tar of ALMA,
/// .bz2 of SDSS; .gz and .Z FITS files are read as they are)
bool IsPackageName(const QString& name)
{
  const QString lower = name.toLower();
  return lower.endsWith(".tar") || lower.endsWith(".tgz") || lower.endsWith(".tar.gz") ||
         lower.endsWith(".tar.bz2") || lower.endsWith(".tar.xz") || lower.endsWith(".txz") ||
         lower.endsWith(".zip") || lower.endsWith(".bz2");
}

/// The extension of a package without it (e.g. "pkg" of HST): by the type
/// the archive gives, else by the first bytes of the file (zip, tar)
QString PackageExtension(const QString& path, const QString& contentType)
{
  const QString type = contentType.toLower();
  if (type.contains("zip") && !type.contains("gzip"))
    {
    return ".zip";
    }
  if (type.contains("x-tar") || type.contains("application/tar"))
    {
    return ".tar";
    }
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly))
    {
    return QString();
    }
  const QByteArray head = file.read(512);
  if (head.startsWith("PK\x03\x04"))
    {
    return ".zip";
    }
  if (head.size() >= 262 && head.mid(257, 5) == "ustar")
    {
    return ".tar";
    }
  if (head.startsWith("\x1f\x8b") && type.contains("tar"))
    {
    return ".tar.gz";
    }
  return QString();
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

// roles of the models for the delegates
const int PixmapRole = Qt::UserRole + 1;
const int SubtitleRole = Qt::UserRole + 2;
const int KindRole = Qt::UserRole + 3;
const int StatusRole = Qt::UserRole + 4;
const int TitleRole = Qt::UserRole + 5;
const int FormatRole = Qt::UserRole + 6;
const int SizeRole = Qt::UserRole + 7;
const int MutedRole = Qt::UserRole + 8;
/// a row of the products: the retrieved file (its id; products not
/// retrieved: none)
const int FileRole = Qt::UserRole + 9;
/// a row of the products: the progress of its download (0-100; -1: none),
/// what it says in short (e.g. "62 %", "connecting"), the button of its card
/// ("download", "cancel" or none)
const int ProgressRole = Qt::UserRole + 10;
const int AmountRole = Qt::UserRole + 11;
const int ActionRole = Qt::UserRole + 12;
/// a cutout asked for, not retrieved yet (its key in PendingCutouts)
const int PendingRole = Qt::UserRole + 13;

//-----------------------------------------------------------------------------
/// The searches, newest first: a few rows, read at once (no query left open)
class SearchesModel : public QAbstractListModel
{
public:
  explicit SearchesModel(QObject* parent)
    : QAbstractListModel(parent)
  {
  }
  QVariantList Rows;
  void refresh(qSlicerAstroVODatabase* database)
  {
    this->beginResetModel();
    this->Rows = database && database->isOpen() ? database->searches() : QVariantList();
    this->endResetModel();
  }
  void clearRows()
  {
    this->beginResetModel();
    this->Rows.clear();
    this->endResetModel();
  }
  int rowCount(const QModelIndex& parent = QModelIndex()) const override
  {
    return parent.isValid() ? 0 : this->Rows.size();
  }
  QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override
  {
    if (!index.isValid() || index.row() >= this->Rows.size())
      {
      return QVariant();
      }
    const QVariantMap record = this->Rows.at(index.row()).toMap();
    if (role == Qt::UserRole)
      {
      return record.value("id");
      }
    if (role == StatusRole)
      {
      return record.value("status");
      }
    if (role == TitleRole)
      {
      return record.value("target");
      }
    const QString status = record.value("status").toString();
    const int results = record.value("results").toInt();
    const QDateTime created = QDateTime::fromString(record.value("created").toString(), Qt::ISODate);
    const QString when = created.isValid() ? QLocale().toString(created.toLocalTime(), QLocale::ShortFormat) : QString();
    QString count = status == "running" ? Tr("searching…") :
                                          (results == 1 ? Tr("1 result") : Tr("%1 results").arg(results));
    if (status == "failed")
      {
      count = Tr("failed");
      }
    if (role == Qt::DisplayRole)
      {
      return QString("%1\n%2 · %3").arg(record.value("target").toString(), count, when);
      }
    if (role == SubtitleRole)
      {
      return QString("%1 · %2").arg(count, when);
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
  /// the kinds of the pictures that came after the rows were read
  QHash<int, QString> Kinds;
  /// the archives whose results are hidden (their chips unchecked)
  QSet<int> Hidden;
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
    // the open query keeps the snapshot of the connection: finished first,
    // the new query sees the data written meanwhile
    this->detach();
    QStringList hidden;
    for (int service : this->Hidden)
      {
      hidden << QString::number(service);
      }
    const QString filter = hidden.isEmpty() ? QString() :
                           QString(" AND results.service_id NOT IN (%1)").arg(hidden.join(","));
    this->setQuery(QString("SELECT results.id, results.obs_collection, results.facility_name, results.instrument_name, "
                           "results.target_name, results.dataproduct_type, results.em_min, results.em_max, "
                           "results.s_resolution, results.access_estsize, results.separation, results.thumbnail, "
                           "results.calib_level, results.obs_publisher_did, results.thumbnail_kind, "
                           "services.name AS service "
                           "FROM results JOIN services ON services.id = results.service_id "
                           "WHERE results.search_id = %1%3 ORDER BY %2").arg(this->Search).arg(order).arg(filter),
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

  void thumbnailChanged(int id, const QString& kind)
  {
    this->Thumbnails.remove(id);
    this->Kinds.insert(id, kind);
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
    if (role == PixmapRole)
      {
      const QString path = self->thumbnailFile(id);
      if (path.isEmpty())
        {
        if (record.value("thumbnail").isNull() && !self->Requested.contains(id) && self->ThumbnailNeeded)
          {
          self->Requested.insert(id);
          self->ThumbnailNeeded(id);
          }
        return QPixmap();
        }
      QPixmap pixmap;
      const QString key = QString("astrovo:%1").arg(path);
      if (!QPixmapCache::find(key, &pixmap))
        {
        pixmap.load(path);
        if (!pixmap.isNull())
          {
          pixmap = pixmap.scaled(400, 400, Qt::KeepAspectRatio, Qt::SmoothTransformation);
          QPixmapCache::insert(key, pixmap);
          }
        }
      return pixmap;
      }
    if (role == SubtitleRole)
      {
      QStringList parts;
      if (!target.isEmpty())
        {
        parts << target;
        }
      if (!telescope.isEmpty())
        {
        parts << telescope;
        }
      return parts.join(" · ");
      }
    if (role == KindRole)
      {
      return this->Kinds.contains(id) ? QVariant(this->Kinds.value(id)) : record.value("thumbnail_kind");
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

//-----------------------------------------------------------------------------
QColor Token(const char* name)
{
  return qSlicerAstroTheme::instance()->color(name);
}

QFont ThemeFont(const char* role, int pixelSize = 0, QFont::Weight weight = QFont::Normal)
{
  QFont font = qSlicerAstroTheme::instance()->font(role);
  if (pixelSize > 0)
    {
    font.setPixelSize(pixelSize);
    }
  if (weight != QFont::Normal)
    {
    font.setWeight(weight);
    }
  return font;
}

/// A picture filling a rounded rectangle (cropped to its shape), or the
/// telescope icon while there is none
void DrawPicture(QPainter* painter, const QRectF& rect, const QPixmap& pixmap, double radius)
{
  QPainterPath path;
  path.addRoundedRect(rect, radius, radius);
  painter->save();
  painter->setClipPath(path);
  painter->fillPath(path, Token("view"));
  if (!pixmap.isNull())
    {
    const qreal ratio = painter->device() ? painter->device()->devicePixelRatioF() : 1.;
    const QSize size(qCeil(rect.width() * ratio), qCeil(rect.height() * ratio));
    const QString key = QString("astrovo-fill:%1:%2x%3").arg(pixmap.cacheKey()).arg(size.width()).arg(size.height());
    QPixmap filled;
    if (!QPixmapCache::find(key, &filled))
      {
      filled = pixmap.scaled(size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
      QPixmapCache::insert(key, filled);
      }
    const QPointF origin(rect.center().x() - filled.width() / ratio / 2., rect.center().y() - filled.height() / ratio / 2.);
    filled.setDevicePixelRatio(ratio);
    painter->drawPixmap(origin, filled);
    }
  else
    {
    const double side = std::min(rect.width(), rect.height()) * 0.38;
    const QRectF iconRect(rect.center().x() - side / 2., rect.center().y() - side / 2., side, side);
    qSlicerAstroTheme::instance()->icon("telescope", "subtle").paint(painter, iconRect.toRect());
    }
  painter->restore();
  painter->setPen(QPen(Token("line"), 1.));
  painter->setBrush(Qt::NoBrush);
  painter->drawPath(path);
}

/// A rounded label (chip) at a point; returns its width
double DrawChip(QPainter* painter, const QPointF& origin, const QString& text, const QFont& font,
                const QColor& foreground, const QColor& background, const QColor& border = QColor())
{
  const QFontMetricsF metrics(font);
  const double height = metrics.height() + 4.;
  const QRectF chip(origin.x(), origin.y(), metrics.horizontalAdvance(text) + 12., height);
  QPainterPath path;
  path.addRoundedRect(chip, height / 2., height / 2.);
  painter->fillPath(path, background);
  if (border.isValid())
    {
    painter->setPen(QPen(border, 1.));
    painter->drawPath(path);
    }
  painter->setFont(font);
  painter->setPen(foreground);
  painter->drawText(chip, Qt::AlignCenter, text);
  return chip.width();
}

/// A rounded label (chip) as a widget, in the colour of a token
QLabel* ChipLabel(const QString& text, const char* token, QWidget* parent)
{
  QLabel* label = new QLabel(text, parent);
  const QColor colour = qSlicerAstroTheme::instance()->color(token);
  QColor tint = colour;
  tint.setAlpha(38);
  label->setStyleSheet(QString("QLabel { color: %1; background: rgba(%2, %3, %4, %5); border-radius: 9px; "
                               "padding: 2px 9px; font-size: 11px; font-weight: 600; }")
                         .arg(colour.name()).arg(tint.red()).arg(tint.green()).arg(tint.blue()).arg(tint.alpha()));
  return label;
}

QString Elided(const QString& text, const QFont& font, double width)
{
  return QFontMetricsF(font).elidedText(text, Qt::ElideRight, width);
}

/// Background and border of an item: selected, under the mouse, or at rest
void DrawItem(QPainter* painter, const QRectF& rect, double radius, const QStyleOptionViewItem& option,
              bool restFill = true)
{
  const bool selected = option.state & QStyle::State_Selected;
  const bool hover = option.state & QStyle::State_MouseOver;
  QPainterPath path;
  path.addRoundedRect(rect, radius, radius);
  if (selected)
    {
    painter->fillPath(path, Token("raised"));
    painter->setPen(QPen(Token("accent"), 1.6));
    painter->drawPath(path);
    }
  else if (hover)
    {
    painter->fillPath(path, Token("hover"));
    painter->setPen(QPen(Token("line-strong"), 1.));
    painter->drawPath(path);
    }
  else if (restFill)
    {
    painter->fillPath(path, Token("panel"));
    painter->setPen(QPen(Token("line"), 1.));
    painter->drawPath(path);
    }
}

//-----------------------------------------------------------------------------
/// Results as cards: the picture (rounded), the archive on it, the
/// collection, the target and telescope, the type, spectral range and size
class CardDelegate : public QStyledItemDelegate
{
public:
  explicit CardDelegate(QObject* parent)
    : QStyledItemDelegate(parent)
  {
  }
  static QSize cardSize() { return QSize(204, 252); }
  QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override { return cardSize(); }
  void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
  {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    const QRectF card = QRectF(option.rect).adjusted(6., 6., -6., -6.);
    DrawItem(painter, card, 14., option);
    const QRectF picture(card.left() + 8., card.top() + 8., card.width() - 16., 142.);
    DrawPicture(painter, picture, index.data(PixmapRole).value<QPixmap>(), 10.);
    // the archive on the picture; "sky" when the picture is the sky at the position
    const QFont small = ThemeFont("label", 10, QFont::DemiBold);
    QColor shade(0, 0, 0, 150);
    const QString archive = index.sibling(index.row(), ResultsModel::ArchiveColumn).data().toString();
    DrawChip(painter, QPointF(picture.left() + 7., picture.top() + 7.), archive, small, QColor(255, 255, 255), shade);
    const QString kind = index.data(KindRole).toString();
    if (kind == "sky" || kind == "survey")
      {
      const QFontMetricsF metrics(small);
      const QString text = kind == "sky" ? Tr("sky") : Tr("survey");
      DrawChip(painter, QPointF(picture.right() - metrics.horizontalAdvance(text) - 19., picture.bottom() - metrics.height() - 11.),
               text, small, QColor(255, 255, 255, 220), shade);
      }
    // texts
    const double left = card.left() + 12.;
    const double width = card.width() - 24.;
    double y = picture.bottom() + 9.;
    const QFont title = ThemeFont("body", 13, QFont::DemiBold);
    painter->setFont(title);
    painter->setPen(Token("text"));
    const double titleHeight = QFontMetricsF(title).height();
    painter->drawText(QRectF(left, y, width, titleHeight), Qt::AlignLeft | Qt::AlignVCenter,
                      Elided(index.sibling(index.row(), ResultsModel::CollectionColumn).data().toString(), title, width));
    y += titleHeight + 1.;
    const QFont subtitle = ThemeFont("label", 12);
    painter->setFont(subtitle);
    painter->setPen(Token("muted"));
    const double subtitleHeight = QFontMetricsF(subtitle).height();
    painter->drawText(QRectF(left, y, width, subtitleHeight), Qt::AlignLeft | Qt::AlignVCenter,
                      Elided(index.data(SubtitleRole).toString(), subtitle, width));
    y += subtitleHeight + 7.;
    // type chip, then the spectral range and the size
    const QFont chip = ThemeFont("monoSmall", 10);
    const QString type = index.sibling(index.row(), ResultsModel::TypeColumn).data().toString();
    double x = left;
    if (!type.isEmpty())
      {
      QColor tint = Token("accent");
      tint.setAlpha(40);
      x += DrawChip(painter, QPointF(x, y), type, chip, Token("accent"), tint) + 6.;
      }
    QStringList facts;
    const QString spectral = index.sibling(index.row(), ResultsModel::SpectralColumn).data().toString();
    if (!spectral.isEmpty())
      {
      facts << spectral;
      }
    const QString size = index.sibling(index.row(), ResultsModel::SizeColumn).data().toString();
    if (!size.isEmpty())
      {
      facts << size;
      }
    painter->setFont(chip);
    painter->setPen(Token("subtle"));
    painter->drawText(QRectF(x, y, card.right() - 12. - x, QFontMetricsF(chip).height() + 4.),
                      Qt::AlignLeft | Qt::AlignVCenter, Elided(facts.join(" · "), chip, card.right() - 12. - x));
    painter->restore();
  }
};

//-----------------------------------------------------------------------------
/// Columns of the rows of the list (right of the picture and the titles);
/// the narrow lists drop the last ones
struct RowColumn
{
  int Column;
  double Width;
};

QVector<RowColumn> RowColumns(double width)
{
  QVector<RowColumn> columns;
  columns << RowColumn{ResultsModel::TypeColumn, 74.} << RowColumn{ResultsModel::SpectralColumn, 176.};
  if (width > 760.)
    {
    columns << RowColumn{ResultsModel::ResolutionColumn, 76.};
    }
  if (width > 640.)
    {
    columns << RowColumn{ResultsModel::SizeColumn, 72.};
    }
  columns << RowColumn{ResultsModel::DistanceColumn, 72.};
  if (width > 860.)
    {
    columns << RowColumn{ResultsModel::ArchiveColumn, 70.};
    }
  return columns;
}

const double RowPicture = 46.;
const double RowMargin = 6.;

/// x of each column of a row of the given width (the first: the titles)
QVector<QPair<int, QRectF>> RowLayout(const QRectF& row)
{
  QVector<QPair<int, QRectF>> layout;
  const QVector<RowColumn> columns = RowColumns(row.width());
  double right = row.right() - 14.;
  QVector<QPair<int, QRectF>> reversed;
  for (int index = columns.size() - 1; index >= 0; --index)
    {
    const double left = right - columns[index].Width;
    reversed << qMakePair(columns[index].Column, QRectF(left, row.top(), columns[index].Width, row.height()));
    right = left - 10.;
    }
  const double titleLeft = row.left() + 10. + RowPicture + 12.;
  layout << qMakePair(static_cast<int>(ResultsModel::CollectionColumn),
                      QRectF(titleLeft, row.top(), std::max(40., right - titleLeft), row.height()));
  for (int index = reversed.size() - 1; index >= 0; --index)
    {
    layout << reversed[index];
    }
  return layout;
}

/// Results as a list: rounded rows with the picture, the collection with the
/// target and telescope, and the columns
class RowDelegate : public QStyledItemDelegate
{
public:
  explicit RowDelegate(QObject* parent)
    : QStyledItemDelegate(parent)
  {
  }
  QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex&) const override
  {
    return QSize(option.rect.width(), static_cast<int>(RowPicture + 2. * RowMargin + 10.));
  }
  void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
  {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    const QRectF row = QRectF(option.rect).adjusted(4., 3., -4., -3.);
    DrawItem(painter, row, 12., option);
    const QRectF picture(row.left() + 10., row.center().y() - RowPicture / 2., RowPicture, RowPicture);
    DrawPicture(painter, picture, index.data(PixmapRole).value<QPixmap>(), 9.);
    const QVector<QPair<int, QRectF>> layout = RowLayout(row);
    const QFont title = ThemeFont("body", 13, QFont::DemiBold);
    const QFont subtitle = ThemeFont("label", 12);
    const QFont value = ThemeFont("mono", 12);
    for (const QPair<int, QRectF>& cell : layout)
      {
      const QRectF rect = cell.second;
      if (cell.first == ResultsModel::CollectionColumn)
        {
        const double titleHeight = QFontMetricsF(title).height();
        const double subtitleHeight = QFontMetricsF(subtitle).height();
        const double top = rect.center().y() - (titleHeight + subtitleHeight + 2.) / 2.;
        painter->setFont(title);
        painter->setPen(Token("text"));
        painter->drawText(QRectF(rect.left(), top, rect.width(), titleHeight), Qt::AlignLeft | Qt::AlignVCenter,
                          Elided(index.sibling(index.row(), ResultsModel::CollectionColumn).data().toString(), title,
                                 rect.width()));
        painter->setFont(subtitle);
        painter->setPen(Token("muted"));
        painter->drawText(QRectF(rect.left(), top + titleHeight + 2., rect.width(), subtitleHeight),
                          Qt::AlignLeft | Qt::AlignVCenter, Elided(index.data(SubtitleRole).toString(), subtitle,
                                                                   rect.width()));
        continue;
        }
      const QString text = index.sibling(index.row(), cell.first).data().toString();
      if (text.isEmpty())
        {
        continue;
        }
      if (cell.first == ResultsModel::TypeColumn)
        {
        const QFont chip = ThemeFont("monoSmall", 10);
        QColor tint = Token("accent");
        tint.setAlpha(40);
        const double height = QFontMetricsF(chip).height() + 4.;
        DrawChip(painter, QPointF(rect.left(), rect.center().y() - height / 2.), Elided(text, chip, rect.width() - 12.),
                 chip, Token("accent"), tint);
        continue;
        }
      painter->setFont(value);
      painter->setPen(cell.first == ResultsModel::SpectralColumn ? Token("text") : Token("muted"));
      const Qt::Alignment alignment = cell.first == ResultsModel::SpectralColumn ||
                                      cell.first == ResultsModel::ArchiveColumn ? Qt::AlignLeft : Qt::AlignRight;
      painter->drawText(rect, alignment | Qt::AlignVCenter, Elided(text, value, rect.width()));
      }
    painter->restore();
  }
};

//-----------------------------------------------------------------------------
/// Header of the list: the names of the columns of the rows; a click sorts
/// by a column (again: the other order)
class ResultsHeader : public QWidget
{
public:
  ResultsHeader(QListView* list, ResultsModel* model, QWidget* parent)
    : QWidget(parent)
    , List(list)
    , Model(model)
  {
    this->setObjectName("AstroVOResultsHeader");
    this->setFixedHeight(26);
    this->setCursor(Qt::PointingHandCursor);
    this->setToolTip(Tr("Sort the results: click a column (again: the other order)."));
    list->viewport()->installEventFilter(this);
  }
  bool eventFilter(QObject* watched, QEvent* event) override
  {
    if (event->type() == QEvent::Resize)
      {
      this->update();
      }
    return QWidget::eventFilter(watched, event);
  }
  QVector<QPair<int, QRectF>> cells() const
  {
    // the rows: the width of the viewport of the list, at its left
    const int offset = this->List->viewport()->mapTo(this->parentWidget(), QPoint(0, 0)).x() -
                       this->mapTo(this->parentWidget(), QPoint(0, 0)).x();
    QVector<QPair<int, QRectF>> layout = RowLayout(QRectF(offset + 4., 0., this->List->viewport()->width() - 8.,
                                                          this->height()));
    // the titles from the picture
    layout[0].second.setLeft(offset + 14.);
    return layout;
  }
  void paintEvent(QPaintEvent*) override
  {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QFont font = ThemeFont("overline", 10, QFont::Bold);
    painter.setFont(font);
    const QVector<QPair<int, QRectF>> layout = this->cells();
    for (const QPair<int, QRectF>& cell : layout)
      {
      const bool sorted = cell.first == this->Model->SortColumn ||
                          (cell.first == ResultsModel::CollectionColumn &&
                           this->Model->SortColumn == ResultsModel::CollectionColumn);
      QString text = this->Model->headerData(cell.first, Qt::Horizontal).toString().toUpper();
      if (sorted)
        {
        text += this->Model->Order == Qt::AscendingOrder ? QString(" ↑") : QString(" ↓");
        }
      painter.setPen(sorted ? Token("accent") : Token("subtle"));
      const bool right = cell.first == ResultsModel::ResolutionColumn || cell.first == ResultsModel::SizeColumn ||
                         cell.first == ResultsModel::DistanceColumn;
      painter.drawText(cell.second, (right ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter,
                       Elided(text, font, cell.second.width()));
      }
  }
  void mousePressEvent(QMouseEvent* event) override
  {
    const QVector<QPair<int, QRectF>> layout = this->cells();
    for (const QPair<int, QRectF>& cell : layout)
      {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
      const QPointF point = event->position();
#else
      const QPointF point = event->localPos();
#endif
      if (cell.second.adjusted(-5., 0., 5., 0.).contains(point))
        {
        const Qt::SortOrder order = cell.first == this->Model->SortColumn && this->Model->Order == Qt::AscendingOrder ?
                                      Qt::DescendingOrder : Qt::AscendingOrder;
        this->Model->sort(cell.first, order);
        this->update();
        return;
        }
      }
  }

  QListView* List;
  ResultsModel* Model;
};

//-----------------------------------------------------------------------------
/// The searches: rounded entries with the target, the number of results and
/// the date, and a dot of the state (searching, done, failed)
class SearchDelegate : public QStyledItemDelegate
{
public:
  explicit SearchDelegate(QObject* parent)
    : QStyledItemDelegate(parent)
  {
  }
  QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex&) const override
  {
    return QSize(option.rect.width(), 58);
  }
  void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
  {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    const QRectF entry = QRectF(option.rect).adjusted(2., 3., -2., -3.);
    DrawItem(painter, entry, 12., option);
    const QString status = index.data(StatusRole).toString();
    QColor dot = Token("ok");
    if (status == "running")
      {
      dot = Token("accent");
      }
    else if (status == "failed")
      {
      dot = Token("err");
      }
    else if (status == "cancelled")
      {
      dot = Token("subtle");
      }
    painter->setPen(Qt::NoPen);
    painter->setBrush(dot);
    painter->drawEllipse(QPointF(entry.left() + 15., entry.top() + 18.), 4., 4.);
    const double left = entry.left() + 28.;
    const double width = entry.width() - 38.;
    const QFont title = ThemeFont("body", 13, QFont::DemiBold);
    const QFont subtitle = ThemeFont("label", 11);
    painter->setFont(title);
    painter->setPen(Token("text"));
    painter->drawText(QRectF(left, entry.top() + 8., width, 20.), Qt::AlignLeft | Qt::AlignVCenter,
                      Elided(index.data(TitleRole).toString(), title, width));
    painter->setFont(subtitle);
    painter->setPen(Token("muted"));
    painter->drawText(QRectF(left, entry.top() + 28., width, 18.), Qt::AlignLeft | Qt::AlignVCenter,
                      Elided(index.data(SubtitleRole).toString(), subtitle, width));
    painter->restore();
  }
};

//-----------------------------------------------------------------------------
/// Products and retrieved files: rounded rows with an icon on a rounded tile,
/// a name with a line under it, a format chip and a size
class EntryDelegate : public QStyledItemDelegate
{
public:
  explicit EntryDelegate(QObject* parent)
    : QStyledItemDelegate(parent)
  {
  }
  /// the button of a card clicked (ActionRole of its row)
  std::function<void(const QModelIndex& index, const QString& action)> Action;
  static QRectF entryRect(const QRect& rect)
  {
    return QRectF(rect).adjusted(1., 2., -1., -2.);
  }
  static QRectF actionRect(const QRectF& entry)
  {
    return QRectF(entry.right() - 38., entry.center().y() - 14., 28., 28.);
  }
  bool editorEvent(QEvent* event, QAbstractItemModel* model, const QStyleOptionViewItem& option,
                   const QModelIndex& index) override
  {
    const QString action = index.data(ActionRole).toString();
    if (!action.isEmpty() && (event->type() == QEvent::MouseButtonRelease ||
                              event->type() == QEvent::MouseButtonDblClick))
      {
      QMouseEvent* mouse = static_cast<QMouseEvent*>(event);
      if (mouse->button() == Qt::LeftButton &&
          actionRect(entryRect(option.rect)).contains(QPointF(mouse->pos())))
        {
        if (event->type() == QEvent::MouseButtonRelease && this->Action)
          {
          this->Action(index, action);
          }
        return true;
        }
      }
    return QStyledItemDelegate::editorEvent(event, model, option, index);
  }
  QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex&) const override
  {
    return QSize(option.rect.width(), 52);
  }
  void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
  {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    const QRectF entry = entryRect(option.rect);
    DrawItem(painter, entry, 11., option);
    const bool muted = index.data(MutedRole).toBool();
    const int progress = index.data(ProgressRole).isValid() ? index.data(ProgressRole).toInt() : -1;
    // icon on a rounded tile
    const QRectF tile(entry.left() + 8., entry.center().y() - 15., 30., 30.);
    QPainterPath tilePath;
    tilePath.addRoundedRect(tile, 8., 8.);
    painter->fillPath(tilePath, Token("view"));
    const QIcon icon = index.data(Qt::DecorationRole).value<QIcon>();
    icon.paint(painter, tile.adjusted(6., 6., -6., -6.).toRect());
    // the button of the card (download it, cancel its download), then the
    // format chip and the size on the right
    double right = entry.right() - 10.;
    const QString action = index.data(ActionRole).toString();
    if (!action.isEmpty())
      {
      const QRectF button = actionRect(entry);
      const bool cancel = action == "cancel";
      QPainterPath buttonPath;
      buttonPath.addRoundedRect(button, 8., 8.);
      painter->fillPath(buttonPath, cancel ? Token("panel") : Token("accent"));
      if (cancel)
        {
        painter->setPen(QPen(Token("line-strong"), 1.));
        painter->drawPath(buttonPath);
        }
      qSlicerAstroTheme::instance()->icon(cancel ? "close" : "download", cancel ? "muted" : "on-accent")
        .paint(painter, button.adjusted(6., 6., -6., -6.).toRect());
      right = button.left() - 8.;
      }
    const QFont mono = ThemeFont("monoSmall", 11);
    const QString size = index.data(SizeRole).toString();
    if (!size.isEmpty())
      {
      const double width = QFontMetricsF(mono).horizontalAdvance(size);
      painter->setFont(mono);
      painter->setPen(Token("muted"));
      painter->drawText(QRectF(right - width, entry.top(), width, entry.height()), Qt::AlignRight | Qt::AlignVCenter, size);
      right -= width + 8.;
      }
    if (index.data(FileRole).toInt() > 0)
      {
      // retrieved (in the VO folder): a green check
      const QRectF mark(right - 16., entry.center().y() - 8., 16., 16.);
      qSlicerAstroTheme::instance()->icon("check", "ok").paint(painter, mark.toRect());
      right -= 16. + 8.;
      }
    const QString format = index.data(FormatRole).toString();
    if (!format.isEmpty())
      {
      const QFont chip = ThemeFont("monoSmall", 10);
      const double width = QFontMetricsF(chip).horizontalAdvance(format) + 12.;
      const double height = QFontMetricsF(chip).height() + 4.;
      QColor tint = Token("data");
      tint.setAlpha(36);
      DrawChip(painter, QPointF(right - width, entry.center().y() - height / 2.), format, chip, Token("data"), tint);
      right -= width + 8.;
      }
    // name and the line under it
    const double left = tile.right() + 10.;
    const double width = std::max(20., right - left);
    const QFont title = ThemeFont("body", 13, QFont::DemiBold);
    const QFont subtitle = ThemeFont("label", 11);
    painter->setFont(title);
    painter->setPen(muted ? Token("subtle") : Token("text"));
    painter->drawText(QRectF(left, entry.top() + 7., width, 19.), Qt::AlignLeft | Qt::AlignVCenter,
                      Elided(index.data(Qt::DisplayRole).toString(), title, width));
    painter->setFont(subtitle);
    if (progress >= 0)
      {
      // downloading: what it says, and a bar under the name
      painter->setPen(Token("accent-ink"));
      painter->drawText(QRectF(left, entry.top() + 24., width, 15.), Qt::AlignLeft | Qt::AlignVCenter,
                        Elided(index.data(AmountRole).toString(), subtitle, width));
      const QRectF track(left, entry.bottom() - 9., width, 4.);
      QPainterPath trackPath;
      trackPath.addRoundedRect(track, 2., 2.);
      painter->fillPath(trackPath, Token("hover"));
      QRectF bar = track;
      if (progress > 0)
        {
        bar.setWidth(track.width() * std::min(100, progress) / 100.);
        }
      else
        {
        // no size yet (or a cutout cut by the archive): a segment that
        // runs along the track, again and again
        const double phase = (QDateTime::currentMSecsSinceEpoch() % 1400) / 1400.;
        const double eased = phase < 0.5 ? 2. * phase * phase : 1. - 2. * (1. - phase) * (1. - phase);
        const double segment = track.width() * 0.28;
        const double start = track.left() - segment + (track.width() + segment) * eased;
        bar = QRectF(std::max(track.left(), start), track.top(),
                     std::min(track.right(), start + segment) - std::max(track.left(), start), track.height());
        }
      QPainterPath barPath;
      barPath.addRoundedRect(bar, 2., 2.);
      painter->fillPath(barPath, Token("accent"));
      }
    else
      {
      painter->setPen(Token(muted ? "subtle" : "muted"));
      painter->drawText(QRectF(left, entry.top() + 26., width, 17.), Qt::AlignLeft | Qt::AlignVCenter,
                        Elided(index.data(SubtitleRole).toString(), subtitle, width));
      }
    painter->restore();
  }
};

/// The jobs: a rounded row each, with a badge of its state (a spinner while
/// running), its title and kind, its details, a progress bar and a button to
/// cancel it (active) or try it again (failed, cancelled)
class JobDelegate : public QStyledItemDelegate
{
public:
  explicit JobDelegate(QObject* parent)
    : QStyledItemDelegate(parent)
  {
  }
  /// called with the id of the job and "cancel" or "retry"
  std::function<void(int, const QString&)> Action;

  QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex&) const override
  {
    return QSize(option.rect.width(), 54);
  }

  static QString kindText(const QString& kind)
  {
    static const QHash<QString, QString> names = {
      {"query", Tr("search")}, {"resolve", Tr("position")}, {"datalink", Tr("products")},
      {"thumbnail", Tr("picture")}, {"cutout", Tr("cutout")}, {"survey", Tr("survey cutout")},
      {"stage", Tr("staging")}, {"download", Tr("download")}, {"login", Tr("sign in")},
      {"logout", Tr("sign out")}, {"ping", Tr("check")}};
    return names.value(kind, kind);
  }

  /// the colour token and icon of a state
  static void stateStyle(const QString& state, const char*& token, QString& icon)
  {
    if (state == "running")
      {
      token = "accent";
      icon.clear();
      }
    else if (state == "queued")
      {
      token = "muted";
      icon = "clock";
      }
    else if (state == "done")
      {
      token = "ok";
      icon = "check";
      }
    else if (state == "failed")
      {
      token = "err";
      icon = "close";
      }
    else
      {
      token = "subtle";
      icon = "stop";
      }
  }

  static QRectF actionRect(const QRectF& row)
  {
    return QRectF(row.right() - 36., row.center().y() - 14., 28., 28.);
  }

  void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
  {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    const QRectF row = QRectF(option.rect).adjusted(1., 2., -1., -2.);
    DrawItem(painter, row, 11., option);
    const QString state = index.data(qSlicerAstroVOJobManager::StateRole).toString();
    const int progress = index.data(qSlicerAstroVOJobManager::ProgressRole).toInt();
    const char* token = "muted";
    QString iconName;
    stateStyle(state, token, iconName);
    const QColor colour = Token(token);

    // the badge of the state: a tinted circle with the icon, or a spinner
    const QRectF badge(row.left() + 10., row.center().y() - 15., 30., 30.);
    QColor tint = colour;
    tint.setAlpha(40);
    painter->setPen(Qt::NoPen);
    painter->setBrush(tint);
    painter->drawEllipse(badge);
    if (state == "running")
      {
      const int angle = static_cast<int>((QDateTime::currentMSecsSinceEpoch() / 3) % 360);
      painter->setPen(QPen(colour, 2.6, Qt::SolidLine, Qt::RoundCap));
      painter->setBrush(Qt::NoBrush);
      painter->drawArc(badge.adjusted(7., 7., -7., -7.), -angle * 16, 270 * 16);
      }
    else
      {
      qSlicerAstroTheme::instance()->icon(iconName, token).paint(painter, badge.adjusted(8., 8., -8., -8.).toRect());
      }

    // the button (cancel or retry), shown under the mouse; always for a
    // failed job (retry)
    const bool active = state == "running" || state == "queued";
    const bool hover = option.state & QStyle::State_MouseOver;
    double right = row.right() - 10.;
    if ((active || state == "failed" || state == "cancelled") && (hover || state == "failed"))
      {
      const QRectF button = actionRect(row);
      QPainterPath buttonPath;
      buttonPath.addRoundedRect(button, 8., 8.);
      painter->fillPath(buttonPath, Token("raised"));
      qSlicerAstroTheme::instance()->icon(active ? "stop" : "reset", active ? "err" : "text")
        .paint(painter, button.adjusted(7., 7., -7., -7.).toRect());
      }
    right = actionRect(row).left() - 10.;

    // the progress: a rounded bar with the percentage (or the state)
    const double barWidth = 150.;
    const QRectF bar(right - barWidth, row.center().y() + 4., barWidth, 6.);
    const QFont mono = ThemeFont("monoSmall", 11);
    QString amount;
    double fraction = 0.;
    if (state == "running")
      {
      fraction = progress / 100.;
      amount = index.data(qSlicerAstroVOJobManager::AmountRole).toString();
      }
    else if (state == "queued")
      {
      amount = Tr("waiting");
      }
    else if (state == "done")
      {
      fraction = 1.;
      amount = Tr("done");
      }
    else
      {
      fraction = progress / 100.;
      amount = state == "failed" ? Tr("failed") : Tr("cancelled");
      }
    painter->setFont(mono);
    painter->setPen(state == "running" ? Token("text") : colour);
    painter->drawText(QRectF(bar.left(), row.top() + 8., bar.width(), 16.), Qt::AlignRight | Qt::AlignVCenter, amount);
    QPainterPath groove;
    groove.addRoundedRect(bar, 3., 3.);
    painter->fillPath(groove, Token("line"));
    if (fraction > 0.)
      {
      QPainterPath fill;
      fill.addRoundedRect(QRectF(bar.left(), bar.top(), std::max(6., bar.width() * std::min(1., fraction)), bar.height()),
                          3., 3.);
      painter->fillPath(fill, colour);
      }
    else if (state == "running")
      {
      // no progress yet: a moving segment
      const double phase = (QDateTime::currentMSecsSinceEpoch() % 1400) / 1400.;
      const double width = bar.width() * 0.28;
      QRectF segment(bar.left() + (bar.width() + width) * phase - width, bar.top(), width, bar.height());
      segment = segment.intersected(bar);
      if (segment.width() > 0.)
        {
        QPainterPath fill;
        fill.addRoundedRect(segment, 3., 3.);
        painter->fillPath(fill, colour);
        }
      }
    right = bar.left() - 14.;

    // title, kind and details
    const double left = badge.right() + 12.;
    const double width = std::max(20., right - left);
    const QFont title = ThemeFont("body", 13, QFont::DemiBold);
    const QString kind = kindText(index.data(qSlicerAstroVOJobManager::KindRole).toString());
    const QFont chip = ThemeFont("label", 10, QFont::DemiBold);
    const double chipWidth = kind.isEmpty() ? 0. : QFontMetricsF(chip).horizontalAdvance(kind) + 20.;
    const QString text = Elided(index.data(Qt::DisplayRole).toString(), title, width - chipWidth);
    painter->setFont(title);
    painter->setPen(state == "cancelled" ? Token("subtle") : Token("text"));
    painter->drawText(QRectF(left, row.top() + 7., width, 19.), Qt::AlignLeft | Qt::AlignVCenter, text);
    if (!kind.isEmpty())
      {
      const double textWidth = QFontMetricsF(title).horizontalAdvance(text);
      QColor chipTint = Token("data");
      chipTint.setAlpha(34);
      DrawChip(painter, QPointF(left + textWidth + 8., row.top() + 8.), kind, chip, Token("data"), chipTint);
      }
    const QString message = index.sibling(index.row(), qSlicerAstroVOJobManager::MessageColumn)
                              .data(Qt::DisplayRole).toString();
    const QString details = !message.isEmpty() ? message :
                            state == "queued" ? Tr("Waiting for a free worker") :
                            state == "done" ? Tr("Finished") :
                            state == "cancelled" ? Tr("Cancelled") : QString();
    const QFont small = ThemeFont("label", 11);
    painter->setFont(small);
    painter->setPen(state == "failed" ? Token("err") : Token("muted"));
    painter->drawText(QRectF(left, row.top() + 27., width, 17.), Qt::AlignLeft | Qt::AlignVCenter,
                      Elided(details, small, width));
    painter->restore();
  }

  bool editorEvent(QEvent* event, QAbstractItemModel* model, const QStyleOptionViewItem& option,
                   const QModelIndex& index) override
  {
    if (event->type() == QEvent::MouseButtonRelease && this->Action)
      {
      const QMouseEvent* mouse = static_cast<QMouseEvent*>(event);
      const QRectF row = QRectF(option.rect).adjusted(1., 2., -1., -2.);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
      const QPointF position = mouse->position();
#else
      const QPointF position = mouse->localPos();
#endif
      if (actionRect(row).contains(position))
        {
        const QString state = index.data(qSlicerAstroVOJobManager::StateRole).toString();
        const int id = index.data(qSlicerAstroVOJobManager::IdRole).toInt();
        if (state == "running" || state == "queued")
          {
          this->Action(id, "cancel");
          return true;
          }
        if (state == "failed" || state == "cancelled")
          {
          this->Action(id, "retry");
          return true;
          }
        }
      }
    return QStyledItemDelegate::editorEvent(event, model, option, index);
  }
};

/// A list of rounded items: no frame, no background of its own (the items
/// are drawn by a delegate), the items under the mouse highlighted
void StyleItemView(QListView* view)
{
  view->setFrameShape(QFrame::NoFrame);
  view->setMouseTracking(true);
  view->viewport()->setAttribute(Qt::WA_Hover, true);
  view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
  view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  view->setEditTriggers(QAbstractItemView::NoEditTriggers);
  view->setSelectionMode(QAbstractItemView::SingleSelection);
  view->setStyleSheet("QListView { background: transparent; border: none; outline: 0; }");
  view->viewport()->setAutoFillBackground(false);
}

//-----------------------------------------------------------------------------
/// A tab of the browser (Results, Activity, Archives, SAMP): its name, then a
/// badge (a number, e.g. of results or of jobs running; its colour a token)
/// or a dot (e.g. SAMP connected)
class TabButton : public QToolButton
{
public:
  explicit TabButton(const QString& text, QWidget* parent)
    : QToolButton(parent)
  {
    this->setText(text);
    this->setCheckable(true);
    this->setAutoRaise(true);
    this->setCursor(Qt::PointingHandCursor);
    this->setAttribute(Qt::WA_Hover, true);
  }
  void setBadge(const QString& badge, const QString& token = QString("muted"))
  {
    if (badge != this->Badge || token != this->BadgeToken)
      {
      // a new count: the badge pops (grows a little, then settles)
      const bool pop = !badge.isEmpty() && !this->Badge.isEmpty() && badge != this->Badge;
      this->Badge = badge;
      this->BadgeToken = token;
      this->updateGeometry();
      this->update();
      const int duration = this->isVisible() ? qSlicerAstroAnimation::duration(320) : 0;
      if (pop && duration > 0)
        {
        if (!this->BadgeAnimation)
          {
          this->BadgeAnimation = new QVariantAnimation(this);
          this->BadgeAnimation->setStartValue(0.);
          this->BadgeAnimation->setEndValue(1.);
          QObject::connect(this->BadgeAnimation, &QVariantAnimation::valueChanged, this, [this](const QVariant& value)
            {
            // up to 1.22 at a third of the way, back to 1 with a small bounce
            const double t = value.toDouble();
            this->BadgeScale = t < 0.3 ? 1. + 0.22 * QEasingCurve(QEasingCurve::OutQuad).valueForProgress(t / 0.3) :
                               1. + 0.22 * (1. - QEasingCurve(QEasingCurve::OutBack).valueForProgress((t - 0.3) / 0.7));
            this->update();
            });
          }
        this->BadgeAnimation->stop();
        this->BadgeAnimation->setDuration(duration);
        this->BadgeAnimation->start();
        }
      }
  }
  void setDot(const QString& token)
  {
    if (token != this->DotToken)
      {
      this->DotToken = token;
      this->updateGeometry();
      this->update();
      }
  }
  QString badge() const { return this->Badge; }
  QSize sizeHint() const override
  {
    const QFontMetrics metrics(this->labelFont());
    int width = 16 + metrics.horizontalAdvance(this->text()) + 16;
    if (!this->Badge.isEmpty())
      {
      width += 8 + this->badgeWidth();
      }
    if (!this->DotToken.isEmpty())
      {
      width += 8 + 8;
      }
    return QSize(width, 32);
  }
  QSize minimumSizeHint() const override { return this->sizeHint(); }

protected:
  QFont labelFont() const { return ThemeFont("body", 13, QFont::DemiBold); }
  int badgeWidth() const
  {
    return std::max(18, QFontMetrics(ThemeFont("body", 11, QFont::Bold)).horizontalAdvance(this->Badge) + 10);
  }
  void paintEvent(QPaintEvent*) override
  {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF frame = QRectF(this->rect()).adjusted(1., 1., -1., -1.);
    const bool checked = this->isChecked();
    const bool hover = this->underMouse();
    // (the checked background: the selection sliding under the tabs)
    const bool sliding = this->property("astroSliding").toBool();
    if ((checked && !sliding) || (hover && !checked))
      {
      QPainterPath path;
      path.addRoundedRect(frame, 8., 8.);
      QColor fill = Token("accent");
      fill.setAlpha(40);
      painter.fillPath(path, checked ? fill : Token("hover"));
      }
    if (this->hasFocus() && this->focusPolicy() != Qt::NoFocus)
      {
      painter.setPen(QPen(Token("accent"), 1.));
      painter.drawRoundedRect(frame, 8., 8.);
      }
    double x = 16.;
    painter.setFont(this->labelFont());
    painter.setPen(checked ? Token("accent-ink") : hover ? Token("text") : Token("muted"));
    const int textWidth = QFontMetrics(this->labelFont()).horizontalAdvance(this->text());
    painter.drawText(QRectF(x, 0., textWidth + 2., this->height()), Qt::AlignLeft | Qt::AlignVCenter, this->text());
    x += textWidth + 8.;
    if (!this->Badge.isEmpty())
      {
      const QRectF pill(x, this->height() / 2. - 9., this->badgeWidth(), 18.);
      const bool strong = this->BadgeToken != "muted";
      painter.save();
      painter.translate(pill.center());
      painter.scale(this->BadgeScale, this->BadgeScale);
      painter.translate(-pill.center());
      QPainterPath path;
      path.addRoundedRect(pill, 9., 9.);
      painter.fillPath(path, strong ? Token(this->BadgeToken.toUtf8().constData()) : Token("hover"));
      painter.setFont(ThemeFont("body", 11, QFont::Bold));
      painter.setPen(strong ? Token("on-accent") : Token("muted"));
      painter.drawText(pill, Qt::AlignCenter, this->Badge);
      painter.restore();
      x += pill.width() + 8.;
      }
    if (!this->DotToken.isEmpty())
      {
      painter.setPen(Qt::NoPen);
      painter.setBrush(Token(this->DotToken.toUtf8().constData()));
      painter.drawEllipse(QRectF(x, this->height() / 2. - 4., 8., 8.));
      }
  }

  QString Badge;
  QString BadgeToken{"muted"};
  QString DotToken;
  double BadgeScale{1.};
  QVariantAnimation* BadgeAnimation{nullptr};
};

/// A picture with rounded corners (the details of a result), with a caption
/// on it
QPixmap RoundedPixmap(const QPixmap& pixmap, const QSize& size, double radius, qreal ratio,
                      const QString& caption = QString())
{
  QPixmap rounded(size * ratio);
  rounded.setDevicePixelRatio(ratio);
  rounded.fill(Qt::transparent);
  QPainter painter(&rounded);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setRenderHint(QPainter::SmoothPixmapTransform);
  DrawPicture(&painter, QRectF(0.5, 0.5, size.width() - 1., size.height() - 1.), pixmap, radius);
  if (!caption.isEmpty())
    {
    const QFont font = ThemeFont("label", 11, QFont::DemiBold);
    const double height = QFontMetricsF(font).height() + 4.;
    DrawChip(&painter, QPointF(10., size.height() - height - 10.), caption, font, QColor(255, 255, 255),
             QColor(0, 0, 0, 160));
    }
  return rounded;
}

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
  void updateSearchStatus();
  void updateDetails();
  void updateProducts();
  /// SAMP: the button of the search bar, sending the data chosen and the results
  void updateSamp();
  QVariantMap sampItem() const;
  void sendResults();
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
  /// the retrieved file of the row chosen (-1: a product not retrieved)
  int selectedFile() const;
  /// the rows of the products and of the retrieved files
  void fillProducts();
  /// the download of each product on its card: progress, and the button to
  /// download it or to cancel its download
  void updateProductProgress();
  /// the job downloading each product (the latest)
  QHash<int, int> ProductJobs;
  QVariantMap sodaService(int result) const;
  /// The result is of an archive that stages its files with an account (CASDA)
  bool isStaged(const QVariantMap& result) const;
  /// The result is a survey cube of the CDS (HiPS3D): cutouts made of its tiles
  bool isSurvey(const QVariantMap& result) const;
  /// user name and session password of the account of a service (job parameters)
  QVariantMap accountParameters(int serviceId) const;
  void updateAccount(const QVariantMap& result);
  void requestProducts(int result);
  void showProductsFailure(const QVariantMap& result);
  QString accountKey(int serviceId) const;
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
  /// the widget the browser is shown in (nullptr: a window of its own)
  QPointer<QWidget> OverlayTarget;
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
  QToolButton* SampButton{nullptr};
  QFrame* SampCard{nullptr};
  QToolButton* SendResultsButton{nullptr};
  QPushButton* SendSampButton{nullptr};
  /// the results (searches, results, details) or the archives
  QStackedWidget* MainStack{nullptr};
  qSlicerAstroVOServicesPage* ServicesPage{nullptr};
  qSlicerAstroMessageWidget* SearchMessage{nullptr};

  // searches and results
  QListView* SearchesView{nullptr};
  QLabel* SearchTitle{nullptr};
  /// the archives of the search: a chip each (state, number of results),
  /// unchecked: their results hidden
  QWidget* SearchStatus{nullptr};
  QSet<int> HiddenServices;
  int ChipsSearch{-1};
  /// the jobs running or failed: the badge of the Activity tab
  void updateActivity();
  /// unpack a package (tar, .bz2) of a retrieved file, then import its files
  void unpackAndImport(int fileId);
  QStackedWidget* ResultsStack{nullptr};
  QListView* ResultsList{nullptr};
  QWidget* ResultsHeaderWidget{nullptr};
  QWidget* ResultsListPage{nullptr};
  QListView* ResultsCards{nullptr};
  QToolButton* ListButton{nullptr};
  QToolButton* CardsButton{nullptr};

  // details
  QWidget* Details{nullptr};
  QLabel* DetailsEmpty{nullptr};
  QLabel* DetailsPicture{nullptr};
  QLabel* DetailsPictureNote{nullptr};
  QLabel* DetailsTitle{nullptr};
  QLabel* DetailsFields{nullptr};
  QLabel* DetailsSubtitle{nullptr};
  QWidget* DetailsChips{nullptr};
  QFrame* DetailsCard{nullptr};
  qSlicerAstroMessageWidget* DetailsMessage{nullptr};
  QListWidget* ProductsTable{nullptr};
  QPushButton* DownloadButton{nullptr};
  QFrame* CutoutFrame{nullptr};
  QLabel* CutoutNote{nullptr};
  QFrame* AccountFrame{nullptr};
  QLabel* AccountLabel{nullptr};
  QPushButton* SignInButton{nullptr};
  QPushButton* SignOutButton{nullptr};
  /// a large product waiting for the confirmation in the details message
  int LargeDownload{-1};
  /// the sign in, in the account card (no dialog)
  QWidget* SignInForm{nullptr};
  QLineEdit* SignInUser{nullptr};
  QLineEdit* SignInPassword{nullptr};
  QCheckBox* SignInRemember{nullptr};
  QPushButton* SignInOk{nullptr};
  qSlicerAstroMessageWidget* SignInMessage{nullptr};
  int SignInService{-1};
  QHash<int, QString> Users;
  QHash<int, QString> SessionPasswords;
  qSlicerAstroValueField* CutoutRAField{nullptr};
  qSlicerAstroValueField* CutoutDecField{nullptr};
  qSlicerAstroValueField* CutoutRadiusField{nullptr};
  QCheckBox* CutoutSpectralCheckBox{nullptr};
  qSlicerAstroValueField* CutoutMinimumField{nullptr};
  qSlicerAstroValueField* CutoutMaximumField{nullptr};
  QString CutoutSpectralUnit;
  QPushButton* CutoutButton{nullptr};
  QPushButton* ImportButton{nullptr};
  QPushButton* FolderButton{nullptr};
  QPushButton* RemoveFileButton{nullptr};
  QCheckBox* ImportCheckBox{nullptr};

  // jobs
  QWidget* JobsPanel{nullptr};
  QListView* JobsView{nullptr};
  /// the result of each job (downloads, cutouts, products, unpacking): a
  /// job chosen in the list shows its result
  QHash<int, int> JobResults;
  /// the file retrieved by each job (a download, a cutout); the job that
  /// finishes (its callbacks run then)
  QHash<int, int> JobFiles;
  int FinishingJob{-1};
  /// a job double clicked: the results, its result and its file or product
  void openJob(int job);
  int track(int job, int result)
  {
    if (job > 0 && result > 0)
      {
      this->JobResults.insert(job, result);
      }
    return job;
  }
  QLabel* JobsSummary{nullptr};
  /// animates the spinners of the running jobs
  QTimer* JobsAnimation{nullptr};
  /// the cutouts asked for: a row of the products at once, with a bar
  /// (the archive cuts, then the download), until the file is retrieved
  struct PendingCutout
  {
    int Result{-1};
    int Job{-1};
    QString Name;
  };
  QMap<int, PendingCutout> PendingCutouts;
  int NextPendingCutout{1};
  int addPendingCutout(int result, int job, const QString& name);
  void setPendingCutoutJob(int key, int job);
  void removePendingCutout(int key);
  /// animates the bars of the products without a size (cyclic)
  QTimer* ProductsAnimation{nullptr};
  void updateJobsSummary();
  QToolButton* JobsButton{nullptr};
  QLabel* StatusLabel{nullptr};
  QProgressBar* StorageBar{nullptr};
  /// the tabs: Results, Activity (JobsButton), Archives (ServicesButton), SAMP
  QButtonGroup* TabGroup{nullptr};
  QToolButton* ResultsTab{nullptr};
  QToolButton* HistoryButton{nullptr};
  QFrame* HistoryPanel{nullptr};
  qSlicerAstroExpander* HistoryExpander{nullptr};
  /// the page of a tab (0 results, 1 activity, 2 archives, 3 SAMP)
  void showTab(int index);
  void updateTabs();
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
    this->Searches->refresh(this->Database);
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
  layout->setContentsMargins(16, 14, 16, 14);
  layout->setSpacing(10);
  layout->addWidget(this->createSearchBar());

  // the tabs: the results, the activity (jobs), the archives, SAMP; one page
  // each, in the same place
  QFrame* tabs = new QFrame(q);
  tabs->setObjectName("AstroVOTabs");
  tabs->setProperty("astroRole", "segmented");
  QHBoxLayout* tabsLayout = new QHBoxLayout(tabs);
  tabsLayout->setContentsMargins(3, 3, 3, 3);
  tabsLayout->setSpacing(2);
  TabButton* resultsTab = new TabButton(Tr("Results"), tabs);
  resultsTab->setObjectName("AstroVOResultsTab");
  resultsTab->setToolTip(Tr("The results of the search shown, and the details of the one chosen"));
  TabButton* activityTab = new TabButton(Tr("Activity"), tabs);
  TabButton* archivesTab = new TabButton(Tr("Archives"), tabs);
  TabButton* sampTab = new TabButton(Tr("SAMP"), tabs);
  this->ResultsTab = resultsTab;
  this->JobsButton = activityTab;
  this->JobsButton->setObjectName("AstroVOJobsButton");
  this->JobsButton->setToolTip(Tr("The activity: searches, products, downloads"));
  this->ServicesButton = archivesTab;
  this->ServicesButton->setObjectName("AstroVOServicesButton");
  this->ServicesButton->setToolTip(Tr("The archives searched: choose them, see how they answer, test, edit and "
                                      "add them; the VO folder"));
  this->SampButton = sampTab;
  this->SampButton->setObjectName("AstroVOSampButton");
  this->SampButton->setToolTip(Tr("SAMP: TOPCAT, Aladin, DS9 and the other applications of the Virtual "
                                  "Observatory (connection, sending data, messages)"));
  this->TabGroup = new QButtonGroup(q);
  this->TabGroup->setExclusive(true);
  int tabIndex = 0;
  for (QToolButton* tab : {static_cast<QToolButton*>(resultsTab), this->JobsButton, this->ServicesButton,
                           this->SampButton})
    {
    this->TabGroup->addButton(tab, tabIndex++);
    tabsLayout->addWidget(tab);
    }
  resultsTab->setChecked(true);
  qSlicerAstroSlidingSelection::attach(this->TabGroup, "tab");
  QHBoxLayout* tabsRow = new QHBoxLayout();
  tabsRow->addWidget(tabs);
  tabsRow->addStretch(1);
  layout->addLayout(tabsRow);

  QSplitter* splitter = new QSplitter(Qt::Horizontal, q);
  splitter->setObjectName("AstroVOSplitter");
  splitter->setChildrenCollapsible(false);

  // results: the title of the search with its history, the archives (chips),
  // the list or the cards
  QWidget* results = new QWidget(splitter);
  QVBoxLayout* resultsLayout = new QVBoxLayout(results);
  resultsLayout->setContentsMargins(0, 0, 0, 0);
  resultsLayout->setSpacing(6);
  QHBoxLayout* resultsHeader = new QHBoxLayout();
  resultsHeader->setSpacing(8);
  this->SearchTitle = new QLabel(results);
  qSlicerAstroTheme::setLabelRole(this->SearchTitle, "section");
  this->SearchTitle->setObjectName("AstroVOSearchTitle");
  resultsHeader->addWidget(this->SearchTitle);
  // the searches made: a panel that opens under the title (search again,
  // remove from the menu of a row)
  this->HistoryButton = new QToolButton(results);
  this->HistoryButton->setObjectName("AstroVOHistoryButton");
  this->HistoryButton->setText(Tr("History"));
  this->HistoryButton->setIcon(qSlicerAstroTheme::instance()->icon("clock", "muted"));
  this->HistoryButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  this->HistoryButton->setCheckable(true);
  this->HistoryButton->setAutoRaise(true);
  this->HistoryButton->setToolTip(Tr("The searches made: show one, search again, remove"));
  this->HistoryPanel = new QFrame(results);
  this->HistoryPanel->setObjectName("AstroVOHistoryPanel");
  this->HistoryPanel->setProperty("astroRole", "card");
  QVBoxLayout* historyLayout = new QVBoxLayout(this->HistoryPanel);
  historyLayout->setContentsMargins(8, 8, 8, 8);
  historyLayout->setSpacing(6);
  historyLayout->addWidget(Overline(Tr("Searches"), this->HistoryPanel));
  this->SearchesView = new QListView(this->HistoryPanel);
  this->SearchesView->setObjectName("AstroVOSearchesView");
  this->SearchesView->setModel(this->Searches);
  StyleItemView(this->SearchesView);
  this->SearchesView->setItemDelegate(new SearchDelegate(this->SearchesView));
  this->SearchesView->setContextMenuPolicy(Qt::CustomContextMenu);
  // the menu of a search (right-click) also from a button on the row
  qSlicerAstroRowMenuButton::attach(this->SearchesView);
  historyLayout->addWidget(this->SearchesView);
  // as tall as its searches, up to four (then it scrolls)
  auto fitSearches = [this]()
    {
    const int rows = std::max(1, std::min(4, this->Searches->rowCount()));
    const int rowHeight = this->Searches->rowCount() > 0 ? this->SearchesView->sizeHintForRow(0) : 48;
    this->SearchesView->setFixedHeight(rows * rowHeight + 2 * this->SearchesView->frameWidth() + 4);
    };
  fitSearches();
  QObject::connect(this->Searches, &QAbstractItemModel::rowsInserted, this->SearchesView, fitSearches);
  QObject::connect(this->Searches, &QAbstractItemModel::rowsRemoved, this->SearchesView, fitSearches);
  QObject::connect(this->Searches, &QAbstractItemModel::modelReset, this->SearchesView, fitSearches);
  // (it slides open under the title)
  this->HistoryExpander = new qSlicerAstroExpander(results);
  this->HistoryExpander->setObjectName("AstroVOHistoryExpander");
  this->HistoryExpander->setWidget(this->HistoryPanel);
  QObject::connect(this->HistoryButton, &QToolButton::toggled, this->HistoryExpander,
                   [this](bool shown) { this->HistoryExpander->setExpanded(shown); });
  // a search chosen: its results, the panel closes
  QObject::connect(this->SearchesView, &QListView::clicked, this->HistoryButton, [this]()
    {
    this->HistoryButton->setChecked(false);
    });
  resultsHeader->addWidget(this->HistoryButton);
  resultsHeader->addStretch(1);
  this->ListButton = new QToolButton(results);
  this->ListButton->setObjectName("AstroVOListButton");
  this->ListButton->setIcon(qSlicerAstroTheme::instance()->icon("list", "text"));
  this->ListButton->setToolTip(Tr("Results as a list"));
  this->ListButton->setCheckable(true);
  this->CardsButton = new QToolButton(results);
  this->CardsButton->setObjectName("AstroVOCardsButton");
  this->CardsButton->setIcon(qSlicerAstroTheme::instance()->icon("grid", "text"));
  this->CardsButton->setToolTip(Tr("Results as cards with their pictures"));
  this->CardsButton->setCheckable(true);
  this->SendResultsButton = new QToolButton(results);
  this->SendResultsButton->setObjectName("AstroVOSendResultsButton");
  this->SendResultsButton->setIcon(qSlicerAstroTheme::instance()->icon("share", "text"));
  this->SendResultsButton->setToolTip(Tr("Send the results as a table to the applications connected by SAMP "
                                         "(e.g. TOPCAT)"));
  this->SendResultsButton->setVisible(false);
  resultsHeader->addWidget(this->SendResultsButton);
  qSlicerAstroSegmentedButton* views = new qSlicerAstroSegmentedButton(results);
  views->setObjectName("AstroVOResultsViews");
  views->layout()->addWidget(this->ListButton);
  views->layout()->addWidget(this->CardsButton);
  resultsHeader->addWidget(views);
  resultsLayout->addLayout(resultsHeader);
  resultsLayout->addWidget(this->HistoryExpander);
  this->SearchStatus = new QWidget(results);
  this->SearchStatus->setObjectName("AstroVOSearchStatus");
  QHBoxLayout* chips = new QHBoxLayout(this->SearchStatus);
  chips->setContentsMargins(0, 0, 0, 0);
  chips->setSpacing(6);
  resultsLayout->addWidget(this->SearchStatus);
  this->ResultsStack = new QStackedWidget(results);
  // the list: a header to sort, rounded rows
  this->ResultsListPage = new QWidget(this->ResultsStack);
  QVBoxLayout* listLayout = new QVBoxLayout(this->ResultsListPage);
  listLayout->setContentsMargins(0, 0, 0, 0);
  listLayout->setSpacing(2);
  this->ResultsList = new QListView(this->ResultsListPage);
  this->ResultsList->setObjectName("AstroVOResultsList");
  this->ResultsList->setModel(this->Results);
  StyleItemView(this->ResultsList);
  this->ResultsList->setUniformItemSizes(true);
  this->ResultsList->setItemDelegate(new RowDelegate(this->ResultsList));
  // (over a result: its own tooltip, from the model)
  this->ResultsList->setToolTip(Tr("The results of the search: click one for its details and its download"));
  this->ResultsHeaderWidget = new ResultsHeader(this->ResultsList, this->Results, this->ResultsListPage);
  listLayout->addWidget(this->ResultsHeaderWidget);
  listLayout->addWidget(this->ResultsList, 1);
  // the cards: rounded cards with the pictures, in a grid
  this->ResultsCards = new QListView(this->ResultsStack);
  this->ResultsCards->setObjectName("AstroVOResultsCards");
  this->ResultsCards->setModel(this->Results);
  StyleItemView(this->ResultsCards);
  this->ResultsCards->setViewMode(QListView::IconMode);
  this->ResultsCards->setResizeMode(QListView::Adjust);
  this->ResultsCards->setMovement(QListView::Static);
  this->ResultsCards->setUniformItemSizes(true);
  this->ResultsCards->setGridSize(CardDelegate::cardSize());
  this->ResultsCards->setSpacing(0);
  this->ResultsCards->setItemDelegate(new CardDelegate(this->ResultsCards));
  this->ResultsCards->setToolTip(Tr("The results of the search: click one for its details and its download"));
  this->ResultsCards->setSelectionModel(this->ResultsList->selectionModel());
  this->ResultsStack->addWidget(this->ResultsListPage);
  this->ResultsStack->addWidget(this->ResultsCards);
  resultsLayout->addWidget(this->ResultsStack, 1);

  // the details of the result chosen: a panel of its own
  QFrame* detailsCard = new QFrame(splitter);
  detailsCard->setObjectName("AstroVODetailsPanel");
  detailsCard->setProperty("astroRole", "voPanel");
  QVBoxLayout* detailsCardLayout = new QVBoxLayout(detailsCard);
  detailsCardLayout->setContentsMargins(6, 8, 2, 8);
  QScrollArea* detailsArea = new QScrollArea(detailsCard);
  detailsArea->setObjectName("AstroVODetailsArea");
  detailsArea->setWidgetResizable(true);
  detailsArea->setFrameShape(QFrame::NoFrame);
  // (the details fit the width of the panel: no sideways scrolling)
  detailsArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  detailsArea->setWidget(this->createDetails());
  detailsCardLayout->addWidget(detailsArea);
  detailsCard->setMinimumWidth(340);

  splitter->addWidget(results);
  splitter->addWidget(detailsCard);
  splitter->setStretchFactor(0, 1);
  splitter->setStretchFactor(1, 0);
  splitter->setSizes(QList<int>() << 860 << 400);

  // the pages of the tabs
  this->MainStack = new QStackedWidget(q);
  this->MainStack->setObjectName("AstroVOMainStack");
  this->MainStack->addWidget(splitter);
  // (the page of a tab fades in)
  qSlicerAstroAnimation::fadePages(this->MainStack);
  // activity: the jobs, a card on its own background
  this->MainStack->addWidget(this->createJobsPanel());
  // archives, and the VO folder (storage) under them
  QWidget* archives = new QWidget(this->MainStack);
  archives->setObjectName("AstroVOArchivesPage");
  QVBoxLayout* archivesLayout = new QVBoxLayout(archives);
  archivesLayout->setContentsMargins(0, 0, 0, 0);
  archivesLayout->setSpacing(10);
  this->ServicesPage = new qSlicerAstroVOServicesPage(archives);
  this->ServicesPage->setDatabase(this->Database);
  this->ServicesPage->setJobManager(this->Jobs);
  archivesLayout->addWidget(this->ServicesPage, 1);
  // (the results are a tab: no button back to them)
  if (QWidget* back = this->ServicesPage->findChild<QWidget*>("AstroVOServicesBackButton"))
    {
    back->setVisible(false);
    }
  QFrame* storage = new QFrame(archives);
  storage->setObjectName("AstroVOStorageCard");
  storage->setProperty("astroRole", "card");
  QHBoxLayout* storageLayout = new QHBoxLayout(storage);
  storageLayout->setContentsMargins(14, 10, 14, 10);
  storageLayout->setSpacing(12);
  QVBoxLayout* storageText = new QVBoxLayout();
  storageText->setSpacing(4);
  storageText->addWidget(Overline(Tr("Storage"), storage));
  this->StatusLabel = Note(QString(), storage);
  this->StatusLabel->setObjectName("AstroVOStatusLabel");
  this->StatusLabel->setWordWrap(false);
  this->StatusLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
  storageText->addWidget(this->StatusLabel);
  this->StorageBar = new QProgressBar(storage);
  this->StorageBar->setObjectName("AstroVOStorageBar");
  this->StorageBar->setTextVisible(false);
  this->StorageBar->setRange(0, 1000);
  this->StorageBar->setFixedHeight(6);
  storageText->addWidget(this->StorageBar);
  storageLayout->addLayout(storageText, 1);
  QPushButton* openFolder = new QPushButton(qSlicerAstroTheme::instance()->icon("folder", "text"),
                                            Tr("Open the folder"), storage);
  openFolder->setObjectName("AstroVOOpenFolderButton");
  openFolder->setToolTip(Tr("Show the VO folder in the file manager"));
  storageLayout->addWidget(openFolder);
  QPushButton* settings = new QPushButton(qSlicerAstroTheme::instance()->icon("settings", "text"), Tr("Settings"),
                                          storage);
  settings->setObjectName("AstroVOSettingsButton");
  settings->setToolTip(Tr("Settings of SlicerAstro: VO folder, its maximum size, parallel queries"));
  storageLayout->addWidget(settings);
  archivesLayout->addWidget(storage);
  QObject::connect(openFolder, &QPushButton::clicked, q, [this]()
    {
    if (this->Database->isOpen())
      {
      QDesktopServices::openUrl(QUrl::fromLocalFile(this->Database->directory()));
      }
    });
  this->MainStack->addWidget(archives);
  // SAMP: a card on its own background
  this->SampCard = new QFrame(this->MainStack);
  this->SampCard->setObjectName("AstroVOSampCard");
  this->SampCard->setProperty("astroRole", "card");
  QVBoxLayout* sampLayout = new QVBoxLayout(this->SampCard);
  sampLayout->setContentsMargins(16, 14, 16, 14);
  qSlicerAstroVOSampPanel* sampPanel = new qSlicerAstroVOSampPanel(this->SampCard);
  sampPanel->setOrientation(Qt::Horizontal);
  sampLayout->addWidget(sampPanel, 1);
  this->MainStack->addWidget(this->SampCard);
  layout->addWidget(this->MainStack, 1);
  QObject::connect(this->TabGroup, &QButtonGroup::idClicked, q, [this](int id) { this->showTab(id); });
  QObject::connect(this->ServicesPage, &qSlicerAstroVOServicesPage::closeRequested, q,
                   [this]() { this->showTab(0); });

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
  QObject::connect(this->ResultsList->selectionModel(), &QItemSelectionModel::currentRowChanged, q,
                   [this](const QModelIndex& current, const QModelIndex&)
    {
    Q_Q(qSlicerAstroVOBrowser);
    q->selectResult(current.isValid() ? this->Results->resultId(current.row()) : -1);
    });
  QObject::connect(this->ListButton, &QToolButton::clicked, q, [q]()
    {
    q->setResultsView("list");
    if (KeepChoices())
      {
      QSettings().setValue("SlicerAstro/VOResultsView", "list");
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
  QObject::connect(settings, &QPushButton::clicked, q, [this]()
    {
    Q_Q(qSlicerAstroVOBrowser);
    // the settings in place of the browser (its window, or the views of the
    // main window); the sky search follows their changes
    qSlicerAstroSettingsPage* page = qSlicerAstroSettingsPage::showSettings(q);
    if (!page)
      {
      return;
      }
    QObject::disconnect(page, &qSlicerAstroSettingsPage::voSettingsChanged, q, nullptr);
    QObject::connect(page, &qSlicerAstroSettingsPage::voSettingsChanged, q, [this]()
      {
      Q_Q(qSlicerAstroVOBrowser);
      this->Jobs->setMaximumWorkers(qSlicerAstroSettingsPage::voWorkers());
      if (QDir(qSlicerAstroSettingsPage::voDirectory()).absolutePath() != this->SettingsDirectory)
        {
        q->openDatabase();
        }
      this->updateStatusBar();
      });
    });
  QObject::connect(this->Database, &qSlicerAstroVODatabase::aboutToClose, q, [this]()
    {
    // the queries of the models use the connection
    this->ResultsTimer->stop();
    this->SearchesTimer->stop();
    this->Results->detach();
    this->Searches->clearRows();
    });
  QObject::connect(this->Database, &qSlicerAstroVODatabase::searchesChanged, q, [this]() { this->SearchesTimer->start(); });
  QObject::connect(this->Database, &qSlicerAstroVODatabase::servicesChanged, q, [this]() { this->updateTabs(); });
  QObject::connect(this->Database, &qSlicerAstroVODatabase::opened, q, [this]() { this->updateTabs(); });
  QObject::connect(this->Database, &qSlicerAstroVODatabase::resultsChanged, q, [this](int search)
    {
    if (search == this->CurrentSearch)
      {
      this->scheduleResultsRefresh();
      }
    });
  QObject::connect(this->Database, &qSlicerAstroVODatabase::thumbnailChanged, q, [this](int result)
    {
    this->Results->thumbnailChanged(result, this->Database->result(result).value("thumbnail_kind").toString());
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
  QObject::connect(this->Jobs, &QAbstractItemModel::dataChanged, q, [this]()
    {
    this->updateActivity();
    this->updateProductProgress();
    });
  QObject::connect(this->JobsButton, &QToolButton::toggled, q, [this]() { this->updateActivity(); });
  QObject::connect(this->Jobs, &qSlicerAstroVOJobManager::packagesMissing, q,
                   [this](const QStringList& packages) { this->showPackagesMessage(packages); });

  // the delegates draw with the colours of the theme
  QObject::connect(qSlicerAstroTheme::instance(), &qSlicerAstroTheme::themeChanged, q, [this]()
    {
    this->SearchesView->viewport()->update();
    this->JobsView->viewport()->update();
    this->ResultsList->viewport()->update();
    this->ResultsCards->viewport()->update();
    this->ResultsHeaderWidget->update();
    this->updateDetails();
    // (the chips of the archives: their colours set when made)
    this->updateSearchStatus();
    });
  // SAMP
  qSlicerAstroVOSamp* samp = qSlicerAstroVOSamp::instance();
  QObject::connect(samp, &qSlicerAstroVOSamp::stateChanged, q, [this]() { this->updateSamp(); });
  QObject::connect(samp, &qSlicerAstroVOSamp::clientsChanged, q, [this]() { this->updateSamp(); });
  QObject::connect(this->SendResultsButton, &QToolButton::clicked, q, [this]() { this->sendResults(); });
  QObject::connect(this->SendSampButton, &QPushButton::clicked, q, [this]()
    {
    const QVariantMap item = this->sampItem();
    if (item.isEmpty())
      {
      return;
      }
    qSlicerAstroVOSamp* samp = qSlicerAstroVOSamp::instance();
    if (samp->sendUrl(item.value("mtype").toString(), item.value("url").toString(),
                      item.value("name").toString()) < 0)
      {
      this->DetailsMessage->showMessage("error", samp->lastError());
      }
    else
      {
      this->DetailsMessage->showMessage("info", Tr("%1 sent to the applications (SAMP).")
                                                  .arg(item.value("name").toString()));
      }
    });
  this->updateSamp();
  this->updateTabs();
  q->setResultsView(QSettings().value("SlicerAstro/VOResultsView", "cards").toString());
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


  QGridLayout* grid = new QGridLayout();
  grid->setHorizontalSpacing(10);
  grid->setVerticalSpacing(4);
  this->TargetEdit = new QLineEdit(bar);
  this->TargetEdit->setObjectName("AstroVOTargetEdit");
  this->TargetEdit->setPlaceholderText(Tr("Object name or coordinates, e.g. NGC 4636 or 190.708 2.688"));
  this->TargetEdit->setClearButtonEnabled(true);
  this->TargetEdit->addAction(qSlicerAstroTheme::instance()->icon("search", "subtle"), QLineEdit::LeadingPosition);
  this->TargetEdit->setMinimumHeight(34);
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
  grid->addWidget(Overline(Tr("Within"), bar), 0, 1);
  grid->addWidget(Overline(Tr("Data"), bar), 0, 2);
  grid->addWidget(Overline(Tr("Spectral range"), bar), 0, 3, 1, 3);
  grid->addWidget(this->TargetEdit, 1, 0);
  grid->addWidget(this->RadiusField, 1, 1);
  grid->addWidget(this->TypeCombo, 1, 2);
  grid->addWidget(this->SpectralCombo, 1, 3);
  grid->addWidget(this->SpectralMinimumField, 1, 4);
  grid->addWidget(this->SpectralMaximumField, 1, 5);
  grid->addWidget(this->SearchButton, 1, 6);
  // (Search becomes Stop while the search runs: one button)
  this->StopButton->setVisible(false);
  grid->setColumnStretch(0, 3);
  grid->setColumnStretch(3, 1);
  layout->addLayout(grid);
  this->SearchMessage = new qSlicerAstroMessageWidget(bar);
  this->SearchMessage->setObjectName("AstroVOSearchMessage");
  layout->addWidget(this->SearchMessage);

  QObject::connect(this->SpectralCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), q,
                   [this](int) { this->updateSpectralFields(); });
  std::function<void()> startSearch = [this]()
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
    };
  QObject::connect(this->TargetEdit, &QLineEdit::returnPressed, q, startSearch);
  QObject::connect(this->SearchButton, &QPushButton::clicked, q, [this, startSearch]()
    {
    if (this->StopButton->isEnabled())
      {
      this->StopButton->click();
      }
    else
      {
      startSearch();
      }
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
  this->DetailsSubtitle = Note(QString(), this->Details);
  this->DetailsSubtitle->setObjectName("AstroVODetailsSubtitle");
  layout->addWidget(this->DetailsSubtitle);
  this->DetailsChips = new QWidget(this->Details);
  this->DetailsChips->setObjectName("AstroVODetailsChips");
  QHBoxLayout* chips = new QHBoxLayout(this->DetailsChips);
  chips->setContentsMargins(0, 0, 0, 0);
  chips->setSpacing(6);
  layout->addWidget(this->DetailsChips);
  // the metadata: a rounded card in groups (sky, spectral, observation)
  this->DetailsCard = new QFrame(this->Details);
  this->DetailsCard->setObjectName("AstroVODetailsCard");
  this->DetailsCard->setProperty("astroRole", "card");
  QVBoxLayout* card = new QVBoxLayout(this->DetailsCard);
  card->setContentsMargins(14, 12, 14, 12);
  card->setSpacing(10);
  layout->addWidget(this->DetailsCard);
  this->DetailsFields = nullptr;
  this->DetailsMessage = new qSlicerAstroMessageWidget(this->Details);
  this->DetailsMessage->setObjectName("AstroVODetailsMessage");
  layout->addWidget(this->DetailsMessage);

  // account of the archive (e.g. CASDA)
  this->AccountFrame = new QFrame(this->Details);
  this->AccountFrame->setObjectName("AstroVOAccountFrame");
  this->AccountFrame->setProperty("astroRole", "card");
  QVBoxLayout* account = new QVBoxLayout(this->AccountFrame);
  account->setContentsMargins(14, 10, 14, 12);
  account->setSpacing(8);
  this->AccountLabel = Note(QString(), this->AccountFrame);
  this->AccountLabel->setObjectName("AstroVOAccountLabel");
  this->AccountLabel->setTextFormat(Qt::RichText);
  this->AccountLabel->setOpenExternalLinks(true);
  account->addWidget(this->AccountLabel);
  QHBoxLayout* accountButtons = new QHBoxLayout();
  this->SignInButton = new QPushButton(qSlicerAstroTheme::instance()->icon("unlock", "on-accent"), Tr("Sign in…"),
                                       this->AccountFrame);
  this->SignInButton->setObjectName("AstroVOSignInButton");
  this->SignInButton->setProperty("astroRole", "primary");
  this->SignOutButton = new QPushButton(qSlicerAstroTheme::instance()->icon("lock", "text"), Tr("Sign out"),
                                        this->AccountFrame);
  this->SignOutButton->setObjectName("AstroVOSignOutButton");
  accountButtons->addWidget(this->SignInButton);
  accountButtons->addWidget(this->SignOutButton);
  accountButtons->addStretch(1);
  account->addLayout(accountButtons);
  // the sign in form (opened by Sign in)
  this->SignInForm = new QWidget(this->AccountFrame);
  this->SignInForm->setObjectName("AstroVOSignInForm");
  QVBoxLayout* signIn = new QVBoxLayout(this->SignInForm);
  signIn->setContentsMargins(0, 0, 0, 0);
  signIn->setSpacing(8);
  QFormLayout* signInFields = new QFormLayout();
  signInFields->setSpacing(8);
  this->SignInUser = new QLineEdit(this->SignInForm);
  this->SignInUser->setObjectName("AstroVOSignInUser");
  this->SignInUser->setPlaceholderText(Tr("user name (e-mail)"));
  this->SignInPassword = new QLineEdit(this->SignInForm);
  this->SignInPassword->setObjectName("AstroVOSignInPassword");
  this->SignInPassword->setEchoMode(QLineEdit::Password);
  QLabel* userLabel = new QLabel(Tr("User"), this->SignInForm);
  userLabel->setProperty("astroRole", "label");
  QLabel* passwordLabel = new QLabel(Tr("Password"), this->SignInForm);
  passwordLabel->setProperty("astroRole", "label");
  signInFields->addRow(userLabel, this->SignInUser);
  signInFields->addRow(passwordLabel, this->SignInPassword);
  signIn->addLayout(signInFields);
  this->SignInRemember = new QCheckBox(Tr("Remember the password (keyring of the system)"), this->SignInForm);
  this->SignInRemember->setObjectName("AstroVOSignInRemember");
  this->SignInRemember->setChecked(true);
  this->SignInRemember->setToolTip(Tr("Kept by the system (e.g. Keychain, Windows Credential Manager, Secret "
                                      "Service). Otherwise it is kept for this session only."));
  signIn->addWidget(this->SignInRemember);
  this->SignInMessage = new qSlicerAstroMessageWidget(this->SignInForm);
  this->SignInMessage->setObjectName("AstroVOSignInMessage");
  signIn->addWidget(this->SignInMessage);
  QHBoxLayout* signInButtons = new QHBoxLayout();
  this->SignInOk = new QPushButton(qSlicerAstroTheme::instance()->icon("unlock", "on-accent"), Tr("Sign in"),
                                   this->SignInForm);
  this->SignInOk->setObjectName("AstroVOSignInOk");
  this->SignInOk->setProperty("astroRole", "primary");
  QPushButton* signInCancel = new QPushButton(Tr("Cancel"), this->SignInForm);
  signInCancel->setObjectName("AstroVOSignInCancel");
  signInButtons->addWidget(this->SignInOk);
  signInButtons->addWidget(signInCancel);
  signInButtons->addStretch(1);
  signIn->addLayout(signInButtons);
  this->SignInForm->setVisible(false);
  account->addWidget(this->SignInForm);
  layout->addWidget(this->AccountFrame);
  QObject::connect(signInCancel, &QPushButton::clicked, q, [this]()
    {
    this->SignInForm->setVisible(false);
    this->SignInPassword->clear();
    this->SignInService = -1;
    this->updateAccount(this->Database->result(this->CurrentResult));
    });
  std::function<void()> submit = [this]()
    {
    Q_Q(qSlicerAstroVOBrowser);
    if (this->SignInService < 0)
      {
      return;
      }
    this->SignInOk->setEnabled(false);
    this->SignInMessage->showMessage("info", Tr("Checking with the archive…"));
    q->signIn(this->SignInService, this->SignInUser->text(), this->SignInPassword->text(),
              this->SignInRemember->isChecked());
    };
  QObject::connect(this->SignInOk, &QPushButton::clicked, q, submit);
  QObject::connect(this->SignInPassword, &QLineEdit::returnPressed, q, submit);
  QObject::connect(q, &qSlicerAstroVOBrowser::signedIn, q, [this](int service, bool success, const QString& text)
    {
    if (service != this->SignInService)
      {
      return;
      }
    this->SignInOk->setEnabled(true);
    if (!success)
      {
      this->SignInMessage->showMessage("error", text);
      return;
      }
    this->SignInMessage->clearMessage();
    this->SignInPassword->clear();
    this->SignInForm->setVisible(false);
    this->SignInService = -1;
    this->updateAccount(this->Database->result(this->CurrentResult));
    });

  // products
  layout->addWidget(Overline(Tr("Products"), this->Details));
  this->ProductsTable = new QListWidget(this->Details);
  this->ProductsTable->setObjectName("AstroVOProductsList");
  StyleItemView(this->ProductsTable);
  EntryDelegate* productsDelegate = new EntryDelegate(this->ProductsTable);
  productsDelegate->Action = [this](const QModelIndex& index, const QString& action)
    {
    const int product = index.data(Qt::UserRole).toInt();
    const int pending = index.data(PendingRole).toInt();
    if (action == "cancel" && pending > 0)
      {
      this->Jobs->cancel(this->PendingCutouts.value(pending).Job);
      return;
      }
    if (action == "cancel")
      {
      this->Jobs->cancel(this->ProductJobs.value(product, -1));
      return;
      }
    // the card chosen, then its download as from the button (large data,
    // pages of the archive)
    this->ProductsTable->setCurrentRow(index.row());
    if (this->DownloadButton->isEnabled())
      {
      this->DownloadButton->click();
      }
    };
  this->ProductsTable->setItemDelegate(productsDelegate);
  this->ProductsAnimation = new QTimer(q);
  this->ProductsAnimation->setInterval(40);
  QObject::connect(this->ProductsAnimation, &QTimer::timeout, q,
                   [this]() { this->ProductsTable->viewport()->update(); });
  this->ProductsTable->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  layout->addWidget(this->ProductsTable);
  // one bar for the row chosen: Download (and import) a product; Import,
  // show its folder or remove a retrieved file (green check on its row)
  QHBoxLayout* productButtons = new QHBoxLayout();
  productButtons->setSpacing(6);
  this->DownloadButton = new QPushButton(qSlicerAstroTheme::instance()->icon("download", "on-accent"),
                                         Tr("Download"), this->Details);
  this->DownloadButton->setObjectName("AstroVODownloadButton");
  this->DownloadButton->setProperty("astroRole", "primary");
  this->DownloadButton->setToolTip(Tr("Download the product chosen into the VO folder."));
  // (not a child of the details: their children are shown with a result)
  this->ImportCheckBox = new QCheckBox(Tr("and import"), q);
  this->ImportCheckBox->setObjectName("AstroVOImportCheckBox");
  this->ImportCheckBox->setToolTip(Tr("Import into the scene when downloaded"));
  this->ImportCheckBox->setChecked(QSettings().value(ImportKey, true).toBool());
  // (chosen from the menu of the Download button: Download and open, or only
  // download)
  this->ImportCheckBox->setVisible(false);
  QToolButton* downloadMenuButton = new QToolButton(this->Details);
  downloadMenuButton->setObjectName("AstroVODownloadMenuButton");
  downloadMenuButton->setIcon(qSlicerAstroTheme::instance()->icon("chevronDown", "text"));
  downloadMenuButton->setPopupMode(QToolButton::InstantPopup);
  downloadMenuButton->setStyleSheet("QToolButton::menu-indicator { image: none; width: 0px; }");
  downloadMenuButton->setToolTip(Tr("Open the data when downloaded, or only download them"));
  QMenu* downloadMenu = new QMenu(downloadMenuButton);
  QAction* openAction = downloadMenu->addAction(Tr("Download and open"));
  openAction->setCheckable(true);
  QAction* onlyAction = downloadMenu->addAction(Tr("Only download (into the VO folder)"));
  onlyAction->setCheckable(true);
  QActionGroup* downloadGroup = new QActionGroup(downloadMenu);
  downloadGroup->addAction(openAction);
  downloadGroup->addAction(onlyAction);
  openAction->setChecked(this->ImportCheckBox->isChecked());
  onlyAction->setChecked(!this->ImportCheckBox->isChecked());
  QObject::connect(openAction, &QAction::triggered, this->ImportCheckBox, [this]() { this->ImportCheckBox->setChecked(true); });
  QObject::connect(onlyAction, &QAction::triggered, this->ImportCheckBox, [this]() { this->ImportCheckBox->setChecked(false); });
  QObject::connect(this->ImportCheckBox, &QCheckBox::toggled, downloadMenu, [this, openAction, onlyAction](bool open)
    {
    openAction->setChecked(open);
    onlyAction->setChecked(!open);
    this->updateProducts();
    });
  downloadMenuButton->setMenu(downloadMenu);
  this->ImportButton = new QPushButton(qSlicerAstroTheme::instance()->icon("fileData", "on-accent"),
                                       Tr("Import"), this->Details);
  this->ImportButton->setObjectName("AstroVOImportButton");
  this->ImportButton->setProperty("astroRole", "primary");
  this->ImportButton->setToolTip(Tr("Import the retrieved file into the scene (double click on its row)"));
  // (short labels and icons: the bar fits the narrowest details panel)
  this->FolderButton = new QPushButton(qSlicerAstroTheme::instance()->icon("folder", "text"), QString(), this->Details);
  this->FolderButton->setObjectName("AstroVOFolderButton");
  this->FolderButton->setToolTip(Tr("Show the folder of the file"));
  this->RemoveFileButton = new QPushButton(qSlicerAstroTheme::instance()->icon("trash", "text"), QString(),
                                           this->Details);
  this->RemoveFileButton->setObjectName("AstroVORemoveFileButton");
  this->RemoveFileButton->setToolTip(Tr("Remove the file from the VO folder"));
  productButtons->addWidget(this->DownloadButton);
  productButtons->addWidget(downloadMenuButton);
  productButtons->addWidget(this->ImportButton);
  productButtons->addStretch(1);
  this->SendSampButton = new QPushButton(qSlicerAstroTheme::instance()->icon("share", "text"), QString(),
                                         this->Details);
  this->SendSampButton->setObjectName("AstroVOSendSampButton");
  this->SendSampButton->setAccessibleName(Tr("Send via SAMP"));
  this->SendSampButton->setVisible(false);
  productButtons->addWidget(this->SendSampButton);
  productButtons->addWidget(this->FolderButton);
  productButtons->addWidget(this->RemoveFileButton);
  layout->addLayout(productButtons);

  // cutout
  this->CutoutFrame = new QFrame(this->Details);
  this->CutoutFrame->setObjectName("AstroVOCutoutFrame");
  this->CutoutFrame->setProperty("astroRole", "card");
  QVBoxLayout* cutoutLayout = new QVBoxLayout(this->CutoutFrame);
  cutoutLayout->setContentsMargins(10, 8, 10, 10);
  cutoutLayout->setSpacing(6);
  // folded: the title and what it is; open: the circle, the spectral range
  QToolButton* cutoutToggle = new QToolButton(this->CutoutFrame);
  cutoutToggle->setObjectName("AstroVOCutoutToggle");
  cutoutToggle->setCheckable(true);
  cutoutToggle->setAutoRaise(true);
  cutoutToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  cutoutToggle->setText(Tr("Cut out a part"));
  cutoutToggle->setToolTip(Tr("Download only a part of the data (a circle on the sky, a spectral range): much "
                              "smaller than the whole data"));
  cutoutToggle->setIcon(qSlicerAstroTheme::instance()->icon("chevronRight", "text"));
  cutoutToggle->setStyleSheet("QToolButton { font-weight: 600; border: none; padding: 2px 0; }");
  cutoutLayout->addWidget(cutoutToggle);
  this->CutoutNote = Note(QString(), this->CutoutFrame);
  this->CutoutNote->setObjectName("AstroVOCutoutNote");
  this->CutoutNote->setVisible(false);
  cutoutLayout->addWidget(this->CutoutNote);
  QWidget* cutoutBody = new QWidget(this->CutoutFrame);
  cutoutBody->setObjectName("AstroVOCutoutBody");
  QGridLayout* cutout = new QGridLayout(cutoutBody);
  cutout->setContentsMargins(0, 4, 0, 0);
  cutout->setHorizontalSpacing(8);
  cutout->setVerticalSpacing(4);
  // (folded: only its title; it slides open and closed)
  qSlicerAstroExpander* cutoutExpander = new qSlicerAstroExpander(this->CutoutFrame);
  cutoutExpander->setObjectName("AstroVOCutoutExpander");
  cutoutExpander->setWidget(cutoutBody);
  cutoutLayout->addWidget(cutoutExpander);
  QObject::connect(cutoutToggle, &QToolButton::toggled, cutoutExpander, [this, cutoutExpander, cutoutToggle](bool open)
    {
    cutoutExpander->setExpanded(open);
    this->CutoutNote->setVisible(open);
    cutoutToggle->setIcon(qSlicerAstroTheme::instance()->icon(open ? "chevronDown" : "chevronRight", "text"));
    });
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

  layout->addStretch(1);

  QObject::connect(this->ProductsTable, &QListWidget::itemSelectionChanged, q, [this]()
    {
    this->updateProducts();
    // the cutout service of the product chosen (ALMA: one per file)
    this->updateCutout();
    });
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
    const QVariantMap result = this->Database->result(this->CurrentResult);
    if (this->isStaged(result))
      {
      q->downloadStaged(this->CurrentResult, 0., 0., -1., -1., -1., this->ImportCheckBox->isChecked());
      return;
      }
    const int product = this->selectedProduct();
    if (product < 0)
      {
      return;
      }
    const QVariantMap row = this->Database->product(product);
    if (row.value("content_type").toString().toLower().startsWith("text/html"))
      {
      QDesktopServices::openUrl(QUrl(row.value("access_url").toString()));
      return;
      }
    const qint64 length = row.value("content_length").toLongLong();
    if (length > 4LL * 1000 * 1000 * 1000)
      {
      // asked in the details (no dialog): the download goes on from the
      // action of the message
      this->LargeDownload = product;
      this->DetailsMessage->showMessage(
        "warning", Tr("The data are %1: the download takes long and fills the VO folder. A cutout (only the part "
                      "around the position) is much smaller, when the archive offers it.").arg(SizeText(length)));
      this->DetailsMessage->addAction("download-whole", Tr("Download the whole data"), true)
        ->setToolTip(Tr("Start the download, in the background."));
      this->DetailsMessage->addAction("download-cancel", Tr("Cancel"))->setToolTip(Tr("Nothing is downloaded."));
      return;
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
    const QVariantMap result = this->Database->result(this->CurrentResult);
    if (this->isSurvey(result))
      {
      q->downloadSurveyCutout(this->CurrentResult, this->CutoutRAField->value(), this->CutoutDecField->value(),
                              this->CutoutRadiusField->value() / 60., emMinimum, emMaximum,
                              this->ImportCheckBox->isChecked());
      return;
      }
    if (this->isStaged(result))
      {
      q->downloadStaged(this->CurrentResult, this->CutoutRAField->value(), this->CutoutDecField->value(),
                        this->CutoutRadiusField->value() / 60., emMinimum, emMaximum, this->ImportCheckBox->isChecked());
      return;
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
  QObject::connect(this->DetailsMessage, &qSlicerAstroMessageWidget::actionTriggered, q, [this](const QString& name)
    {
    Q_Q(qSlicerAstroVOBrowser);
    const int product = this->LargeDownload;
    this->LargeDownload = -1;
    if (name == "download-whole" && product > 0)
      {
      this->DetailsMessage->clearMessage();
      q->downloadProduct(product, this->ImportCheckBox->isChecked());
      }
    else if (name == "download-cancel")
      {
      this->DetailsMessage->clearMessage();
      }
    else if (name == "products-retry" && this->CurrentResult > 0)
      {
      this->DetailsMessage->showMessage("info", Tr("Reading the products…"));
      this->requestProducts(this->CurrentResult);
      }
    });
  QObject::connect(this->SignInButton, &QPushButton::clicked, q, [this]()
    {
    Q_Q(qSlicerAstroVOBrowser);
    q->showSignIn(this->Database->result(this->CurrentResult).value("service_id").toInt());
    });
  QObject::connect(this->SignOutButton, &QPushButton::clicked, q, [this]()
    {
    Q_Q(qSlicerAstroVOBrowser);
    q->signOut(this->Database->result(this->CurrentResult).value("service_id").toInt());
    });
  QObject::connect(this->CutoutSpectralCheckBox, &QCheckBox::toggled, q, [this](bool checked)
    {
    this->CutoutMinimumField->setEnabled(checked);
    this->CutoutMaximumField->setEnabled(checked);
    });
  // a row: double click imports a retrieved file, downloads a product (or
  // opens its page)
  QObject::connect(this->ProductsTable, &QListWidget::itemDoubleClicked, q, [this]()
    {
    QPushButton* button = this->selectedFile() > 0 ? this->ImportButton : this->DownloadButton;
    if (button->isEnabled())
      {
      button->click();
      }
    });
  QObject::connect(this->ImportButton, &QPushButton::clicked, q, [this]()
    {
    Q_Q(qSlicerAstroVOBrowser);
    if (this->selectedFile() > 0)
      {
      q->importFile(this->selectedFile());
      }
    });
  QObject::connect(this->FolderButton, &QPushButton::clicked, q, [this]()
    {
    if (this->selectedFile() > 0)
      {
      const QVariantMap file = this->Database->file(this->selectedFile());
      QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(file.value("absolute_path").toString()).absolutePath()));
      }
    });
  QObject::connect(this->RemoveFileButton, &QPushButton::clicked, q, [this]()
    {
    if (this->selectedFile() > 0)
      {
      this->Database->removeFile(this->selectedFile());
      }
    });
  return this->Details;
}

//-----------------------------------------------------------------------------
QWidget* qSlicerAstroVOBrowserPrivate::createJobsPanel()
{
  Q_Q(qSlicerAstroVOBrowser);
  // a card on its own background (as SAMP)
  QFrame* card = new QFrame(q);
  card->setProperty("astroRole", "card");
  this->JobsPanel = card;
  this->JobsPanel->setObjectName("AstroVOJobsPanel");
  QVBoxLayout* layout = new QVBoxLayout(this->JobsPanel);
  layout->setContentsMargins(16, 14, 16, 14);
  layout->setSpacing(10);
  QHBoxLayout* header = new QHBoxLayout();
  header->setSpacing(8);
  QLabel* title = new QLabel(Tr("Activity"), this->JobsPanel);
  qSlicerAstroTheme::setLabelRole(title, "section");
  header->addWidget(title);
  this->JobsSummary = new QLabel(this->JobsPanel);
  this->JobsSummary->setObjectName("AstroVOJobsSummary");
  this->JobsSummary->setProperty("astroRole", "note");
  header->addWidget(this->JobsSummary, 1);
  QPushButton* cancel = new QPushButton(qSlicerAstroTheme::instance()->icon("stop", "text"), Tr("Cancel"),
                                        this->JobsPanel);
  cancel->setObjectName("AstroVOJobsCancelButton");
  cancel->setToolTip(Tr("Cancel the jobs chosen (the button of a row cancels it too)"));
  QPushButton* retry = new QPushButton(qSlicerAstroTheme::instance()->icon("reset", "text"), Tr("Retry"),
                                       this->JobsPanel);
  retry->setObjectName("AstroVOJobsRetryButton");
  retry->setToolTip(Tr("Try the failed or cancelled jobs chosen again"));
  QPushButton* clear = new QPushButton(qSlicerAstroTheme::instance()->icon("trash", "text"), Tr("Clear finished"),
                                       this->JobsPanel);
  clear->setObjectName("AstroVOJobsClearButton");
  header->addWidget(cancel);
  header->addWidget(retry);
  header->addWidget(clear);
  layout->addLayout(header);
  this->JobsView = new QListView(this->JobsPanel);
  this->JobsView->setObjectName("AstroVOJobsView");
  StyleItemView(this->JobsView);
  this->JobsView->setSelectionMode(QAbstractItemView::ExtendedSelection);
  this->JobsView->setModel(this->Jobs);
  this->JobsView->setModelColumn(qSlicerAstroVOJobManager::TitleColumn);
  JobDelegate* delegate = new JobDelegate(this->JobsView);
  delegate->Action = [this](int id, const QString& action)
    {
    if (action == "cancel")
      {
      this->Jobs->cancel(id);
      }
    else
      {
      this->track(this->Jobs->retry(id), this->JobResults.value(id, -1));
      }
    };
  this->JobsView->setItemDelegate(delegate);
  layout->addWidget(this->JobsView, 1);
  QObject::connect(this->Jobs, &QAbstractItemModel::rowsInserted, this->JobsView, &QListView::scrollToBottom);
  // a job chosen: its result shown (in its search), in the list and the cards
  QObject::connect(this->JobsView->selectionModel(), &QItemSelectionModel::currentChanged, q,
                   [this](const QModelIndex& current)
    {
    Q_Q(qSlicerAstroVOBrowser);
    const int result = this->JobResults.value(current.data(qSlicerAstroVOJobManager::IdRole).toInt(), -1);
    if (result > 0 && result != this->CurrentResult)
      {
      q->showResult(result);
      }
    });
  // double clicked: the results, with its result and its file chosen
  QObject::connect(this->JobsView, &QAbstractItemView::doubleClicked, q, [this](const QModelIndex& index)
    {
    this->openJob(index.data(qSlicerAstroVOJobManager::IdRole).toInt());
    });
  QObject::connect(this->Jobs, &qSlicerAstroVOJobManager::jobFinished, q,
                   [this](int id) { this->FinishingJob = id; });
  // the spinners turn while jobs run and the panel is shown
  this->JobsAnimation = new QTimer(q);
  this->JobsAnimation->setInterval(50);
  QObject::connect(this->JobsAnimation, &QTimer::timeout, q, [this]()
    {
    if (this->JobsView->isVisible())
      {
      this->JobsView->viewport()->update();
      }
    });
  QObject::connect(cancel, &QPushButton::clicked, q, [this]()
    {
    const QModelIndexList rows = this->JobsView->selectionModel()->selectedIndexes();
    for (const QModelIndex& index : rows)
      {
      this->Jobs->cancel(index.data(qSlicerAstroVOJobManager::IdRole).toInt());
      }
    });
  QObject::connect(retry, &QPushButton::clicked, q, [this]()
    {
    const QModelIndexList rows = this->JobsView->selectionModel()->selectedIndexes();
    for (const QModelIndex& index : rows)
      {
      const int id = index.data(qSlicerAstroVOJobManager::IdRole).toInt();
      this->track(this->Jobs->retry(id), this->JobResults.value(id, -1));
      }
    });
  QObject::connect(clear, &QPushButton::clicked, this->Jobs, &qSlicerAstroVOJobManager::clearFinished);
  QObject::connect(this->Jobs, &QAbstractItemModel::dataChanged, q, [this]() { this->updateJobsSummary(); });
  QObject::connect(this->Jobs, &QAbstractItemModel::rowsInserted, q, [this]() { this->updateJobsSummary(); });
  QObject::connect(this->Jobs, &QAbstractItemModel::rowsRemoved, q, [this]() { this->updateJobsSummary(); });
  QObject::connect(this->Jobs, &QAbstractItemModel::modelReset, q, [this]() { this->updateJobsSummary(); });
  return this->JobsPanel;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::updateJobsSummary()
{
  // e.g. 2 running · 1 waiting · 1 failed; the spinners turn while any runs
  QHash<QString, int> counts;
  for (int row = 0; row < this->Jobs->rowCount(); ++row)
    {
    counts[this->Jobs->index(row, 0).data(qSlicerAstroVOJobManager::StateRole).toString()]++;
    }
  QStringList parts;
  if (counts.value("running"))
    {
    parts << Tr("%1 running").arg(counts.value("running"));
    }
  if (counts.value("queued"))
    {
    parts << Tr("%1 waiting").arg(counts.value("queued"));
    }
  if (counts.value("failed"))
    {
    parts << Tr("%1 failed").arg(counts.value("failed"));
    }
  if (counts.value("done"))
    {
    parts << Tr("%1 done").arg(counts.value("done"));
    }
  this->JobsSummary->setText(parts.join("  ·  "));
  const bool running = counts.value("running") > 0;
  if (running && !this->JobsAnimation->isActive())
    {
    this->JobsAnimation->start();
    }
  else if (!running && this->JobsAnimation->isActive())
    {
    this->JobsAnimation->stop();
    this->JobsView->viewport()->update();
    }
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
    this->StatusLabel->setText(Tr("VO folder %1 · %2 of %3 retrieved")
                                 .arg(QDir::toNativeSeparators(this->Database->directory()),
                                      SizeText(static_cast<double>(this->Database->filesSize())).isEmpty() ?
                                        QString("0 kB") :
                                        SizeText(static_cast<double>(this->Database->filesSize())),
                                      SizeText(qSlicerAstroSettingsPage::voMaximumGigabytes() * 1.e9)));
    }
  const double maximum = qSlicerAstroSettingsPage::voMaximumGigabytes() * 1.e9;
  const double used = this->Database->isOpen() ? static_cast<double>(this->Database->filesSize()) : 0.;
  this->StorageBar->setValue(maximum > 0. ? static_cast<int>(std::min(1000., 1000. * used / maximum)) : 0);
  this->updateActivity();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::updateActivity()
{
  // the jobs running (a badge on the Activity tab, accent) or failed (red,
  // until the activity is shown); what the busiest one does in its tooltip
  int running = 0;
  int failed = 0;
  int best = -1;
  int bestProgress = -1;
  for (int row = 0; row < this->Jobs->rowCount(); ++row)
    {
    const QModelIndex index = this->Jobs->index(row, 0);
    const QString state = index.data(qSlicerAstroVOJobManager::StateRole).toString();
    if (state == "running" || state == "queued")
      {
      running++;
      const int progress = index.data(qSlicerAstroVOJobManager::ProgressRole).toInt();
      if (state == "running" && progress > bestProgress)
        {
        bestProgress = progress;
        best = row;
        }
      }
    else if (state == "failed")
      {
      failed++;
      }
    }
  TabButton* tab = static_cast<TabButton*>(this->JobsButton);
  if (running > 0)
    {
    tab->setBadge(QString::number(running), "accent");
    }
  else if (failed > 0 && !this->JobsButton->isChecked())
    {
    tab->setBadge("!", "err");
    }
  else
    {
    tab->setBadge(QString());
    }
  QString tip = Tr("The activity: searches, products, downloads");
  if (best >= 0)
    {
    const QModelIndex index = this->Jobs->index(best, 0);
    tip = index.data(Qt::DisplayRole).toString();
    const QString message = this->Jobs->index(best, qSlicerAstroVOJobManager::MessageColumn).data().toString();
    if (bestProgress > 0)
      {
      tip += QString(" · %1 %").arg(bestProgress);
      }
    else if (!message.isEmpty())
      {
      tip += " · " + message;
      }
    if (running > 1)
      {
      tip += " " + Tr("(+%1)").arg(running - 1);
      }
    }
  else if (failed > 0)
    {
    tip = Tr("%1 job(s) failed: show them").arg(failed);
    }
  this->JobsButton->setToolTip(tip);
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::showTab(int index)
{
  QAbstractButton* button = this->TabGroup->button(index);
  if (button && !button->isChecked())
    {
    button->setChecked(true);
    }
  this->MainStack->setCurrentIndex(index);
  if (index == 2)
    {
    this->ServicesPage->refresh();
    }
  this->updateActivity();
  this->updateTabs();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::updateTabs()
{
  // the number of results of the search shown, of the archives searched
  const int results = this->CurrentSearch > 0 ? this->Database->resultCount(this->CurrentSearch) : 0;
  static_cast<TabButton*>(this->ResultsTab)->setBadge(results > 0 ? QString::number(results) : QString());
  int enabled = 0;
  const QVariantList services = this->Database->isOpen() ? this->Database->services() : QVariantList();
  for (const QVariant& service : services)
    {
    enabled += service.toMap().value("enabled").toBool() ? 1 : 0;
    }
  static_cast<TabButton*>(this->ServicesButton)->setBadge(enabled > 0 ? QString::number(enabled) : QString());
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
  this->Results->Kinds.clear();
  this->Results->refresh();
  this->ResultsHeaderWidget->update();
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
      const QSignalBlocker blocker(this->ResultsList->selectionModel());
      this->ResultsList->setCurrentIndex(this->Results->index(row, 0));
      }
    }
  this->SendResultsButton->setEnabled(
    this->Results->rowCount() > 0 && !qSlicerAstroVOSamp::instance()->clientsAccepting("table.load.votable").isEmpty());
  this->updateSearchStatus();
  this->updateTabs();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::updateSearchStatus()
{
  Q_Q(qSlicerAstroVOBrowser);
  const QVariantMap search = this->Database->search(this->CurrentSearch);
  const bool running = search.value("status").toString() == "running" && !this->SearchJobs.value(this->CurrentSearch).isEmpty();
  this->StopButton->setEnabled(running);
  this->SearchButton->setText(running ? Tr("Stop") : Tr("Search"));
  this->SearchButton->setIcon(qSlicerAstroTheme::instance()->icon(running ? "stop" : "search", "on-accent"));
  this->SearchButton->setToolTip(running ? Tr("Stop the queries of the search shown.") :
                                           Tr("Search the archives (in parallel; the results come in as they "
                                              "answer)."));
  if (this->ChipsSearch != this->CurrentSearch)
    {
    // another search: all its archives shown
    this->ChipsSearch = this->CurrentSearch;
    if (!this->HiddenServices.isEmpty())
      {
      this->HiddenServices.clear();
      this->Results->Hidden.clear();
      this->scheduleResultsRefresh();
      }
    }
  QLayout* layout = this->SearchStatus->layout();
  while (QLayoutItem* item = layout->takeAt(0))
    {
    // deleted later: a chip clicked rebuilds the chips from its own toggled
    // signal (Qt 5 then updates the accessibility of the deleted chip); out
    // of the window and without its name meanwhile
    if (QWidget* widget = item->widget())
      {
      widget->hide();
      widget->setObjectName(QString());
      widget->setParent(nullptr);
      widget->deleteLater();
      }
    delete item;
    }
  if (search.isEmpty())
    {
    return;
    }
  const QVariantList services = this->Database->searchServices(this->CurrentSearch);
  if (services.isEmpty() && search.value("status").toString() == "running")
    {
    layout->addWidget(Note(Tr("Resolving the position…"), this->SearchStatus));
    }
  for (const QVariant& value : services)
    {
    const QVariantMap service = value.toMap();
    const int id = service.value("service_id").toInt();
    const QString state = service.value("status").toString();
    const QString name = service.value("name").toString();
    QToolButton* chip = new QToolButton(this->SearchStatus);
    chip->setObjectName(QString("AstroVOServiceChip_%1").arg(name));
    chip->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    chip->setAutoRaise(false);
    const char* token = "muted";
    QString text = name;
    QString tip;
    QString badge;
    if (state == "done")
      {
      token = "ok";
      const int rows = service.value("rows").toInt();
      const bool truncated = service.value("truncated").toInt() != 0;
      // the number of results: a badge (green; orange: none)
      badge = QString("%1%2").arg(rows).arg(truncated ? QString("+") : QString());
      chip->setCheckable(true);
      chip->setChecked(!this->HiddenServices.contains(id));
      tip = rows == 0 ? Tr("%1 found nothing").arg(name) :
            truncated ? Tr("%1: the first %2 results (the archive has more; a smaller region or range finds the "
                           "others)").arg(name).arg(rows) :
                        Tr("%1: %2 results").arg(name).arg(rows);
      tip += "\n" + (chip->isChecked() ? Tr("Click to hide them") : Tr("Click to show them"));
      chip->setProperty("astroResults", rows);
      }
    else if (state == "failed")
      {
      token = "err";
      const QString message = service.value("message").toString();
      text += ": " + (message.size() > 42 ? message.left(40) + QString::fromUtf8("…") : message);
      tip = message;
      }
    else if (state == "cancelled")
      {
      text += " " + Tr("stopped");
      }
    else
      {
      text += QString::fromUtf8(" …");
      tip = Tr("%1 is being asked").arg(name);
      }
    chip->setText(text);
    chip->setToolTip(tip);
    // a dot in the colour of the state
    QPixmap dot(20, 20);
    dot.setDevicePixelRatio(2.);
    dot.fill(Qt::transparent);
    {
    QPainter painter(&dot);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Token(token));
    if (state == "done" || state == "failed")
      {
      painter.drawEllipse(QRectF(1., 1., 8., 8.));
      }
    else
      {
      painter.setPen(QPen(Token(token), 1.4));
      painter.setBrush(Qt::NoBrush);
      painter.drawEllipse(QRectF(1.5, 1.5, 7., 7.));
      }
    }
    chip->setIcon(QIcon(dot));
    chip->setIconSize(QSize(10, 10));
    if (!badge.isEmpty())
      {
      // the badge after the name (the icon on the right), in place of the dot
      QFont font = chip->font();
      font.setBold(true);
      font.setPointSizeF(std::max(6., font.pointSizeF() * 0.85));
      const QFontMetricsF metrics(font);
      const QColor colour = Token(badge == "0" ? "warn" : "ok");
      const double height = 16.;
      const double width = std::max(height, std::ceil(metrics.horizontalAdvance(badge)) + 10.);
      QPixmap pill(static_cast<int>(width * 2.), static_cast<int>(height * 2.));
      pill.setDevicePixelRatio(2.);
      pill.fill(Qt::transparent);
      {
      QPainter painter(&pill);
      painter.setRenderHint(QPainter::Antialiasing);
      QColor fill = colour;
      fill.setAlphaF(0.2);
      QColor edge = colour;
      edge.setAlphaF(0.65);
      painter.setPen(QPen(edge, 1.));
      painter.setBrush(fill);
      painter.drawRoundedRect(QRectF(0.5, 0.5, width - 1., height - 1.), height / 2., height / 2.);
      painter.setFont(font);
      painter.setPen(colour);
      painter.drawText(QRectF(0., 0., width, height), Qt::AlignCenter, badge);
      }
      chip->setIcon(QIcon(pill));
      chip->setIconSize(QSize(static_cast<int>(width), static_cast<int>(height)));
      chip->setLayoutDirection(Qt::RightToLeft);
      chip->setProperty("astroBadge", badge);
      }
    chip->setStyleSheet(QString("QToolButton { border: 1px solid %1; border-radius: 11px; padding: 2px 9px; "
                                "background: %2; color: %3; }"
                                "QToolButton:checked { border-color: %4; background: %5; color: %6; }"
                                "QToolButton:hover { border-color: %4; }")
                          .arg(Token("line").name(), Token("panel").name(),
                               Token(chip->isCheckable() ? "subtle" : token).name(),
                               Token("line-strong").name(), Token("raised").name(), Token("text").name()));
    if (chip->isCheckable())
      {
      QObject::connect(chip, &QToolButton::toggled, q, [this, id](bool shown)
        {
        if (shown)
          {
          this->HiddenServices.remove(id);
          }
        else
          {
          this->HiddenServices.insert(id);
          }
        this->Results->Hidden = this->HiddenServices;
        this->refreshResults();
        });
      }
    layout->addWidget(chip);
    }
  static_cast<QHBoxLayout*>(layout)->addStretch(1);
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
    const QString kind = result.value("thumbnail_kind").toString();
    this->DetailsPicture->setPixmap(RoundedPixmap(pixmap, QSize(320, 220), 14., this->DetailsPicture->devicePixelRatioF(),
                                                  kind == "sky" ? Tr("Sky at the position · DSS2") :
                                                  kind == "survey" ? Tr("Peak of the survey at the position") :
                                                                     Tr("Preview of the archive")));
    this->DetailsPicture->setToolTip(
      kind == "sky" ? Tr("No preview from the archive: the sky at the position of the data "
                         "(DSS2 colour survey, from the hips2fits service of the CDS).") :
      kind == "survey" ? Tr("The brightest of a few channels of the survey around the middle of the spectral range "
                            "searched (from its tiles: HiPS3D of the CDS).") :
                         Tr("Preview of the data given by the archive (DataLink)."));
    }
  else
    {
    this->DetailsPicture->setPixmap(RoundedPixmap(QPixmap(), QSize(320, 220), 14., this->DetailsPicture->devicePixelRatioF(),
                                                  QString()));
    this->DetailsPicture->setToolTip(QString());
    }
  this->DetailsPictureNote->setVisible(false);
  const QString collection = result.value("obs_collection").toString();
  this->DetailsTitle->setText(collection.isEmpty() ? result.value("service").toString() : collection);
  QStringList subtitle;
  for (const char* key : {"target_name", "facility_name", "instrument_name"})
    {
    const QString text = result.value(key).toString();
    if (!text.isEmpty() && !subtitle.contains(text))
      {
      subtitle << text;
      }
    }
  this->DetailsSubtitle->setText(subtitle.join(" · "));
  this->DetailsSubtitle->setVisible(!subtitle.isEmpty());
  // chips: type, calibration level, archive
  QLayout* chips = this->DetailsChips->layout();
  while (QLayoutItem* item = chips->takeAt(0))
    {
    delete item->widget();
    delete item;
    }
  if (!result.value("dataproduct_type").toString().isEmpty())
    {
    chips->addWidget(ChipLabel(result.value("dataproduct_type").toString(), "accent", this->DetailsChips));
    }
  if (!result.value("calib_level").isNull())
    {
    QLabel* level = ChipLabel(Tr("level %1").arg(result.value("calib_level").toInt()), "data", this->DetailsChips);
    level->setToolTip(Tr("Calibration level (ObsCore): 0 raw, 1 instrumental, 2 calibrated, 3 science ready, "
                         "4 analysis products."));
    chips->addWidget(level);
    }
  chips->addWidget(ChipLabel(result.value("service").toString(), "muted", this->DetailsChips));
  static_cast<QHBoxLayout*>(chips)->addStretch(1);
  // the metadata, in groups
  QLayout* card = this->DetailsCard->layout();
  while (QLayoutItem* item = card->takeAt(0))
    {
    if (item->widget())
      {
      item->widget()->hide();
      item->widget()->deleteLater();
      }
    delete item;
    }
  QGridLayout* grid = nullptr;
  int row = 0;
  std::function<void(const QString&)> group = [this, card, &grid, &row](const QString& title)
    {
    QWidget* section = new QWidget(this->DetailsCard);
    QVBoxLayout* sectionLayout = new QVBoxLayout(section);
    sectionLayout->setContentsMargins(0, 0, 0, 0);
    sectionLayout->setSpacing(6);
    sectionLayout->addWidget(Overline(title, section));
    QWidget* rows = new QWidget(section);
    grid = new QGridLayout(rows);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(5);
    grid->setColumnStretch(1, 1);
    sectionLayout->addWidget(rows);
    card->addWidget(section);
    row = 0;
    };
  std::function<void(const QString&, const QString&)> add = [&grid, &row](const QString& name, const QString& value)
    {
    if (value.trimmed().isEmpty() || !grid)
      {
      return;
      }
    QWidget* parent = grid->parentWidget();
    QLabel* key = new QLabel(name, parent);
    key->setProperty("astroRole", "label");
    QLabel* text = new QLabel(value, parent);
    text->setFont(qSlicerAstroTheme::instance()->font("mono"));
    text->setTextInteractionFlags(Qt::TextSelectableByMouse);
    text->setWordWrap(true);
    grid->addWidget(key, row, 0, Qt::AlignTop);
    grid->addWidget(text, row, 1);
    row++;
    };
  group(Tr("On the sky"));
  if (!result.value("s_ra").isNull())
    {
    add(Tr("Position"), QString("%1°  %2°").arg(result.value("s_ra").toDouble(), 0, 'f', 5)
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
  if (!result.value("separation").isNull())
    {
    add(Tr("Distance"), AngleText(result.value("separation").toDouble()));
    }
  if (!result.value("em_min").isNull())
    {
    group(Tr("Spectral"));
    add(Tr("Range"), SpectralText(result.value("em_min"), result.value("em_max")));
    const double low = result.value("em_min").toDouble();
    const double high = result.value("em_max").toDouble();
    if (IsHI(low, high))
      {
      add(Tr("HI velocity"), QString("%1 – %2 km/s").arg(Number(VelocityOfWavelength(low), 5),
                                                          Number(VelocityOfWavelength(high), 5)));
      }
    if (!result.value("em_res_power").isNull())
      {
      add(Tr("Resolving power"), Number(result.value("em_res_power").toDouble(), 4));
      }
    }
  if (this->isSurvey(result))
    {
    // the description of the survey (HiPS properties)
    const QVariantMap properties = QJsonDocument::fromJson(result.value("columns").toString().toUtf8())
                                     .object().toVariantMap();
    group(Tr("Survey"));
    std::function<void(const QString&, const QString&, const QString&)> text =
      [&grid, &row](const QString& name, const QString& value, const QString& link)
      {
      if (value.trimmed().isEmpty() || !grid)
        {
        return;
        }
      QWidget* parent = grid->parentWidget();
      QLabel* key = new QLabel(name, parent);
      key->setProperty("astroRole", "label");
      QLabel* label = new QLabel(parent);
      label->setWordWrap(true);
      // links of the survey: only to web pages
      const QString scheme = QUrl(link).scheme().toLower();
      if (scheme != "http" && scheme != "https")
        {
        label->setText(value.trimmed());
        label->setTextFormat(Qt::PlainText);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        }
      else
        {
        label->setTextFormat(Qt::RichText);
        label->setText(QString("<a href=\"%1\" style=\"color: %3; text-decoration: none;\">%2</a>")
                         .arg(link.toHtmlEscaped(), value.trimmed().toHtmlEscaped(), Token("accent").name()));
        label->setOpenExternalLinks(true);
        label->setTextInteractionFlags(Qt::TextBrowserInteraction);
        }
      grid->addWidget(key, row, 0, Qt::AlignTop);
      grid->addWidget(label, row, 1);
      row++;
      };
    text(Tr("About"), properties.value("obs_description").toString(), QString());
    text(Tr("Reference"), properties.value("bib_reference").toString(), properties.value("bib_reference_url").toString());
    text(Tr("Credit"), properties.value("obs_ack").toString(), QString());
    text(Tr("Licence"), properties.value("hips_license").toString(), QString());
    bool scale = false;
    const double pixel = properties.value("s_pixel_scale").toString().toDouble(&scale);
    if (scale && pixel > 0.)
      {
      add(Tr("Data pixel"), AngleText(pixel));
      }
    text(Tr("Copyright"), properties.value("obs_copyright").toString(), properties.value("obs_copyright_url").toString());
    add(Tr("Survey"), properties.value("ID").toString());
    }
  group(Tr("Observation"));
  if (result.value("t_exptime").toDouble() > 0.)
    {
    add(Tr("Exposure"), QString("%1 s").arg(Number(result.value("t_exptime").toDouble(), 5)));
    }
  if (!result.value("access_estsize").isNull())
    {
    add(Tr("Size"), SizeText(result.value("access_estsize").toDouble() * 1.e3));
    }
  // the identifier, with a copy button
  const QString did = result.value("obs_publisher_did").toString();
  if (!did.isEmpty() && grid)
    {
    QWidget* parent = grid->parentWidget();
    QLabel* key = new QLabel(Tr("Identifier"), parent);
    key->setProperty("astroRole", "label");
    QWidget* value = new QWidget(parent);
    QHBoxLayout* valueLayout = new QHBoxLayout(value);
    valueLayout->setContentsMargins(0, 0, 0, 0);
    valueLayout->setSpacing(4);
    QLabel* text = new QLabel(did, value);
    text->setFont(qSlicerAstroTheme::instance()->font("monoSmall"));
    text->setTextInteractionFlags(Qt::TextSelectableByMouse);
    text->setWordWrap(true);
    QToolButton* copy = new QToolButton(value);
    copy->setObjectName("AstroVOCopyIdentifierButton");
    copy->setIcon(qSlicerAstroTheme::instance()->icon("copy", "muted"));
    copy->setAutoRaise(true);
    copy->setToolTip(Tr("Copy the identifier of the data (publisher DID)"));
    QObject::connect(copy, &QToolButton::clicked, copy, [did]() { QApplication::clipboard()->setText(did); });
    valueLayout->addWidget(text, 1);
    valueLayout->addWidget(copy, 0, Qt::AlignTop);
    grid->addWidget(key, row, 0, Qt::AlignTop);
    grid->addWidget(value, row, 1);
    row++;
    }

  // products
  const QString status = result.value("products_status").toString();
  if (result.value("products_status").isNull() && !this->ProductsRequested.contains(this->CurrentResult))
    {
    this->requestProducts(this->CurrentResult);
    }
  this->updateAccount(result);
  if (status == "failed" && !(this->isStaged(result) && this->accountParameters(result.value("service_id").toInt()).isEmpty()))
    {
    this->showProductsFailure(result);
    }
  this->fillProducts();
  this->updateProductProgress();
  const QVariantList products = this->Database->products(this->CurrentResult);
  if (products.isEmpty() && status != "failed")
    {
    this->DetailsMessage->showMessage("info", status.isEmpty() ? Tr("Reading the products…") :
                                                                 Tr("The archive lists no products."));
    }
  this->updateProducts();
  this->updateCutout();
  Q_UNUSED(q);
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::fillProducts()
{
  QListWidget* list = this->ProductsTable;
  const QSignalBlocker blocker(list);
  const int previous = this->selectedProduct();
  const int previousFile = this->selectedFile();
  list->clear();
  // the retrieved files: the whole data of a product (a green check on its
  // row), the others (cutouts, files of packages) as rows of their own
  QHash<int, QVariantMap> productFiles;
  QList<QVariantMap> otherFiles;
  const QVariantList files = this->CurrentResult >= 0 ? this->Database->files(this->CurrentResult) : QVariantList();
  for (const QVariant& value : files)
    {
    const QVariantMap file = value.toMap();
    const int product = file.value("product_id").toInt();
    if (file.value("cutout").isNull() && product > 0 && !productFiles.contains(product))
      {
      productFiles.insert(product, file);
      }
    else
      {
      const QString path = file.value("absolute_path").toString();
      if (!file.value("cutout").isNull() || IsFITSName(path) || IsImageName(path) || IsPackageName(path))
        {
        otherFiles << file;
        }
      }
    }
  const QVariantList products = this->CurrentResult >= 0 ? this->Database->products(this->CurrentResult) :
                                                           QVariantList();
  int preferred = -1;
  for (const QVariant& value : products)
    {
    const QVariantMap product = value.toMap();
    const QString semantics = product.value("semantics").toString();
    if (semantics == "#cutout" && !product.value("service_def").toString().isEmpty())
      {
      // a cutout service of the archive: the Cutout card, not a product
      continue;
      }
    QListWidgetItem* item = new QListWidgetItem(list);
    const bool page = product.value("content_type").toString().toLower().startsWith("text/html");
    item->setText(page ? Tr("Web page") : SemanticsText(semantics));
    item->setData(Qt::UserRole, product.value("id"));
    // the line under the title: the description of the archive, or the
    // name of the file when it only repeats it ("download cadc:...")
    const QString description = product.value("description").toString();
    const QString file = ProductName(product.value("access_url").toString());
    const bool plain = description.isEmpty() || description.startsWith("download ", Qt::CaseInsensitive);
    item->setData(SubtitleRole, plain ? (file.isEmpty() ? semantics : file) : description);
    item->setData(FormatRole, FormatText(product.value("content_type").toString()));
    item->setData(SizeRole, SizeText(static_cast<double>(product.value("content_length").toLongLong())));
    const QString icon = semantics == "#this" ? "fileData" : semantics == "#preview" || semantics == "#thumbnail" ?
                         "eye" : semantics == "#cutout" ? "crop" : semantics == "#package" ? "archive" : "file";
    item->setIcon(qSlicerAstroTheme::instance()->icon(icon, semantics == "#this" ? "accent" : "muted"));
    QString tip = description;
    if (!product.value("access_url").toString().isEmpty())
      {
      tip += (tip.isEmpty() ? QString() : QString("\n")) + product.value("access_url").toString();
      }
    if (!product.value("error_message").toString().isEmpty())
      {
      tip += "\n" + product.value("error_message").toString();
      item->setData(MutedRole, true);
      }
    const int id = product.value("id").toInt();
    if (productFiles.contains(id))
      {
      const QVariantMap retrieved = productFiles.value(id);
      item->setData(FileRole, retrieved.value("id"));
      tip += "\n" + Tr("Retrieved: %1").arg(QDir::toNativeSeparators(retrieved.value("absolute_path").toString()));
      }
    item->setToolTip(tip);
    if (previousFile <= 0 && id == previous)
      {
      preferred = list->count() - 1;
      }
    else if (preferred < 0 && previous < 0 && previousFile <= 0 && semantics == "#this" &&
             (IsFITSType(product.value("content_type").toString()) ||
              IsFITSName(ProductName(product.value("access_url").toString()))))
      {
      preferred = list->count() - 1;
      }
    }
  for (const QVariantMap& file : otherFiles)
    {
    const QString path = file.value("absolute_path").toString();
    const bool cutout = !file.value("cutout").isNull();
    QListWidgetItem* item = new QListWidgetItem(
      qSlicerAstroTheme::instance()->icon(cutout ? "crop" : IsPackageName(path) ? "archive" : "fileData", "accent"),
      cutout ? Tr("Cutout") : Tr("Retrieved file"), list);
    item->setData(Qt::UserRole, -1);
    item->setData(FileRole, file.value("id"));
    item->setData(SubtitleRole, QFileInfo(path).fileName());
    item->setData(FormatRole, IsFITSName(path) ? QString("FITS") : QFileInfo(path).suffix());
    item->setData(SizeRole, SizeText(file.value("size").toDouble()));
    item->setToolTip(QDir::toNativeSeparators(path));
    if (file.value("id").toInt() == previousFile)
      {
      preferred = list->count() - 1;
      }
    }
  for (auto pending = this->PendingCutouts.constBegin(); pending != this->PendingCutouts.constEnd(); ++pending)
    {
    if (pending.value().Result != this->CurrentResult)
      {
      continue;
      }
    QListWidgetItem* item = new QListWidgetItem(qSlicerAstroTheme::instance()->icon("crop", "accent"), Tr("Cutout"), list);
    item->setData(Qt::UserRole, -1);
    item->setData(PendingRole, pending.key());
    item->setData(SubtitleRole, pending.value().Name);
    item->setData(FormatRole, QString("FITS"));
    item->setToolTip(Tr("The cutout asked for: the archive cuts the data, then it is downloaded into the VO folder."));
    }
  if (preferred < 0 && previousFile > 0)
    {
    // (the retrieved file chosen: now the row of its product)
    for (int row = 0; row < list->count(); ++row)
      {
      if (list->item(row)->data(FileRole).toInt() == previousFile)
        {
        preferred = row;
        }
      }
    }
  if (preferred < 0 && list->count() > 0)
    {
    preferred = 0;
    }
  if (preferred >= 0)
    {
    list->setCurrentRow(preferred);
    }
  list->setFixedHeight(std::max(1, std::min(list->count(), 5)) * 52 + 4);
  list->setVisible(list->count() > 0);
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOBrowserPrivate::selectedFile() const
{
  const QListWidgetItem* item = this->ProductsTable->currentItem();
  const int file = item ? item->data(FileRole).toInt() : 0;
  return file > 0 ? file : -1;
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOBrowserPrivate::selectedProduct() const
{
  const QListWidgetItem* item = this->ProductsTable->currentItem();
  return item ? item->data(Qt::UserRole).toInt() : -1;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::updateProductProgress()
{
  const QVariantMap result = this->Database->result(this->CurrentResult);
  // (staged and survey data: the whole result, from the buttons below)
  const bool perProduct = !result.isEmpty() && !this->isStaged(result) && !this->isSurvey(result);
  bool cyclic = false;
  for (int row = 0; row < this->ProductsTable->count(); ++row)
    {
    QListWidgetItem* item = this->ProductsTable->item(row);
    const int productId = item->data(Qt::UserRole).toInt();
    const int pending = item->data(PendingRole).toInt();
    int progress = -1;
    QString amount;
    QString action;
    if (pending > 0)
      {
      // cut by the archive (no size: the cyclic bar), then downloaded
      const QVariantMap job = this->Jobs->job(this->PendingCutouts.value(pending).Job);
      const QString state = job.value("state").toString();
      // (the cutout of an archive: its address, then the archive cuts while
      // it is downloaded; a survey cutout: made from its tiles, measured)
      const QString kind = job.value("kind").toString();
      const bool measured = kind == "download" || kind == "survey";
      progress = measured ? std::max(0, job.value("progress").toInt()) : 0;
      amount = state == "queued" ? Tr("waiting") : kind == "download" ? Tr("downloading") : Tr("cutting the data");
      if (measured && job.value("progress").toInt() > 0)
        {
        amount = QString("%1 %").arg(job.value("progress").toInt());
        }
      const QString message = job.value("message").toString();
      if (!message.isEmpty())
        {
        amount += QString("  ·  ") + message;
        }
      action = "cancel";
      }
    else if (productId > 0 && perProduct)
      {
      const QVariantMap job = this->Jobs->job(this->ProductJobs.value(productId, -1));
      const QString state = job.value("state").toString();
      if (state == "running" || state == "queued")
        {
        progress = std::max(0, job.value("progress").toInt());
        amount = state == "queued" ? Tr("waiting") : Tr("downloading");
        const QString message = job.value("message").toString();
        if (job.value("progress").toInt() > 0)
          {
          amount = QString("%1 %").arg(job.value("progress").toInt());
          }
        if (!message.isEmpty())
          {
          amount += QString("  ·  ") + message;
          }
        action = "cancel";
        }
      else if (item->data(FileRole).toInt() <= 0)
        {
        const QVariantMap product = this->Database->product(productId);
        const bool page = product.value("content_type").toString().toLower().startsWith("text/html");
        if (!page && !product.value("access_url").toString().isEmpty() &&
            product.value("service_def").toString().isEmpty() && product.value("error_message").toString().isEmpty())
          {
          action = "download";
          }
        }
      }
    if (item->data(ProgressRole).toInt() != progress || item->data(AmountRole).toString() != amount ||
        item->data(ActionRole).toString() != action || !item->data(ProgressRole).isValid())
      {
      const QSignalBlocker blocker(this->ProductsTable);
      item->setData(ProgressRole, progress);
      item->setData(AmountRole, amount);
      item->setData(ActionRole, action);
      }
    if (progress == 0)
      {
      cyclic = true;
      }
    }
  if (cyclic && !this->ProductsAnimation->isActive() && qSlicerAstroAnimation::enabled())
    {
    this->ProductsAnimation->start();
    }
  else if (!cyclic && this->ProductsAnimation->isActive())
    {
    this->ProductsAnimation->stop();
    }
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOBrowserPrivate::addPendingCutout(int result, int job, const QString& name)
{
  if (job <= 0)
    {
    return -1;
    }
  const int key = this->NextPendingCutout++;
  PendingCutout pending;
  pending.Result = result;
  pending.Job = job;
  pending.Name = name;
  this->PendingCutouts.insert(key, pending);
  if (result == this->CurrentResult)
    {
    this->fillProducts();
    this->updateProductProgress();
    this->updateProducts();
    // the new row in sight
    this->ProductsTable->scrollToBottom();
    }
  return key;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::setPendingCutoutJob(int key, int job)
{
  if (!this->PendingCutouts.contains(key))
    {
    return;
    }
  if (job <= 0)
    {
    this->removePendingCutout(key);
    return;
    }
  this->PendingCutouts[key].Job = job;
  this->updateProductProgress();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::removePendingCutout(int key)
{
  const PendingCutout pending = this->PendingCutouts.take(key);
  if (pending.Result == this->CurrentResult && pending.Result > 0)
    {
    this->fillProducts();
    this->updateProductProgress();
    this->updateProducts();
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::updateProducts()
{
  const QVariantMap sampItem = this->sampItem();
  this->SendSampButton->setVisible(qSlicerAstroVOSamp::instance()->isConnected() && !sampItem.isEmpty());
  this->SendSampButton->setEnabled(
    !qSlicerAstroVOSamp::instance()->clientsAccepting(sampItem.value("mtype").toString()).isEmpty());
  this->SendSampButton->setToolTip(this->SendSampButton->isEnabled() ?
                                     Tr("Send via SAMP: to the applications connected (%1)")
                                       .arg(sampItem.value("mtype").toString()) :
                                     Tr("No application connected by SAMP takes it"));
  const QVariantMap result = this->Database->result(this->CurrentResult);
  // a retrieved file: Import, its folder, remove; otherwise Download
  const bool retrieved = this->selectedFile() > 0;
  this->ImportButton->setVisible(retrieved);
  this->FolderButton->setVisible(retrieved);
  this->RemoveFileButton->setVisible(retrieved);
  this->DownloadButton->setVisible(!retrieved);
  if (QToolButton* menu = this->Details->findChild<QToolButton*>("AstroVODownloadMenuButton"))
    {
    menu->setVisible(!retrieved);
    }
  if (retrieved)
    {
    const QString path = this->Database->file(this->selectedFile()).value("absolute_path").toString();
    this->ImportButton->setEnabled(IsFITSName(path) || IsImageName(path) || IsPackageName(path));
    return;
    }
  if (this->isSurvey(result))
    {
    this->DownloadButton->setEnabled(false);
    this->DownloadButton->setToolTip(Tr("A survey of the whole sky region: make a cutout of it (below)."));
    return;
    }
  if (this->isStaged(result))
    {
    // the archive prepares the files of the result (all its products)
    const bool signedIn = !this->accountParameters(result.value("service_id").toInt()).isEmpty();
    this->DownloadButton->setEnabled(signedIn);
    this->DownloadButton->setToolTip(signedIn ? Tr("The archive prepares the data (minutes for large cubes), then "
                                                   "they are downloaded into the VO folder.") :
                                                Tr("Sign in to the archive first."));
    return;
    }
  const QVariantMap product = this->Database->product(this->selectedProduct());
  const bool page = product.value("content_type").toString().toLower().startsWith("text/html");
  this->DownloadButton->setText(page ? Tr("Open in the web browser") :
                                       this->ImportCheckBox->isChecked() ? Tr("Download && open") : Tr("Download"));
  this->DownloadButton->setIcon(qSlicerAstroTheme::instance()->icon(page ? "link" : "download", "on-accent"));
  if (page)
    {
    // a page of the archive about the data (e.g. Subaru at CADC: the data
    // are at another archive), not the data
    this->DownloadButton->setEnabled(!product.value("access_url").toString().isEmpty());
    this->DownloadButton->setToolTip(Tr("A page of the archive about the data (not the data): it opens in the web "
                                        "browser."));
    return;
    }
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
void qSlicerAstroVOBrowserPrivate::updateSamp()
{
  qSlicerAstroVOSamp* samp = qSlicerAstroVOSamp::instance();
  const bool connected = samp->isConnected();
  const int clients = samp->clients().size();
  TabButton* sampTab = static_cast<TabButton*>(this->SampButton);
  sampTab->setBadge(connected && clients > 0 ? QString::number(clients) : QString());
  sampTab->setDot(connected ? "ok" : "subtle");
  this->SampButton->setToolTip(connected ? Tr("SAMP: connected, %1 other application(s)").arg(clients) :
                                           Tr("SAMP: not connected (TOPCAT, Aladin, DS9 and the other "
                                              "applications of the Virtual Observatory)"));
  this->SendResultsButton->setVisible(connected);
  this->SendResultsButton->setEnabled(!samp->clientsAccepting("table.load.votable").isEmpty() &&
                                      this->Results->rowCount() > 0);
  this->updateProducts();
}

//-----------------------------------------------------------------------------
QVariantMap qSlicerAstroVOBrowserPrivate::sampItem() const
{
  // a retrieved file, else the product chosen: its URL and how to send it
  QVariantMap item;
  QString url, name, contentType;
  if (this->selectedFile() > 0)
    {
    const QString path = this->Database->file(this->selectedFile()).value("absolute_path").toString();
    if (path.isEmpty() || !QFileInfo::exists(path))
      {
      return item;
      }
    url = QUrl::fromLocalFile(path).toString();
    name = QFileInfo(path).fileName();
    }
  else
    {
    const QVariantMap product = this->Database->product(this->selectedProduct());
    if (product.isEmpty() || !product.value("service_def").toString().isEmpty() ||
        !product.value("error_message").toString().isEmpty())
      {
      return item;
      }
    url = product.value("access_url").toString();
    name = ProductName(url);
    contentType = product.value("content_type").toString().toLower();
    }
  if (url.isEmpty())
    {
    return item;
    }
  const QString lower = name.toLower();
  const QString type = this->Database->result(this->CurrentResult).value("dataproduct_type").toString().toLower();
  QString mtype;
  if (contentType.contains("votable") || lower.endsWith(".vot") || lower.endsWith(".votable") ||
      lower.endsWith(".xml"))
    {
    mtype = "table.load.votable";
    }
  else if (IsFITSType(contentType) || IsFITSName(name))
    {
    mtype = type == "spectrum" ? "spectrum.load.ssa-generic" : "image.load.fits";
    }
  if (mtype.isEmpty())
    {
    return item;
    }
  item["mtype"] = mtype;
  item["url"] = url;
  item["name"] = name;
  return item;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::sendResults()
{
  // the results of the search shown, with the main ObsCore columns
  Q_Q(qSlicerAstroVOBrowser);
  struct Column
  {
    const char* Name;
    const char* Unit;
    const char* Ucd;
  };
  const Column columns[] = {
    {"obs_publisher_did", "", "meta.ref.ivoid"},
    {"obs_collection", "", "meta.id"},
    {"facility_name", "", "meta.id;instr.tel"},
    {"instrument_name", "", "meta.id;instr"},
    {"target_name", "", "meta.id;src"},
    {"dataproduct_type", "", "meta.code.class"},
    {"s_ra", "deg", "pos.eq.ra;meta.main"},
    {"s_dec", "deg", "pos.eq.dec;meta.main"},
    {"s_fov", "deg", "phys.angSize;instr.fov"},
    {"s_resolution", "arcsec", "pos.angResolution"},
    {"em_min", "m", "em.wl;stat.min"},
    {"em_max", "m", "em.wl;stat.max"},
    {"t_min", "d", "time.start;obs.exposure"},
    {"t_max", "d", "time.end;obs.exposure"},
    {"t_exptime", "s", "time.duration;obs.exposure"},
    {"access_url", "", "meta.ref.url"},
    {"access_format", "", "meta.code.mime"},
    {"access_estsize", "kbyte", "phys.size;meta.file"},
    {"service", "", "meta.id"},
  };
  // (Qt 5: no QList constructor with a size)
  QList<QVariantList> values;
  for (size_t column = 0; column < sizeof(columns) / sizeof(columns[0]); ++column)
    {
    values.append(QVariantList());
    }
  const QList<int> ids = q->resultIds();
  for (int id : ids)
    {
    const QVariantMap result = this->Database->result(id);
    for (size_t column = 0; column < sizeof(columns) / sizeof(columns[0]); ++column)
      {
      const QVariant value = result.value(columns[column].Name);
      values[column] << (value.isNull() ? QVariant() : value);
      }
    }
  QVariantList table;
  for (size_t column = 0; column < sizeof(columns) / sizeof(columns[0]); ++column)
    {
    QVariantMap entry;
    entry["name"] = columns[column].Name;
    entry["unit"] = columns[column].Unit;
    entry["ucd"] = columns[column].Ucd;
    entry["values"] = values[column];
    table << entry;
    }
  const QString name = this->SearchTitle->text().isEmpty() ? Tr("Sky search") : this->SearchTitle->text();
  qSlicerAstroVOSamp* samp = qSlicerAstroVOSamp::instance();
  if (samp->sendColumns(name, table, QString(), QString("slicerastro:search-%1").arg(this->CurrentSearch)) < 0)
    {
    this->SearchMessage->showMessage("error", samp->lastError());
    }
}

//-----------------------------------------------------------------------------
QVariantMap qSlicerAstroVOBrowserPrivate::sodaService(int result) const
{
  // the service of the product chosen; otherwise a service of the result,
  // not one of another file (ALMA lists one per file: the file is the ID of
  // its URL)
  const QVariantMap chosen = this->Database->product(this->selectedProduct());
  const QString name = ProductName(chosen.value("access_url").toString());
  const QVariantList products = this->Database->products(result);
  QVariantMap fallback;
  for (const QVariant& value : products)
    {
    const QString text = value.toMap().value("service").toString();
    if (text.isEmpty())
      {
      continue;
      }
    const QVariantMap service = QJsonDocument::fromJson(text.toUtf8()).object().toVariantMap();
    if (!service.value("standardID").toString().toLower().startsWith("ivo://ivoa.net/std/soda#sync"))
      {
      continue;
      }
    const QString accessUrl = service.value("accessURL").toString();
    if (value.toMap().value("id") == chosen.value("id") || (!name.isEmpty() && ProductName(accessUrl) == name))
      {
      return service;
      }
    if (fallback.isEmpty() && !QUrlQuery(QUrl(accessUrl)).hasQueryItem("ID"))
      {
      fallback = service;
      }
    }
  return fallback;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::updateCutout()
{
  const QVariantMap service = this->sodaService(this->CurrentResult);
  const QVariantMap result = this->Database->result(this->CurrentResult);
  const bool staged = this->isStaged(result);
  const bool survey = this->isSurvey(result);
  // a cut of the data: not shown for their previews, thumbnails, pages
  const QVariantMap chosen = this->Database->product(this->selectedProduct());
  const bool data = chosen.isEmpty() || IsCutoutData(chosen);
  this->CutoutFrame->setVisible(survey || ((!service.isEmpty() || staged) && data));
  if (!this->CutoutFrame->isVisibleTo(this->Details))
    {
    return;
    }
  // (a survey image: no spectral range)
  const bool surveyImage = survey && result.value("access_format").toString() == "application/x-hips";
  const QString file = chosen.isEmpty() || survey ? QString() : ProductName(chosen.value("access_url").toString());
  this->CutoutNote->setText(
    surveyImage ? Tr("An image of the survey is cut for the region (a circle around a position), at the pixel of the "
                     "survey (at most 2048 pixels a side), by the hips2fits service of the CDS.") :
    survey ? Tr("The survey is cut for the region: only the part in a circle around a position (and in a spectral "
                "range) is downloaded.") :
    file.isEmpty() ? Tr("The archive cuts the data on its server (its cutout service, IVOA SODA): only the part in "
                        "a circle around a position (and in a spectral range) is downloaded, much smaller than the "
                        "whole data.") :
                     Tr("The archive cuts %1 on its server (its cutout service, IVOA SODA): only the part in a "
                        "circle around a position (and in a spectral range) is downloaded, much smaller than the "
                        "whole data.").arg(file));
  this->CutoutButton->setEnabled(!staged || !this->accountParameters(result.value("service_id").toInt()).isEmpty());
  const QVariantMap search = this->Database->search(result.value("search_id").toInt());
  QVariantMap circle;
  QVariantMap band;
  if (staged || survey)
    {
    // the cutout service of the archive (POS, BAND)
    circle.insert("name", "CIRCLE");
    if (!surveyImage)
      {
      band.insert("name", "BAND");
      }
    }
  const QVariantList parameters = service.value("parameters").toList();
  if (!service.isEmpty() && parameters.isEmpty())
    {
    // a descriptor without its input parameters (ALMA): those of SODA
    circle.insert("name", "CIRCLE");
    band.insert("name", "BAND");
    }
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
  // the retrieved files are rows of the products (a green check)
  this->fillProducts();
  this->updateProductProgress();
  this->updateProducts();
  this->updateCutout();
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVOBrowserPrivate::isStaged(const QVariantMap& result) const
{
  if (result.isEmpty())
    {
    return false;
    }
  return this->Database->serviceAccount(result.value("service_id").toInt()).value("kind").toString() == "casda";
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVOBrowserPrivate::isSurvey(const QVariantMap& result) const
{
  if (result.isEmpty())
    {
    return false;
    }
  // survey cubes (HiPS3D) and survey images (HiPS): cutouts of the region
  return this->Database->service(result.value("service_id").toInt()).value("mode").toString() == "hips";
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVOBrowserPrivate::accountKey(int serviceId) const
{
  return QString("SlicerAstro/VOAccounts/%1").arg(QUrl(this->Database->service(serviceId).value("url").toString()).host());
}

//-----------------------------------------------------------------------------
QVariantMap qSlicerAstroVOBrowserPrivate::accountParameters(int serviceId) const
{
  Q_Q(const qSlicerAstroVOBrowser);
  QVariantMap parameters;
  const QString user = q->accountUser(serviceId);
  if (!user.isEmpty())
    {
    parameters.insert("username", user);
    if (this->SessionPasswords.contains(serviceId))
      {
      parameters.insert("password", this->SessionPasswords.value(serviceId));
      }
    }
  return parameters;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::updateAccount(const QVariantMap& result)
{
  const int serviceId = result.value("service_id").toInt();
  const QVariantMap account = this->Database->serviceAccount(serviceId);
  this->AccountFrame->setVisible(!account.isEmpty());
  if (account.isEmpty())
    {
    return;
    }
  const QString user = this->accountParameters(serviceId).value("username").toString();
  const QString title = account.value("title", Tr("account")).toString().toHtmlEscaped();
  const QString archive = result.value("service").toString().toHtmlEscaped();
  if (user.isEmpty())
    {
    QString text = Tr("The data of %1 need a <b>%2</b>.").arg(archive, title);
    if (!account.value("signup").toString().isEmpty())
      {
      text += " " + Tr("<a href=\"%1\">Create one</a> (free).").arg(account.value("signup").toString().toHtmlEscaped());
      }
    this->AccountLabel->setText(text);
    }
  else
    {
    this->AccountLabel->setText(Tr("%1: signed in as <b>%2</b>.").arg(title, user.toHtmlEscaped()));
    }
  this->SignInButton->setVisible(user.isEmpty() && !this->SignInForm->isVisibleTo(this->AccountFrame));
  this->SignOutButton->setVisible(!user.isEmpty());
  if (!user.isEmpty() && this->SignInService == serviceId)
    {
    this->SignInForm->setVisible(false);
    this->SignInService = -1;
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::openJob(int job)
{
  Q_Q(qSlicerAstroVOBrowser);
  const int result = this->JobResults.value(job, -1);
  if (result <= 0 || this->Database->result(result).isEmpty())
    {
    return;
    }
  this->ResultsTab->click();
  if (result != this->CurrentResult)
    {
    q->showResult(result);
    }
  // its row in the products: the file it retrieved, the product it downloads
  // or the cutout it makes
  int product = -1;
  for (auto entry = this->ProductJobs.constBegin(); entry != this->ProductJobs.constEnd(); ++entry)
    {
    if (entry.value() == job)
      {
      product = entry.key();
      }
    }
  const int file = this->JobFiles.value(job, -1);
  for (int row = 0; row < this->ProductsTable->count(); ++row)
    {
    QListWidgetItem* item = this->ProductsTable->item(row);
    const int pending = item->data(PendingRole).toInt();
    if ((file > 0 && item->data(FileRole).toInt() == file) ||
        (file <= 0 && product > 0 && item->data(Qt::UserRole).toInt() == product) ||
        (pending > 0 && this->PendingCutouts.value(pending).Job == job))
      {
      this->ProductsTable->setCurrentRow(row);
      this->ProductsTable->scrollToItem(item);
      break;
      }
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::showProductsFailure(const QVariantMap& result)
{
  // the products could not be read: no data to download (the picture, when
  // it is the sky at the position, is not the data)
  const QString archive = this->Database->service(result.value("service_id").toInt()).value("name").toString();
  QString text = Tr("No data to download: %1 does not give the products of this result now. %2")
                   .arg(archive.isEmpty() ? Tr("the archive") : archive, result.value("products_message").toString());
  if (result.value("thumbnail_kind").toString() == "sky")
    {
    text += " " + Tr("The picture is the sky at the position (DSS2), not the data.");
    }
  this->DetailsMessage->showMessage("warning", text);
  this->DetailsMessage->addAction("products-retry", Tr("Try again"), true)
    ->setToolTip(Tr("Ask the archive again for the data at this position."));
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::requestProducts(int result)
{
  this->ProductsRequested.insert(result);
  QVariantMap parameters = this->accountParameters(this->Database->result(result).value("service_id").toInt());
  parameters.insert("result", result);
  parameters.insert("timeout", 60);
  const QVariantMap row = this->Database->result(result);
  const QString name = row.value("obs_collection").toString().isEmpty() ? row.value("service").toString() :
                                                                           row.value("obs_collection").toString();
  this->track(this->Jobs->submit(
    "datalink", Tr("Products of %1").arg(name), parameters,
    [this, result](const QVariantMap&) { this->Database->notifyProductsChanged(result); },
    [this, result](const QString&, const QString&)
    {
      this->ProductsRequested.remove(result);
      this->Database->notifyProductsChanged(result);
    }), result);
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
  // a package without the extension
  if (!IsFITSName(path) && !IsImageName(path) && !IsPackageName(path))
    {
    const QString extension = PackageExtension(path, download.value("contentType").toString());
    const QString renamed = extension.isEmpty() ? QString() : UniquePath(path + extension);
    if (!renamed.isEmpty() && QFile::rename(path, renamed))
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
  if (fileId > 0 && this->FinishingJob > 0)
    {
    this->JobFiles.insert(this->FinishingJob, fileId);
    }
  // the VO folder within its maximum size (not the data of the scene, not this file)
  QStringList kept = this->keptFiles();
  kept << path;
  this->Database->trimFiles(static_cast<qint64>(qSlicerAstroSettingsPage::voMaximumGigabytes() * 1.e9), kept);
  if (import && fileId > 0)
    {
    if (IsFITSName(path) || IsImageName(path) || IsPackageName(path))
      {
      q->importFile(fileId);
      }
    else if (resultId == this->CurrentResult)
      {
      this->DetailsMessage->showMessage("info", Tr("%1 is not data SlicerAstro can show: it stays in the VO folder.")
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
  this->SearchMessage->addAction("install", Tr("Install"), true)
    ->setToolTip(Tr("Download the packages and install them in the Python of this application."));
  QObject::connect(this->SearchMessage, &qSlicerAstroMessageWidget::actionTriggered, q,
                   [this](const QString& name)
    {
    if (name != "install")
      {
      return;
      }
    // pip in its own process (PythonSlicer): the application stays responsive
    this->SearchMessage->showMessage("info", Tr("Installing the Python packages (pyvo, astropy)… The application "
                                                "can be used meanwhile."));
    QProcess* pip = new QProcess(this->SearchMessage);
    QObject::connect(pip, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this->SearchMessage,
                     [this, pip](int code, QProcess::ExitStatus status)
      {
      if (status == QProcess::NormalExit && code == 0)
        {
        this->SearchMessage->showMessage("success", Tr("pyvo and astropy are installed: search again."));
        this->Jobs->restartWorkers();
        }
      else
        {
        const QString output = QString::fromUtf8(pip->readAllStandardError()).trimmed().section('\n', -3);
        this->SearchMessage->showMessage("error", Tr("The installation failed: %1").arg(output));
        }
      pip->deleteLater();
      });
    pip->start(this->Jobs->pythonExecutable(), QStringList() << "-m" << "pip" << "install" << "pyvo>=1.6" << "astropy>=7");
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
  d->Jobs->setMaximumWorkers(qSlicerAstroSettingsPage::voWorkers());
  if (directory.isEmpty())
    {
    d->SettingsDirectory = QDir(qSlicerAstroSettingsPage::voDirectory()).absolutePath();
    }
  const bool opened = d->Database->open(directory.isEmpty() ? d->SettingsDirectory : directory);
  d->CurrentResult = -1;
  d->CurrentSearch = -1;
  d->PendingQueries.clear();
  d->SearchJobs.clear();
  d->ProductsRequested.clear();
  d->Results->Requested.clear();
  d->Searches->refresh(d->Database);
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
  // the results of the search, not the archives
  d->showTab(0);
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
  d->Searches->refresh(d->Database);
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
  if (row >= 0 && d->ResultsList->currentIndex().row() != row)
    {
    const QSignalBlocker blocker(d->ResultsList->selectionModel());
    d->ResultsList->setCurrentIndex(d->Results->index(row, 0));
    }
  d->updateDetails();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowser::showResult(int id)
{
  Q_D(qSlicerAstroVOBrowser);
  const QVariantMap result = d->Database->result(id);
  if (result.isEmpty())
    {
    return;
    }
  const int search = result.value("search_id").toInt();
  if (search > 0 && search != d->CurrentSearch)
    {
    this->showSearch(search);
    }
  if (d->ResultsTimer->isActive())
    {
    d->ResultsTimer->stop();
    d->refreshResults();
    }
  while (d->Results->canFetchMore() && d->Results->rowOfResult(id) < 0)
    {
    d->Results->fetchMore();
    }
  this->selectResult(id);
  const int row = d->Results->rowOfResult(id);
  if (row >= 0)
    {
    d->ResultsList->scrollTo(d->Results->index(row, 0));
    d->ResultsCards->scrollTo(d->Results->index(row, 0));
    }
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOBrowser::resultOfJob(int jobId) const
{
  Q_D(const qSlicerAstroVOBrowser);
  return d->JobResults.value(jobId, -1);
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
  const int job = d->track(d->Jobs->download(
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
    }), resultId);
  if (job > 0)
    {
    // its progress on its card
    d->ProductJobs.insert(productId, job);
    d->updateProductProgress();
    }
  return job;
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
  // its row in the products at once (key: set once the job is submitted)
  std::shared_ptr<int> pending = std::make_shared<int>(-1);
  const int job = d->track(d->Jobs->submit(
    "cutout", tr("Cutout of %1").arg(name), parameters,
    [this, d, resultId, productId, import, name, base, pending](const QVariantMap& answer)
    {
      const QString cutout = QString::fromUtf8(
        QJsonDocument(QJsonObject::fromVariantMap(answer.value("cutout").toMap())).toJson(QJsonDocument::Compact));
      const QString folder = QDir(d->Database->dataDirectory())
                               .absoluteFilePath(SafeName(d->Database->result(resultId).value("service").toString()) +
                                                 "/cutouts");
      const QString path = UniquePath(QDir(folder).absoluteFilePath(base + "-cutout.fits"));
      const int download = d->track(d->Jobs->download(
        QUrl(answer.value("url").toString()), path, tr("Download the cutout of %1").arg(name),
        [d, resultId, productId, import, cutout, pending](const QVariantMap& download)
        {
          d->removePendingCutout(*pending);
          d->downloadFinished(resultId, productId, download, cutout, import);
        },
        [d, resultId, pending](const QString& message, const QString& kind)
        {
          d->removePendingCutout(*pending);
          if (resultId == d->CurrentResult && kind != "cancelled")
            {
            d->DetailsMessage->showMessage("error", message);
            }
        }), resultId);
      d->setPendingCutoutJob(*pending, download);
      Q_UNUSED(this);
    },
    [d, resultId, pending](const QString& message, const QString& kind)
    {
      d->removePendingCutout(*pending);
      if (resultId == d->CurrentResult && kind != "cancelled")
        {
        d->DetailsMessage->showMessage("error", message);
        }
    }), resultId);
  *pending = d->addPendingCutout(resultId, job, base + "-cutout.fits");
  return job;
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOBrowser::downloadStaged(int resultId, double ra, double dec, double radius, double emMinimum,
                                          double emMaximum, bool import)
{
  Q_D(qSlicerAstroVOBrowser);
  const QVariantMap result = d->Database->result(resultId);
  if (result.isEmpty())
    {
    return -1;
    }
  QVariantMap parameters = d->accountParameters(result.value("service_id").toInt());
  parameters.insert("result", resultId);
  parameters.insert("timeout", 1800);
  if (radius > 0.)
    {
    parameters.insert("circle", QVariantList() << ra << dec << radius);
    }
  if (emMinimum > 0. && emMaximum > 0.)
    {
    parameters.insert("band", QVariantList() << std::min(emMinimum, emMaximum) << std::max(emMinimum, emMaximum));
    }
  const bool cutout = parameters.contains("circle") || parameters.contains("band");
  const QString name = result.value("obs_collection").toString().isEmpty() ? result.value("service").toString() :
                                                                               result.value("obs_collection").toString();
  return d->track(d->Jobs->submit(
    "stage", cutout ? tr("Prepare a cutout of %1").arg(name) : tr("Prepare %1").arg(name), parameters,
    [this, d, resultId, import, cutout](const QVariantMap& answer)
    {
      const QString cut = cutout ? QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(
                                     answer.value("cutout").toMap())).toJson(QJsonDocument::Compact)) : QString();
      const QString folder = QDir(d->Database->dataDirectory())
                               .absoluteFilePath(SafeName(d->Database->result(resultId).value("service").toString()) +
                                                 (cutout ? "/cutouts" : ""));
      const QStringList urls = answer.value("urls").toStringList();
      for (const QString& url : urls)
        {
        QString name = SafeName(QFileInfo(QUrl(url).path()).fileName());
        if (name.isEmpty())
          {
          name = QString("result-%1.fits").arg(resultId);
          }
        d->track(d->Jobs->download(
          QUrl(url), UniquePath(QDir(folder).absoluteFilePath(name)), tr("Download %1").arg(name),
          [d, resultId, import, cut](const QVariantMap& download)
          {
            d->downloadFinished(resultId, -1, download, cut, import);
          },
          [d, resultId](const QString& message, const QString& kind)
          {
            if (resultId == d->CurrentResult && kind != "cancelled")
              {
              d->DetailsMessage->showMessage("error", message);
              }
          }), resultId);
        }
      Q_UNUSED(this);
    },
    [d, resultId](const QString& message, const QString& kind)
    {
      if (resultId == d->CurrentResult && kind != "cancelled")
        {
        d->DetailsMessage->showMessage(kind == "account" ? "warning" : "error", message);
        }
    }), resultId);
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOBrowser::downloadSurveyCutout(int resultId, double ra, double dec, double radius,
                                                double emMinimum, double emMaximum, bool import)
{
  Q_D(qSlicerAstroVOBrowser);
  const QVariantMap result = d->Database->result(resultId);
  if (result.isEmpty())
    {
    return -1;
    }
  const QString name = result.value("obs_collection").toString().isEmpty() ? result.value("obs_id").toString() :
                                                                               result.value("obs_collection").toString();
  const QString folder = QDir(d->Database->dataDirectory())
                           .absoluteFilePath(SafeName(result.value("service").toString()) + "/cutouts");
  // the identifier without its authority and type (CDS/C/HI4PI/NHI: HI4PI-NHI)
  QString base = SafeName(result.value("obs_id").toString().section('/', 2).replace('/', '-'));
  if (base.isEmpty())
    {
    base = SafeName(name);
    }
  QVariantMap parameters;
  parameters.insert("result", resultId);
  parameters.insert("circle", QVariantList() << ra << dec << radius);
  if (emMinimum > 0. && emMaximum > 0.)
    {
    parameters.insert("band", QVariantList() << std::min(emMinimum, emMaximum) << std::max(emMinimum, emMaximum));
    }
  const QString path = UniquePath(QDir(folder).absoluteFilePath(base + "-cutout.fits"));
  parameters.insert("path", path);
  // its row in the products at once (key: set once the job is submitted)
  std::shared_ptr<int> pending = std::make_shared<int>(-1);
  const int job = d->track(d->Jobs->submit(
    "survey", tr("Cutout of %1").arg(name), parameters,
    [d, resultId, import, pending](const QVariantMap& answer)
    {
      d->removePendingCutout(*pending);
      const QString cutout = QString::fromUtf8(
        QJsonDocument(QJsonObject::fromVariantMap(answer.value("cutout").toMap())).toJson(QJsonDocument::Compact));
      d->downloadFinished(resultId, -1, answer, cutout, import);
    },
    [d, resultId, pending](const QString& message, const QString& kind)
    {
      d->removePendingCutout(*pending);
      if (resultId == d->CurrentResult && kind != "cancelled")
        {
        d->DetailsMessage->showMessage(kind == "input" || kind == "not-found" ? "warning" : "error", message);
        }
    }), resultId);
  *pending = d->addPendingCutout(resultId, job, QFileInfo(path).fileName());
  return job;
}

//-----------------------------------------------------------------------------
int qSlicerAstroVOBrowser::signIn(int serviceId, const QString& username, const QString& password, bool remember)
{
  Q_D(qSlicerAstroVOBrowser);
  QVariantMap parameters;
  parameters.insert("service", serviceId);
  parameters.insert("username", username.trimmed());
  parameters.insert("password", password);
  parameters.insert("remember", remember);
  const QString user = username.trimmed();
  return d->Jobs->submit(
    "login", tr("Sign in to %1").arg(d->Database->service(serviceId).value("name").toString()), parameters,
    [this, d, serviceId, user, password](const QVariantMap& answer)
    {
      d->Users.insert(serviceId, user);
      if (KeepChoices())
        {
        QSettings().setValue(d->accountKey(serviceId), user);
        }
      // not in the keyring (not wanted, or no keyring): for this session only
      if (answer.value("remembered").toBool())
        {
        d->SessionPasswords.remove(serviceId);
        }
      else
        {
        d->SessionPasswords.insert(serviceId, password);
        }
      const QVariantMap result = d->Database->result(d->CurrentResult);
      if (result.value("service_id").toInt() == serviceId)
        {
        d->Database->resetProducts(d->CurrentResult);
        d->ProductsRequested.remove(d->CurrentResult);
        d->updateDetails();
        }
      emit this->signedIn(serviceId, true, QString());
    },
    [this, serviceId](const QString& message, const QString&)
    {
      emit this->signedIn(serviceId, false, message);
    });
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowser::signOut(int serviceId)
{
  Q_D(qSlicerAstroVOBrowser);
  const QString user = this->accountUser(serviceId);
  if (!user.isEmpty())
    {
    QVariantMap parameters;
    parameters.insert("service", serviceId);
    parameters.insert("username", user);
    d->Jobs->submit("logout", tr("Sign out of %1").arg(d->Database->service(serviceId).value("name").toString()),
                    parameters);
    }
  d->Users.remove(serviceId);
  d->SessionPasswords.remove(serviceId);
  if (KeepChoices())
    {
    QSettings().remove(d->accountKey(serviceId));
    }
  d->Users.insert(serviceId, QString());
  d->updateDetails();
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVOBrowser::accountUser(int serviceId) const
{
  Q_D(const qSlicerAstroVOBrowser);
  if (d->Users.contains(serviceId))
    {
    return d->Users.value(serviceId);
    }
  return KeepChoices() ? QSettings().value(d->accountKey(serviceId)).toString() : QString();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowser::showSignIn(int serviceId)
{
  Q_D(qSlicerAstroVOBrowser);
  // the form in the account card of the details (no dialog)
  d->SignInService = serviceId;
  d->SignInMessage->clearMessage();
  d->SignInOk->setEnabled(true);
  d->SignInUser->setText(this->accountUser(serviceId));
  d->SignInPassword->clear();
  d->SignInForm->setVisible(true);
  d->SignInButton->setVisible(false);
  d->AccountFrame->setVisible(true);
  if (d->SignInUser->text().isEmpty())
    {
    d->SignInUser->setFocus();
    }
  else
    {
    d->SignInPassword->setFocus();
    }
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
  if (IsPackageName(path))
    {
    // a tar package or a compressed file: unpacked, then its files imported
    d->unpackAndImport(fileId);
    return ids;
    }
  const bool image = IsImageName(path);
  if (!IsFITSName(path) && !image)
    {
    d->DetailsMessage->showMessage("info", tr("%1 is not data SlicerAstro can show: it stays in the VO folder.")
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
  // the name of the file without its extension (not cut at its first dot:
  // ALMA names its files member.uid___A001_....spw16.cube.I.pbcor.fits)
  QString name = QFileInfo(path).fileName();
  const QStringList extensions = {".fits.gz", ".fit.gz", ".fts.gz", ".fits.fz", ".fits.z", ".fits", ".fit", ".fts",
                                   ".fz", ".png", ".jpg", ".jpeg", ".gif", ".tif", ".tiff", ".bmp"};
  for (const QString& extension : extensions)
    {
    if (name.toLower().endsWith(extension))
      {
      name.chop(extension.size());
      break;
      }
    }
  if (name.startsWith("member."))
    {
    name.remove(0, 7);
    }
  properties.insert("name", name);
  vtkNew<vtkCollection> loaded;
  // (a picture, preview of the archive: an AstroVolume too, its 2D FITS image)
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
  if (image && !ids.isEmpty() && app->applicationLogic() && app->applicationLogic()->GetSelectionNode())
    {
    // the picture in the views
    app->applicationLogic()->GetSelectionNode()->SetActiveVolumeID(ids.first().toUtf8().constData());
    app->applicationLogic()->PropagateVolumeSelection(0);
    }
  d->Database->setFileUsed(fileId);
  emit this->fileImported(fileId, ids);
  return ids;
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowserPrivate::unpackAndImport(int fileId)
{
  Q_Q(qSlicerAstroVOBrowser);
  const QVariantMap file = this->Database->file(fileId);
  const QString path = file.value("absolute_path").toString();
  QVariantMap parameters;
  parameters.insert("path", path);
  this->track(this->Jobs->submit(
    "unpack", Tr("Unpack %1").arg(QFileInfo(path).fileName()), parameters,
    [this, file](const QVariantMap& answer)
    {
      Q_Q(qSlicerAstroVOBrowser);
      const int resultId = file.value("result_id").toInt();
      const QStringList paths = answer.value("files").toStringList();
      // the data of the result are imported, the other files stay in the
      // VO folder (Retrieved): the FITS files that best match the result
      // (ALMA: its source and spectral window, corrected for the primary
      // beam, not a calibrator), else the largest
      const QString identifier = this->Database->result(resultId).value("obs_id").toString().toLower();
      const QRegularExpressionMatch window = QRegularExpression("\\.spw\\.?(\\d+)").match(identifier);
      const QRegularExpressionMatch source = QRegularExpression("\\.source\\.([^.]+)").match(identifier);
      QHash<QString, int> ranks;
      int best = INT_MIN;
      QString largest;
      qint64 largestSize = -1;
      for (const QString& unpacked : paths)
        {
        if (!IsFITSName(unpacked))
          {
          continue;
          }
        const QString name = QFileInfo(unpacked).fileName().toLower();
        int rank = 0;
        rank += name.contains(".pbcor.") ? 2 : 0;
        rank += name.contains(".cube.") ? 2 : 0;
        rank -= name.contains(".pb.") ? 3 : 0;
        rank -= QRegularExpression("_(bp|ph|chk|flux|pol|amp|check)[._]").match(name).hasMatch() ? 3 : 0;
        rank += window.hasMatch() && name.contains(QString("spw%1.").arg(window.captured(1))) ? 3 : 0;
        rank += source.hasMatch() && name.contains(source.captured(1)) ? 3 : 0;
        ranks.insert(unpacked, rank);
        best = std::max(best, rank);
        if (QFileInfo(unpacked).size() > largestSize)
          {
          largestSize = QFileInfo(unpacked).size();
          largest = unpacked;
          }
        }
      const bool ranked = best > 0;
      // the files the user can import (FITS, pictures), the data of the
      // result ticked: the user chooses on a page
      QHash<QString, int> fileIds;
      QStringList candidates;
      QStringList chosen;
      for (const QString& unpacked : paths)
        {
        // each file of the package retrieved with the provenance of the package
        QVariantMap entry;
        entry.insert("result_id", resultId);
        entry.insert("path", unpacked);
        entry.insert("url", file.value("url"));
        entry.insert("size", QFileInfo(unpacked).size());
        entry.insert("did", file.value("did"));
        entry.insert("service", file.value("service"));
        entry.insert("collection", file.value("collection"));
        const int id = this->Database->addFile(entry);
        if (id <= 0 || (!IsFITSName(unpacked) && !IsImageName(unpacked)))
          {
          continue;
          }
        fileIds.insert(QFileInfo(unpacked).absoluteFilePath(), id);
        candidates << unpacked;
        if (IsFITSName(unpacked) && (ranked ? ranks.value(unpacked, INT_MIN) == best : unpacked == largest))
          {
          chosen << unpacked;
          }
        }
      const QString package = QFileInfo(file.value("absolute_path").toString()).fileName();
      this->updateFiles();
      if (candidates.isEmpty())
        {
        if (resultId == this->CurrentResult)
          {
          this->DetailsMessage->showMessage("info", Tr("%1: %2 files in Retrieved, none SlicerAstro can import.")
                                                      .arg(package).arg(paths.size()));
          }
        return;
        }
      if (resultId == this->CurrentResult)
        {
        this->DetailsMessage->showMessage("info", Tr("%1: %2 files in Retrieved; choose those to import.")
                                                    .arg(package).arg(paths.size()));
        }
      qSlicerAstroPackagePage* page = qSlicerAstroPackagePage::showPackage(
        QStringList() << file.value("absolute_path").toString(), paths, chosen, q);
      if (!page)
        {
        return;
        }
      page->setLoadsFiles(false);
      QObject::connect(page, &qSlicerAstroPackagePage::filesChosen, q,
                       [this, fileIds, package, resultId](const QStringList& files)
        {
        Q_Q(qSlicerAstroVOBrowser);
        int imported = 0;
        for (const QString& path : files)
          {
          const int id = fileIds.value(QFileInfo(path).absoluteFilePath(), -1);
          if (id > 0 && !q->importFile(id).isEmpty())
            {
            imported++;
            }
          }
        if (resultId == this->CurrentResult)
          {
          this->DetailsMessage->showMessage(imported > 0 ? "success" : "warning",
                                            Tr("%1: %2 of %3 files imported.").arg(package).arg(imported)
                                              .arg(files.size()));
          }
        });
    },
    [this, file](const QString& message, const QString& kind)
    {
      if (file.value("result_id").toInt() == this->CurrentResult && kind != "cancelled")
        {
        this->DetailsMessage->showMessage("error", message);
        }
    }), file.value("result_id").toInt());
  Q_UNUSED(q);
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowser::setResultsView(const QString& view)
{
  Q_D(qSlicerAstroVOBrowser);
  const bool cards = view == "cards";
  d->ResultsStack->setCurrentWidget(cards ? static_cast<QWidget*>(d->ResultsCards) : d->ResultsListPage);
  d->ListButton->setChecked(!cards);
  d->CardsButton->setChecked(cards);
}

//-----------------------------------------------------------------------------
QString qSlicerAstroVOBrowser::resultsView() const
{
  Q_D(const qSlicerAstroVOBrowser);
  return d->ResultsStack->currentWidget() == d->ResultsCards ? QString("cards") : QString("list");
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowser::showBrowser()
{
  Q_D(qSlicerAstroVOBrowser);
  // the VO folder of the settings changed (not a folder opened by a script)
  if (!d->Database->isOpen() ||
      QDir(qSlicerAstroSettingsPage::voDirectory()).absolutePath() != d->SettingsDirectory)
    {
    this->openDatabase();
    }
  d->Jobs->setMaximumWorkers(qSlicerAstroSettingsPage::voWorkers());
  if (d->OverlayTarget)
    {
    // a page of another widget: its owner shows it (once)
    if (!this->isVisible())
      {
      emit this->showRequested();
      }
    this->setGeometry(d->OverlayTarget->rect());
    this->show();
    this->raise();
    d->TargetEdit->setFocus();
    return;
    }
  this->show();
  this->raise();
  this->activateWindow();
  d->TargetEdit->setFocus();
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowser::setOverlayTarget(QWidget* target)
{
  Q_D(qSlicerAstroVOBrowser);
  if (d->OverlayTarget == target)
    {
    return;
    }
  if (d->OverlayTarget)
    {
    d->OverlayTarget->removeEventFilter(this);
    }
  d->OverlayTarget = target;
  if (target)
    {
    // a child over the target, opaque in the background colour of the theme
    this->setParent(target, Qt::Widget);
    this->setMinimumSize(0, 0);
    this->setAutoFillBackground(true);
    QPalette palette = this->palette();
    palette.setColor(QPalette::Window, qSlicerAstroTheme::instance()->color("bg"));
    this->setPalette(palette);
    target->installEventFilter(this);
    this->setGeometry(target->rect());
    this->setVisible(false);
    }
  else
    {
    // a window of its own again (hidden)
    this->setParent(nullptr, Qt::Window);
    this->setMinimumSize(900, 560);
    this->setAutoFillBackground(false);
    this->setVisible(false);
    }
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowser::showArchives(bool show)
{
  Q_D(qSlicerAstroVOBrowser);
  d->showTab(show ? 2 : 0);
}

//-----------------------------------------------------------------------------
qSlicerAstroVOServicesPage* qSlicerAstroVOBrowser::servicesPage() const
{
  Q_D(const qSlicerAstroVOBrowser);
  return d->ServicesPage;
}

//-----------------------------------------------------------------------------
QWidget* qSlicerAstroVOBrowser::overlayTarget() const
{
  Q_D(const qSlicerAstroVOBrowser);
  return d->OverlayTarget;
}

//-----------------------------------------------------------------------------
bool qSlicerAstroVOBrowser::eventFilter(QObject* watched, QEvent* event)
{
  Q_D(qSlicerAstroVOBrowser);
  if (watched == d->OverlayTarget && event->type() == QEvent::Resize)
    {
    this->setGeometry(d->OverlayTarget->rect());
    }
  return this->QWidget::eventFilter(watched, event);
}

//-----------------------------------------------------------------------------
void qSlicerAstroVOBrowser::closeEvent(QCloseEvent* event)
{
  Q_D(qSlicerAstroVOBrowser);
  // hidden: the jobs go on (the geometry of the window, not of a page)
  if (KeepChoices() && !d->OverlayTarget)
    {
    QSettings().setValue(GeometryKey, this->saveGeometry());
    }
  event->accept();
}
