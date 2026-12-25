# Roadmap

## SlicerAstro 2.0.0 stable

SlicerAstro 2.0.0 is now a Preview release. The next step is the stable
release 2.0.0, after the Preview has been tested by users and the issues
they report are fixed.

SlicerAstroApp is built on forks of some of its dependencies (3D Slicer,
VTK, SlicerVirtualReality, 3DBarolo, WCSLIB, ERFA), with the fixes and
features it needs. Towards the stable release, these changes will be
proposed upstream as pull requests, so that the application can be built
again from the upstream projects. The forks, what each one adds and the
upstream pull requests are listed in
[SlicerAstroApp#5](https://github.com/Punzo/SlicerAstroApp/issues/5).

## Working together: collaborative work across desktop, web and virtual reality

The goal is to make SlicerAstro collaborative. The idea is similar to Google
Docs, for data cubes: several people open the same data, each on their own
computer, and work on them at the same time.

- Everybody sees where the others are and what they point at.
- A change made by one person, such as the edit of a mask, a measurement or a
  comment, appears at once for all the others.
- It works between the desktop application, the web browser and virtual
  reality. For example, one person paints a mask in a headset while another
  one checks the spectrum on a laptop.

Today, collaborative work is limited. When SlicerAstro runs
[on a server](../user_guide/web.md), two people can connect to the same running instance, by
opening the same address in their web browsers. They then see and control the same window, as
if they sat at the same computer: there is one mouse pointer, one view of the data and one
panel for both, so they have to take turns. With collaborative work, each person would have
their own SlicerAstro, with their own views and tools, and only the data and the changes
would be shared.

Collaborative work is a major development: the state of the application has to be shared
between computers, simultaneous changes have to be combined, and accounts and
permissions are needed. It is a long-term goal, and its timing depends on the
interest of the community and on the resources available.

## Towards the SKA era: from gigabytes to terabytes

The Square Kilometre Array (SKA) will produce data cubes much larger than the memory of a
personal computer. The simulated cube of the
[SKA Science Data Challenge 2](https://arxiv.org/abs/2303.07943) is already about 1 TB.
The goal is to explore and measure such cubes as easily as the small ones of today.

SlicerAstro already takes two steps in this direction:

- **Remote use.** SlicerAstro can run [on a server](../user_guide/web.md), next to the data.
  You work with it from your web browser.
- **Multi-resolution 3D rendering.** A cube that does not fit in the memory of the graphics
  card is kept in the RAM of the computer. Each part of it is drawn at the resolution that the
  view needs. See [Large cubes](../user_guide/large_cubes_3d.md).

The main limit today is the RAM: the cube, or the part of it that you open, must fit in the
memory of one node. The long-term goal is to remove this limit, for the analysis as well as
for the visualization. There are two ways to do it:

- **Out-of-core processing.** The data stay on the disk. One node reads and processes them in
  parts, and only the parts in use are in the RAM. This is a major rework, because 3D Slicer assumes that the whole volume is loaded in
  the RAM (in a `vtkImageData` object). The bricks also have to be read efficiently from the
  FITS file, which is stored channel by channel. See
  [Cubes larger than the RAM](../user_guide/large_cubes/how_it_works.md#cubes-larger-than-the-ram).
- **High-performance computing (HPC).** Many processors and GPUs work on the data in parallel.

The best choice depends on the data and on the task. A good combination of the two makes the
best use of the available hardware.

Like the collaborative work above, this is a long-term goal. The plan will follow the needs of
the community as the SKA data arrive.

## Other file formats

SlicerAstro reads and writes astronomical data as FITS, the standard format of astronomy, and
FITS will stay its main format. Support for other formats could be added:

- **CASA images**, to open the products of CASA without exporting them to FITS first;
- **HDF5** and **Zarr**, which can store a cube in blocks, and also at several resolutions. This
  suits the [cubes larger than the RAM](../user_guide/large_cubes/how_it_works.md#cubes-larger-than-the-ram).

These formats do not all describe the coordinates, the units and the beam in the same way as
FITS. SlicerAstro has to read them correctly from each format, so that the measurements are the
same. The order of the work depends on the formats that the community uses.

## Simulations

Support for simulations could be added if the community needs it: particles and grids of
hydrodynamical simulations, and mock observations to compare them with the data cubes.

## Get in touch

Ideas, use cases, collaborations and funding are welcome, and they help to decide what comes
first. Open an issue in the [SlicerAstro issue
tracker](https://github.com/Punzo/SlicerAstro/issues), or [contact the
author](https://www.davidepunzo.com/#contact), Davide Punzo.
