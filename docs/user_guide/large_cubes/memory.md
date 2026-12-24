# Memory

## How much RAM you need

The cube and its coarser levels must fit in RAM. The extra RAM for the coarser levels
depends on the number of channels and on the type of rendering:

| Cube (32-bit) | Colour functions | Maximum or minimum |
| --- | --- | --- |
| Several hundred channels or more | + 14% | + 7% |
| Up to 128 channels | up to + 33% | up to + 17% |

Cubes with few channels need more because their coarser levels are reduced only along
the two sky axes. For a cube with many channels, on four processor cores:

| Cube | Extra RAM | Preparation time |
| --- | --- | --- |
| 4 GB | 0.6 GB | 6 s |
| 8 GB | 1.1 GB | 13 s |
| 50 GB | 7 GB | about 80 s |
| 100 GB | 14 GB | under 3 min |

The 4 and 8 GB values were measured; the others are extrapolated. More cores shorten
the preparation. Cubes with few channels take longer, up to about 5 seconds per GB.

### Example: 16 GB of GPU memory and 128 GB of RAM

On this computer the cube size is limited by the RAM, not by the GPU. The table shows
the total RAM used by a cube with many channels and a mask of up to 255 sources, edited
with the Cloud Lasso, Paint or Erase:

| Cube | Coarser levels | Mask | Total in 3D | Total while editing |
| --- | --- | --- | --- | --- |
| 20 GB | 3 GB | 5 GB | 28 GB | 38 GB |
| 40 GB | 6 GB | 10 GB | 56 GB | 76 GB |
| 60 GB | 9 GB | 15 GB | 84 GB | 114 GB |
| 80 GB | 11 GB | 20 GB | 111 GB | 151 GB (too much) |

The largest practical cube is therefore:

| Number of sources | View the cube and its mask | Edit the mask |
| --- | --- | --- |
| up to 255 | about 80 GB | about 60 GB |
| 256 to 32 767 | about 70 GB | about 50 GB |

These limits leave some RAM for the operating system. They are calculated from
measurements on smaller data: cubes of up to 8 GB, and masks of up to 4 billion voxels
for display and 1 billion for editing. Moment maps, smoothed cubes and other products
need additional RAM.

## Cubes larger than the RAM

SlicerAstro does not use the disk as additional memory. If a cube does not fit in RAM,
[open only the part you need](../../tutorials/large_cubes.md).
