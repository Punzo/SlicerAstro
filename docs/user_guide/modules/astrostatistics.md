# AstroStatistics

The statistics of the voxels inside a box, or in each segment of a mask: number of voxels, minimum, maximum, mean, standard
deviation, median, sum and total flux. The result is a table that can be copied to a spreadsheet.

The **total flux**, in Jy, is the sum of the intensities converted as in [AstroProfiles](astroprofiles.md#units):

$$
S = \sum_i I_i\,\frac{A_\mathrm{pixel}}{A_\mathrm{beam}}, \qquad
A_\mathrm{pixel} = |\mathrm{CDELT1}\;\mathrm{CDELT2}\;\det(\mathrm{PC})|, \qquad
A_\mathrm{beam} = \frac{\pi}{4 \ln 2}\,\mathrm{BMAJ}\;\mathrm{BMIN}.
$$

It is a sum over the channels, not an integral over the velocity: multiply it by the channel width to have Jy km/s. Data in
Jy/beam need a beam in the header; without one, as in WEIN069, the total flux cannot be selected.

This module is in 3D Slicer, and not among the steps of the AstroWorkbench. There, the noise in a box is measured in [3D Display](../workbench/inspector.md#3d-display).
