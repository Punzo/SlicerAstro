# Testing

The tests of SlicerAstro compare the results with a reference that is computed independently.

| What | Reference |
|---|---|
| moment maps, profiles, statistics | spectral-cube, astropy, radio-beam and casacore |
| coordinates and headers of real files | astropy |
| reprojection and mosaics | astropy reproject, casacore, Montage and analytic results |
| smoothing | scipy |
| kinematics | published values of NGC 2403 (Fraternali et al. 2002) |
| the interface | the actions of a user in the application, and what the views show |

## Run the tests

```bash
cd inner-build
ctest -j8 --output-on-failure        # all the tests
ctest -R AstroReproject              # the tests of a module
```

The C++ tests check the MRML nodes and the libraries. The Python tests (`*/Testing/Python/*Test.py`) run in 3D Slicer, on
synthetic FITS files or on the sample data.

## Data of real instruments

`AstroFITSRealDataTest` reads FITS files of real instruments and archives
(NVSS, 2MASS, SDSS, HST, Chandra from the `TestingData-v1` release; WSRT,
VLA, ALMA, VLT/MUSE, DSS and CTIO data of `SampleData-v2`) and compares the
dimensions, the voxels and the world coordinates with the values of astropy
(`AstroVolume/Testing/Python/RealData/*.json`, written by
`RealData/prepare_real_data.py`). `SLICERASTRO_TESTING_DATA_DIR` reads the
files from a directory instead of downloading them.

## Comparison with other programs

The moment maps, integrated spectra and statistics (with and without input
masks) are compared with spectral-cube, astropy, radio-beam and casacore by
the scripts of `AstroVolume/Testing/validation` (results in its README: the
differences are below 5e-6 of the peak values).

## Tests with a condition

Some tests are run on request or need special hardware:

| Test | Condition |
|---|---|
| `AstroFITSIOTest.test_LargeCube` | `SLICERASTRO_LARGE_TESTS=1` (cube of more than 2³¹ voxels, 8.7 GB of memory and disk) |
| `AstroFITSIOTest.test_Memory` | Linux (peak memory from `/proc`) |
| `AstroSmoothingSelfTest.test_AstroSmoothingGPU` | OpenGL |
| `AstroWorkbench.test_OutOfCoreRendering`, `test_SegmentationOverBricks` | SlicerAstroApp, whose VTK renders cubes larger than the graphics card memory (skipped in 3D Slicer). `SLICERASTRO_TEST_OUT_OF_CORE_MB=1024` tests a cube of 2 GB instead of 256 MB |

## How they run in parallel

- **Own displays.** On Linux with Xvfb, the tests with windows (Slicer, Qt
  widgets, OpenGL) run on virtual X displays started for the tests
  (`SLICERASTRO_TEST_DISPLAYS`, 8 by default, from display
  `:SLICERASTRO_TEST_FIRST_DISPLAY`, 120): one test per display at a time,
  never on the desktop. With `SLICERASTRO_TEST_DISPLAYS=0` they share the
  display of the environment and run one at a time.
- **Sample data once.** `py_AstroTestSampleData` downloads the sample data of
  the tests into the cache of Slicer before them (CTest fixture); the tests
  only read the cache.
- **Long tests by method.** The Modeling, Workbench and scene tests are one
  CTest test per test method (`py_<Script>_<method>`,
  `slicerastro_add_python_unittest_methods` in
  `CMake/SlicerAstroTesting.cmake`, which finds the `def test_...` methods).
  The other Python tests are one CTest test per file
  (`slicerastro_add_python_unittest`): one start of 3D Slicer for all the
  methods.
- **Time of each method.** The Python tests run with
  `CMake/SlicerAstroUnitTest.py`: the log of the test has a line
  `SlicerAstro test started <time> <method>` before each method (the last one
  is the method that hung or crashed) and, at the end, the methods from the
  slowest (`SlicerAstro test time <seconds> s <result> <method>`). The CI of
  SlicerAstroApp prints the slowest methods of all the tests in the summary
  of the run.
- **Time limit.** A test fails after 15 minutes (e.g. waiting on a dialog)
  instead of blocking the others. Tests never show modal dialogs in testing
  mode. Where the tests render much slower (a software OpenGL), configure a
  longer limit: `-DSlicerAstro_TEST_TIMEOUT:STRING=<seconds>` (the CI of
  SlicerAstroApp: 30 minutes on macOS, whose runners render with Apple's
  software OpenGL).

The same tests run for every change: see [Continuous integration](continuous_integration.md).

```{toctree}
:hidden:

testing/writing_tests
```
