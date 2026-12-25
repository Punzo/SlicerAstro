# AstroProfiles

The integrated spectrum, or global profile, is the sum over the source in each channel. It gives the flux, the line widths and
the systemic velocity.

## Which voxels

| | In each channel | Use it for |
|---|---|---|
| **Mask, aperture** (default) | all the voxels on the sky area of the mask | the global profile of a source |
| **Mask, voxels** | only the voxels of the mask | the emission that you selected |
| **Threshold** | the voxels between two values | data without a mask |

The aperture is the area that the mask covers in any channel. It includes the faint wings of the line, and the noise averages
out. In data of an interferometer without the short spacings, the channels with extended emission have a *negative bowl* around
the source, which lowers the flux.

With a threshold, the faint emission is lost and the noise peaks are added. The default range is from 3σ to the maximum of the
data.

Channels without selected voxels are 0, and channels without data are blank.

## What is measured

| | Definition |
|---|---|
| **Flux** | $\sum_k S_k\,\Delta v$ |
| **W50, W20** | the width at 50% and 20% of the peak, between the two outermost crossings, with a linear interpolation between the channels |
| **Systemic velocity** | the middle of W50 |

## Units

| Data | Flux density $S$ |
|---|---|
| Jy/beam, mJy/beam, ... | the sum, times the area of a pixel over the area of the beam, $\pi\,\theta_\mathrm{maj}\theta_\mathrm{min}/(4\ln 2)$ |
| Jy/pixel | the sum |
| MJy/sr, Jy/arcsec² | the sum, times the solid angle of a pixel |
| K, counts, magnitudes, erg/s/cm²/Å | not converted: the profile is the sum, in the unit of the data |

The beam is needed for data in Jy/beam. If the header does not have it, set it in
[Inspect](../workbench/inspector.md#inspect).

The profile is a spectrum listed under the cube, and a curve in the plot.
Example: [Moment maps and spectra](../workbench/moments_and_spectra.md#example-the-integrated-spectrum).
