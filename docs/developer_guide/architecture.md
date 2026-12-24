# Architecture

SlicerAstro is a set of modules for [3D Slicer](https://www.slicer.org). 3D Slicer gives the
platform: the data model (MRML), the rendering (VTK), the widgets (Qt) and the Python
interpreter. SlicerAstro adds what astronomy needs: FITS files, world coordinates, the
analysis of spectral cubes, and an interface made for them.

The application and the [extension](../user_guide/extension.md) are built from the same
source code. The application adds its own versions of 3D Slicer and VTK, which render cubes
larger than the memory of the graphics card.

Three ideas explain most of the code:

1. **The scene is the only place of the data.** Cubes, masks, measurements and the
   parameters of every panel are nodes of one MRML scene. Modules do not send data to each
   other: they read and write the scene.
2. **Computation and interface are separate.** A computation is a C++ logic class that knows
   nothing about widgets. A panel, a Python script and a test call the same function.
3. **The window never waits.** Files and computations run in worker threads or processes. A
   worker does not touch the scene; its results enter the scene in the GUI thread.

```{toctree}
:maxdepth: 1

architecture/modules_and_data
architecture/computations
architecture/interface
```

## The layers

![The layers of SlicerAstro: interface, computation, data, libraries, platform](../images/architecture_layers.svg)

A layer uses the layers below it, never those above. The libraries depend on VTK only, not
on MRML: they can be tested, and used, without 3D Slicer.

| Library | Content | Built on |
|---|---|---|
| `vtkFits` | `vtkFITSReader`, `vtkFITSWriter`: cubes, images and masks in FITS format | CFITSIO, WCSLIB |
| `vtkAstroCoordinates` | `vtkAstroFrames`: celestial and spectral reference frames; `vtkAstroUnits` | ERFA |
| `vtkAstroReproject` | `vtkAstroReprojector`: change of grid and mosaics; `vtkAstroBeams`: common resolution; exact overlap of pixels (from astropy *reproject*) | `vtkAstroCoordinates`, WCSLIB |
| `vtkAstroImageFilters` | kernel, separable and intensity-driven gradient smoothing on the CPU | `vtkSMPTools` (TBB) |
| `vtkOpenGLFilters` | the same three filters on the graphics card | OpenGL |

The versions and the licences of the external libraries are in
[Dependencies](build/dependencies.md).

## How the parts work together

![The scene in the middle: the interface writes parameters, the logic reads and writes data, the views follow the events](../images/architecture_loop.svg)

Take a moment map as the example:

1. The panel writes the choices of the user in a parameters node.
2. The panel starts the logic of the module.
3. The logic reads the voxels and the world coordinates of the cube.
4. The logic puts the maps in the scene.
5. The scene sends events. The views draw the maps, and the Workbench adds them to the card
   of the cube.

The logic does not know who listens. This is why the same computation works from the
Workbench, from the interface of 3D Slicer, and from Python.

## Where to go in the code

| To change | Look in |
|---|---|
| how a FITS file is read or written | `vtkFits`, `AstroVolume/MRML/vtkMRMLAstroFileRead`, `vtkMRMLAstroFileWrite` |
| coordinates, frames, units | `vtkAstroCoordinates`, `AstroVolume/MRML/vtkMRMLAstroVolumeDisplayNode` |
| a computation | the `Logic` folder of its module |
| the panel of a computation | `qSlicerAstro<Name>ModuleWidget` of its module |
| masks, contours, presets | `AstroVolume/Logic/vtkSlicerAstroVolumeLogic` |
| colours, fonts, common controls | `AstroVolume/Widgets` (`qSlicerAstroTheme`) |
| axes, beams, colour bars | `AstroVolume/MRMLDM` |
| the main window | `AstroWorkbench/AstroWorkbenchLib` |
| virtual reality | `AstroWorkbench/AstroWorkbenchLib/VR*.py` |
| the archives and SAMP | `AstroVO` |

To add a module, copy the structure of `AstroMomentMaps`, described in
[Modules and data](architecture/modules_and_data.md).
