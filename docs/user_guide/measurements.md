# Measurements on the sky

SlicerAstro measures on the data with the world coordinates (WCS) of the
**active dataset**: angular distances, lengths, areas and angles on the sky,
and velocity differences. 3D Slicer alone measures in millimetres, in the
plane of the slice.

```{list-table}
:header-rows: 1
:widths: 16 84

* - Tool
  - What it measures
* - [Distance](#distance)
  - **separation**: angular distance of the two points on the sky (great circle); **velocity difference** of the two points
* - [Path](#path)
  - **sky length** along the curve; **separation** of its two points farthest apart; **velocity difference**: the range of the velocities of its points (highest minus lowest)
* - [Region](#region)
  - **sky length** (perimeter) and **sky area**: solid angle enclosed by the curve, when it lies in one channel
* - [Angle](#angle)
  - **sky angle**: angle at the vertex between the great circles to the two other points, when the three points lie in one channel
* - Points
  - the sky position and the velocity of each point
```

## Make a measurement

1. Open the **Measure** tab of the inspector and choose a tool. The same tools
   are in the header of the Workbench.
2. Click the points in a slice view or in the 3D view. A right click ends a
   path or a region.
3. Drag a point to correct it: the values change at once.

The list of the tab shows every measurement with its values. A click shows the
values below, a double click moves the views to it, the eye hides it and the
bin deletes it. The main values are also written beside the measurement in the
views.

## Distance

![The separation of the two galaxies of WEIN069, in a channel map and in 3D](../images/workbench_measure.webp)

A line between two points. Both points are here in the same channel, on the
two galaxies of WEIN069: they are 6.5′ apart, and the velocity difference is
zero. With points in different channels the line crosses the cube in 3D, and
the velocity difference is that of their channels.

## Path

![The length of the HI emission of NGC 2403 along a path in a channel map](../images/workbench_measure_path.webp)

A curve through the points, e.g. along a spiral arm, a tail or a filament. The
**sky length** follows the curve (22.5′ here), the **separation** is the
straight distance between its two farthest points (18′).

## Region

![The area of the HI emission of NGC 2403 in a channel map](../images/workbench_measure_region.webp)

A closed curve around a source: its perimeter and its area on the sky. The area
is measured when all the points are in one channel.

## Angle

![The angle between two sides of the HI emission of NGC 2403 in a channel map](../images/workbench_measure_angle.webp)

Three points in one channel: the second one is the vertex. The angle is
measured on the sky with the WCS, between the great circles from the vertex to
the two other points. It is not the angle drawn on the screen: in a small field
like this one the two are the same, in a wide map they can differ by many
degrees (at Dec 60° in a plate carrée map, 45° on the screen can be 65° on the
sky).

## Units and data

- Angles are in arcsec, arcmin or degrees, areas in arcsec², arcmin² or deg².
- Velocities are in km/s, with the velocity definition of the data (**VRAD** or
  **VOPT**).
- The values are updated when another dataset becomes active. Without world
  coordinates, the measurements of 3D Slicer are used.
- In 3D Slicer without the Workbench, the measurements are the markups of the
  *Markups* module and of its toolbar (line, open curve, closed curve, angle):
  the values are in the *Measurements* section of the module.

Tutorial: [Measure on the sky](../tutorials/sources_and_masks.md#measure-on-the-sky).
