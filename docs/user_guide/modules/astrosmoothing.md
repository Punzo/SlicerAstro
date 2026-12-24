# AstroSmoothing

Faint, extended emission is below the noise in a single voxel, but not in the average of many. Smoothing lowers the noise at the
cost of resolution.

| Filter | What it does | Use it for |
|---|---|---|
| **Box** | mean over a box of voxels | a quick look |
| **Gaussian** | convolution with a Gaussian | measurements: the new beam is known |
| **Intensity** | smooths the faint emission, and keeps the bright one sharp | display and masks |

The noise σ of the result is measured again.

## Gaussian

The kernel has a full width at half maximum along each axis, in voxels, and it can be rotated (*Advanced*). The beam of the
result is computed and written in its header.

Data in Jy/beam are scaled by the ratio of the beam areas, so a point source keeps its peak, as in CASA `imsmooth`. Brightness
temperatures (K) are not scaled.

## Intensity-driven gradient

This filter is a diffusion that depends on the signal ([Punzo et al. 2016](https://arxiv.org/abs/1609.03782)). At each iteration

$$
I' = I + \Delta t\,S\,(C_x L_x + C_y L_y + C_z L_z), \qquad S = \frac{1}{1 + I^2 / (K\sigma)^2},
$$

where $L_x$ is the sum of the differences with the two neighbours along $x$. Where the signal is weak, $S$ is close to 1 and
the noise is smoothed away. Where it is much stronger than $K\sigma$, $S$ is close to 0 and nothing changes.

| Parameter | Default | |
|---|---|---|
| Conductance $C$ | 5 | strength along each axis; 0 for no smoothing |
| $K$ | 1.5 | signal, in units of σ, from which the emission is kept |
| Time step $\Delta t$ | 0.0325 | |
| Iterations | 20 | more iterations, more smoothing |

:::{important}
The intensity-driven filter does not conserve the flux. Use its result to see faint emission and to make a mask; measure on the
original data inside that mask.
:::

## Mask and hardware

**Make a mask of the emission** selects the voxels of the smoothed data above 3σ, on the grid of the input. This is the *smooth
and clip* method of [Signal and masks](../../concepts/masks.md).

The filters run on all the cores of the processor or, for cubes, on the graphics card (OpenGL).
