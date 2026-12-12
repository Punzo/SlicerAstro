# Tutorials

The tutorials go step by step through the analysis of one data cube,
**WEIN069**, in the SlicerAstro application. WEIN069 is an HI cube of a
galaxy group in the Zone of Avoidance with a tidal tail, from the WSRT survey
of the Perseus-Pisces filament (Ramatsoku et al. 2016). It comes with a
SoFiA 2 mask and catalogue of its sources (sample **WEIN069_MASK**). Both are
samples of SlicerAstro, a click away on the Home page. The contours tutorial
also uses NGC 2403 (its HI cube and an optical image of the Digitized Sky
Survey), and the reprojection tutorial the two ALMA CO fields of the
Antennae galaxies. The Virtual Observatory tutorial finds data of the
Antennae in the archives, the SAMP tutorial sends WEIN069 to TOPCAT and
Aladin, and the last one loads a part of the HI cube of NGC 3198.

![WEIN069 in 3D: the volume rendering and the SoFiA mask](../images/hero_3d.webp)

::::{grid} 2
:gutter: 2

:::{grid-item-card} 1. A first look at a data cube
:link: first_cube
:link-type: doc
Load WEIN069, move through the channels, look at it in 3D, change the
colours.
:::

:::{grid-item-card} 2. Datasets, products and views
:link: datasets_and_views
:link-type: doc
A click on a dataset or on a product, a drag onto one view: what each
shows where.
:::

:::{grid-item-card} 3. Sources, masks and measurements
:link: sources_and_masks
:link-type: doc
The SoFiA mask and catalogue, editing a mask, measuring on the sky.
:::

:::{grid-item-card} 4. Moment maps, spectra and contours
:link: moments_and_profiles
:link-type: doc
Moment maps of the largest galaxy, the integrated spectrum, contours.
:::

:::{grid-item-card} 5. Contours
:link: contours
:link-type: doc
Contours of WEIN069 over its channel maps; the HI column density of
NGC 2403 over the DSS image.
:::

:::{grid-item-card} 6. Kinematics: PV slices and 3DBarolo
:link: kinematics
:link-type: doc
A position-velocity slice and a tilted-ring model of the largest galaxy.
:::

:::{grid-item-card} 7. WEIN069 in virtual reality
:link: astrovr
:link-type: doc
The cube in the headset, under the Milky Way or in your room: paint its mask and measure in 3D.
:::

:::{grid-item-card} 8. Reprojection and mosaics
:link: reproject
:link-type: doc
WEIN069 in Galactic coordinates with wider channels; a mosaic of two CO
fields of the Antennae.
:::

:::{grid-item-card} 9. The Antennae in the Virtual Observatory
:link: sky_search
:link-type: doc
The Sky page: an ALMA CO cube, a cutout of the MUSE survey, survey
images.
:::

:::{grid-item-card} 10. TOPCAT and Aladin with SAMP
:link: samp
:link-type: doc
WEIN069 to Aladin, its catalogue plotted in TOPCAT, positions and
selections both ways.
:::

:::{grid-item-card} 11. A part of a large cube
:link: large_cubes
:link-type: doc
Only a box on the sky and a range of channels of NGC 3198 read from the
file.
:::

:::{grid-item-card} Python scripting
:link: ../user_guide/scripting
:link-type: doc
The same steps from Python, a turning 3D view and movies.
:::
::::

```{toctree}
:hidden:

first_cube
datasets_and_views
sources_and_masks
moments_and_profiles
contours
kinematics
astrovr
reproject
sky_search
samp
large_cubes
```
