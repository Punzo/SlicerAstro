# What the server needs

![From the disk to the RAM and the GPU of the server, then as a video to the browser](../../images/scheme_hardware.svg)

| Part | What it does | How much |
| --- | --- | --- |
| **RAM** | Holds the whole cube, its masks and the results | The first limit to the size of a cube: see below |
| **GPU** | Draws the 3D view and makes the video | One for each session |
| **CPU** | Reads files, computes maps, spectra and smoothing | At least 4 cores for each person |
| **Disk** | Stores the data | Close to the server: each cube is read when it is opened |

SlicerAstro also runs on a server without a GPU. This is enough for 2D views and small cubes,
and slow for large cubes in 3D.

## Memory for each person

For a cube of 32-bit values with many channels, and a mask with up to 255 sources:

- to **view** the cube and its mask in 3D: about 1.4 × the size of the cube;
- to **edit** the mask too: about 1.9 × the size of the cube.

| Cube | To view | To view and edit |
| --- | --- | --- |
| 10 GB | 14 GB | 19 GB |
| 40 GB | 56 GB | 76 GB |
| 60 GB | 84 GB | 114 GB |

The factors come from measurements on cubes of up to 8 GB; the values for larger cubes are
extrapolated. [How much RAM you need](../large_cubes/memory.md#how-much-ram-you-need) shows how they
are obtained. A cube of 600 GB does not fit in most servers: open a part of it.

## One GPU for each session

One SlicerAstro uses one GPU. Two GPUs do not draw a cube twice as fast, and their memories do
not add up.

The memory of the GPU does not limit the size of the cube: only the parts in view are sent to it, at the resolution of the screen.
A GPU with 16 GB can draw a cube of 80 GB. See [Large cubes](../large_cubes_3d.md).

## One person, a group, a data centre

Each person has a separate SlicerAstro, with its own settings and results. All of them read the
same data.

![Three set-ups: one person with one GPU, several people who share a GPU, several people with a GPU each](../../images/scheme_people.svg)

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
