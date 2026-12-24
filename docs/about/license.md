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

The MP4 and GIF movies are written by [FFmpeg](https://ffmpeg.org), a separate
program under the GPL-3. SlicerAstroApp includes it, as built for the Python
package [imageio-ffmpeg](https://github.com/imageio/imageio-ffmpeg). The 3D Slicer
extension does not include it: the Export panel asks once to accept the licence
and installs it.

The texts of these licences, and the addresses of the source code of each version
in the packages, FFmpeg included, are in the
[Licenses folder](https://github.com/Punzo/SlicerAstro/tree/main/Licenses) of the
repository and of the packages.

The exact overlap of the reprojection is the code of astropy reproject
(T. Robitaille et al.), derived from Montage (J. Good, Caltech/IPAC), both
BSD-3; their notices are in `vtkAstroReproject/ThirdParty/overlap`. The rest
of the reprojection is written for SlicerAstro (see
[AstroReproject](../user_guide/modules/astroreproject.md#why-a-new-implementation)).
