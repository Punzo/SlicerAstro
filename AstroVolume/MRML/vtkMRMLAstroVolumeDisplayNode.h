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

#ifndef __vtkMRMLAstroVolumeDisplayNode_h
#define __vtkMRMLAstroVolumeDisplayNode_h

// MRML includes
#include "vtkMRMLScalarVolumeDisplayNode.h"

#include <vtkSlicerAstroVolumeModuleMRMLExport.h>

// VTK includes
#include <vtkStringArray.h>
#include <vtkDoubleArray.h>

// WCS includes
#include "wcslib.h"

class vtkAlgorithmOutput;
class vtkImageData;
class vtkMRMLUnitNode;

/// \brief MRML node for representing a volume display attributes.
///
/// vtkMRMLAstroVolumeDisplayNode nodes describe how volume is displayed.
/// \ingroup SlicerAstro_QtModules_AstroVolumeNode
class VTK_MRML_ASTRO_EXPORT vtkMRMLAstroVolumeDisplayNode : public vtkMRMLScalarVolumeDisplayNode
{
  public:
  static vtkMRMLAstroVolumeDisplayNode *New();
  vtkTypeMacro(vtkMRMLAstroVolumeDisplayNode,vtkMRMLScalarVolumeDisplayNode);
  void PrintSelf(ostream& os, vtkIndent indent) override;

  virtual vtkMRMLNode* CreateNodeInstance() override;

  /// Set node attributes
  virtual void ReadXMLAttributes( const char** atts) override;

  /// Write this node's information to a MRML file in XML format.
  virtual void WriteXML(ostream& of, int indent) override;

  /// Copy the node's attributes to this object
  virtual void Copy(vtkMRMLNode *node) override;

  /// Copy WCS to this object
  virtual void CopyWCS(vtkMRMLNode *node);

  /// Get node XML tag name (like Volume, Model)
  virtual const char* GetNodeTagName() override {return "AstroVolumeDisplay";};

  /// Set/Get the CoordinateSystem.
  /// Default is "WCS"
  /// \sa SetSpace(), GetSpace()
  vtkGetStringMacro(Space);
  vtkSetStringMacro(Space);

  /// Set/Get the SpaceQuantities.
  /// The default is 3 and the values are "time; length; velocity"
  /// \sa SetSpaceQuantities(), GetSpaceQuantities()
  vtkGetObjectMacro(SpaceQuantities, vtkStringArray);
  vtkSetObjectMacro(SpaceQuantities, vtkStringArray);

  /// Set the i-th SpaceQunatity name
  bool SetSpaceQuantity(int ind, const char *name);

  /// Set/Get the ContoursColor
  /// \sa SetContoursColor(), GetContoursColor()
  vtkGetObjectMacro(ContoursColor, vtkDoubleArray);
  vtkSetObjectMacro(ContoursColor, vtkDoubleArray);

  /// Set the i-th SpaceQunatity name
  void SetContoursColor(int ind, double color);

  /// Set FitSlices
  virtual void SetFitSlices(bool fit);

  /// Get FitSlices
  vtkGetMacro(FitSlices,bool);

  enum
     {
     FitSlicesModifiedEvent = 123000,
     };

  /// Set WCSStruct
  virtual void SetWCSStruct(struct wcsprm*);

  ///Get WCSStruct
  virtual struct wcsprm* GetWCSStruct();

  /// Set/Get the WCSStatus.
  /// \sa SetWCSStatus(), GetWCSStatus()
  vtkSetMacro(WCSStatus,int);
  vtkGetMacro(WCSStatus,int);

  /// Set/Get the OpacityShift.
  /// \sa SetOpacityShift(), GetOpacityShift()
  vtkSetMacro(OpacityShift,double);
  vtkGetMacro(OpacityShift,double);

  /// Set/Get the OldOpacityShift.
  /// \sa SetOldOpacityShift(), GetOldOpacityShift()
  vtkSetMacro(OldOpacityShift,double);
  vtkGetMacro(OldOpacityShift,double);

  /// Set/Get the PresetOffset.
  /// \sa SetPresetOffset(), GetPresetOffset()
  vtkSetMacro(PresetOffset,double);
  vtkGetMacro(PresetOffset,double);

  /// Set/Get the OldPresetOffset.
  /// \sa SetOldPresetOffset(), GetOldPresetOffset()
  vtkSetMacro(OldPresetOffset,double);
  vtkGetMacro(OldPresetOffset,double);

