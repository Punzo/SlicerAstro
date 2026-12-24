# SlicerAstro

SlicerAstro is a free, open-source application to look at astronomical data cubes and to
analyse them, in 2D, in 3D and in virtual reality. It is made in particular for observations
of neutral hydrogen (HI), and works with any spectral-line data in FITS format.

With SlicerAstro you can explore a cube with its world coordinates, find and mask sources,
make moment maps, spectra and position-velocity diagrams, model rotating galaxies with
3DBarolo, and compare observations at different wavelengths. It is built on
[3D Slicer](https://www.slicer.org).

![The AstroWorkbench of SlicerAstro](_static/AstroWorkbench.png)

## Start here

::::{grid} 1 1 3 3
:gutter: 2

:::{grid-item-card} 1. Install
:link: user_guide/installation
:link-type: doc
The application for Linux, Windows and macOS.
:::

:::{grid-item-card} 2. Get started
:link: user_guide/getting_started
:link-type: doc
From an empty window to your first maps, in ten minutes.
:::

:::{grid-item-card} 3. Learn
:link: tutorials/index
:link-type: doc
Tutorials, step by step, from the first cube to 3DBarolo and virtual reality.
:::
::::

## Find what you need

::::{grid} 1 2 3 3
:gutter: 2

:::{grid-item-card} The window
:link: user_guide/workbench
:link-type: doc
Every part of the AstroWorkbench, and its shortcuts.
:::

:::{grid-item-card} Analysis modules
:link: user_guide/modules/index
:link-type: doc
What each module does, with its methods and references.
:::

:::{grid-item-card} Large cubes
:link: user_guide/large_cubes_3d
:link-type: doc
Cubes larger than the memory of the graphics card.
:::

:::{grid-item-card} On a server
:link: user_guide/web
:link-type: doc
SlicerAstro close to the data, in your web browser.
:::

:::{grid-item-card} Python
:link: user_guide/scripting
:link-type: doc
Run the analysis and make movies from scripts.
:::

:::{grid-item-card} Citing
:link: about/citing
:link-type: doc
What to cite when you use SlicerAstro in a paper.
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
:caption: Tutorials
:maxdepth: 2

tutorials/index
```

```{toctree}
:hidden:
:caption: User guide
:maxdepth: 1

user_guide/workbench
user_guide/coordinates
user_guide/measurements
user_guide/modules/index
user_guide/large_cubes_3d
user_guide/virtual_reality
user_guide/scripting
user_guide/extension
```

```{toctree}
:hidden:
:caption: On a server
:maxdepth: 1

user_guide/web
user_guide/web_setup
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
about/license
```
