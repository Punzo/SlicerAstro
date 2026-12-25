<img src="SlicerAstroIcon.png" alt="SlicerAstro" width="160">

SlicerAstro
===========

SlicerAstro is an extension of [3D Slicer](https://www.slicer.org) for the
interactive 3D visualisation and analysis of astronomical data cubes and
images, in particular of neutral hydrogen (HI) and other spectral-line
observations.

- **Data**: FITS images and data cubes (also `.fits.gz` and `.fz`) with
  their world coordinates (WCS), FITS masks (SoFiA), source catalogues.
- **Visualisation**: 2D views with WCS axes and beam, 3D volume rendering,
  contours, masks, channel maps, measurements on the sky.
- **Analysis**: smoothing (CPU and GPU), masking, statistics, profiles,
  moment maps, position-velocity slices and diagrams, kinematic modelling
  with [3DBarolo](https://github.com/editeodoro/Bbarolo).
- **Reprojection**: regridding on the sky and in frequency/velocity with
  celestial and spectral reference frames, flux-conserving resampling,
  common and target beams, mosaics.
- **AstroWorkbench**: the SlicerAstro interface around the views: datasets,
  channel scrubber, smoothing, masks, moment maps, profiles, position-velocity
  diagrams, 3DBarolo models, reprojection and saved scenes.

![The AstroWorkbench with the HI cube WEIN069: channel map, position-velocity slice and 3D view](docs/_static/AstroWorkbench.png)

<table>
<tr>
<td width="50%"><img src="docs/images/astrovr_scene.webp" alt="AstroVR: WEIN069 in the orb, under the Milky Way"></td>
<td width="50%"><img src="docs/images/astrovr_mask.webp" alt="AstroVR: the SoFiA mask of WEIN069 in the orb"></td>
</tr>
<tr>
<td colspan="2" align="center"><b>AstroVR</b>: the data in a virtual reality headset, under the Milky Way or in your room, moved with the controllers or the bare hands, masks painted in 3D (Linux and Windows)</td>
</tr>
<tr>
<td><img src="docs/images/hero_3d.webp" alt="Volume rendering of WEIN069"></td>
<td><img src="docs/images/hero_mask.webp" alt="The SoFiA mask of WEIN069 in 3D"></td>
</tr>
<tr>
<td align="center">Volume rendering of the HI cube WEIN069</td>
<td align="center">Its SoFiA sources, one segment each</td>
</tr>
<tr>
<td><img src="docs/images/workbench_moments.webp" alt="Moment maps of WEIN069"></td>
<td><img src="docs/images/workbench_model.webp" alt="A 3DBarolo model of WEIN069"></td>
</tr>
<tr>
<td align="center">Moment maps from the SoFiA mask</td>
<td align="center">A tilted-ring model with 3DBarolo</td>
</tr>
</table>

Installation
------------

**The SlicerAstro application (recommended)**: 3D Slicer with SlicerAstro
built in. It opens on the AstroWorkbench, contains everything it needs
(virtual reality included) and works offline. Packages for Windows, Linux
and macOS are on the
[SlicerAstroApp releases](https://github.com/Punzo/SlicerAstroApp/releases)
page.

**The 3D Slicer extension**: if you already work in 3D Slicer, add
SlicerAstro from its Extensions Manager (category *Spectral Imaging*). The modules
and the AstroWorkbench run in the interface of 3D Slicer, together with the
other extensions. The extension follows the release cycle of 3D Slicer; for
the complete experience (the whole application in the SlicerAstro theme,
the Python packages of the sky search included, virtual reality with bare
hands on Linux), use the application.

See [Installation](docs/user_guide/installation.md).

To build SlicerAstro from source, see the
[developer guide](docs/developer_guide/build.md).

Modules
-------

The modules are in the **Astronomy** category of the module selector.

| Module | Description |
| --- | --- |
| [AstroWorkbench](docs/user_guide/workbench.md) | The SlicerAstro interface around the views. |
| [AstroVolume](docs/user_guide/modules/astrovolume.md) | Loads FITS data and sets how they are shown. |
| [AstroSmoothing](docs/user_guide/modules/astrosmoothing.md) | Box, Gaussian and intensity-driven gradient smoothing. |
| [AstroMasking](docs/user_guide/modules/astromasking.md) | Blanks or crops the data with a region of interest or a segmentation. |
| [AstroStatistics](docs/user_guide/modules/astrostatistics.md) | Statistics and total flux in a region or in the segments of a mask. |
| [AstroProfiles](docs/user_guide/modules/astroprofiles.md) | Integrated spectra. |
| [AstroMomentMaps](docs/user_guide/modules/astromomentmaps.md) | Moment maps: integrated intensity, velocity field, velocity dispersion. |
| [AstroPVSlice](docs/user_guide/modules/astropvslice.md) | Interactive position-velocity slice along a line. |
| [AstroPVDiagram](docs/user_guide/modules/astropvdiagram.md) | Position-velocity diagram along a curved path. |
| [AstroModeling](docs/user_guide/modules/astromodeling.md) | Tilted-ring models of disk galaxies with 3DBarolo. |
| [AstroReproject](docs/user_guide/modules/astroreproject.md) | Reprojection, resampling and mosaicking. |
| [AstroSoFiACatalog](docs/user_guide/modules/astrosofiacatalog.md) | SoFiA and other source catalogues on the data. |
| [AstroVO](docs/user_guide/modules/astrovo.md) | Searches the Virtual Observatory archives and imports their data (sky search). |

Documentation
-------------

- [Getting started](docs/user_guide/getting_started.md): from an empty window
  to the first maps, in ten minutes.
- [The AstroWorkbench](docs/user_guide/workbench.md), part by part, with
  examples to follow step by step.
- [Python scripting](docs/user_guide/scripting.md): run the modules, turn the
  3D view and make movies from Python.

The documentation (concepts, user guide, modules, developer guide) is in
[`docs/`](docs/index.md) and published on Read the Docs:
<https://slicerastro.readthedocs.io>.

```bash
pip install -r docs/requirements.txt
sphinx-build docs docs/_build/html
```

Citing
------

If you use SlicerAstro, please cite:

Punzo, D., van der Hulst, J. M., Roerdink, J. B. T. M., Fillion-Robin, J. C.,
Yu, L. 2017, SlicerAstro: a 3-D interactive visual analytics tool for HI
data, Astronomy and Computing, 19, 45, doi:[10.1016/j.ascom.2017.03.004](https://doi.org/10.1016/j.ascom.2017.03.004)
([arXiv:1703.06651](https://arxiv.org/abs/1703.06651)).

SlicerAstro is registered in the Astrophysics Source Code Library (ASCL) as
[ascl:1611.021](https://ascl.net/1611.021) (indexed in ADS as
[2016ascl.soft11021P](https://ui.adsabs.harvard.edu/abs/2016ascl.soft11021P)).

See [Citing SlicerAstro](docs/about/citing.md) for the other references.

License
-------

SlicerAstro is distributed under the BSD 3-Clause License (see
[LICENSE](LICENSE)). The packages include third-party libraries with their
own licences (see [Licence](docs/about/license.md)).
