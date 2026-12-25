# From voxels to physics

Once the voxels of the source are selected, the cube is reduced to quantities with a physical meaning: maps, spectra,
slices and the parameters of a model.

![Moment maps, integrated spectrum and position-velocity slice of the model galaxy](../images/scheme_products.svg)

## Moment maps

The moments describe the line profile at each position on the sky:

$$
M_0 = \sum_k I_k\,\Delta v,\qquad
M_1 = \frac{\sum_k I_k\,v_k}{\sum_k I_k},\qquad
M_2 = \sqrt{\frac{\sum_k I_k\,(v_k - M_1)^2}{\sum_k I_k}}.
$$

- **Moment 0**, the integrated intensity, is proportional to the amount of gas. If the HI line is optically
  thin, the column density is

  $$
  N_\mathrm{HI} = 1.82\times10^{18}\ \mathrm{cm^{-2}} \int \frac{T_\mathrm{B}}{\mathrm{K}}\,\frac{\mathrm{d}v}{\mathrm{km\,s^{-1}}} .
  $$

- **Moment 1**, the velocity field, shows the motion of the gas. In a rotating disk the velocity changes along the
  major axis and is constant along the minor axis. A twist of this pattern is a sign of a warp or of non-circular
  motions.
- **Moment 2** is the width of the profile. It is the velocity dispersion of the gas only where the profile has one
  component. In the centre of the figure it is high because the beam mixes gas with different rotation velocities:
  this is *beam smearing*, not turbulence.

Moments 1 and 2 are averages weighted by the intensity. Noise at velocities far from the line changes them much more
than moment 0, so they need a [mask](masks.md).

Method: [AstroMomentMaps](../user_guide/modules/astromomentmaps.md).

## Integrated spectrum

The sum over the source in each channel gives the global profile. The profile of a rotating disk has two horns,
because a large part of the gas has a velocity close to the maximum along the line of sight. The profile gives:

- the **flux** $\int S\,\mathrm{d}v$, and with the distance $D$ the HI mass,
  $M_\mathrm{HI} = 2.36\times10^{5}\,D^2 \int S\,\mathrm{d}v$ (solar masses, Mpc, Jy km/s);
- the **line widths** W50 and W20, at 50% and 20% of the peak, which measure the rotation;
- the **systemic velocity**, the middle of W50.

Method: [AstroProfiles](../user_guide/modules/astroprofiles.md).

## Position-velocity slices

A slice along the major axis shows the rotation of the disk, without any sum along the line of sight. The ridge of the
emission follows the projected rotation curve, $v_\mathrm{rot}\sin i$. In an edge-on disk, the rotation curve is at
the outer edge of the emission instead.

Gas at anomalous velocities, which the rotation does not explain, is separate from the disk in this slice. Examples
are an outflow and extraplanar gas. In the velocity field the same gas is hidden in the average.

Methods: [AstroPVSlice](../user_guide/modules/astropvslice.md) along a line,
[AstroPVDiagram](../user_guide/modules/astropvdiagram.md) along a curve.

## Models of the rotation

The kinematics of a galaxy cannot be read from the shape of the emission in the cube, because this shape is a
projection of positions and velocities ([The third axis is velocity](visualization.md#the-third-axis-is-velocity)). A
model goes in the opposite direction. It assumes a geometry and a motion, computes the cube that the telescope would
observe, and compares it with the data.

A **tilted-ring model** describes the disk as concentric rings, each with its rotation velocity, inclination
and position angle (Rogstad, Lockhart & Wright 1974, ApJ 193, 309). The velocity along the line of sight is

$$
v = v_\mathrm{sys} + v_\mathrm{rot}(r)\,\cos\phi\,\sin i ,
$$

with $\phi$ the angle from the major axis in the plane of the disk. The inclination $i$ and the rotation velocity
enter as a product, so they are partly degenerate. At intermediate inclinations the shape of the velocity field
separates them. In a disk seen nearly face-on it does not, and the inclination must come from other data, for example
from an optical image.

[AstroModeling](../user_guide/modules/astromodeling.md) uses 3DBarolo (Di Teodoro & Fraternali 2015, MNRAS 451, 3021),
which compares the model with the *cube* and not with the velocity field. The model is convolved with the beam before
the comparison, so the beam smearing is taken into account.

### What the model does not explain

A tilted-ring model is a simplification of a real galaxy. It is a good approximation of a regular disk, and it does
not describe tidal tails or strongly non-circular orbits, for example those in a bar ([Punzo et al.
2017](https://arxiv.org/abs/1703.06651)). This is useful in two ways:

- **Before the fit**, the 3D view shows the gas that does not belong to the disk. Select the disk with a mask, and fit
  the model only there.
- **After the fit**, the comparison of the model with the data shows the gas that the regular rotation does not
  explain, such as extraplanar gas, inflows and outflows.

This remaining gas still has two axes on the sky and one in velocity. The 3D view shows where it is in the cube, not
where it is in space.

In practice: [Moment maps and spectra](../user_guide/workbench/moments_and_spectra.md) and
[Kinematics](../user_guide/workbench/kinematics.md).
