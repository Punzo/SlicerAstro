# AstroPVSlice

A position-velocity (PV) slice cuts the cube along a straight line on the sky. It shows all the velocities along the line, without
the average that a velocity field makes ([From voxels to physics](../../concepts/products.md#position-velocity-slices)).

![A PV slice through the galaxies of WEIN069](../../images/workbench_pvslice.webp)

## Place the line

The line is drawn on the moment-0 map of the cube, in the panel and in the red view. The map is the one made by
[AstroMomentMaps](astromomentmaps.md); if there is none, it is computed from the voxels above 2σ.

| | |
|---|---|
| **Drag an end** | turns and stretches the line |
| **Drag the centre** | moves it |
| **RA, Dec, PA, Length** | the exact values; PA is counted from north towards east, 0–180° |
| **Centre on peak** | puts the line on the brightest pixel of the map |
| **Major axis** | puts the line through the centre of the emission, along its longest direction |

The ends of the line are on the great circle through its centre. **Major axis** takes the emission connected to the
centre of the line (above 5% of the peak of the map), and in it the pixels above 20% of its own peak: their intensity-weighted centre, and the axis of their largest second moment. In a galaxy with a companion or a tail, check the result
by eye.

## Read the slice

The yellow view has the angular offset along the line on one axis and the velocity on the other. The **3D view** buttons turn the
camera of the 3D view to the same slice:

| | |
|---|---|
| **Sky** | along the velocity axis, north up |
| **Along line** | the plane of the slice, seen from its edge |
| **Face-on** | the plane of the slice, seen from the front, velocity up |

For a curved structure use [AstroPVDiagram](astropvdiagram.md). Example: [Kinematics](../workbench/kinematics.md#example-a-position-velocity-slice).
