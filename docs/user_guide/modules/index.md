# Modules

Each step of the analysis is a module: a method, its options and its result. The pages of this section say what each module
computes, with the formulas, and where the method comes from. In the AstroWorkbench the modules are the tabs and the steps of
the [inspector](../workbench/inspector.md), and AstroVO is the page **Sky** (AstroStatistics is not in the Workbench); in 3D Slicer they are in the category **Astronomy** of the module selector.

| Step | Module | What it does |
|---|---|---|
| **Open** | {icon}`module-volume data` [AstroVolume](astrovolume.md) | data, display, contours and masks |
| | {icon}`module-sky-search-vo data` [AstroVO](astrovo.md) | search the archives of the Virtual Observatory |
| **Select** | {icon}`module-smoothing logic` [AstroSmoothing](astrosmoothing.md) | bring out faint emission |
| | {icon}`module-sofia-sources data` [AstroSoFiACatalog](astrosofiacatalog.md) | catalogues of sources |
| | {icon}`module-masking logic` [AstroMasking](astromasking.md) | crop the data, or blank a part |
| **Measure** | {icon}`module-moment-maps logic` [AstroMomentMaps](astromomentmaps.md) | intensity, velocity field, dispersion |
| | {icon}`module-profiles logic` [AstroProfiles](astroprofiles.md) | integrated spectrum, flux, line widths |
| | {icon}`module-statistics logic` [AstroStatistics](astrostatistics.md) | statistics in a region or a mask |
| | {icon}`module-pv-slice logic` [AstroPVSlice](astropvslice.md) | position-velocity along a line |
| | {icon}`module-pv-diagram logic` [AstroPVDiagram](astropvdiagram.md) | position-velocity along a curve |
| **Model** | {icon}`module-modelling logic` [AstroModeling](astromodeling.md) | tilted rings with 3DBarolo |
| **Compare** | {icon}`module-reproject logic` [AstroReproject](astroreproject.md) | another grid, frame or resolution; mosaics |

Three rules hold for all of them:

- **The voxels of the input are never changed.** The result is a new dataset, listed under the input.
- **Long computations run in the background.** The button shows the progress and can cancel it.
- **Blank voxels (`NaN`) are left out** of every sum.

The ideas behind the methods are in the [Concepts](../../concepts/index.md).

```{toctree}
:hidden:
:maxdepth: 1

astrovolume
astrovo
astrosmoothing
astrosofiacatalog
astromasking
astromomentmaps
astroprofiles
astrostatistics
astropvslice
astropvdiagram
astromodeling
astroreproject
```