  /// Set/Get the PresetStretch.
  /// \sa SetPresetStretch(), GetPresetStretch()
  vtkSetMacro(PresetStretch,double);
  vtkGetMacro(PresetStretch,double);

  /// Set/Get the OldPresetStretch.
  /// \sa SetOldPresetStretch(), GetOldPresetStretch()
  vtkSetMacro(OldPresetStretch,double);
  vtkGetMacro(OldPresetStretch,double);

  /// Set radio as velocity definition
  virtual bool SetRadioVelocityDefinition(bool update = true);

  /// Set optical as velocity definition
  virtual bool SetOpticalVelocityDefinition(bool update = true);

  /// Get the velocity definition currently in use (CTYPE3); empty for data
  /// without a third WCS axis (e.g. 2D images)
  virtual std::string GetVelocityDefinition();

  /// Whether the WCS has a third axis (the spectral axis of the data cubes).
  /// The keywords of an axis (ctype, cunit, crval, ...) exist only up to
  /// NAXIS: the third ones must not be read or written for 2D images.
  bool HasSpectralAxis();

  /// Unit of the third WCS axis (CUNIT3, e.g. m/s, Hz, m); empty without
  /// a third axis
  std::string GetSpectralAxisUnit();

  /// Whether the spectral axis is a wavelength (WAVE, AWAV: optical data
  /// without a rest wavelength, no velocities)
  bool IsWavelengthAxis();

  /// Whether the longitude of the celestial axes of the display (display sky
  /// frame) is the right ascension (also without celestial axes). In the
  /// sexagesimal format the right ascension is in h m s, the longitudes of
  /// the other frames (Galactic, ecliptic, supergalactic) in d m s.
  bool IsLongitudeRightAscension();

  /// Short names of the celestial axes of the display: RA and Dec, l and b
  /// (Galactic), the ecliptic longitude and latitude, SGL and SGB
  /// (supergalactic)
  std::string GetLongitudeName();
  std::string GetLatitudeName();

  /// \name Display options of the coordinates
  /// Of each volume (saved in the scene; by default as in the file): the sky
  /// frame, the format of the sky coordinates, the spectral axis and its
  /// reference frame of the readouts and of the axes of the views (to see
  /// several datasets in the same frame, reproject them). They are
  /// applied to a copy of the WCS (GetDisplayWCSStruct): the WCS of the data
  /// (GetWCSStruct, GetReferenceSpace), used by the modules, is unchanged,
  /// except the velocity definition (radio or optical), which the modules
  /// follow (vtkSlicerAstroVolumeLogic::SetDisplaySpectralAxis).
  /// The vtkSlicerAstroVolumeLogic setters also update the views (and the
  /// velocity definition of the data).
  /// @{
  enum
    {
    /// the frame (or the spectral axis) of the file
    AsInFile = -1
    };
  enum SpectralAxisOption
    {
    SpectralAxisAsInFile = 0,
    SpectralAxisFrequency,
    SpectralAxisRadioVelocity,
    SpectralAxisOpticalVelocity
    };
  /// Sky frame: AsInFile or vtkAstroFrames::ICRS, FK5 (J2000), FK4 (B1950),
  /// Galactic, Supergalactic, Ecliptic (J2000)
  void SetDisplaySkyFrame(int frame);
  int GetDisplaySkyFrame();
  /// Sexagesimal (right ascension in h m s, the other coordinates in d m s)
  /// or decimal degrees
  void SetDisplaySexagesimal(bool sexagesimal);
  bool GetDisplaySexagesimal();
  /// Spectral axis: SpectralAxisOption
  void SetDisplaySpectralAxis(int option);
  int GetDisplaySpectralAxis();
  /// Spectral reference frame: AsInFile or vtkAstroFrames::SpectralFrame
  void SetDisplaySpectralFrame(int frame);
  int GetDisplaySpectralFrame();
  /// @}

  /// WCS of the readouts and of the axes: the WCS of the data in the sky frame
  /// and with the spectral axis of the display options (its spectral
  /// reference frame is applied per position by GetDisplaySpace and
  /// GetDisplayWorld). nullptr without WCS.
  struct wcsprm* GetDisplayWCSStruct();

  /// Text that changes when the coordinates shown change (the WCS and the
  /// display options above), and not with the other properties of the node
  /// (e.g. the window and level of the slice views).
  std::string GetDisplayCoordinatesKey();

  /// Display coordinates (display options) of a voxel (IJK, from 0)
  bool GetDisplaySpace(const double ijk[3], double world[3]);

