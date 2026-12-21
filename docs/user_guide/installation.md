# Installation

The **SlicerAstro application** is the recommended way to use SlicerAstro.
It is 3D Slicer with SlicerAstro built in. It opens on the
[AstroWorkbench](workbench.md), contains everything it needs and works
offline. The SlicerAstro extension of 3D Slicer is also available. It is
meant for users who already work in 3D Slicer, and it is not the preferred
way to install SlicerAstro.

## The SlicerAstro application (recommended)

Download the package for your system from the
[releases of SlicerAstroApp](https://github.com/Punzo/SlicerAstroApp/releases):

::::{tab-set}

:::{tab-item} Linux
Extract the `.tar.gz` archive and run `SlicerAstro` in the extracted folder.

At its first start, SlicerAstro adds itself to the applications of the
desktop (`~/.local/share/applications/slicerastro.desktop`, with its icon).
It is then in the applications list and in the dock (e.g. Ubuntu). The
entry points to the copy that was started last.
:::

:::{tab-item} Windows
Run the installer. It installs SlicerAstro for the current user, so no
administrator rights are needed.

The package is not signed. At the first start, Windows SmartScreen shows
"Windows protected your PC": choose *More info* > *Run anyway*.
:::

:::{tab-item} macOS
Open the `.dmg` and drag SlicerAstro into *Applications*.

The package is not notarized by Apple (it has no Apple Developer ID), so
macOS does not open it at the first start ("Apple could not verify
“SlicerAstro” is free of malware"). Allow it once:

- macOS 15 (Sequoia) and later: click *Done*, then in *System Settings* >
  *Privacy & Security* click *Open Anyway* beside the message about
  SlicerAstro, and confirm with *Open Anyway* (your password).
- macOS 14 and earlier: right-click (or Ctrl-click) the application, choose
  *Open*, then *Open* again.

Or remove the quarantine of the download in the Terminal:
`xattr -dr com.apple.quarantine /Applications/SlicerAstro*.app`
:::

::::

The application contains:

- the SlicerAstro modules, the AstroWorkbench and the 3D Slicer modules they
  use (no medical modules, no Extensions Manager);
- the libraries of SlicerAstro: CFITSIO, WCSLIB, ERFA, FFTW and 3DBarolo;
- the Python packages astropy, pyvo and astroquery (the
  [sky search](modules/astrovo.md) of the Virtual Observatory);
- virtual reality on Linux and Windows (see [Virtual reality](virtual_reality.md)).

Nothing else has to be installed. SlicerAstro opens on the
[Home page](workbench.md#home) of the AstroWorkbench. Continue with
[Getting started](getting_started.md) or the
[first tutorial](../tutorials/first_cube.md).

## In the web browser

The SlicerAstro application is also a Docker image that runs SlicerAstro on a
Linux machine (yours, or a private server) or in GitHub Codespaces, and shows
it in the web browser: see [SlicerAstro in the web browser](web.md).

## The 3D Slicer extension (not recommended)

If you already work in 3D Slicer, you can add SlicerAstro to it as an
extension:

1. Install the [3D Slicer](https://download.slicer.org) Preview release
   (SlicerAstro 2.0 is developed with 3D Slicer 5.13).
2. Open the **Extensions Manager** (toolbar icon, or *View > Extensions
   Manager*), search for **SlicerAstro** and click **Install**.
3. Restart 3D Slicer. The SlicerAstro modules are in the **Astronomy**
   category of the module selector, and `Ctrl+Shift+W` opens the
   AstroWorkbench.

The extension depends on the release cycle of 3D Slicer and on the
extensions built for it. It runs in the interface of 3D Slicer, with the
medical modules alongside. For a headset, also install
**SlicerVirtualReality** from the Extensions Manager. Prefer
the application unless you need SlicerAstro together with other 3D Slicer
extensions.

## Platforms

SlicerAstro is built for Linux, Windows and macOS. It is developed and tested
on Linux, with Qt 5 and Qt 6 builds of 3D Slicer. Virtual reality is not
available on macOS.

## Building from source

See the [developer guide](../developer_guide/build.md), and
[BUILD.md](https://github.com/Punzo/SlicerAstroApp/blob/main/BUILD.md) of
SlicerAstroApp for the application.
