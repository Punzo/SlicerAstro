# Licences of the third-party software in the SlicerAstro packages

SlicerAstro is under the BSD 3-Clause licence (`LICENSE` in the
[repository](https://github.com/Punzo/SlicerAstro)). Its packages also contain the software
below. Because of FFTW and 3DBarolo the packages as a whole are under the GPL.

## Libraries of SlicerAstro

| Software | Licence | Source code of the version in the packages |
| --- | --- | --- |
| CFITSIO | NASA, permissive | <https://github.com/Punzo/cfitsio/tree/408694634f75367471d097c0ca30281d96d40884> |
| WCSLIB | LGPL-3 (`LGPL-3.txt`) | <https://github.com/Punzo/wcslib/tree/773f4e19549127aaba06ab5bdd98bcffad8de860> |
| ERFA | BSD-3 | <https://github.com/Punzo/erfa/tree/52fb5df87ebb0bf683e26af126fed38a2856251e> |
| FFTW 3.3.11 | GPL-2 (`GPL-2.txt`) | <https://www.fftw.org/fftw-3.3.11.tar.gz> |
| 3DBarolo | GPL-2 (`GPL-2.txt`) | <https://github.com/Punzo/Bbarolo/tree/97dfde3d5de87c6faffb0d4c908bdeaf22a39ccc> |
| bzip2 1.0.8 | BSD style | <https://sourceware.org/pub/bzip2/bzip2-1.0.8.tar.gz> |

## FFmpeg

FFmpeg writes the MP4 and GIF movies. It is a **separate program** under the GPL-3
(`GPL-3.txt`), which SlicerAstro starts; it is not linked into SlicerAstro. SlicerAstroApp
includes it, unchanged, in the Python package
[imageio-ffmpeg](https://github.com/imageio/imageio-ffmpeg) 0.8.2 (folder
`site-packages/imageio_ffmpeg/binaries`). The extension of 3D Slicer does not include it: it is
installed when the user accepts its licence.

The program is a different build in each system. The source code of FFmpeg, and of the libraries
in that build (x264, x265 and others) with the scripts that build it:

| System | Build | Source code of FFmpeg | Build and its libraries |
| --- | --- | --- | --- |
| Linux | 9.0.2-17-g2a571b6068 | <https://github.com/FFmpeg/FFmpeg/tree/2a571b6068> | <https://github.com/BtbN/FFmpeg-Builds/tree/autobuild-2026-09-30-13-08> |
| Windows | 9.0.2, gyan.dev essentials | <https://github.com/FFmpeg/FFmpeg/tree/n9.0.2> | <https://github.com/GyanD/codexffmpeg/releases/tag/9.0.2> |
| macOS, Intel | 9.0.2, evermeet.cx | <https://github.com/FFmpeg/FFmpeg/tree/n9.0.2> | <https://evermeet.cx/ffmpeg/> |
| macOS, Apple silicon | 9.0, osxexperts.net | <https://github.com/FFmpeg/FFmpeg/tree/n9.0> | <https://www.osxexperts.net/> |

`ffmpeg -version` prints the options and the libraries of a build. If you cannot get the source
code from these addresses, open an
[issue](https://github.com/Punzo/SlicerAstro/issues): we help you to get it.

## The rest of the application

SlicerAstroApp is based on 3D Slicer, VTK, ITK, CTK, Qt (LGPL-3, `LGPL-3.txt`) and Python; see the
[licence of 3D Slicer](https://github.com/Slicer/Slicer/blob/main/License.txt). The Python
packages have their licences in their `.dist-info` folders.
