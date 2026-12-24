# The data cube

![A data cube and its cuts: a channel map, a position-velocity slice and a spectrum](../images/scheme_cube.svg)

A data cube is a stack of maps of the same field, one for each velocity channel. Its elements are the **voxels**, the
pixels of a volume. The emission of a rotating galaxy moves across the maps from one channel to the next: the
approaching half is in the channels of low velocity, the receding half in those of high velocity.

Three properties of the observation tell how to read a voxel: the beam, the channel width and the noise.

## Resolution: the beam and the channel

The **beam** is the image of a point source. It is described by a Gaussian, with the full widths at half
maximum $\theta_\mathrm{maj}$ and $\theta_\mathrm{min}$ (`BMAJ`, `BMIN`) and a position angle (`BPA`).
Its solid angle is

$$
\Omega = \frac{\pi}{4 \ln 2}\,\theta_\mathrm{maj}\,\theta_\mathrm{min}.
$$

The pixels are smaller than the beam: usually three to five of them cover its width. Neighbouring pixels are therefore
correlated, in the signal and in the noise, and a cube has fewer independent values than voxels. A structure smaller
than the beam is not resolved, even if the pixels are small.

Along the spectral axis, the **channel width** $\Delta v$ has the same role, or the spectral resolution when it is
larger than a channel.

## Units: flux and brightness

| `BUNIT` | A voxel is | A sum over an area |
| --- | --- | --- |
| Jy/beam | the flux density received in one beam | must be divided by the pixels per beam, to give Jy |
| Jy/pixel | the flux density of the pixel | is the flux density in Jy |
| K | the brightness temperature | is not a flux: it needs the beam and the frequency |

Jy/beam and K describe the same intensity. For the HI line, with the beam in arcseconds:

$$
T_\mathrm{B}\,[\mathrm{K}] = \frac{6.06\times10^{5}}{\theta_\mathrm{maj}\,\theta_\mathrm{min}}\; S\,[\mathrm{Jy/beam}].
$$

A larger beam collects the flux of a larger area. For extended gas the value in Jy/beam increases, and the noise in K
decreases. This is why faint and extended gas is searched in data with a low angular resolution.

SlicerAstro reads the unit and the beam from the header, and gives a flux in Jy only when they allow it. If the beam
is missing, type it, or estimate it from the correlation of the noise, in the [Inspect
tab](../user_guide/workbench/inspector.md#inspect).

## Noise: the natural unit

Radio data are intrinsically noisy, and most of the sources are faint and often extended ([Punzo et al.
2016](https://arxiv.org/abs/1609.03782)). The **noise** σ is the standard deviation of the voxels without signal. It
is the natural unit of a cube, because the ratio of a value to σ, the signal-to-noise ratio, tells whether the value
can be trusted. The defaults of SlicerAstro are therefore multiples of σ: the surfaces of the 3D view, the contours
and the thresholds.

When a cube is loaded, σ is the mean of two standard deviations, each measured on two channels near one end of the
spectral axis, where there is usually no line. Blank voxels are left out. A cube with fewer than six channels has no
such ends, and all its voxels are used. If your source reaches the ends of the band, measure σ again in a box without
emission ([3D Display](../user_guide/workbench/inspector.md#3d-display)).

Two rules follow from Gaussian statistics:

- **Averaging lowers the noise.** The mean of $n$ independent values has the noise $\sigma/\sqrt{n}$. This is why a
  cube is [smoothed](../user_guide/modules/astrosmoothing.md) before searching for faint gas: the signal-to-noise
  ratio of the gas increases, as long as the gas is coherent over the size of the filter.
- **A large cube has high noise peaks.** One voxel of pure noise in 740 is above 3σ. In a cube of 10⁸ voxels, more
  than 10⁵ of them pass this threshold by chance. A single voxel is therefore not a detection. A detection is a group
  of voxels, as large as the beam and present in several channels.

## Blank voxels

Voxels without data, outside the primary beam or flagged, are `NaN`. They are not zeros. SlicerAstro leaves them out
of every sum and draws them transparent.

Next: [Coordinates](../user_guide/coordinates.md).
