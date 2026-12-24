# Installation

There are three ways to use SlicerAstro. If you are not sure, take the first one.

| | Best for | Go to |
| --- | --- | --- |
| **Application** (recommended) | Your own computer: Linux, Windows or macOS. Nothing else to install. | [Install the application](#install-the-application) |
| **Server** | Data cubes that are too large to download. You use SlicerAstro in a web browser. | [SlicerAstro on a server](web.md) |
| **3D Slicer extension** | People who already work with 3D Slicer. | [SlicerAstro in 3D Slicer](extension.md) |

## Check your computer

| | What you need |
| --- | --- |
| **System** | Linux with glibc 2.35 or newer (e.g. Ubuntu 22.04, Debian 12), 64-bit Windows, or macOS 15 or newer (Apple silicon or Intel) |
| **Disk** | About 1.5 GB for the application, plus your data |
| **Memory (RAM)** | More than the size of your largest cube: about 1.4 times to view it, about 1.9 times to edit its mask ([details](large_cubes/memory.md#how-much-ram-you-need)) |
| **Graphics card** | Any recent card. A cube can be larger than the memory of the card. Without a card the 3D view works, but it is slow. |
| **Virtual reality** | Linux or Windows, and a headset ([setup](virtual_reality.md)). Not available on macOS. |

## Install the application

Download the package for your system from the
[download page](https://www.davidepunzo.com/SlicerAstroApp/), then follow the steps for
your system. No administrator rights are needed.

::::{tab-set}

:::{tab-item} Linux
1. Extract the `.tar.gz` file where you want to keep the application.
2. Open the extracted folder and run `SlicerAstro`.

After the first start, SlicerAstro is also in the applications list of your desktop.
:::

:::{tab-item} Windows
1. Run the installer (`.exe`).
2. Start SlicerAstro from the Start menu.
3. The first time, Windows may show *Windows protected your PC*. Click **More info**, then
   **Run anyway**.
:::

:::{tab-item} macOS
1. Open the `.dmg` file and drag SlicerAstro into **Applications**.
2. Open SlicerAstro. macOS says that it could not verify the application. Click **Done**.
3. Open **System Settings › Privacy & Security**. Beside the message about SlicerAstro, click
   **Open Anyway**, and confirm with your password.

You do this only once. If the application still does not open, see
[Troubleshooting](troubleshooting.md#slicerastro-does-not-open-on-macos).
:::

::::

:::{admonition} Why does my system show a warning?
:class: note
Windows and macOS warn about every application without a paid developer certificate, and
SlicerAstro does not have one. The source code is public, and all the packages are built
from it on GitHub.
:::

## Check that it works

SlicerAstro opens on its **Home** page. Under **Sample data**, click **WEIN069**. After a
short download you see a galaxy group in neutral hydrogen, in 2D and in 3D:

![WEIN069 in SlicerAstro, here with the mask and the catalogue of its sources](../images/workbench_overview.webp)

(In the picture, the sources are coloured by the sample **WEIN069_MASK**.)

You are ready: continue with [Getting started](getting_started.md).

## Update or remove

**To update**, install the new package as above. Your settings are kept. Your saved scenes
are in `SlicerAstro/Scenes` in your home folder and are not touched.

**To remove** SlicerAstro, delete its folder (Linux), uninstall it in the Windows settings,
or move it from **Applications** to the Trash (macOS).

## What is in the application

- All the [SlicerAstro modules](modules/index.md) and the
  [AstroWorkbench](workbench.md), the main window.
- The software they use: 3D Slicer, CFITSIO, WCSLIB, ERFA, FFTW, 3DBarolo and FFmpeg.
- Python, with astropy, pyvo and astroquery.

After the installation SlicerAstro works offline. The network is needed only for the
sample data and for the [sky search](modules/astrovo.md).

To build SlicerAstro yourself, see the [developer guide](../developer_guide/build.md).
