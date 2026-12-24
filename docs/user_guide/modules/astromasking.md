# AstroMasking

AstroMasking keeps a part of the data. The part is a box or a segment of a mask.

| | Result |
|---|---|
| **Crop** | a smaller dataset, with only the region |
| **Blank** | the same grid, with the voxels inside or outside the region set to `NaN` or to a value |

Crop a large cube around a source before a long computation. Blank the outside of a mask to keep only a source, or its inside to
look at what remains.

The voxels that are kept have the values of the input. The result therefore keeps its noise σ, on which the 3D surfaces are
based, and its colour scale.
