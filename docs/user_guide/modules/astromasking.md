# AstroMasking

**Blank** or **crop** the data with a region of interest (ROI) or a
segmentation: blank the voxels inside or outside the region (with NaN or a
value), or crop the data to the region. The result is a new volume, shown in
the views when it is ready:

- in the AstroWorkbench it takes the place of the input in the views;
  **Hide** on its card in the panel brings the input back;
- in the module of 3D Slicer the input and the result are shown side by side
  in 3D.

The voxels that are kept have the values of the input, so the result keeps
its noise (the 3σ, 7σ and 15σ levels of the 3D view) and its 2D colour scale.
