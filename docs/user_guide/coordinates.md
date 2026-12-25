# Coordinates

A FITS cube is a regular grid of voxels. Its header has the world coordinate
system (WCS): how to convert the index of a voxel to a position on the sky
and to a velocity, a frequency or a wavelength. This page explains what
SlicerAstro does with the two.

![The straight grid of the pixels of the file, and the curved lines of right ascension and declination](../images/scheme_grid.svg)

## The voxels stay on their grid

The 2D and 3D views draw the voxels **as they are in the file**, on their
grid of indices (I, J, K). The WCS is **not** applied to them: a cube is not
reprojected to be drawn, and the value under the cursor is the one in the
file.

Only these use the WCS:

- the [**axes**](coordinates/axes.md) of the slice views and of the 3D views: ticks, numbers and
  grid lines;
- the compass, the beam and the N, S, E and W letters;
- the values under the cursor, in the status bar;
- the [measurements](measurements.md) on the sky.

What follows from this:

- The box of a cube has the shape of its grid. One voxel has the same size on
  the screen along the three axes: the depth of the box is a number of
  channels, not a distance.
- In a wide field, or near a celestial pole, the grid lines are curved and
  the ticks are not equally spaced. The voxels are straight, the sky is not.
- Each axis shows the coordinate that varies along it. In a cube rotated by
  90° on the sky, Dec is along the horizontal axis and RA along the vertical
  one.
- The corners of an all-sky map are outside the projection: they have no
  position on the sky.
- Two cubes on different grids do not overlap voxel by voxel, also when they
  show the same field. [Reproject](#a-new-grid-reproject) one of them on the
  grid of the other.

## Choose the coordinates in Inspect

![Galactic coordinates and the optical velocity chosen in Inspect](../images/workbench_coordinates.webp)

**Coordinates**, in the *Inspect* tab of the inspector, sets how the
coordinates of the dataset are shown:

| | Choices |
|---|---|
| Sky | as in the file, ICRS, FK5 (J2000), FK4 (B1950), Galactic, Ecliptic (J2000), Supergalactic |
| Format | hours, minutes and seconds (degrees for Dec and for the other frames), or decimal degrees |
| Spectrum | as in the file, frequency, radio velocity, optical velocity |
| Spectral frame | as in the file, Barycentric, LSRK, LSRD, Geocentric, Topocentric, Galactocentric |
| Line | the rest frequency of the line, for the velocities |

In the picture the grid of the 3D view is tilted: the box follows the pixels of
the cube, aligned with RA and Dec, and the grid follows the coordinates chosen,
here Galactic.

The axes of the 2D and 3D views, the channel scrubber and the values under
the cursor change at once, all together. A choice that the header does not
allow (e.g. a velocity without a rest frequency) cannot be selected, and its
tooltip tells why.

These are choices of **display**: the voxels, their grid and the views stay
the same, only the numbers change. Two of them do more:

- **Radio** or **optical velocity** is also the velocity definition used by
  the modules (e.g. moment maps, 3DBarolo).
- **Line**, with *Apply*, changes the rest frequency of the data. It is saved
  in the file (`RESTFRQ`).

The radio velocity is v = c (f₀ − f) / f₀, the optical one
v = c (f₀ − f) / f, with f₀ the rest frequency.

## A new grid: Reproject

Galactic coordinates in Inspect write *l* and *b* on the axes, but the image
does not turn. To have new voxels, on another grid, use **Reproject** (the
*Reproject* step of [Process](workbench/inspector.md#process)). It computes a new
dataset, and the input stays as it is.

| To | Use |
|---|---|
| read the position or the velocity in another frame | Inspect |
| turn the cube with north up, or along the Galactic plane | Reproject |
| overlay or compare two datasets voxel by voxel | Reproject |
| change the pixel size, the channel width or the projection | Reproject |
| join several fields in a mosaic | Reproject |

See [AstroReproject](modules/astroreproject.md) for its options and
algorithms, and
[Reprojection and mosaics](workbench/reprojection.md) for examples.

```{toctree}
:hidden:

coordinates/axes
```
