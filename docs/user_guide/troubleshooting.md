# Troubleshooting

## SlicerAstro does not open on macOS

First follow the steps of the [installation](installation.md#install-the-application), with
**Open Anyway** in *System Settings › Privacy & Security*. If nothing happens after that, macOS
also asks for the program inside the application:

1. In **Applications**, right-click SlicerAstro and choose **Show Package Contents**.
2. Open **Contents**, then **MacOS**, and double-click **SlicerAstro**.
3. macOS shows the same message again. Click **Done**, then **Open Anyway** in
   *Privacy & Security*.

From then on SlicerAstro opens as any other application.

You can also do it with one command in the Terminal:
`xattr -dr com.apple.quarantine /Applications/SlicerAstro*.app`. If macOS answers "Operation not
permitted", use the steps above.

## Messages about the FITS header

Problems found in the headers (missing or inconsistent keywords, WCSLIB and
CFITSIO errors) are reported in the **error log**, once per file: click the
error log button of the header of the Workbench, beside the Python console
button (`Ctrl+0`; *View > Error Log* in the full 3D Slicer interface). The
button turns amber when there are new warnings, red when there are new
errors (see [Error log](workbench.md#error-log)). Data without valid world coordinates are shown in pixel
coordinates.

DSS images with only the old plate solution (`PPO`, `AMDX`, `AMDY`
keywords, without a standard WCS) cannot be reprojected.

## Scenes of SlicerAstro 1.x

Scenes saved with SlicerAstro 1.x are not compatible with SlicerAstro 2:
masks were label map volumes (now segmentations) and the parameters of the
modules changed. A message says so when such a scene is loaded. Load the
FITS files of the data and of the masks instead (FITS masks are loaded as
segmentations) and save a new scene.

## Large data cubes

Loading a cube needs memory for its voxels only (about 4 bytes per voxel;
compressed `.fits.gz` files are decompressed to a temporary file, not in
memory). Cubes of more than 2³¹ voxels are supported. The analysis modules
create new volumes (e.g. smoothed cubes, reprojections): each needs memory
for its own voxels.

A cube larger than the memory of the graphics card needs 7% to 33% more RAM to
be shown in 3D, and editing a large mask needs RAM too: see
[Large cubes in 3D](large_cubes_3d.md#how-much-ram-you-need). If the bar of the 3D view
shows *not enough RAM for 3D*, close other data and show the cube again, or
[open a part of it](../tutorials/large_cubes.md).

## Slow interaction on Linux with Wayland

On Wayland every mouse motion is delivered to the application. SlicerAstro
combines the mouse motions of the views (as Qt does on X11); the
environment variable `SLICERASTRO_COMPRESS_MOUSE_MOVES=0` disables it and
`=1` enables it on other platforms.

## GPU smoothing

AstroSmoothing uses the GPU through OpenGL. If no GPU backend is available
the module uses the CPU (multithreaded).
