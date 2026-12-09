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

The **Screen Capture** module of 3D Slicer records the views: a turn of the
3D view, a sweep of the slices (the channels of a cube), and makes a video
with [ffmpeg](https://ffmpeg.org). Install ffmpeg first (Linux: the `ffmpeg`
package; macOS: Homebrew), or choose it in the Screen Capture module (on
Windows it can download it).

This script makes two movies of WEIN069 in `~/SlicerAstro/Movies`: a full
turn of the 3D view at the maximum rendering quality, and the channel maps
from the first channel to the last one:

```{literalinclude} ../scripts/make_movies.py
:language: python
```

The same movies can be made without code in the **Screen Capture** module
(*Utilities* in the module list of 3D Slicer).

## Further reading

- the [script repository of 3D Slicer](https://slicer.readthedocs.io/en/latest/developer_guide/script_repository.html):
  examples for the views, the cameras, the markups, the segmentations;
- the [Python FAQ of 3D Slicer](https://slicer.readthedocs.io/en/latest/developer_guide/python_faq.html).