  /// Display coordinates of numberOfPoints FITS pixel coordinates (from 1, 4
  /// per point, as wcsp2s): stat[i] != 0 and NaN sky coordinates for the points
  /// outside the projection (the spectral one is NaN too only if it depends on
  /// the position on the sky). False if the WCS is not valid.
  bool GetDisplayWorld(int numberOfPoints, const double* pixel, double* world, int* stat);

  /// Whether, around a voxel, it is the display latitude that varies along the
  /// first axis of the data and the longitude along the second one (e.g. a
  /// cube rotated by 90 degrees, or shown in Galactic coordinates): the axes
  /// of all the views show along each axis the coordinate that varies.
  bool AreSkyAxesSwapped(const double ijk[3]);

  /// Spectral axis of the display WCS: its type (FREQ, VRAD, VOPT, WAVE...),
  /// its quantity (frequency, velocity, wavelength) and its reference frame
  /// (FITS SPECSYS, e.g. LSRK; empty if unknown)
  std::string GetDisplaySpectralType();
  std::string GetDisplaySpectralQuantity();
  std::string GetDisplaySpectralFrameName();

  /// Spectral axis of the file (CTYPE3 as in the file, e.g. FREQ, VRAD, WAVE;
  /// the AIPS VELO-xxx and FELO-xxx as VRAD and VOPT)
  std::string GetFileSpectralType();

  /// Why a display option cannot be applied to this volume (empty if it can):
  /// e.g. no celestial axes, no spectral reference frame (SPECSYS) in the
  /// file, no date or position of the observation (topocentric, geocentric)
  std::string GetSkyFrameUnavailableReason(int frame);
  std::string GetSpectralAxisUnavailableReason(int option);
  std::string GetSpectralFrameUnavailableReason(int frame);

  /// The display string of a spectral value with its type and frame, e.g.
  /// "1420.10 MHz (FREQ, LSRK)" (readouts)
  std::string AddDisplaySpectralInfoToStringZ(std::string value);

  /// Get WCS Coordinates from IJK
  virtual bool GetReferenceSpace(const double ijk[3],
                                 double SpaceCoordinates[3]);

  /// Get IJK Coordinates from WCS
  virtual bool GetIJKSpace(const double SpaceCoordinates[3],
                           double ijk[3]);

  /// Get the first tick for the display of axes at given unitNode in WCS units
  virtual double GetFirstWcsTickAxis(const double worldA, const double worldB,
                                     const double wcsStep, vtkMRMLUnitNode *node);

  /// Get the first tick for the display of the axis X in WCS units
  virtual double GetFirstWcsTickAxisX(const double worldA, const double worldB, const double wcsStep);

  /// Get the first tick for the display of the axis Y in WCS units
  virtual double GetFirstWcsTickAxisY(const double worldA, const double worldB, const double wcsStep);

  /// Get the first tick for the display of the axis Z in WCS units
  virtual double GetFirstWcsTickAxisZ(const double worldA, const double worldB, const double wcsStep);

  /// Get the ticks step for the display of axes at given unitNode in WCS units
  virtual double GetWcsTickStepAxis(const double wcsLength,
                                    int *numberOfPoints,
                                    vtkMRMLUnitNode *node);

  /// Get the ticks step for the display of the axis X in WCS units
  virtual double GetWcsTickStepAxisX(const double wcsLength,
                                     int* numberOfPoints);

  /// Get the ticks step for the display of the axis Y in WCS units
  virtual double GetWcsTickStepAxisY(const double wcsLength,
                                     int* numberOfPoints);

  /// Get the ticks step for the display of the axis Z in WCS units
  virtual double GetWcsTickStepAxisZ(const double wcsLength,
                                     int* numberOfPoints);

  /// Given a volume node, create a human
  /// readable string describing the contents
  virtual std::string GetPixelString(double *ijk);

  /// Label of a tick of a coordinate axis, in the units and the format shown
  /// (display options of the coordinates): with the fields and the decimals
  /// that the step of the ticks needs. Used by the axes of all the views.
  /// \param axis 0: longitude, 1: latitude, 2: spectral
  /// \param value display coordinate (GetDisplayWorld)
  /// \param step distance between the ticks (GetWcsTickStepAxisX, Y, Z)
  /// \param fields the sexagesimal fields of the label before, replaced by the
  /// ones of this label: the leading fields equal to them are left out (e.g.
  /// 10h 21m 30s, 40s, 50s, 22m 0s). For the first label fields[1] = -1.
  std::string GetTickLabel(int axis, double value, double step, double fields[3],
                           bool additionalSpace = false);

