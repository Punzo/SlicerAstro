# Tutorials

The tutorials go from the first look at a cube to a measurement. The first ones use **WEIN069**, an HI cube of a galaxy group behind the
Milky Way, with a tidal tail, from the WSRT survey of the Perseus-Pisces filament (Ramatsoku et al. 2016). Its mask and
catalogue, made with SoFiA 2, are the sample **WEIN069_MASK**. Both are on the Home page, one click away.

![WEIN069 in 3D: the volume rendering](../images/hero_3d.webp){width="60%"}

Each tutorial takes five to fifteen minutes. The first two are for everybody; then choose what you need.

## The basics

::::{grid} 1 2 2 2
:gutter: 3

:::{grid-item-card} {icon}`cube3d ui` A first look at a data cube
:link: first_cube
:link-type: doc
Load WEIN069, move through the channels, look at it in 3D.
:::

:::{grid-item-card} {icon}`layers ui` Datasets, products and views
:link: datasets_and_views
:link-type: doc
What is shown where: click a dataset, drag a result onto a view.
:::
::::

## From the cube to a measurement

::::{grid} 1 2 2 3
:gutter: 3

:::{grid-item-card} {icon}`tabMask data` Sources, masks and measurements
:link: sources_and_masks
:link-type: doc
The SoFiA mask and catalogue; distances on the sky.
:::

:::{grid-item-card} {icon}`lasso data` The Cloud Lasso
:link: cloud_lasso
:link-type: doc
Select a galaxy and its tail in 3D, and make your own mask.
:::

:::{grid-item-card} {icon}`module-moment-maps logic` Moment maps and spectra
:link: moments_and_profiles
:link-type: doc
The moment maps, the integrated spectrum and the line widths.
:::

:::{grid-item-card} {icon}`contour data` Contours
:link: contours
:link-type: doc
HI over an optical image, in units of column density.
:::

:::{grid-item-card} {icon}`module-modelling logic` Kinematics
:link: kinematics
:link-type: doc
A position-velocity slice, and a tilted-ring model of NGC 2403.
:::
::::

## More data

::::{grid} 1 2 2 2
:gutter: 3

:::{grid-item-card} {icon}`module-sky-search-vo data` The Antennae in the Virtual Observatory
:link: sky_search
:link-type: doc
Find an ALMA cube, cut a part of a MUSE survey, get survey images.
:::

:::{grid-item-card} {icon}`module-reproject logic` Reprojection and mosaics
:link: reproject
:link-type: doc
Another frame, wider channels, and a mosaic of two fields.
:::

:::{grid-item-card} {icon}`crop data` A part of a large cube
:link: large_cubes
:link-type: doc
Read only the box and the channels that you need.
:::

:::{grid-item-card} {icon}`share data` TOPCAT and Aladin with SAMP
:link: samp
:link-type: doc
Plot the catalogue in TOPCAT, and share the selections.
:::
::::

## Other ways to work

::::{grid} 1 2 2 2
:gutter: 3

:::{grid-item-card} {icon}`headset ui` WEIN069 in virtual reality
:link: astrovr
:link-type: doc
The cube in a headset: paint its mask and measure in 3D.
:::

:::{grid-item-card} {icon}`terminal base` Python scripting
:link: ../user_guide/scripting
:link-type: doc
The same steps from a script, and movies.
:::
::::

```{toctree}
:hidden:

first_cube
datasets_and_views
sources_and_masks
cloud_lasso
moments_and_profiles
contours
kinematics
sky_search
reproject
large_cubes
samp
astrovr
```
