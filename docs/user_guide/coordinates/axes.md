# The axes of the views

The axes read the coordinates of the data: they are computed from the header, and not from the screen.

![The WCS axes of a channel map and of the 3D view](../../images/workbench_axes.webp)

## The WCS axes

The **WCS axes** button in the bar of a view shows or hides them. In the 3D
views they are along the edges of the cube, with a grid on the faces behind
the data. The ticks and the grid are the same from all the sides and at every
zoom; where an axis is short on the screen only some of the numbers are shown,
two at least, inclined if they have no other room. When you look at the cube
from the front, the velocity axis goes away from you: it is a short line at a
corner of the cube. In a very small view it can be too short for two numbers,
and it is not drawn: zoom in, or turn the cube a little.

## The names

The third axis has the name of its real type, as in the FITS header and in the
channel scrubber: **FREQ** (frequency), **VRAD** (radio velocity), **VOPT**
(optical velocity), **VELO** (apparent radial velocity) or **WAVE**
(wavelength). The axes on the sky are **RA** and **Dec**, or in the other
frames the FITS names, e.g. **GLON** and **GLAT** for the Galactic longitude
and latitude (l and b).

The numbers and the names stay beside their edge, outside the cube, while you
turn it: when you zoom in on a source, they leave the view together with the
edges, and the grid stays. The buttons of the views are in [The bars of the
views](../workbench/views.md#the-bars-of-the-views).

## Without the axes

With the axes off, letters around the data give the directions: N, S, E and
W on the sky, and for the third axis **+v** and **-v** (velocity), **+f** and
**-f** (frequency) or **+w** and **-w** (wavelength), where the values grow
and where they decrease. North and east are those of the sky frame of the file
(Galactic north for a file in Galactic coordinates), whatever you choose in
Inspect.
