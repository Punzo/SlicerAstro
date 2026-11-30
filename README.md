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

Installation
------------

- **SlicerAstro application**: 3D Slicer with SlicerAstro built in, which opens on
  the AstroWorkbench and works offline. Packages for Windows, Linux and macOS
  are on the [SlicerAstroApp releases](https://github.com/Punzo/SlicerAstroApp/releases)
  page.
- **3D Slicer extension**: install SlicerAstro from the Extensions Manager of
  3D Slicer (category *Astronomy*).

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

The documentation (user guide, modules, developer guide) is in
[`docs/`](docs/index.md); it will be published on Read the Docs, one version per
release. It is built with Sphinx and MyST, like the 3D Slicer documentation:

```bash
pip install -r docs/requirements.txt
sphinx-build docs docs/_build/html
```

Citing
------

If you use SlicerAstro, please cite:

Punzo, D., van der Hulst, J. M., Roerdink, J. B. T. M., Fillion-Robin, J. C.,
Yu, L. 2017, SlicerAstro: a 3-D interactive visual analytics tool for HI
data, Astronomy and Computing, 19, 45
([arXiv:1703.06651](https://arxiv.org/abs/1703.06651)).

See [Citing SlicerAstro](docs/about/citing.md) for the other references.

License
-------

SlicerAstro is distributed under the BSD 3-Clause License (see
[LICENSE](LICENSE)). The packages include third-party libraries with their
own licences (see [Licence](docs/about/license.md)).
