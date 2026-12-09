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
6. [Inspector](#inspector): Inspect, Mask, Sources, Measure, Process and
   Model.
7. [Status bar](#status-bar): the coordinates and the value under the
   cursor.

## Header bar

![The header bar](../images/workbench_header.webp)

From left to right:

- the **title** and the name of the active dataset;
- the **layouts** of the views: one view, three views (channel map, moment
  0 and 3D), four views, and views with a plot (spectra, rotation curves);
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
  (see [AstroVO](modules/astrovo.md)). Data imported from it are shown in
  the views.

### Home

![The Home page](../images/workbench_home.webp)

The Home page replaces the views and the panels:

- **Open data**, **Scenes**, **Search the sky** and **Learn** (this
  documentation);
- **Recent**: the files and scenes opened last (newest first), cleared with
  *Clear history*;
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
  Large files offer a part by default (see [Settings](#settings)).
- **Import the folder** loads all the files of the folder that SlicerAstro
  opens.
- Packages (tar, zip) are unpacked next to them. A page lists their files
  with the data ticked, and only the files chosen are loaded. Packages
  chosen in the *Add data* dialog of 3D Slicer open the same page.

## Datasets

![The Datasets list](../images/workbench_datasets.webp)

Each dataset (cube, image or spectrum) has a card:

- a **preview** computed from the data (the moment-0 map of a cube) and its
  **integrated spectrum**;
- the size, and chips with the channel width, the line (e.g. HI 21 cm) and
  the beam;
- **active** on the dataset shown in the views. A click on another card
  shows it in the views, keeping the zoom, the channel and the camera;
- its **products** below it: masks (with their number of segments),
  catalogues (with their number of sources), moment maps, smoothed or
  blanked cubes, PV diagrams, models. A click on a product shows it;
- **HI contours** chips: the contours of another dataset drawn over this one
  (e.g. an HI cube over an optical image), shown or hidden with a click;
- the **bin**, which removes the dataset, and its products too if you
  choose.

The filter at the top shows the datasets whose name, object or line contains
the text. **Drag a card onto a view** to show it in that view only (the 3D
view renders it).

## Views

The views show the active dataset:

- **Channel map** (XY): the sky plane at one channel;
- **Moment-0 map**, once computed (otherwise the sky plane again);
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
| click or drag on the spectrum | go to that channel |
| `←` `→`, `↓` `↑` | previous or next channel |
| `Page Up`, `Page Down` | ten channels forward or back |
| `Home`, `End` | first or last channel |
| `Space` | play or pause the channels |

## Inspector

The inspector on the right has six tabs. All of them work on the dataset
shown in **Inspect**: the active dataset, or one of its products chosen at
the top of the tab.

### Inspect

![Inspect: Display](../images/workbench_inspector_display.webp)

Inspect has three sections, one open at a time:

- **Info**: the facts of the data (size, axes, units, noise), the beam (also
  to enter one when the header has none), and the FITS header.
- **Display**: the 2D colours.
  - The colour table (Observatory, magma, viridis, grey...), reversed,
    inverted, logarithmic or smooth.
  - The histogram of the data, with the noise σ and the window of the
    colours: drag its edges, type the minimum and maximum, or choose a
    percentage of the values (95% to 100%).
  - **3D rendering**: the 3D colour function (named e.g. "Surfaces at 3σ,
    7σ, 15σ"), the box that crops the rendering, and the quality (Adaptive,
    Normal, Maximum).
- **Contours**: contour levels over the data, in units of the noise (σ) or
  in data values, with their colours. The source can be the dataset itself or
  another dataset, e.g. HI contours over an optical image (the data are
  reprojected on the grid shown).

![Contours of WEIN069 at 3σ, 6σ and 12σ](../images/workbench_contours.webp)

### Mask

![The Mask tab: the SoFiA segments of WEIN069](../images/workbench_mask.webp)

The **mask** of the dataset is a segmentation: one segment per source or
region, e.g. the segments of a SoFiA mask. The tab lists the segments, shows
or hides each of them, and adds or deletes them.

**Edit** opens the Segment Editor of 3D Slicer in the tab: paint, draw,
erase, threshold, islands, and the **Cloud Lasso** of SlicerAstro (a lasso
with a threshold in units of the noise, keys `n` `m` `k` `l` `c` `x`).
Leaving the tab ends the editing. **Export** saves the mask as a FITS mask.

Masks are attached to their cube by the WCS, also masks of a part of the
cube. They are copied to smoothed cubes, cutouts and moment maps.

### Sources

![The Sources tab: the SoFiA catalogue of WEIN069](../images/workbench_sources.webp)

The catalogues of sources of the dataset (SoFiA or other catalogues), in a
table. **Import** adds a catalogue. Points, Labels and 2D show the sources in
the views, and a click on a row goes to the source.

### Measure

![The Measure tab: the separation of the two galaxies](../images/workbench_measure.webp)

The **Measure** tab measures on the sky. Its tools (the same as the header's)
place:

- a **Distance**: the angular separation and the velocity difference;
- an **Angle**;
- **Points**;
- a **Path**: its length, the separation of its two points farthest apart
  and the range of their velocities, with arrows along it for its direction;
- a **Region**: its perimeter and area;
- a **Box**.

The list shows each markup with its values. A click shows them below, with
what is measured (the measurements panel of the Markups module of 3D Slicer).
A double click moves the views to the markup, and the eye and the bin hide
or delete it. Two points in one channel have a velocity difference of zero:
it is shown in the panel, not written in the views. The points of the
catalogues are in Sources. See also [Measurements](measurements.md).

### Process

![Process: the Moments step](../images/workbench_moments.webp)

**Process** is the pipeline of the dataset. Each step is ready, or done when
the dataset has its product, and a click opens its panel:

| Step | | Module |
|---|---|---|
| Smooth | box, Gaussian or intensity-driven gradient filter, to bring out faint emission | [AstroSmoothing](modules/astrosmoothing.md) |
| Crop / blank | crop the cube to a box or a mask, or blank the voxels inside or outside it | [AstroMasking](modules/astromasking.md) |
| Moments | integrated intensity, velocity field and dispersion | [AstroMomentMaps](modules/astromomentmaps.md) |
| Profiles | integrated spectrum, with W50, W20, systemic velocity and flux | [AstroProfiles](modules/astroprofiles.md) |
| PV slice | position-velocity slice along a straight line on the sky | [AstroPVSlice](modules/astropvslice.md) |
| PV diagram | position-velocity diagram along a curve on the sky (e.g. a tidal tail) | [AstroPVDiagram](modules/astropvdiagram.md) |
| Reproject | another grid, mosaics, spectral regridding, matched beams | [AstroReproject](modules/astroreproject.md) |

![Process: Profiles, in the layout with a plot](../images/workbench_profiles.webp)

![Process: PV slice along the galaxies of WEIN069](../images/workbench_pvslice.webp)

The computations run in the background, with their progress and *Cancel* in
the panel. Their products appear under the dataset in Datasets.

### Model

![Model: a tilted-ring model of the largest galaxy of WEIN069](../images/workbench_model.webp)

**Model** fits tilted-ring models of disk galaxies with 3DBarolo (see
[AstroModeling](modules/astromodeling.md)):

1. **Estimate**: 3DBarolo finds the galaxy and estimates its centre,
   systemic velocity, inclination and position angle.
2. Check the rings and the parameters, and choose which are free in the fit.
3. **Fit** (or **Create model** for a model of the parameters as they are).
4. The **rings** (e.g. the rotation curve) are plotted and listed. They can
   be edited in the table, and **Calculate model** makes the model of the
   table.

![The rotation curve of the fit](../images/workbench_model_rings.webp)

**Display** shows the contours of the data and of the model in the 2D
views, the model in 3D, the region of the model (off by default), and the
rotation curve on the PV slices along the major and minor axes. **Show in
views** arranges the views for the results.

## Status bar

The status bar shows the right ascension, declination, velocity and value
of the voxel under the cursor, and the beam. It also shows short messages of
the Workbench for a few seconds.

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

SlicerAstro has two themes: **Observatory** (dark, the default, for long
sessions with the data) and **Daylight** (light). The sun or moon button of
the header, `Ctrl+Shift+T`, the Home page and the settings switch them.

![The Daylight theme](../images/workbench_light.webp)

## Settings

The settings button of the header opens the settings of SlicerAstro in place
of the views. Changes apply at once and are kept for the next sessions.

- **Appearance**: the theme (dark, light, or as the operating system).
- **Files**: save new data as `.fits.gz`, offer a part of large files, the
  scenes folder.
- **3D views**: the renderer (ray casting on the graphics card by default),
  the quality (Adaptive, Normal, Maximum), and the size of the largest cube
  shown in 3D automatically.
- **Sky search**: the folder of the downloaded data, the number of archives
  asked in parallel, the largest download.
- **Virtual reality**: the backend (OpenXR or OpenVR), the passthrough, the
  hand gestures, the hints, the music, and a check of the headset (see
  [Virtual reality](virtual_reality.md)).

## About and shortcuts

**About SlicerAstro** (`F1`, the help button of the header) shows the
versions of SlicerAstro and of its libraries (with a button to copy them),
the folders, the shortcuts and the credits.

![About SlicerAstro: the shortcuts](../images/workbench_about_shortcuts.webp)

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
