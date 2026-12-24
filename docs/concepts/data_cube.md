# The data cube

![A data cube and its cuts: a channel map, a position-velocity slice and a spectrum](../images/scheme_cube.svg)

A cube is a stack of maps of the same field, one for each velocity channel. Its elements are the
**voxels**. A rotating galaxy crosses the stack from one side to the other: the approaching half is in
the first channels, the receding half in the last ones (the opposite if the frequency increases with the
channel).

Three numbers of the observation tell how to read a voxel: the beam, the channel width and the noise.

## Resolution: the beam and the channel

The **beam** is the image of a point source. It is described by a Gaussian, with the full widths at half
maximum $\theta_\mathrm{maj}$ and $\theta_\mathrm{min}$ (`BMAJ`, `BMIN`) and a position angle (`BPA`).
Its solid angle is

$$
\Omega = \frac{\pi}{4 \ln 2}\,\theta_\mathrm{maj}\,\theta_\mathrm{min}.
$$

The pixels are smaller than the beam, usually three to five on its width. Neighbouring pixels are
therefore not independent: neither the signal nor the noise changes much from one to the next. A
structure smaller than the beam is not resolved, however sharp the pixels look.

Along the spectral axis the same role is played by the **channel width** $\Delta v$, or by the spectral
resolution when it is larger than a channel.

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

A larger beam collects more flux, so the same gas has a higher value in Jy/beam and a lower noise in K.
This is why faint, extended gas is searched in data with a low angular resolution.

SlicerAstro reads the unit and the beam from the header, and measures fluxes in Jy only when they
allow it. If the beam is missing, it can be typed, or estimated from the correlation of the noise, in
the [Inspect tab](../user_guide/workbench/inspector.md#inspect).

## Noise: the natural unit

The **noise** σ is the standard deviation of the voxels without signal. A value means little by itself:
its ratio to σ tells whether it can be trusted. SlicerAstro therefore uses σ as the unit of its
defaults: the surfaces of the 3D view, the contours and the thresholds are at multiples of σ.

When a cube is loaded, σ is the mean of two standard deviations, each measured on two channels near one
end of the spectral axis, where there is usually no line. Blank voxels are left out. A cube with fewer than six
channels has no such ends, and all its voxels are used. If your source
reaches the ends of the band, measure σ again in a box without emission
([3D Display](../user_guide/workbench/inspector.md#3d-display)).

Two rules follow from Gaussian statistics:

- **Averaging lowers the noise.** The mean of $n$ independent values has the noise $\sigma/\sqrt{n}$. This is
  the reason to [smooth](../user_guide/modules/astrosmoothing.md) a cube before searching for faint gas.
- **A large cube has high noise peaks.** One voxel of pure noise in 740 is above 3σ. In a cube of 10⁸
  voxels, more than 10⁵ of them pass this threshold by chance. A single voxel is not a detection: a
  group of them, as large as the beam and in several channels, is.

## Blank voxels

Voxels without data (outside the primary beam, or flagged) are `NaN`. They are not zeros: SlicerAstro
leaves them out of every sum and draws them transparent.

Next: [Coordinates](../user_guide/coordinates.md).
