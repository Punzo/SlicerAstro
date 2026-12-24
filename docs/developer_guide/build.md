# Building from source

SlicerAstro is a 3D Slicer extension with a superbuild: the libraries it
depends on are downloaded and built first.

## Requirements

- A build of 3D Slicer (5.13 or later), with Qt 5 or Qt 6
  ([building 3D Slicer](https://slicer.readthedocs.io/en/latest/developer_guide/build_instructions/index.html)).
- CMake 3.28 or later, a C++17 compiler, Git.

## Build

```bash
git clone https://github.com/Punzo/SlicerAstro.git
mkdir SlicerAstro-build && cd SlicerAstro-build
cmake -DSlicer_DIR:PATH=/path/to/Slicer-SuperBuild/Slicer-build ../SlicerAstro
make -j8
```

The extension is built in `inner-build`. Start 3D Slicer with it:

```bash
./inner-build/SlicerWithSlicerAstro
```

Package it (archive for the Extensions Manager):

```bash
cd inner-build && make package
```

## The Docker image for the web browser

The image of [SlicerAstro on a server](../user_guide/web.md) is built from the SlicerAstroApp sources and a Linux package of
SlicerAstro (`SlicerAstro-<version>-linux-amd64.tar.gz`: from a release, from
the `SlicerAstro-linux` artifact of a CI run, or built with `make package`,
see the build instructions of SlicerAstroApp). With the package in
`<package folder>`, in the SlicerAstroApp source folder:

```bash
docker build -t slicerastroappweb:<version> \
  --build-context package=<package folder> \
  --build-context app=. \
  Docker/web
.github/ci/smoke-test-web.sh slicerastroappweb:<version>
```

The smoke test starts the image, checks the page and its sign in, and runs
the smoke test of the application in the desktop of the container (modules,
Python packages, sky search, a FITS cube loaded).

The continuous integration of SlicerAstroApp builds and smoke-tests the image
for every change. For a release tag (`v*`) it pushes the image to the
registry and saves it to the file attached to the release.

## Dependencies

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
Linux, Windows and macOS (see [Continuous integration](continuous_integration.md)).

## Coding conventions

- C++17, the VTK and 3D Slicer style; explicit types (no `auto` or
  `decltype`).
- Messages for the user in the 3D Slicer error log; long computations in the
  background (`vtkSlicerAstroVolumeLogic::RunInBackground`).
