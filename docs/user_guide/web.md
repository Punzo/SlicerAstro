# SlicerAstro on a server

Modern radio surveys produce data cubes that are often too large for a personal computer, and
that take a long time to download. It is no longer practical that each astronomer copies the
data to look at them.

The alternative is **remote visualization**: the analysis goes to the data. SlicerAstro runs
on a computer close to the data, and you use it from a web browser.

![SlicerAstro in a web browser, with the cube WEIN069 and its mask (the address is an example)](../images/web_browser.webp)

It is the complete SlicerAstro, with the same tools as the [application](installation.md).

:::{tip}
You only want to install it? Go to [Install SlicerAstro on a server](web_setup.md).
:::

## How it works

![Left: each user copies the cube. Right: the cube stays on the server and only the video of the window travels](../images/server_why.svg)

The server reads the FITS file, does the computations and draws the views. It sends the
window to your browser as a live video. Your browser sends back only the movements of the
mouse and the keys.

The network traffic therefore depends on the size of the window, and **not on the size of the
cube**. For comparison, this is the time to download a cube once, at the full speed of the
network:

| Size of the cube | at 100 Mbit/s | at 1 Gbit/s |
| --- | --- | --- |
| 10 GB | 13 minutes | 80 seconds |
| 100 GB | 2 hours | 13 minutes |
| 600 GB | 13 hours | 80 minutes |

## When to use it

| Your situation | Suggestion |
| --- | --- |
| The cube fits in the memory of your computer | The [application](installation.md): simpler, and faster to respond |
| You need only a part of a large cube | The application, and [open only that part](../tutorials/large_cubes.md) |
| The cube does not fit, or takes too long to download | A server |
| Several people study the same data | A server, with one copy of the data |
| The data must not leave the archive | A server |
| You work from different places or computers | A server: the session stays open when you close the browser |

There are also limits to keep in mind:

- **Response time.** Each action travels to the server and back. A short network delay is more
  important than a high speed.
- **Image quality.** The video is compressed, and can lose faint details while the picture
  moves. Do not measure or publish from a screenshot of the browser: the pictures of the
  [Export tab](workbench.md#export) and all the measurements are made on the server, from
  the original data.
- **Virtual reality** needs the headset near the server
  ([details](web_setup.md#virtual-reality)).

## What the server needs

![From the disk to the RAM and the GPU of the server, then as a video to the browser](../images/server_hardware.svg)

| Part | What it does | How much |
| --- | --- | --- |
| **RAM** | Holds the whole cube, its masks and the results | The first limit to the size of a cube: see below |
| **GPU** | Draws the 3D view and makes the video | One for each session |
| **CPU** | Reads files, computes maps, spectra and smoothing | At least 4 cores for each person |
| **Disk** | Stores the data | Close to the server: each cube is read when it is opened |

SlicerAstro also runs on a server without a GPU. This is enough for 2D views and small cubes,
and slow for large cubes in 3D.

### Memory for each person

For a cube of 32-bit values with many channels, and a mask with up to 255 sources:

- to **view** the cube and its mask in 3D: about 1.4 × the size of the cube;
- to **edit** the mask too: about 1.9 × the size of the cube.

| Cube | To view | To view and edit |
| --- | --- | --- |
| 10 GB | 14 GB | 19 GB |
| 40 GB | 56 GB | 76 GB |
| 60 GB | 84 GB | 114 GB |

The factors come from measurements on cubes of up to 8 GB; the values for larger cubes are
extrapolated. [How much RAM you need](large_cubes_3d.md#how-much-ram-you-need) shows how they
are obtained. A cube of 600 GB does not fit in most servers: open a part of it.

### One GPU for each session

One SlicerAstro uses one GPU. Two GPUs do not draw a cube twice as fast, and their memories do
not add up.

The memory of the GPU does not limit the size of the cube, because SlicerAstro uses
*multi-resolution adaptive rendering*. It works like an online map, which loads a coarse map
of the country first, and the streets only where you zoom in:

- The cube is divided into small blocks (*bricks*). The whole cube stays in the RAM, with copies
  at 1/2, 1/4, 1/8, ... of its resolution.
- The GPU receives only the bricks in view, at the resolution that the screen can show.
- When you zoom, rotate or move, the resolution adapts: the closer you look, the finer the
  bricks, up to the full resolution of the data.

For example, a GPU with 16 GB can draw a cube of 80 GB. The whole cube is drawn at half its
resolution or less (about 10 GB at 1/2, which is about as fine as the pixels of the screen).
When you zoom in on a galaxy, that region is drawn at full resolution. Measurements and analysis
always use the full-resolution data in the RAM. See [Large cubes in 3D](large_cubes_3d.md).

![The same galaxy at full, 1/2, 1/4, 1/8 and 1/16 resolution](../images/large_cubes_levels.webp)

## One person, a group, a data centre

Each person has a separate SlicerAstro, with its own settings and results. All of them read the
same data.

![Three set-ups: one person with one GPU, several people who share a GPU, several people with a GPU each](../images/server_deployments.svg)

| | A. One person | B. A group, one GPU | C. Many people, several GPUs |
| --- | --- | --- | --- |
| **Example** | Your workstation, used from home | A research group, a course with students | A survey team, a data centre |
| **Cubes** | Limited by the RAM | Small and medium | Large |
| **GPU** | All for you | Shared: with many large cubes, the 3D views become coarser | One for each person |

In **B**, each SlicerAstro sees the whole memory of the GPU and does not know about the others.
Give a part to each one in **Settings › 3D views › Graphics card memory**: for example 8 GB for
each of three people, with a GPU of 24 GB.

Two people can also look at **the same session**: they open the same address, and see and control
the same window.
