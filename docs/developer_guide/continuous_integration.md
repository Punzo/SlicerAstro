# Continuous integration

SlicerAstro is built and tested by GitHub Actions. The workflows are in
`.github/workflows/`, and the scripts they run are in `.github/ci/`. The
scripts can also be run on your own computer.

| Workflow | What it does | Runs on | When |
|---|---|---|---|
| `extension.yml` (Extension (Linux)) | Builds 3D Slicer from source, then SlicerAstro, then runs all the tests; two jobs: `linux` (Qt 6) and `linux-qt5` (Qt 5 in Kitware's build environment) | Ubuntu 24.04; `slicer/buildenv-qt5-almalinux8-gcc14` | weekly (Sunday 03:00 UTC), on demand, on pushes to `main` (not for documentation-only changes) |
| `dependencies.yml` (Dependencies) | Builds CFITSIO, WCSLIB, ERFA, FFTW and 3DBarolo with the pinned versions and runs a smoke test | Linux, Windows (Visual Studio 2022), macOS arm64 and Intel | changes to `SuperBuild/` or `.github/ci/dependencies/`, on demand |
| `vo-services.yml` (VO services) | Asks the archives of the sky search (`AstroVO/Resources/services.json`) as the sky browser does (an ObsCore query of one row, a search around NGC 4636), and the name resolvers, hips2fits and the IVOA registry (`python -m AstroVOLib.network`, no Slicer needed); fails if an archive searched by default does not answer, the others are reported; a table in the summary of the run. In Slicer: `SLICERASTRO_VO_NETWORK_TESTS=1 ctest -R test_Network` | Ubuntu | weekly (Monday 05:17 UTC), changes to the worker, `network.py` or `services.json`, on demand |
| `docs.yml` (Documentation) | Builds this documentation with Sphinx, with warnings as errors (published by Read the Docs, configured by `.readthedocs.yaml`: the default branch as *latest*, release tags as versions, pull request previews) | Ubuntu | changes to `docs/` |

The full extension is built here only on Linux. SlicerAstro is in the
[ExtensionsIndex](https://github.com/Slicer/ExtensionsIndex) (since
2026-12-12): the 3D Slicer extensions factory builds and tests it every night
on Linux, Windows and macOS, against the 3D Slicer Preview of the day.

The tests of SlicerAstro also run on Linux, Windows and macOS (arm64 and
Intel) in the CI of [SlicerAstroApp](https://github.com/Punzo/SlicerAstroApp),
in the build tree of the application, for every commit and pull request, and
on demand (`gh workflow run app.yml -R Punzo/SlicerAstroApp`). A release does
not run them again: the CI of its commit did. The test logs, the timings of
every test and the stacks of the slow tests are the `test-logs-<platform>`
artifacts of every run. See *Release* in the `BUILD.md` of SlicerAstroApp.

The same runs test the forks of the application on every platform: the tests
that Punzo/VTK adds for the rendering of large cubes, and the tests of the
volume rendering, the segmentations and the segment editor of 3D Slicer.

The two Linux jobs match the configurations of the factory
([SlicerPreview dashboard](https://slicer.cdash.org/index.php?project=SlicerPreview)):
the Linux packages are built with Qt 5.15.2 in the
`slicer/buildenv-qt5-almalinux8-gcc14` image (AlmaLinux 8, GCC 14), the
macOS and Windows packages with Qt 6.11 (the `linux` job uses Qt 6.12). The
`linux-qt5` job runs the same script in that image (`docker run`), so it
builds what Linux users of the extension get.

## Extension (Linux)

### Steps (`linux` job)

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
4. **Tests**: `ctest -j2 --output-on-failure` under Xvfb, with a 30-minute
   limit per test. Set `CTEST_EXCLUDE` to a regular expression to leave tests
   out.

### Time and cache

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

### Updating 3D Slicer

Change `SLICER_SHA` in `.github/ci/build-extension.sh` to the 3D Slicer commit
SlicerAstro is developed against. The next run rebuilds most of 3D Slicer, so
expect it to stop at the time limit once.

## Reading failures

Job logs can be downloaded only by repository administrators. To make
failures readable by everyone, the workflows run `.github/ci/annotate-errors.sh`
when a step fails. It publishes the compiler, linker and test errors of the
log as **annotations**:

- They appear on the run's summary page.
- They can also be fetched without a token:

  ```bash
  curl -s https://api.github.com/repos/Punzo/SlicerAstro/check-runs/<job id>/annotations
  ```

GitHub keeps about 4 KB per annotation, so the script leaves out compiler and
linker command lines and splits the errors over several annotations. When a
test fails, the CTest logs are also uploaded as the `test-logs` artifact.

## Running the CI build locally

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

## Writing tests that pass in CI

- **Registration:** Python tests are registered with
  `slicerastro_add_python_unittest` (or `slicerastro_add_python_unittest_methods`
  for one test per method), not `slicer_add_python_unittest`: the runner of
  SlicerAstro logs the time and the result of each method. They are registered
  whenever 3D Slicer has Python. They do not depend on
  `Slicer_USE_QtTesting`, which is off in Qt 6 builds of 3D Slicer.
- **Skipping:** a test that cannot run on the machine (no GPU backend, missing
  opt-in variable) calls `self.skipTest(<reason>)`: the runner of SlicerAstro
  logs it as skipped, and CTest counts it as passed. Read the log to know that a
  test really ran.
- **One window application at a time:** the tests with windows (Python tests,
  Qt widget tests, OpenGL tests) share the CTest resource lock
  `SlicerAstroDisplay`, so another application on the same X display does not
  take the active window, the focus or the input events of a test. Run Slicer
  tests with `QT_QPA_PLATFORM=xcb`: with Qt 6 and a Wayland session, Qt
  otherwise opens the windows on the desktop instead of Xvfb.
- **No window manager:** Xvfb has none, so with Qt 6 calling
  `activateWindow()` does not make a window active. Tests that need keyboard
  shortcuts of the main window call `QApplication.setActiveWindow()` when the
  window is still not active (see `AstroCloudLassoTest`).
- **Software OpenGL:** OpenGL is Mesa llvmpipe. The OpenGL smoothing works.
- **Data:** sample and testing data are downloaded from the GitHub releases
  (`SampleData-v2`, `TestingData-v1`) and cached.

## Portability of the dependencies (Windows)

The Dependencies workflow found these MSVC problems. Keep them in mind when
changing the forks or the code that uses them:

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
