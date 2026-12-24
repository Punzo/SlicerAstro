# Writing a test

A test compares a result with a reference that does not come from SlicerAstro: an analytic model, numpy, scipy or astropy. It
must also run on a machine without a screen, on four platforms. These rules make that possible.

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
