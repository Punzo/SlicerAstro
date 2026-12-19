# AstroWorkbench

The AstroWorkbench is the interface of SlicerAstro: the datasets, the views
and the tools for spectral cubes, in one window. The SlicerAstro application
opens on it. In 3D Slicer, `Ctrl+Shift+W` (or the **Astro Workbench**
module) opens it in place of the interface of 3D Slicer, and the same keys
go back.

![The parts of the AstroWorkbench](../images/workbench_parts.webp)

1. [Header bar](#header-bar): layouts of the views, tools, markups, theme,
   help, settings.
2. [Rail](#rail): Home, Scenes, Data, Sky.
3. [Datasets](#datasets): the loaded data, with previews and their products.
4. [Views](#views): channel maps, position-velocity slices, moment maps, 3D
   and plots, each with its view bar.
5. [Channel scrubber](#channel-scrubber): the spectral axis over the
   integrated spectrum.
6. [Inspector](#inspector): Inspect, 2D Display, 3D Display, Contours, Mask,
   Sources, Measure, Process and Model.
7. [Status bar](#status-bar): the coordinates and the value under the
   cursor.

## Header bar

![The header bar](../images/workbench_header.webp)

From left to right:

- the **title** and the name of the active dataset;
- the **layouts** of the views: one view, three views (channel map,
  position-velocity along declination and 3D), four views, views with a
  plot (spectra, rotation curves), and the 3D view above three slice views
  (the channel map and the two position-velocity views). The button of the
  layout shown is selected, also when another module changed it;
- the **tools** of the views (one at a time):

  | Tool | |
  |---|---|
  | Navigate | pan, zoom and move through the channels (the default) |
  | Crosshair | the same position in all the views |
  | Slice intersections | the lines of the slices of the other views |
  | Colour function | left-drag in a view: in 2D the contrast (left-right) and brightness (up-down), in 3D the colour function along the data values and its opacity |

- the **markups**, measured on the sky (see [Measure](#measure)): Points,
  Line (angular separation and velocity difference), Curve, Closed curve
  (perimeter and area), Angle and a box (ROI). Click to place, `Esc` or a
  right click to stop;
- on the right: the **theme** (dark or light, `Ctrl+Shift+T`),
  **About SlicerAstro** (`F1`), the **settings**, the **Python console**
  (`Ctrl+3`), the **error log** (`Ctrl+0`, see [Error log](#error-log)) and
  the way back to the **full 3D Slicer** interface (`Ctrl+Shift+W`).

## Rail

The rail on the left switches between the activities:

- **Home**: the welcome page;
- **Scenes**: the saved scenes;
- **Data**: the datasets and the views (the usual place);
- **Sky**: the sky search of the Virtual Observatory, in place of the views
  (see [AstroVO](modules/astrovo.md) and the tutorials
  [The Antennae in the Virtual Observatory](../tutorials/sky_search.md) and
  [TOPCAT and Aladin with SAMP](../tutorials/samp.md)). Data imported from
  it are shown in the views.

### Home

![The Home page](../images/workbench_home.webp)

The Home page replaces the views and the panels:

- **Open data**, **Scenes**, **Search the sky** and **Learn** (this
  documentation);
- **Recent**: the files and scenes opened last (newest first, up to 50),
  each with its kind, its folder and when it was opened; a click opens it
  again. The list scrolls when it is long, and *Clear history* empties it;
- **About SlicerAstro** and **Settings**, below Recent;
- **Sample data**: a click downloads a sample (once, then it is cached) and
  opens it;
- the **theme**: dark, light, or as the operating system.

It opens when the Workbench starts without data. Loading data, or **Scenes**
or **Data**, brings the views back. In 3D Slicer, the same page in one
column is the **Welcome** module.

### Open data

**Open** (in Home and in Datasets), and files dropped on the window, load
FITS data, masks, SoFiA catalogues, pictures and scenes, in the right order
(the data first, the catalogues last). The page of files replaces the views:

- When one FITS file is chosen, a panel next to the files chooses its
  extension (e.g. DATA or STAT of a MUSE cube) and a part of it (pixel and
  channel ranges, with the memory each takes). Only those voxels are read.
  Large files offer a part by default (see [Settings](#settings)). Tutorial:
  [A part of a large cube](../tutorials/large_cubes.md).
- **Import the folder** loads all the files of the folder that SlicerAstro
  opens.
- Packages (tar, zip) are unpacked next to them. A page lists their files
  with the data ticked, and only the files chosen are loaded. Packages
  chosen in the *Add data* dialog of 3D Slicer open the same page.

## Datasets

![The Datasets list](../images/workbench_datasets.webp)

Each dataset (cube, image or spectrum) has a card: a preview computed from
the data (the moment-0 map of a cube) and its integrated spectrum, the size,
chips with the channel width, the line and the beam, and the bin, which
removes the dataset (and its products if you choose). The **active**
dataset, the one shown in the views, has an amber outline. Under the card
are its **products**: masks, catalogues, moment maps, smoothed or blanked
cubes, PV diagrams, reprojected data, models. A **dot** says where each is
shown (amber: the active view, green: another view). The contours drawn
over the dataset are products too, one per source (e.g. **HI contours ·
NGC2403**, the contours of another dataset). The filter at the top finds
datasets by name, object or line.

### Show data in the views

| Action | Result |
|---|---|
| click a card | the dataset active, in all the views, fitted (data on the same sky grid keep the channel) |
| click the active card | the dataset back in every view: the products shown in its place and the data dropped on single views go away |
| click a cube product | in place of the dataset in all its views, the dataset still active; click again: the dataset back |
| click a map product | in one view (the one already showing a map, otherwise the bottom right view, otherwise the top left one); already in a view (e.g. dragged there, or after Compute): the dataset back |
| click a mask, a catalogue | shown in all the views, or hidden |
| click contours | shown in the views showing their dataset, or hidden |
| click a profile | in the plot, or out of it |
| right-click a product | rename or delete it (with the products made from it) |
| the arrow of a card | its products shown or hidden, the dataset not opened |
| drag a card or a product onto a view | shown in that view only (3D view: a cube rendered; plot view: the spectrum of a cube; a mask or contours: in that view too, if it shows their dataset) |

The **Show** buttons of the result cards in the Process panels do the same
as a click on the product; they say **Hide** while the product is in a
view, however it got there, as the dot of its row. Two or three moment maps
computed are each shown in a slice view (the layout changes to the four
views if it has fewer slice views). Tutorial:
[Datasets, products and views](../tutorials/datasets_and_views.md), each
case on WEIN069.

## Views

The views show the active dataset:

- **Channel map** (XY): the sky plane at one channel;
- **Position-velocity** slices (XZ along right ascension, ZY along
  declination), and the PV slices and diagrams of Process;
- **3D**: the volume rendering of the cube, its masks and markups;
- **Plot**: the spectra of Profiles and the rotation curves of Model.

The view clicked last has an amber border. It is the **active view**, and
the scrubber moves it. The channel maps showing the same voxels stay linked
(the same channel).

### The bars of the views

Each view has a bar with what it shows (e.g. `XY · ch 41 · 2786.95 km/s`)
and its buttons.

Slice views:

| Button | |
|---|---|
| Orientation | sky plane (XY), or position-velocity (XZ, ZY) |
| Layers | the data shown (background, foreground and its opacity) |
| Beam | the beam of the data (FWHM ellipse), bottom left |
| WCS axes | the world coordinates along the borders |
| Slice in 3D | this slice in the 3D views |
| Fit | the data fitted to the view |
| Maximize | this view alone, or back to the layout (double-click does the same) |

3D views:

| Button | |
|---|---|
| Eye | the volume rendering shown or hidden (the masks stay) |
| Beam | the 3D resolution element (beam × spectral resolution) |
| Look from | the data seen from an axis: north, south, east, west, along the velocity |
| Fit | the camera reset to the data |
| Headset | this view in the virtual reality headset (see [Virtual reality](virtual_reality.md)) |
| Maximize | this view alone, or back to the layout |

The slice views also show a compass (north and east) and a scale bar.

## Channel scrubber

![The channel scrubber](../images/workbench_scrubber.webp)

The scrubber below the views is the spectral axis of the active cube over its
integrated spectrum, with the velocity (or frequency) and the channel number.

| | |
|---|---|
| click or drag on the spectrum | go to that channel (the scrubber then takes the keys below) |
| `←` `→`, `↓` `↑` | previous or next channel |
| `Page Up`, `Page Down` | ten channels forward or back |
| `Home`, `End` | first or last channel |
| `Space` | play or pause the channels |

## Inspector

The inspector on the right has nine tabs, each with an icon and its name.
In a narrow inspector, 2D Display and 3D Display are named 2D and 3D, and
then only the open tab shows its name (the others their icon, the name in
the tooltip). All of them work on the active dataset. **Inspect**, **2D
Display**, **3D Display** and **Contours** can also work on one of its
products (e.g. a moment map), chosen at the top of these four tabs when the
dataset has products.

### Inspect

The facts of the data (size, axes, units, noise), then:

- **Coordinates**: how the coordinates of the dataset are shown (sky frame
  and format, spectral axis and frame; by default as in the file), with the
  coordinates of the centre of the data. **Line**: the rest frequency of a
  cube in frequencies (a line of the list, or *Other frequency…* and its
  value), or the line of an optical cube in wavelengths; **Apply** computes
  the velocities with it, and it is saved in the file (`RESTFRQ`).
- **Beam**: the beam of the data, also to enter or estimate one when the
  header has none.
- **Header**: the FITS keywords, with a filter.

### 2D Display

![2D Display: the colours of WEIN069](../images/workbench_inspector_display.webp)

The 2D colours: the colour table (Observatory, magma, viridis, grey...),
reversed, inverted, logarithmic or smooth, and the histogram of the data
with the noise σ and the window of the colours (drag its edges, type the
minimum and maximum, or choose a percentage of the values). Tutorial:
[A first look at a data cube](../tutorials/first_cube.md#change-the-colours).

### 3D Display

The volume rendering of a cube (images and spectra are not rendered in
3D):

- the **colour function** (named e.g. "Surfaces at 3σ, 7σ, 15σ"), its
  shift, stretch and opacity, and **Shown in 3D**;
- the **box** that crops the rendering: show it, crop, fit it to the cube,
  or measure the noise σ inside it;
- the **quality**: Adaptive (lower while the view moves), Normal, Maximum.

![3D Display: the Advanced part](../images/workbench_inspector_rendering.webp)

**Advanced** (closed at the start) changes the rendering by hand:

- **Projection**: Composite (the surfaces and the emission, the default),
  Maximum or Minimum (the maximum or minimum value along each line of
  sight).
- **Opacity and colour**: the curves of the colour function, along the data
  values with an axis in units of σ. Click to add a point, drag it to move
  it, double-click a colour point to change its colour; `Delete` removes the
  selected point (the first and last points stay). The selected point can
  also be typed: its value (and in σ), its opacity and its colour.
- **Light**: shading, smooth surfaces (on by default), and the ambient,
  diffuse and specular light and the shininess of the surfaces.
- **Voxels**: interpolated (smooth) or nearest (the voxels as blocks).

The changes are kept when the noise σ changes. Choosing the colour function
again in the list undoes them.

### Contours

![Contours of WEIN069 at 3σ, 6σ and 12σ](../images/workbench_contours.webp)

Contour levels over the data, in units of the noise (σ), in data values or
in HI column densities, with their colours. The source can be the dataset
itself or another dataset, e.g. HI contours over an optical image (the data
are reprojected on the grid shown). Tutorial: [Contours](../tutorials/contours.md).

### Mask

![The Mask tab: the SoFiA segments of WEIN069](../images/workbench_mask.webp)

The **mask** of the dataset is a segmentation: one segment per source or
region, e.g. the segments of a SoFiA mask. The tab lists the segments, shows
or hides each of them, and adds or deletes them. **Edit** opens the Segment
Editor of 3D Slicer in the tab (with the **Cloud Lasso** of SlicerAstro, and
**Undo** and **Redo** above the effects); leaving the tab ends the editing.
**Export** saves the mask as a FITS mask. Tutorial:
[Sources, masks and measurements](../tutorials/sources_and_masks.md).

Masks are attached to their cube by the WCS, also masks of a part of the
cube. They are copied to smoothed cubes, cutouts and moment maps.

A dataset has one mask. A mask loaded before its cube is attached when the
cube is loaded. When the dataset has a mask with segments already, loading
another mask of it asks whether to **Replace** it (the catalogues of the
old mask move to the new one), **Merge** the two masks (the segments of
the file are added), or **Cancel**. Deleting a mask keeps its catalogues:
they stay on the cube.

### Sources

![The Sources tab: the SoFiA catalogue of WEIN069](../images/workbench_sources.webp)

The catalogues of sources of the dataset (SoFiA or other catalogues), in a
table, and their points in the views. **Import** adds a catalogue,
**Export** saves it with the changes, and the bin removes it (after a
confirmation in the tab). A click on a row goes to the source; a click on a
point selects its row. The table is editable (the cells changed are marked,
their tooltip gives the value they had); with **Move** the points are
dragged in the views; **Add source** and **Delete** add and remove sources.
**Show** sets where the points are shown (3D views, slice views, names),
their colours and size. Tutorial:
[Sources, masks and measurements](../tutorials/sources_and_masks.md#the-catalogue);
module: [AstroSoFiACatalog](modules/astrosofiacatalog.md).

### Measure

![The Measure tab: the separation of the two galaxies](../images/workbench_measure.webp)

The **Measure** tab measures on the sky with the tools of the header: a
**Distance** (angular separation and velocity difference), an **Angle**,
**Points**, a **Path** (its length and the range of its velocities), a
**Region** (perimeter and area) and a **Box**. The list shows each markup
with its values; a click shows them below, a double click moves the views
to it, the eye and the bin hide or delete it. The points of the catalogues
are in Sources. See [Measurements](measurements.md) for what is measured,
and the [tutorial](../tutorials/sources_and_masks.md#measure-on-the-sky).

### Process

![Process: the Moments step](../images/workbench_moments.webp)

**Process** is the pipeline of the dataset. Each step is ready, or done when
the dataset has its product, and a click opens its panel. The moment-0 map
that PV slice or PV diagram computes for its line is a product of the
dataset too, but **Moments** is done only by maps computed in its panel:

| Step | | Module |
|---|---|---|
| Smooth | box, Gaussian or intensity-driven gradient filter, to bring out faint emission | [AstroSmoothing](modules/astrosmoothing.md) |
| Crop / blank | crop the cube to a box or a mask, or blank the voxels inside or outside it | [AstroMasking](modules/astromasking.md) |
| Moments | integrated intensity, velocity field and dispersion | [AstroMomentMaps](modules/astromomentmaps.md) |
| Profiles | integrated spectrum, with W50, W20, systemic velocity and flux | [AstroProfiles](modules/astroprofiles.md) |
| PV slice | position-velocity slice along a straight line on the sky | [AstroPVSlice](modules/astropvslice.md) |
| PV diagram | position-velocity diagram along a curve on the sky (e.g. a tidal tail) | [AstroPVDiagram](modules/astropvdiagram.md) |
| Reproject | another grid, mosaics, spectral regridding, matched beams | [AstroReproject](modules/astroreproject.md) |

The computations run in the background, with their progress and *Cancel* in
the panel. Their products appear under the dataset in Datasets. Tutorials:
[Moment maps and spectra](../tutorials/moments_and_profiles.md),
[Kinematics](../tutorials/kinematics.md) (PV slices) and
[Reprojection and mosaics](../tutorials/reproject.md).

### Model

![Model: a tilted-ring model of NGC 2403](../images/workbench_model.webp)

**Model** fits tilted-ring models of disk galaxies with 3DBarolo:
**Estimate** the galaxy and its geometry, check the rings and the free
parameters, then **Fit** (or **Create model** without a fit). The rings
(e.g. the rotation curve) are plotted and listed, and can be edited for
**Calculate model**. **Display** shows the contours of the data and of the
model, the model in 3D and the rotation curve on the PV slices along the
major and minor axes, which **Show in views** puts in the yellow and green
views. Tutorial: [Kinematics: PV slices and 3DBarolo](../tutorials/kinematics.md);
module: [AstroModeling](modules/astromodeling.md).

## Status bar

The status bar shows the right ascension, declination, frequency or velocity
and value of the voxel under the cursor, and the beam. It also shows short
messages of the Workbench for a few seconds.

## Scenes

![The Scenes page](../images/workbench_scenes.webp)

A saved scene keeps the state of the Workbench: the scene of 3D Slicer (data,
masks, contours, products, views), a preview of the views and a description
(name, date, datasets, notes). The **Scenes** page of the rail saves the
current scene with a name and notes. The saved scenes are listed as a
logbook (Today, This week, Earlier, with a filter), where they are opened,
updated, exported as a zip file, renamed and deleted.

Each saved scene is a folder in the scenes folder:

```text
<scenes folder>/<scene name>/
    scene.mrb          the scene
    preview.png        the views when the scene was saved
    scene.json         name, dates, datasets, notes
```

The scenes folder is by default `~/SlicerAstro/Scenes` (in the home folder
of the user). It is shown in **About › Folders** (`F1`) and kept in the
application setting `SlicerAstro/ScenesDirectory`. To use another folder,
choose it in the [settings](#settings), or set it from the Python console:

```python
from AstroWorkbenchLib import Scenes
Scenes.setScenesDirectory("/data/my-scenes")
```

The downloaded sample data are kept in the cache of 3D Slicer, also shown in
**About › Folders**.

## Themes

SlicerAstro has two themes: **Observatory** (dark, for long sessions with the
data) and **Daylight** (light). The sun or moon button of the header,
`Ctrl+Shift+T`, the Home page and the settings switch them. The default is
Observatory in the SlicerAstro application; with the extension in 3D Slicer
the SlicerAstro panels follow 3D Slicer (its Dark or Light style, *Edit >
Application Settings > Appearance*) until you choose a theme.

![The Daylight theme](../images/workbench_light.webp)

## Settings

The settings button of the header opens the settings of SlicerAstro in place
of the views. Changes apply at once and are kept for the next sessions.

- **Appearance**: the theme (dark, light, or as the operating system).
- **Files**: save new data as `.fits.gz`, offer a part of large files, the
  scenes folder.
- **3D views**: the renderer (ray casting on the graphics card by default;
  on the processor on a Mac without a graphics card, e.g. a virtual
  machine, where OpenGL interprets the shaders), the quality (Adaptive, Normal, Maximum), and the size of the largest cube
  shown in 3D automatically.
- **Sky search**: the folder of the downloaded data, the number of archives
  asked in parallel, the largest download.
- **Virtual reality**: the backend (OpenXR or OpenVR), the passthrough, the
  hand gestures, the hints, the music, and a check of the headset (see
  [Virtual reality](virtual_reality.md)).

## About

**About SlicerAstro** (`F1`, the help button of the header) shows the
versions of SlicerAstro and of its libraries (with a button to copy them),
the folders, the shortcuts and the credits.

![About SlicerAstro: the shortcuts](../images/workbench_about_shortcuts.webp)

## Shortcuts

The keys act on the active view: click in a view first. On macOS, `Ctrl` is
`Cmd`. **About › Shortcuts** has the same list, with the clicks on the
datasets (see [Show data in the views](#show-data-in-the-views)) and the keys
of the [channel scrubber](#channel-scrubber).

| Workbench | |
|---|---|
| `Ctrl+Shift+W` | open or close the Workbench (full Slicer) |
| `Ctrl+Shift+T` | switch between the dark and light theme |
| `Space` | play or pause the channels |
| `F1` | About SlicerAstro |
| `Ctrl+3` | Python console (developer button) |
| `Ctrl+0` | error log (error log button) |
| click in a view | make it the active view (the scrubber moves it) |

| Slice views | |
|---|---|
| mouse wheel, `←` `→`, `b` `f` | previous or next channel (slice) |
| `Ctrl`+wheel, right-drag | zoom |
| middle-drag, `Shift`+left-drag | pan |
| `Shift`+move | move the crosshair in all the views |
| `r` | reset zoom and pan |
| `[` `]` | previous or next data as background |
| `t` | show or hide the foreground |
| double-click | maximize the view or restore the layout |

| Colour-function tool (header) | |
|---|---|
| 2D view: left-drag `←` `→` | contrast: narrower or wider window of the 2D colour function |
| 2D view: left-drag `↑` `↓` | brightness: the window moves along the data values |
| 3D view: left-drag `←` `→` | move the 3D colour function along the data values |
| 3D view: left-drag `↑` `↓` | more or less opaque |
| pointer button | back to navigation (2D Display and 3D Display show the new values) |

| 3D views | |
|---|---|
| left-drag, arrows | rotate |
| right-drag, `Ctrl`+wheel, `+` `-` | zoom |
| middle-drag, `Shift`+left-drag | pan |
| `Home`, `End`, `Page Down` | look from an axis (with `Shift`: the opposite one) |
| `Insert`, `Keypad 0` | reset the camera |
| `Ctrl+B` | tilt lock |

| Segment Editor: AstroCloudLasso | |
|---|---|
| `n` `m` | lower or raise the minimum threshold |
| `k` `l` | lower or raise the maximum threshold |
| `c` | update the last lasso when the threshold range changes, on or off |
| `x` | fill or erase |

In the headset, AstroVR has its own controls: see
[the controllers](virtual_reality.md#the-controllers) and
[the hands](virtual_reality.md#the-hands).

## Python console

The developer button of the header (`Ctrl+3`) shows the Python console of
3D Slicer below the views. See [Python scripting](scripting.md).

## Error log

The **error log** button of the header (a page with an exclamation mark,
beside the Python console button; `Ctrl+0`) shows the error log of
3D Slicer below the views: the messages, warnings and errors of the
application, with their time and source. Problems with the data are
reported there, e.g. the FITS headers with missing or inconsistent keywords
(see [Troubleshooting](troubleshooting.md#messages-about-the-fits-header)),
and the details of a computation that failed.

![The error log below the views](../images/workbench_error_log.webp)

- **All**, **Errors**, **Warnings** and **Messages** choose the messages
  listed; **Clear** empties the list;
- click a message to read it whole on the right (select several to copy
  them, e.g. to ask for help);
- while the error log is hidden, its button turns **amber** when there are
  new warnings and **red** when there are new errors; it goes back to grey
  when the error log is shown.

Click the button again (or the close button of the error log) to hide it.
