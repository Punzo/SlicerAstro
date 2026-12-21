# AstroMomentMaps

Moment maps of a data cube: **0th** (integrated intensity), **1st**
(intensity-weighted velocity: the velocity field) and **2nd** (velocity
dispersion). The voxels used are those in a mask (a segment: all the
channels), or within a threshold range and a velocity range: by default
from 3σ (the noise of the data) to the maximum of the data (included), in all
the channels (from the centre of the first one to the centre of the last
one). The 0th moment is the sum of the intensities times the channel width.
