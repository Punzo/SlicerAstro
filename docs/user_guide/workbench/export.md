# Figures, movies and 3D models

![The Export tab: a movie of the 3D view](../../images/workbench_export.webp)

The **Export** tab saves what you see. Choose the view at the top, or click it in the layout. The files are written in the
**Folder** at the bottom of the tab, and never replace one that exists: the name has the data, the view, the date and the
time.

## Figures

**Save picture**, or the camera {icon}`camera ui` in the bar of a view, saves the view with its axes, beam and colour bar.

| | |
|---|---|
| **Format** | PNG, JPEG, TIFF, PDF or EPS |
| **Width** | one column (88 mm) or two columns (180 mm) of a journal, or the pixels of the screen |
| **Resolution** | pixels per inch at this width. 300 or more for print |
| **Background** | white, for the 3D views |

The view is not enlarged but drawn again at the size of the figure: the data are sharp and the texts have 8 points in print.
In PDF and EPS the view is an image at the chosen resolution, not vector graphics.

The same options are in the [settings](settings.md), and the camera button uses them.

## Movies

A movie shows everything that the view shows.

- A movie of a **slice view** goes through its slices, for example the channels. Choose the first and the last one, and the
  slices per second.
- A movie of a **3D view** moves the camera around the data and ends where it started, so it can be played in a loop.
  *Left to right* and *Up and down* make a full turn; *Cinematic* sees the data from above and below, then moves closer.

| | |
|---|---|
| **Format** | **MP4** for slides and web pages; **GIF**, with fewer colours and larger files; **Images**, a PNG file for each frame |
| **Width** | HD, Full HD, 4K, or the pixels of the screen |
| **Duration** | seconds of a 3D movie |
| **Frame rate** | 24, 30 or 60 frames per second |

Each frame is drawn at the full size, so a 3D movie can take some minutes, more in 4K or without a graphics card. Do not
change the display of the data in the meantime, because the movie shows it. Press the button again to stop.

:::{admonition} FFmpeg
:class: note
MP4 and GIF files are written by [FFmpeg](https://ffmpeg.org), a separate program under the GPL. The application includes
it. In 3D Slicer the tab offers to install it. Another FFmpeg can be chosen in the settings.
:::

## Mask as a 3D model

**Export mask** writes the surfaces of the segments with their colours:

- **GLB** (glTF 2.0): one file, for Blender, PowerPoint and web pages;
- **OBJ**, with its MTL file, for most other 3D programs.

The model has the shape of the grid of the cube, as in the 3D view. To save the mask as FITS, use the
[Mask](selection.md#mask) tab.

The same exports from Python: [Save figures and masks](../scripting.md#save-figures-and-masks).
