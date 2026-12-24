# Computations and files

A smoothing or a reprojection can take minutes, and a large FITS file is slow to read. This
page explains how the window stays free meanwhile, and the rules for new code.

## A computation in the background

![Sequence diagram of a computation of moment maps](../../images/architecture_computation.svg)

A computation has three parts, and only the second one is long:

1. **Prepare**, in the GUI thread. The logic checks the input, takes a reference to the voxel
   buffers, and copies what is small: the parameters and the world coordinates.
2. **Work**, in a worker thread. It computes from the prepared data, on all the cores
   (`vtkSMPTools`).
3. **Finish**, in the GUI thread. The logic gives the results to the nodes and calls
   `done(success)`.

The logic describes these parts with functions and gives them to `StartInBackground`:

```cpp
this->GetAstroVolumeLogic()->StartInBackground(
  "Calculating the moment maps...",
  work,          // in the worker thread
  progress,      // returns 0-100, read by a timer of the GUI thread
  cancel,        // asks the work to stop
  finished,      // in the GUI thread, also after a cancel
  synchronous);  // true: return only at the end (scripts, tests)
```

`qSlicerAstroBackgroundRunner` runs them. The logic does not know this class: AstroVolume
registers it at the start. Without a user interface nothing is registered, and the same call
computes at once.

The filters of AstroSmoothing on the graphics card are the exception: they run in the GUI
thread, the one that uses OpenGL.

### Rules for the work

MRML and Qt are not thread safe. The work therefore:

- uses only what was prepared: voxel buffers held with a `vtkSmartPointer`, and values copied
  from the nodes. A buffer stays valid even if the user removes its node meanwhile;
- uses its own copy of the world coordinates (`CopyDisplayNodeForWorker`), because the
  functions of WCSLIB write in their `wcsprm` structure while the views use it too;
- never reads, changes or looks up a node of the scene, and never touches a widget;
- checks the request to cancel regularly.

When the scene is closed or the application quits, `cancelAndWaitAll()` stops the running
jobs first.

### From Python

The functions of the logics that are visible in Python return when the result is ready, so
the next line of a script can use it. See [Python scripting](../../user_guide/scripting.md).

## Reading a file

![Sequence diagram of the loading of a FITS file](../../images/architecture_loading.svg)

3D Slicer reads a file and makes its nodes in one step, in the GUI thread. SlicerAstro
separates the two:

- `vtkMRMLAstroFileRead` reads the voxels in a worker thread, with their range and noise;
- the usual reader of 3D Slicer then makes the nodes. The storage node finds the voxels
  already read (`TakePending`) and does not open the file again.

Everything that opens files in 3D Slicer (scenes, scripts, drag and drop) keeps working, since
the second step is the standard one. Files are read one after the other.

## Writing a file

Saving has the same parts in the opposite order. The storage node prepares the header and the
data (`PrepareWrite`), `vtkMRMLAstroFileWrite` writes the file in a worker thread, and
`FinishWrite` updates the node. The file is written under a temporary name: an existing file is
replaced only when the new one is complete.
