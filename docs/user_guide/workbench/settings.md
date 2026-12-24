# Settings and tools

## Settings

The settings {icon}`settings ui` open in place of the views. A change applies at once.

| | |
|---|---|
| **Appearance** | the theme: dark, light, or as the operating system |
| **Files** | save new data as `.fits.gz`; when to offer a part of a large file; the scenes folder |
| **WCS axes** | whether new views show the coordinates. By default the 2D views do, the 3D views do not |
| **3D views** | the renderer and the quality; the graphics card memory; the largest cube shown in 3D automatically |
| **Figures**, **Movies** | folder, format and size of the [exports](export.md); the FFmpeg program |
| **Sky search** | the folder of the downloads, how many archives are asked together, the maximum size of the data kept |
| **Virtual reality** | the backend, passthrough, hand gestures, hints, music, and a [test of the headset](../virtual_reality.md#the-settings) |

**Graphics card memory.** *Automatic* is the value given by the driver. Set a lower one if other programs use the card too.
The arrow keys go through the powers of two, and any value can be typed. A cube larger than three quarters of this memory is
rendered from RAM: see [Large cubes](../large_cubes_3d.md).

**Renderer.** The graphics card is the default. On a Mac without one, such as a virtual machine, the processor is used.

## Themes

**Observatory** is dark, for long sessions with the data. **Daylight** is light. The button {icon}`sun ui` in the header or
`Ctrl+Shift+T` changes between them. In 3D Slicer, the panels of SlicerAstro follow the style of 3D Slicer until you choose.

![The Daylight theme](../../images/workbench_light.webp)

## Error log

![The error log below the views](../../images/workbench_error_log.webp)

The error log {icon}`errorLog ui` (`Ctrl+0`) opens below the views. It has the messages, the warnings and the errors of the
application, with their time and source: problems in a [FITS header](../troubleshooting.md#messages-about-the-fits-header),
or why a computation failed. While it is closed, its button turns amber after a new warning and red after a new error.

Choose the kind of messages with the buttons at the top. Click a message to read it whole; select several to copy them, for
example when you ask for help.

## Python console

The button {icon}`terminal ui` (`Ctrl+3`) opens the Python console below the views. See [Python scripting](../scripting.md).

## About

**About SlicerAstro** {icon}`help ui` (`F1`) has the versions of SlicerAstro and of its libraries, with a button to copy
them, the folders, the shortcuts and the credits.

![About SlicerAstro: the shortcuts](../../images/workbench_about_shortcuts.webp)
