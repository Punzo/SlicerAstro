# AstroMomentMaps

Moment maps reduce the spectrum at each position on the sky to three numbers.

$$
M_0 = \sum_k I_k\,\Delta v, \qquad
M_1 = \frac{\sum_k I_k v_k}{\sum_k I_k}, \qquad
M_2 = \sqrt{\frac{\sum_k I_k (v_k - M_1)^2}{\sum_k I_k}} .
$$

| Map | Meaning | Unit |
|---|---|---|
| **0th** | integrated intensity | unit of the data × km/s |
| **1st** | intensity-weighted velocity: the velocity field | km/s |
| **2nd** | width of the line: the velocity dispersion | km/s |

## Which voxels

- **Mask**: the voxels of a segment, in all the channels. This is the better choice, above all for the 1st and the 2nd moment.
- **Threshold**: the voxels between two values, in a range of velocities. By default from 3σ to the maximum of the data, in all
  the channels.

Why the choice matters is shown in [Signal and masks](../../concepts/masks.md). What the maps mean, and what they hide, is in
[From voxels to physics](../../concepts/products.md#moment-maps).

The velocities have the definition chosen for the cube in [Inspect](../coordinates.md#choose-the-coordinates-in-inspect).

Tutorial: [Moment maps and spectra](../../tutorials/moments_and_profiles.md).
