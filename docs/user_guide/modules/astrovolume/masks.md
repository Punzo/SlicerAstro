# Masks

A mask says which voxels belong to a source. In SlicerAstro it is a **segmentation** on the grid of its cube, with a segment for
each source or structure. Why a mask matters for every measurement is explained in
[Signal and masks](../../../concepts/masks.md).

The mask is edited with the Segment Editor and with the [Cloud Lasso](../../workbench/selection.md#mask).

## Load and save

- A FITS mask, for example from SoFiA, is loaded as a segmentation with one segment for each source.
- It is attached to the cube with the same grid, compared with the WCS. The order in which the two are loaded does not matter.
- The mask of a part of the cube is placed at its position in the whole cube, and it is saved on its own grid.
- The mask is saved as FITS, with one number for each segment.

## Copy to another dataset

A module uses a mask only on the grid of its input. **Copy to** and **Move** bring the selected segments to the mask of another
dataset:

| The other dataset | How the segments are copied |
|---|---|
| on the same grid, e.g. a smoothed copy or a cutout | voxel by voxel |
| a 2D map of the same field | projected along the channels |
| on another grid | reprojected with the WCS, nearest neighbour |

## Names of the segments

Each segment has a type that says what it is. Double-click the colour of a segment in the Segment Editor to choose it.

| Category | Types |
|---|---|
| Source detection | source, source candidate, continuum source, absorption feature, artefact, noise peak |
| Galaxy | target galaxy, companion galaxy, background galaxy, foreground star |
| Gas structure | gas disk, warp, extraplanar gas, tidal tail, bridge, gas cloud, high-velocity cloud, ring, anomalous gas |
| Kinematics | approaching side, receding side, non-circular motion |
| Analysis region | mask, region of interest, noise region, exclusion region, contour, model |

New segments are *Mask*, the sources of a FITS mask *Source*, the contours *Contour*, and the outputs of 3DBarolo *Model*. The
type is saved in the FITS mask (keyword `SEGTRMn`) and read back.
