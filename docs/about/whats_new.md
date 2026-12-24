# What's new in SlicerAstro 2.0

SlicerAstro 2.0 runs on the current 3D Slicer (5.13, VTK 9.6, Qt 5 and
Qt 6) and comes as an application of its own.

## Highlights

- **[SlicerAstroApp](../user_guide/installation.md)**: 3D Slicer with
  SlicerAstro built in, for Windows, Linux and macOS, also
  [on a server, in the web browser](../user_guide/web.md) (Docker, GitHub Codespaces).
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
- FITS cubes and masks loaded, and masks exported, in the background, with
  progress and cancel.
- An existing FITS file is replaced only when the new one is complete; a
  truncated file is not loaded, and a message says why.
- File names with brackets, parentheses or letters that are not ASCII.
- [Sky and spectral coordinates](../user_guide/coordinates.md) chosen for each
  dataset (ICRS, FK5, Galactic, ...; frequency, velocity, wavelength): all the
  views and the axes of the PV diagrams follow them.
- Corrected GIPSY optical-velocity headers (FREQ-OHEL, FREQ-OLSR) and DSS
  images with an unusable plate solution.
- `DATAMIN` and `DATAMAX` from the data (those of a header can be stale), and
  the values of the header saved without rounding.
- New samples: NGC 2403, NGC 891, NGC 3198, NGC 4631, the Antennae (HI,
  CO, MUSE, optical), WEIN069 with its SoFiA mask and catalogue.

## Display

- WCS axes exact on the sky (also rotated data and PV slices), the beam on
  the sky, faster interaction.
- [WCS axes in the 3D views](../user_guide/coordinates/axes.md), with a
  grid behind the data; [colour bars](../user_guide/workbench/views.md#colour-bar)
  in the 2D and 3D views.
- [Export](../user_guide/workbench/export.md): figures for articles, movies of
  the channels and of the 3D views, masks as 3D models (GLB, OBJ).
- [Two 3D views](../user_guide/workbench/views.md#two-3d-views) side by side, to
  compare two cubes.
- [Contours](../user_guide/workbench/inspector.md#contours) of a dataset over another
  one, matched by the WCS, e.g. HI over an optical image.
- 3D colour functions with readable names, colour-blind safe surfaces,
  magma and viridis; their curves, projection and light editable.
- [Cubes larger than the memory of the graphics card](../user_guide/large_cubes_3d.md)
  in 3D, rendered from the RAM at the resolution of the screen (in
  SlicerAstroApp).
- Masks as segmentations, attached to their cube by the WCS (also masks of
  a part of it), copied to other volumes; the Cloud Lasso; an astronomical
  terminology of the segments. Masks of hundreds of sources stay fast, and
  take 1 byte per voxel up to 255 sources.
- [Mask editing](../user_guide/workbench/selection.md#mask) in the Workbench, with the
  tools of 3D Slicer (paint, draw, islands, level tracing, threshold), undo and
  redo.
- [Measurements on the sky](../user_guide/measurements.md): separations,
  lengths, areas, angles, velocity differences.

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
- The noise of cubes with blank voxels is higher: 1.x counted the blank voxels
  too, and its noise was too low. The 3D colours, the masks and the moment maps
  start from this value.
- AstroProfiles: aperture profiles of a mask, empty channels at 0, the
  velocity range applied, Jy only for data with a beam.

Both flux corrections were found by comparing with spectral-cube, astropy
and casacore.
