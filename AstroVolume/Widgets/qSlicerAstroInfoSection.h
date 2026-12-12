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

#ifndef __qSlicerAstroInfoSection_h
#define __qSlicerAstroInfoSection_h

// Qt includes
#include <QScopedPointer>
#include <QStringList>
#include <QWidget>

// CTK includes
#include <ctkVTKObject.h>

#include "qSlicerAstroVolumeModuleWidgetsExport.h"

class qSlicerAstroInfoSectionPrivate;
class vtkMRMLNode;
class vtkObject;

/// \ingroup SlicerAstro_QtModules_AstroVolume_Widgets
/// Information about an astronomical volume, a reusable section
/// (AstroVolume panel, Workbench): facts (object, telescope, dimensions,
/// unit, beam, channel width, noise, spectral axis, file), coordinate
/// conventions of the readouts (right ascension in hours or degrees, radio
/// or optical velocities), the beam (estimate from the noise, edit, apply)
/// and the FITS header (searchable).
class Q_SLICERASTRO_QTMODULES_ASTROVOLUME_WIDGETS_EXPORT qSlicerAstroInfoSection : public QWidget
{
  Q_OBJECT
  QVTK_OBJECT

public:
  explicit qSlicerAstroInfoSection(QWidget* parent = nullptr);
  ~qSlicerAstroInfoSection() override;

  /// Text of a fact ("Object", "Telescope", "Dimensions", "Unit", "Beam",
  /// "Channel width", "Noise (σ)", "Spectral axis", "File")
  Q_INVOKABLE QString fact(const QString& name) const;
  /// Text of the beam state (estimated, applied, missing)
  Q_INVOKABLE QString beamStatus() const;
  /// Number of FITS keywords shown in the header table
  Q_INVOKABLE int keywordRowCount() const;
  /// The file of the data, and its HDU (0: the first image HDU with data)
  Q_INVOKABLE QString fileName() const;
  Q_INVOKABLE int hduNumber() const;
  /// The image extensions of the file listed in the Extension row
  Q_INVOKABLE QStringList extensionNames() const;
  /// Rest wavelength (vacuum, m) of the line chosen in the Line row
  Q_INVOKABLE double selectedLineWavelength() const;
  /// Rest frequency (Hz) chosen in the Rest frequency row
  Q_INVOKABLE double selectedRestFrequency() const;


public slots:
  /// The volume described (nullptr: none)
  void setVolumeNode(vtkMRMLNode* node);
  /// Estimate the beam from the noise into the fields (not applied)
  bool estimateBeam();
  /// Apply the beam of the fields (arc seconds, degrees) to the data
  bool applyBeam();
  /// Show only the keywords (or values) containing the text
  void setKeywordFilter(const QString& text);
  /// Show or hide the FITS header table
  void setHeaderVisible(bool visible);
  /// Updates the widgets from the volume
  void updateFromVolume();
  /// Data in wavelengths: sets the chosen line (the spectral axis becomes an
  /// optical velocity); false if not applied
  bool applyLine();
  /// Data with a frequency axis: sets the chosen rest frequency (the
  /// velocities are computed again); false if not applied
  bool applyRestFrequency();
  /// The data of another image extension of the file: loaded as a new
  /// dataset (or the dataset already loaded), made active; returns it
  vtkMRMLNode* loadExtension(int hdu);

signals:
  /// The coordinates shown changed: a display option of the coordinates
  /// (sky frame, format, spectral axis or frame), or the spectral axis of
  /// the data (e.g. a line set: wavelengths to velocities)
  void spectralAxisChanged();

protected slots:
  void onSkyFrameChanged(int index);
  void onCoordinateFormatChanged(int index);
  void onSpectralAxisChanged(int index);
  void onSpectralFrameChanged(int index);
  void onRestFrequencyChanged(int index);
  void onBeamEdited();
  void onExtensionActivated(int index);
  void onLineChanged(int index);
  /// The file icon of "As in the file" (theme colours)
  void updateCoordinateIcons();

protected:
  void fillKeywords();
  void updateExtensions();
  /// Chooses the line most likely in the wavelengths of the data
  void preselectLine();
  /// Shows the rest frequency of the data in the Rest frequency row
  void preselectRestFrequency();
  /// The display options of the coordinates in the rows (common to all the
  /// volumes; the choices not possible for the volume disabled, with why)
  void updateCoordinateOptions();
  /// The centre of the data with the display options of the coordinates
  void updateCoordinatePreview();
  /// The loaded dataset of an HDU of a file (whole data), or nullptr
  vtkMRMLNode* loadedData(const QString& file, int hdu) const;
  /// Makes a dataset the active volume
  void activate(vtkMRMLNode* node);

  QScopedPointer<qSlicerAstroInfoSectionPrivate> d_ptr;

private:
  Q_DECLARE_PRIVATE(qSlicerAstroInfoSection);
  Q_DISABLE_COPY(qSlicerAstroInfoSection);
};

#endif
