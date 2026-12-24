# Python scripting

SlicerAstro is scriptable in Python, like 3D Slicer: everything in the
interface (loading data, the modules, the views, the cameras) can be driven
from a script. The examples on this page use the WEIN069 sample, downloaded
the first time and then cached.

## Where Python runs

**The Python console.** The developer button of the header of the
Workbench (or `Ctrl+3`) shows the Python console below the views. It has
`slicer`, `qt`, `vtk` and `ctk` already imported; `Tab` completes names.
To run a script file from it:

```python
exec(open("/path/to/script.py").read())
```

**From the command line.** The application runs a script at start:

```bash
SlicerAstro --python-script /path/to/script.py
```

Add `--no-splash` to skip the splash screen, and `--no-main-window` for a
script without the interface (e.g. a batch of moment maps; the views are not
there, so no screenshots or movies). Close the application at the end with
`slicer.util.exit()`.

Python packages that are not in the application are installed in it with
`slicer.util.pip_install("package")`. NumPy and Astropy are included.

## Load a cube and read its data

The data of a cube are a NumPy array (velocity, Dec, RA), its FITS header is
in the attributes of the volume (`SlicerAstro.<KEYWORD>`), so Astropy builds
its WCS:

```{literalinclude} ../scripts/load_and_inspect.py
:language: python
```

In a script, `slicer.util.loadVolume` returns when the cube is loaded; only the
files opened from the interface are read in the background.

`slicer.util.arrayFromVolume` does not accept the volumes of SlicerAstro
(`vtkMRMLAstroVolumeNode`): read the array from the image data, as above.

## Run modules

Each module has a **parameters node** that holds its settings, and runs with
the **Apply** button of its panel. The long computations run in the
background: `slicer.qSlicerAstroBackgroundRunner().waitForJobs()` waits for
them. This script smooths WEIN069, computes the moment maps of the smoothed
cube and its integrated spectrum, and saves the moment-0 map as FITS:

```{literalinclude} ../scripts/run_modules.py
:language: python
```

The names of the settings are the methods of the parameters nodes (e.g.
`SetIntensityMin` of `vtkMRMLAstroMomentMapsParametersNode`): type
`parameters.Set` and `Tab` in the console to list them. The modules are
described in [Modules](modules/index.md).

## Rotate the 3D view

The camera of a 3D view is turned with `Azimuth` (about the vertical) and
`Elevation`; the **spin** of the view turns it on its own:

```{literalinclude} ../scripts/rotate_3d_view.py
:language: python
```

The application also has a 3D view for the virtual reality headset, hidden
until the headset starts. `layoutManager.threeDWidget(0)` may be that one:
the scripts look for the visible 3D view of the layout instead (the
`threeDWidget()` function in them).

## Make a movie

`slicer.qSlicerAstroMovieMaker` makes the movies of the
[Export](workbench/export.md) tab of the Workbench: the slices of a slice
view, or a turn of the camera of a 3D view. The MP4 and GIF files are written
by [FFmpeg](https://ffmpeg.org) (see [Movies](workbench/export.md#movies)).

This script makes two movies of WEIN069: a turn of the 3D view at the maximum
rendering quality, and the channel maps from the first channel to the last
one:

```{literalinclude} ../scripts/make_movies.py
:language: python
```

## Save figures and masks

`slicer.qSlicerAstroFigureMaker` saves a view as a figure, with the options of
the settings; those set here are kept in the settings too:

```python
figures = slicer.qSlicerAstroFigureMaker()
figures.format = "pdf"  # "png", "jpg", "tif", "pdf" or "eps"
figures.widthMillimeters = 88  # one column; 180: two columns; 0: as on the screen
figures.resolution = 300
path = figures.saveView(slicer.app.layoutManager().sliceWidget("Red").sliceView())
figures.waitForFiles()
```

`slicer.qSlicerAstroModelExporter` exports a mask as a 3D model:

```python
exporter = slicer.qSlicerAstroModelExporter()
exporter.format = "glb"  # or "obj"
path = exporter.exportMask(slicer.util.getNode("WEIN069_mask"))
```

Both return the path of the new file, in the folder of the figures. The
figures are written in the background: `waitForFiles` waits for them.

## Further reading

- the [script repository of 3D Slicer](https://slicer.readthedocs.io/en/latest/developer_guide/script_repository.html):
  examples for the views, the cameras, the markups, the segmentations;
- the [Python FAQ of 3D Slicer](https://slicer.readthedocs.io/en/latest/developer_guide/python_faq.html).
