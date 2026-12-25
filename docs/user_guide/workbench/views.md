# Views

| View | Content |
|---|---|
| **Channel map** (XY) | the sky at one channel |
| **Position-velocity** (XZ, ZY) | the velocity against right ascension, or against declination |
| **3D** | the volume rendering of the cube, with its masks and measurements |
| **Plot** | spectra and rotation curves |

What each one shows best, and what it hides, is explained in
[Seeing in three dimensions](../../concepts/visualization.md). The voxels are drawn on the grid of the file;
the axes and the values under the cursor use the [coordinates](../coordinates.md) of the header.

The view clicked last has an amber border: it is the **active view**. Channel maps of the same data stay on the same
channel.

## The bars of the views

The bar at the top of a view gives what it shows, for example `XY · ch 41 · 2786.95 km/s`, and its buttons. Each
button does its action at once; its options are in the [settings](settings.md) and in the
[Export](export.md) tab.

**Slice views**

| | |
|---|---|
| {icon}`viewOrientation ui` Orientation | sky (XY) or position-velocity (XZ, ZY) |
| {icon}`layers ui` Layers | the data in the background and in the foreground, and the opacity |
| {icon}`beam ui` Beam | the ellipse of the beam (FWHM), at the bottom left |
| {icon}`wcsAxes ui` WCS axes | the coordinates along the borders, and a compass on the sky views |
| {icon}`colorBar ui` Colour bar | the colours with their values |
| {icon}`sliceIn3D ui` 3D | this slice, inside the 3D views |
| {icon}`viewFit ui` Fit | the data fitted to the view |
| {icon}`camera ui` Camera | a [figure](export.md) of this view |
| {icon}`viewMaximize ui` Maximize | this view alone, or back. A double click does the same |

**3D views**

| | |
|---|---|
| {icon}`eye ui` Eye | the volume rendering shown or hidden. The masks stay |
| {icon}`wcsAxes ui` WCS axes | the coordinates along the edges of the cube, with a grid behind the data |
| {icon}`beam ui` Beam | the resolution element in 3D: beam × spectral resolution |
| {icon}`colorBar ui` Colour bar | the colours of the rendering with their values |
| {icon}`viewOrientation ui` Look from | the camera on one side of the data: north, south, east, west, or along the spectral axis |
| {icon}`viewFit ui` Fit | the camera back to the start |
| {icon}`camera ui` Camera | a [figure](export.md) of this view |
| {icon}`headset ui` Headset | this view in [virtual reality](../virtual_reality.md) |
| {icon}`viewMaximize ui` Maximize | this view alone, or back |

## Colour bar

![The colour bars of a channel map and of the 3D view](../../images/workbench_axes.webp)

The bar is on the right side of the view and follows its display. In a slice view it goes from the lowest to the
highest value of the [2D Display](inspector.md#2d-display) tab, and values outside have the colour of the end. In a 3D
view it starts from the first value that is not transparent.

The values are in the unit of the data, with a suitable prefix: a map in Jy/beam with values of a few thousandths is
labelled in mJy/beam.

## Two 3D views

![Two 3D views: the cube and its smoothed copy](../../images/workbench_two_3d_views.webp)

The last layout of the header has two 3D views side by side, each with its own camera. It opens with the active cube
in both:

- **to compare two cubes**, for example before and after smoothing, drag the other one onto the second view;
- **to see one cube from two sides**, turn only one of the views.

A click on the card of the active dataset puts it in both again.

## Channel scrubber

![The channel scrubber](../../images/workbench_scrubber.webp)

The scrubber is the spectral axis of the active cube, drawn over its integrated spectrum. It gives the velocity or the
frequency, and the channel. Click or drag on it to go to a channel, then use the keys:

| | |
|---|---|
| `←` `→` or `↓` `↑` | previous or next channel |
| `Page Up`, `Page Down` | ten channels |
| `Home`, `End` | first or last channel |
| `Space` | play or pause |

## Status bar

The line at the bottom of the window gives the sky position, the velocity or frequency and the value of the voxel under
the cursor, and the beam of the data.

## Example: walk through a cube

1. Load **WEIN069** from the Home page. Its file has a frequency axis: to see velocities, set **Inspect › Coordinates › Spectrum** to
   **Radio velocity**.
2. Drag on the **channel scrubber**. The galaxies appear between about 2700 and 3000 km/s. Press `Space` to play the channels.
3. Hold `Shift` and move the mouse over a galaxy: the other views move to the same position. In the position-velocity view, the
   emission of a rotating galaxy is tilted, or has the shape of an "S".
4. Double-click the 3D view to enlarge it, and drag to turn the cube. The surfaces are at 3σ, 7σ and 15σ of the noise.
5. Click **Look from** to see the cube from the north, from the east or along the velocity. In **3D Display**, the **Quality**
   **Maximum** gives the finest picture.

![WEIN069 in 3D at the maximum quality](../../images/hero_3d.webp)

The largest galaxy is on the left (east), with gas extending away from its disk. Two smaller sources are to the west. The faint blobs
around them are noise above 3σ: a [mask](selection.md) separates the sources from the noise.

:::{important}
The third axis is the velocity, not the distance. The view shows what is connected in position and velocity, not the shape of the
galaxies in space: [The third axis is velocity](../../concepts/visualization.md#the-third-axis-is-velocity).
:::

Next: [Inspector](inspector.md).
