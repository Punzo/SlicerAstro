# SlicerAstro

**Interactive 3D visualization and analysis of astronomical data cubes.**

An observation of a spectral line is a data cube, with two positional dimensions and one spectral dimension. The 3D
view of a galaxy shows the distribution of its gas and its kinematics at the same time, and gives an immediate
overview of the structures in the data and of their coherence ([Punzo et al. 2017](https://arxiv.org/abs/1703.06651)).
A tidal tail is easy to recognise in this view, because its emission is coherent in all three dimensions. The third
axis is velocity: the view mixes morphology, kinematics and geometry
([Punzo et al. 2015](https://arxiv.org/abs/1505.06976)); a model is needed to separate them.

Tails, filaments and extraplanar gas are often close to the noise, and they are important to understand how galaxies
evolve ([Punzo et al. 2016](https://arxiv.org/abs/1609.03782)). Automated pipelines are necessary for large surveys;
visual inspection remains essential to control their results and to study the complex cases. SlicerAstro is made for
this work: linked 1D, 2D and 3D views, with interactive filtering, masking and modelling. It was developed for neutral
hydrogen (HI) and works with any spectral line in FITS format, such as CO, Hα and the cubes of integral-field
spectrographs.

SlicerAstro is free and open source. It is built on [3D Slicer](https://www.slicer.org) and runs on
Linux, Windows and macOS, on a server, and in virtual reality.

These pages are also an [ebook](https://www.davidepunzo.com/SlicerAstro/SlicerAstro.epub) (EPUB), to read them without a
connection.

![The AstroWorkbench of SlicerAstro](_static/AstroWorkbench.png)

::::{grid} 1 1 3 3
:gutter: 3

:::{grid-item-card} {tile}`download ui` Install
:link: user_guide/installation
:link-type: doc
The application for Linux, Windows and macOS.
:::

:::{grid-item-card} {tile}`run ui` Get started
:link: user_guide/getting_started
:link-type: doc
From an empty window to the first maps, in ten minutes.
:::

:::{grid-item-card} {tile}`module-welcome ui` Learn
:link: user_guide/workbench
:link-type: doc
The AstroWorkbench, part by part, with examples to follow.
:::
::::

## The path of a cube

This documentation follows the path of a cube, from the file to the physical result. The
[Concepts](concepts/index.md) explain the ideas behind each step.

::::{grid} 1 2 3 3
:gutter: 3

:::{grid-item-card} {tile}`fileData data` 1. Open
:link: user_guide/workbench/datasets
:link-type: doc
FITS cubes, images and masks, with their beam, noise and sky and spectral coordinates.
:::

:::{grid-item-card} {tile}`cube3d ui` 2. Look
:link: user_guide/workbench
:link-type: doc
Channel maps, position-velocity slices and volume rendering, linked in one window.
:::

:::{grid-item-card} {tile}`tabMask ui` 3. Select
:link: user_guide/workbench/selection
:link-type: doc
Sources and masks: from a source finder, or drawn in 3D.
:::

:::{grid-item-card} {tile}`module-moment-maps logic` 4. Measure
:link: user_guide/modules/index
:link-type: doc
Moment maps, spectra, fluxes and distances on the sky.
:::

:::{grid-item-card} {tile}`module-modelling logic` 5. Model
:link: user_guide/modules/astromodeling
:link-type: doc
The rotation of the gas, with tilted rings fitted to the cube.
:::

:::{grid-item-card} {tile}`telescope data` 6. Compare
:link: user_guide/modules/astrovo
:link-type: doc
Other data from the archives, on the same grid or as contours.
:::
::::

## Beyond the desktop

::::{grid} 1 2 3 3
:gutter: 3

:::{grid-item-card} {tile}`layers data` Large cubes
:link: user_guide/large_cubes_3d
:link-type: doc
Cubes larger than the memory of the graphics card.
:::

:::{grid-item-card} {tile}`globe base` On a server
:link: user_guide/web
:link-type: doc
SlicerAstro next to the data, used from a web browser.
:::

:::{grid-item-card} {tile}`headset ui` Virtual reality
:link: user_guide/virtual_reality
:link-type: doc
The cube in your hands, with controllers or bare hands.
:::

:::{grid-item-card} {tile}`terminal logic` Python
:link: user_guide/scripting
:link-type: doc
The same analysis, figures and movies from scripts.
:::

:::{grid-item-card} {tile}`module-workbench base` Architecture
:link: developer_guide/architecture
:link-type: doc
How the code is organised, for those who want to extend it.
:::

:::{grid-item-card} {tile}`copy ui` Cite
:link: about/citing
:link-type: doc
What to cite when SlicerAstro is used in a paper.
:::
::::

```{toctree}
:hidden:
:caption: Start here
:maxdepth: 1

user_guide/installation
user_guide/getting_started
user_guide/sample_data
user_guide/troubleshooting
```

```{toctree}
:hidden:
:caption: Learn
:maxdepth: 2

concepts/index
```

```{toctree}
:hidden:
:caption: Work with a cube
:maxdepth: 2

user_guide/workbench
user_guide/measurements
user_guide/modules/index
user_guide/scripting
```

```{toctree}
:hidden:
:caption: Beyond the desktop
:maxdepth: 2

user_guide/large_cubes_3d
user_guide/web
user_guide/virtual_reality
user_guide/extension
```

```{toctree}
:hidden:
:caption: Developer guide
:maxdepth: 2

developer_guide/build
developer_guide/architecture
developer_guide/testing
developer_guide/continuous_integration
```

```{toctree}
:hidden:
:caption: About
:maxdepth: 1

about/whats_new
about/roadmap
about/citing
about/credits
about/license
```
