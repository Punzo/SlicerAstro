# Interface, views and services

This page describes the parts around the data: the Workbench, what is drawn in the views, the
search in the archives, and virtual reality.

## The Workbench

![The window of the Workbench with the class of each part](../../images/architecture_workbench.svg)

The Workbench is a Python module (`AstroWorkbenchLib`). The class `Workbench` creates the parts
of the window and connects them to the scene. Controls that need speed, or that the panels of
3D Slicer show too, are C++ widgets in `AstroVolume/Widgets`: the sections of the inspector, the
cards of the datasets, the axis of the channel scrubber.

The **Process** and **Model** tabs contain no copy of the modules: `PipelineStep` asks each
module for its panel (`createNewWidgetRepresentation()`) and gives it the active dataset. A new
option in a module therefore appears in the Workbench without more code.

All the colours and fonts are tokens of `qSlicerAstroTheme` (`accent`, `panel`, `muted`, …),
with one value for the dark theme and one for the light theme. A widget says its role
(`astroRole`), and the theme gives the colours. This documentation and its diagrams read the
same tokens.

## The views

The slice, 3D and plot views are those of 3D Slicer. SlicerAstro draws on them with
*displayable managers*, classes that follow the scene and own the actors of one view:

| Displayable manager | Draws | Views |
|---|---|---|
| `vtkMRMLAstroTwoDAxesDisplayableManager` | sky and spectral axes with their numbers | slice |
| `vtkMRMLAstroThreeDAxesDisplayableManager` | axes and grid around the cube | 3D |
| `vtkMRMLAstroBeamDisplayableManager` | the beam as an ellipse | slice |
| `vtkMRMLAstroBeam3DDisplayableManager` | the beam and the channel width as a solid | 3D |
| `vtkMRMLAstroColorBarDisplayableManager` | the colour bar | slice, 3D |

The volume rendering is that of VTK. The application adds the rendering of cubes that do not
fit in the memory of the graphics card, explained in
[Large cubes](../../user_guide/large_cubes_3d.md).

## The sky search

![The processes of the sky search](../../images/architecture_sky_search.svg)

An archive can answer after minutes, or never. The requests therefore run in separate Python
processes, not in threads: a process that hangs is stopped without effect on the window.

`qSlicerAstroVOJobManager` keeps the queue. It sends a job to a worker as one line of JSON, and
the worker answers with lines of JSON (progress, result, error). The results go into an SQLite
database; the browser shows its tables. A search is therefore still there after a restart.
The exchange with TOPCAT, Aladin or DS9 (SAMP) uses the same method, with its own process.

## Virtual reality

Virtual reality uses the SlicerVirtualReality extension for the headset. The `VR*.py` files of
the Workbench add the astronomical part:

| Files | Role |
|---|---|
| `VRSession`, `VRSetup` | start and stop; find the headset software |
| `VRScene` | the room and what is shown in it |
| `VRControls`, `VRNavigation` | controllers, movement, scale |
| `VRHands`, `VRGestures` | bare hands |
| `VRBrush`, `VRMarkups` | painting masks, measuring |
| `VRHints`, `VRMusic` | help in the headset, music |
