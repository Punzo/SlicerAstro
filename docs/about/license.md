# Licence

SlicerAstro is distributed under the BSD 3-Clause licence (see `LICENSE` in
the repository).

The SlicerAstro packages include third-party libraries with their own
licences: CFITSIO (NASA, permissive), bzip2 (BSD-style), WCSLIB (LGPL-3),
ERFA (BSD-3), FFTW (GPL-2) and 3DBarolo (GPL-2). Because of FFTW and 3DBarolo, the
distributed packages as a whole are subject to the GPL; the SlicerAstro
sources remain BSD. Only AstroModeling uses 3DBarolo and FFTW: in the 3D
Slicer extension its panel asks once to accept the GPL-2 before the first
operation (a requirement of the 3D Slicer Extensions Index for the
non-permissive parts of an extension).

The exact overlap of the reprojection is derived from astropy reproject and
Montage (BSD-3; notices in `vtkAstroReproject/ThirdParty/overlap`).
