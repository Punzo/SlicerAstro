# SlicerAstro in 3D Slicer

SlicerAstro is also an extension of [3D Slicer](https://www.slicer.org). Use it if you
already work with 3D Slicer, or if you need SlicerAstro together with other extensions.
In all other cases, the [application](installation.md) is easier to install and can do
more (see [below](#differences-from-the-application)).

## Install the extension

1. Install the **Preview** release of [3D Slicer](https://download.slicer.org). SlicerAstro
   2.0 needs version 5.13.
2. In 3D Slicer, open **View › Extensions Manager** and search for **SlicerAstro**.
3. Click **Install**, then restart 3D Slicer.
4. Press `Ctrl+Shift+W` to open the [AstroWorkbench](workbench.md). The single modules are in
   the **Astronomy** category of the module list.

For a virtual reality headset, install the extension **SlicerVirtualReality** too.

## Differences from the application

Both contain the same modules and the same scientific libraries. The application uses its
own versions of 3D Slicer and VTK, with features that the extension cannot have yet.

| | Application | Extension |
| --- | --- | --- |
| Data formats, coordinates, moment maps, smoothing, 3DBarolo, sky search | yes | yes |
| Masks, sources and the tools of the Segment Editor | yes | yes |
| [Cubes larger than the memory of the graphics card](large_cubes_3d.md), in 3D | yes | no |
| Memory of the graphics card | found automatically | you enter it in the settings |
| Editing the mask of a large cube | fast: only the changed region is processed | slower |
| Extra RAM while editing a mask | none for the cube, compressed undo history | a copy of the cube, uncompressed undo history |
| Blank voxels (NaN) in 3D | transparent | depends on the graphics driver: they can look like solid blocks |
| Virtual reality with controllers | yes | yes, with SlicerVirtualReality |
| Virtual reality with bare hands, or on Linux with Wayland or passthrough | yes | no |
| Other modules of 3D Slicer, Extensions Manager | no | yes |
