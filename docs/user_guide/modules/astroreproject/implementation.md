# Why a new implementation

The reprojection is not a new algorithm, but its code is written for
SlicerAstro, because none of the existing codes could be used as a library:

- **astropy reproject** is a Python package. SlicerAstro needed the
  reprojection in C++: it runs in the C++ logic of the module, in the
  background with the progress and *Cancel*, in parallel on the data in
  memory, and the C++ modules use it too (the contours of other data in
  AstroVolume).
- **CASA** and its C++ libraries (casacore) have the spectral regridding
  (`imregrid`) and the linear mosaics (`linearmosaic`) of radio data, but
  they are too big to add as a dependency: a large set of libraries with
  their own build and data tables (the measures data), for the 3D Slicer
  extension and SlicerAstroApp on Linux, macOS and Windows.
- **Montage** was not used for the mosaics: it is a toolkit of command-line
  programs working on FITS files on disk, designed for optical and infrared
  image mosaics (background matching and co-addition). The mosaics of
  SlicerAstro are linear mosaics of radio data (primary beam and noise
  weights, [Sault weighting](methods.md#mosaics), as CASA `linearmosaic` and Miriad `linmos`),
  with the spectral regridding and the frame conversions, on the data loaded
  in the scene.

The tests compare the results with astropy reproject, casacore and Montage.