  /// \brief Get display string from a value
  /// \param world wcs coordinate
  /// \param unit node
  /// \param precision decimals of the last field (rounded)
  /// \param oldOutputValues fields of the value before: the leading ones equal
  /// to them are left out; oldOutputValues[1] = -1: all the fields are shown
  /// \param outputValues fields of this value (the first one with the sign)
  virtual std::string GetDisplayStringFromValue(const double world,
                                                vtkMRMLUnitNode *node,
                                                int precision,
                                                const double oldOutputValues[3],
                                                double outputValues[3],
                                                bool additionalSpace = false);

  /// \brief Get display string from a value for the axes X
  /// \param world wcs coordinate
  /// \return Given a coordinate of the volume
  /// create a string if special formatting is required (C++ method)
  virtual std::string GetDisplayStringFromValueX(const double world,
                                                 const double oldOutputValues[3],
                                                 double outputValues[3],
                                                 int precision = 0,
                                                 bool additionalSpace = false);

  /// \brief Get display string from a value for the axes Y
  /// \param world wcs coordinate
  /// \return Given a coordinate of the volume
  /// create a string if special formatting is required (C++ method)
  virtual std::string GetDisplayStringFromValueY(const double world,
                                                 const double oldOutputValues[3],
                                                 double outputValues[3],
                                                 int precision = 0,
                                                 bool additionalSpace = false);

  /// \brief Get display string from a value for the axes Z
  /// \param world wcs coordinate
  /// \return Given a coordinate of the volume
  /// create a string if special formatting is required (C++ method)
  virtual std::string GetDisplayStringFromValueZ(const double world,
                                                 const double oldOutputValues[3],
                                                 double outputValues[3],
                                                 int precision = 0,
                                                 bool additionalSpace = false);

  /// \brief add velocity type to a display string from a value for the axes Z
  /// \param string value (alrady fromatted by GetDisplayStringFromValue)
  /// \return string value formatted with velocity information
  virtual std::string AddVelocityInfoToDisplayStringZ(std::string value);

  /// Attribute of a map made from a cube (moment maps): the velocity
  /// definition of the spectral axis of the cube, as written by
  /// AddVelocityInfoToDisplayStringZ (e.g. " (VOPT)"), shown by the data
  /// probe after the values of the map. A map has no spectral axis of its
  /// own; BTYPE is the quantity of its values (Intensity, Velocity...).
  /// MRML only (kept in scenes, not in FITS files).
  static const char* GetVelocityDefinitionAttributeName() { return "AstroVolume.VelocityDefinition"; }

protected:
  char* Space;
  vtkStringArray* SpaceQuantities;
  /// No world coordinates: an empty struct, as in a new node
  void ClearWCSStruct();

  struct wcsprm* WCS;
  int WCSStatus;
  vtkDoubleArray* ContoursColor;
  static const double CONTOURSCOLOR_INVALID[3];

  bool FitSlices;

  double OpacityShift;
  double OldOpacityShift;

  double PresetOffset;
  double OldPresetOffset;

  double PresetStretch;
  double OldPresetStretch;

  /// display WCS (GetDisplayWCSStruct), rebuilt when the node (or its
  /// display options) change
  bool UpdateDisplayWCS();
  /// spectral value of the display WCS -> display spectral frame, at a sky
  /// position of the data WCS (degrees)
  bool ConvertDisplaySpectralFrame(double& spectral, double longitude, double latitude);
  struct wcsprm* DisplayWCS;
  bool DisplayWCSValid;
  vtkMTimeType DisplayWCSNodeTime;
  /// display options of the coordinates
  int DisplaySkyFrame;
  bool DisplaySexagesimal;
  int DisplaySpectralAxis;
  int DisplaySpectralFrame;
  /// spectral frames of the conversion of GetDisplayWorld (-1: none)
  int DisplayFromSpectralFrame;
  int DisplayToSpectralFrame;
  /// sky frames of the conversion of GetDisplayWorld (-1: none), their
  /// equinoxes and the epoch (MJD) of the observation
  int DisplayFromSkyFrame;
  int DisplayToSkyFrame;
  double DisplayFromSkyEquinox;
  double DisplayToSkyEquinox;
  double DisplaySkyEpoch;

  vtkMRMLAstroVolumeDisplayNode();
  ~vtkMRMLAstroVolumeDisplayNode() override;
  vtkMRMLAstroVolumeDisplayNode(const vtkMRMLAstroVolumeDisplayNode&);
  void operator=(const vtkMRMLAstroVolumeDisplayNode&);
};

#endif

