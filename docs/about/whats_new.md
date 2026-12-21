# What's new in SlicerAstro 2.0

SlicerAstro 2.0 runs on the current 3D Slicer (5.13, VTK 9.6, Qt 5 and
Qt 6) and comes as an application of its own.

## Highlights

- **[SlicerAstroApp](../user_guide/installation.md)**: 3D Slicer with
  SlicerAstro built in, for Windows, Linux and macOS, also
  [in the web browser](../user_guide/web.md) (Docker, GitHub Codespaces).
- **[AstroWorkbench](../user_guide/workbench.md)**: one window for the
  datasets and their products, the views, the channel scrubber and the
  analysis steps.
- **[AstroVR](../user_guide/virtual_reality.md)**: the data in a virtual
  reality headset, moved with the controllers or the bare hands; masks
  painted and measurements in 3D.
- **[Sky search](../user_guide/modules/astrovo.md)**: data of the Virtual
  Observatory archives, and SAMP with TOPCAT, Aladin and DS9.
- **Observatory** and **Daylight** themes, new fonts, icons and logo.

## Data

- CFITSIO 4.7, WCSLIB 8.10, ERFA (reference frames), 3DBarolo 1.8.
- `.fits.gz` and `.fz` files, cubes of more than 2³¹ voxels, frequency and
  wavelength axes, CO and other lines, 1D spectra; a part of a large file
  read on its own.
- The coordinates of each dataset shown in its own sky and spectral frame.
- Corrected GIPSY optical-velocity headers (FREQ-OHEL, FREQ-OLSR) and DSS
  images with an unusable plate solution.
- `DATAMIN` and `DATAMAX` from the data (those of a header can be stale), and
  the values of the header saved without rounding.
- New samples: NGC 2403, NGC 891, NGC 3198, NGC 4631, the Antennae (HI,
  CO, MUSE, optical), WEIN069 with its SoFiA mask and catalogue.

## Display

- WCS axes exact on the sky (also rotated data and PV slices), the beam on
  the sky, faster interaction.
- 3D colour functions with readable names, colour-blind safe surfaces,
  magma and viridis; their curves, projection and light editable.
- Masks as segmentations, attached to their cube by the WCS (also masks of
  a part of it), copied to other volumes; the Cloud Lasso; an astronomical
  terminology of the segments.
- Measurements on the sky: separations, lengths, areas, angles, velocity
  differences.

## Analysis

- AstroReproject: a new engine (flux-conserving resampling, spectral
  regridding, matched beams, mosaics).
- AstroSmoothing: multithreaded CPU filters, fixed GPU filters.
- AstroModeling: 3DBarolo 1.8, corrected rotation curves.
- AstroSoFiACatalog: catalogues editable in a table and saved again.
- All long computations in the background, with progress and cancel.
- AstroProfiles and AstroMomentMaps: default ranges with all the data (up
  to the brightest voxel, all the channels).

## Changes from SlicerAstro 1.x

- Scenes of 1.x cannot be loaded (masks were label maps, the module
  parameters changed): load the FITS files again and save a new scene.
- Moment-0 maps without a mask over the whole velocity range are lower by
  (N − 1) / N (N channels): 1.x used a wrong channel width.
- Fluxes in Jy use the exact beam area, π / (4 ln 2) BMAJ BMIN (1.x:
  1.13 BMAJ BMIN, 0.27% higher).
- AstroProfiles: aperture profiles of a mask, empty channels at 0, the
  velocity range applied, Jy only for data with a beam.

Both flux corrections were found by comparing with spectral-cube, astropy
and casacore.
