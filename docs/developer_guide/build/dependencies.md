# Dependencies

The superbuild downloads these libraries and builds them before SlicerAstro.

| Library | Version | Licence | Use |
|---|---|---|---|
| [CFITSIO](https://heasarc.gsfc.nasa.gov/fitsio/) | 4.7.0 + development branch (fork) | NASA (permissive) | FITS files |
| [bzip2](https://sourceware.org/bzip2/) | the static library of 3D Slicer (otherwise 1.0.8, built by the superbuild) | bzip2 (BSD-style) | `.bz2` files |
| [WCSLIB](https://www.atnf.csiro.au/people/mcalabre/WCS/) | 8.10 (CMake build in a fork) | LGPL-3 | world coordinates |
| [ERFA](https://github.com/liberfa/erfa) | 2.0.1 + main branch (CMake build in a fork) | BSD-3 | celestial and spectral reference frames |
| [FFTW](https://www.fftw.org) | 3.3.11 (source release: the generated codelets are not in git) | GPL-2 | 3DBarolo |
| [3DBarolo](https://github.com/editeodoro/Bbarolo) | 1.8 (fork with SlicerAstro patches) | GPL-2 | kinematic modelling |

The pinned versions are in `SuperBuild/External_*.cmake`. The workflow
`.github/workflows/dependencies.yml` builds and tests these libraries on
Linux, Windows and macOS (see [Continuous integration](../continuous_integration.md)).

## Windows

The compiler of Microsoft (MSVC) needs some care. Keep these points in mind when you
change the forks or the code that uses them:

- **`wcsset()` clash.** The Microsoft C runtime declares a non-standard
  `wcsset()` (a wide-character string function) that clashes with WCSLIB's
  `wcsset()`. WCSLIB, 3DBarolo and SlicerAstro are compiled with
  `_CRT_DECLARE_NONSTDC_NAMES=0`, so code including `wcs.h` must not use the
  non-underscore POSIX names of the CRT (`strdup`, `fileno`, …).
- **No global data across DLLs.** The libraries are DLLs built with
  `WINDOWS_EXPORT_ALL_SYMBOLS`, which exports functions but no usable data. Do
  not read global arrays such as `wcs_errmsg` from another library:
  SlicerAstro uses `vtkAstroWCSStatusDescription()` and 3DBarolo uses
  `wcsStatusMessage()`. FFTW's own data (`fftw_version`) needs `FFTW_DLL`.
- **POSIX-only headers and functions.** `getopt.h`, `unistd.h`,
  `sys/ioctl.h`, `mkstemp` and `popen` need `_WIN32` alternatives, and so do
  the alternative operator spellings (`and`, `or`).
- **A quick check on Linux** finds some of these problems before CI does:

  ```bash
  g++ -std=c++17 -fsyntax-only -fno-operator-names -Werror=vla <file>
  ```
