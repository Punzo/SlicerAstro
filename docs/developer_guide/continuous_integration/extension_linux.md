# The Linux build of the extension

The workflow `extension.yml` builds 3D Slicer from source, then SlicerAstro, and runs all the tests.

## Steps

1. **System packages and Qt** (`.github/ci/install-system-packages.sh`):
   - compilers, CMake, ccache, Mesa (OpenGL), the X11/xcb libraries, OpenSSL
     and Xvfb from apt;
   - Qt 6.12.1 with [aqtinstall](https://github.com/miurahr/aqtinstall)
     (its development version: 3.3.0 does not find Qt 6.12),
     including the `qt5compat`, `qtscxml` and `qtmultimedia` modules that 3D Slicer
     and CTK (PythonQt) need.
2. **3D Slicer** (`.github/ci/build-extension.sh`):
   - Checks out the pinned commit (`SLICER_SHA` in the script).
   - Configures a Release superbuild with Qt 6, without the parts SlicerAstro
     does not use: DICOM, diffusion, BRAINSTools, CLI modules, SimpleITK,
     extensions manager, web engine, multimedia, internationalization,
     documentation and the 3D Slicer tests. Without Qt Multimedia AstroVR has
     no music: its test (`test_VirtualRealityMusic`) checks that case there,
     and the playback in a build with it (the SlicerAstroApp build).
   - Installs scipy into 3D Slicer's Python. The smoothing tests compare
     their results with scipy.
3. **SlicerAstro**: built against that 3D Slicer build tree with
   `BUILD_TESTING=ON`.
4. **Tests**: `ctest -j 4 --output-on-failure` under Xvfb, with a 30-minute
   limit per test. Set `CTEST_EXCLUDE` to a regular expression to leave tests
   out.

## Time and cache

A GitHub runner has 4 cores, 16 GB of memory and a 6-hour limit per job.
Building 3D Slicer from scratch takes about 4 to 6 hours on it. The workflow
handles this as follows:

- Every compilation goes through **ccache**. The cache (up to 4.5 GB per job,
  the two jobs sharing the 10 GB of GitHub Actions cache of the repository) is
  saved even when the job fails or is stopped, once it was restored whole and
  the build started: a run cancelled before (e.g. during the restore) leaves
  the caches as they are.
- The 3D Slicer build stops after `SLICER_TIME_LIMIT` (290 minutes), so there
  is time left to save the cache. The script then exits with code 124 and the
  log says "run again".
- The next run (re-run the job, push, or wait for the weekly run) restores the
  cache. It recompiles only what is missing and goes on to SlicerAstro and the
  tests. The first run on a new 3D Slicer commit usually stops at the time
  limit; the second run completes.
- The build runs on `/mnt`, the runner's large scratch disk, after deleting
  toolchains the build does not need (Android, .NET, Haskell).

Caches created on a branch other than `main` are visible only to that
branch. A new branch therefore starts with a cold cache unless `main` has
one.

## Updating 3D Slicer

Change `SLICER_SHA` in `.github/ci/build-extension.sh` to the 3D Slicer commit
SlicerAstro is developed against. The next run rebuilds most of 3D Slicer, so
expect it to stop at the time limit once.

## Run it on your computer

The scripts work on any Ubuntu 24.04 system, for example a container:

```bash
docker run --rm -it -v $PWD:/src:ro -v $HOME/ci-work:/work ubuntu:24.04 bash
# inside the container
/src/.github/ci/install-system-packages.sh /work/Qt     # prints Qt6_DIR=...
export Qt6_DIR=/work/Qt/6.12.1/gcc_64/lib/cmake/Qt6 JOBS=$(nproc)
/src/.github/ci/build-extension.sh /src /work/build
```

The Qt 5 job in Kitware's build environment (the image provides `Qt5_DIR`):

```bash
docker run --rm -it -v $PWD:/src:ro -v $HOME/ci-work-qt5:/work slicer/buildenv-qt5-almalinux8-gcc14 bash
# inside the container
dnf install -y epel-release && dnf install -y ccache   # optional
JOBS=$(nproc) /src/.github/ci/build-extension.sh /src /work/build
```

Environment variables of `build-extension.sh`:

| Variable | Meaning |
|---|---|
| `Qt6_DIR` or `Qt5_DIR` | Qt 6 or Qt 5 CMake directory (one of them is required) |
| `SLICER_REPOSITORY`, `SLICER_SHA` | 3D Slicer repository and commit |
| `JOBS` | parallel jobs (default: all processors) |
| `SLICER_TIME_LIMIT` | time limit of the 3D Slicer build, in minutes |
| `CTEST_EXCLUDE` | regular expression of tests not to run |
| `CCACHE_DIR`, `CCACHE_MAXSIZE` | compiler cache, when ccache is installed |
