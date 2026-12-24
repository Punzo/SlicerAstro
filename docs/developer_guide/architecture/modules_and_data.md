# Modules and data

This page describes the static structure: the modules, the classes of one module, and the
nodes that hold the data.

## The modules

![The modules and their dependencies](../../images/architecture_modules.svg)

**AstroVolume** is the common part. It defines the nodes of cubes and masks, draws the axes
and the beams, and holds the widgets of all the panels. Every other module depends on it.

The **processing modules** each do one step of the analysis. They are independent, with two
exceptions. The position-velocity modules use the logic of AstroMomentMaps, to make the map on
which the line is drawn. AstroReproject registers its engine in the AstroVolume logic
(`SetReprojectFunction`), so that the contours of a radio map can be drawn on an optical
image without a dependency of AstroVolume on AstroReproject.

**AstroWorkbench** computes nothing. It arranges the panels of the other modules in one
window.

## The classes of a module

A processing module has four classes. AstroMomentMaps is the example; the others have the
same structure.

![Class diagram of AstroMomentMaps](../../images/architecture_module_classes.svg)

| Class | Role |
|---|---|
| *Module* | The plugin that 3D Slicer loads. `setup()` registers the nodes and connects the logic to the AstroVolume logic. |
| *Logic* | The computation. No widgets, no questions to the user. |
| *ParametersNode* | The input, the options, the results and the progress. Saved with the scene. |
| *ModuleWidget* | The panel. It shows the parameters node and starts the logic. |

`Calculate…()` computes and returns when the result is ready: it is for scripts and tests.
`Start…()` returns at once and calls `done(success)` at the end: it is for the panels. Both
run the same code ([Computations and files](computations.md)).

A module folder has the same parts everywhere:

```text
AstroMomentMaps/
├── qSlicerAstroMomentMapsModule.*         the plugin
├── qSlicerAstroMomentMapsModuleWidget.*   the panel
├── Logic/                                 the computation
├── Resources/                             the icon
├── Testing/                               C++ and Python tests
└── Documentation/
```

The parameters nodes are in `AstroVolume/MRML`, not in the module: the Workbench and other
modules can read them without a dependency on the module.

## The data in the scene

![Class diagram of the MRML nodes](../../images/architecture_data_classes.svg)

The nodes of SlicerAstro extend those of 3D Slicer. The views, the scene files and the
Segment Editor therefore work with astronomical data as with any other data.

**A cube is three nodes.** `vtkMRMLAstroVolumeNode` holds the voxels and, as attributes
`SlicerAstro.<KEYWORD>`, the FITS header. Its display node holds the world coordinate system (a
WCSLIB `wcsprm`) and converts between voxels (IJK) and sky; it also holds the reference frame
chosen by the user. The storage node reads and writes the file. Images, moment maps and
position-velocity diagrams use the same classes.

**A mask is a segmentation.** The cube refers to it with the role `SlicerAstroMask`, and to
its contours with the role `SlicerAstroContours`. A mask has one segment for each source, so the tools of
the Segment Editor paint, erase and merge sources. In a FITS mask the value of a voxel is the number of
its source.

**A measurement is a markup.** `vtkMRMLAstroMeasurement` adds to the lines, angles and
curves of 3D Slicer the values on the sky: a great-circle separation instead of millimetres.

**A result knows its input.** It refers to the input with the role
`SlicerAstro.ProductOf`. The Workbench uses this reference to put the results in the card of
their cube.

Voxel arrays are shared, not copied. This rule matters: a cube of 2048³ voxels in 32-bit
floating point takes 32 GiB.
