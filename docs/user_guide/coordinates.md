# Coordinates

A FITS cube is a regular grid of voxels. Its header has the world coordinate
system (WCS): how to convert the index of a voxel to a position on the sky
and to a velocity, a frequency or a wavelength. This page explains what
SlicerAstro does with the two.

## The voxels stay on their grid

The 2D and 3D views draw the voxels **as they are in the file**, on their
grid of indices (I, J, K). The WCS is **not** applied to them: a cube is not
reprojected to be drawn, and the value under the cursor is the one in the
file.

Only these use the WCS:

- the **axes** of the slice views and of the 3D views: ticks, numbers and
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

## The axes

![The WCS axes of a channel map and of the 3D view](../images/workbench_axes.webp)

The **WCS axes** button in the bar of a view shows or hides them. In the 3D
views they are along the edges of the cube, with a grid on the faces behind
the data. The ticks and the grid are the same from all the sides and at every
zoom; where an axis is short on the screen only some of the numbers are shown,
two at least, inclined if they have no other room. When you look at the cube
from the front, the velocity axis goes away from you: it is a short line at a
corner of the cube. In a very small view it can be too short for two numbers,
and it is not drawn: zoom in, or turn the cube a little.

The third axis has the name of its real type, as in the FITS header and in the
channel scrubber: **FREQ** (frequency), **VRAD** (radio velocity), **VOPT**
(optical velocity), **VELO** (apparent radial velocity) or **WAVE**
(wavelength). The axes on the sky are **RA** and **Dec**, or in the other
frames the FITS names, e.g. **GLON** and **GLAT** for the Galactic longitude
and latitude (l and b).

The numbers and the names stay beside their edge, outside the cube, while you
turn it: when you zoom in on a source, they leave the view together with the
edges, and the grid stays. The buttons of the views are in [The bars of the
views](workbench.md#the-bars-of-the-views).

With the axes off, letters around the data give the directions: N, S, E and
W on the sky, and for the third axis **+v** and **-v** (velocity), **+f** and
**-f** (frequency) or **+w** and **-w** (wavelength), where the values grow
and where they decrease. North and east are those of the sky frame of the file
(Galactic north for a file in Galactic coordinates), whatever you choose in
Inspect.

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
*Reproject* step of [Process](workbench.md#process)). It computes a new
dataset, and the input stays as it is.

| To | Use |
|---|---|
| read the position or the velocity in another frame | Inspect |
| turn the cube with north up, or along the Galactic plane | Reproject |
| overlay or compare two datasets voxel by voxel | Reproject |
| change the pixel size, the channel width or the projection | Reproject |
| join several fields in a mosaic | Reproject |

See [AstroReproject](modules/astroreproject.md) for its options and
algorithms, and the tutorial
[Reprojection and mosaics](../tutorials/reproject.md).
