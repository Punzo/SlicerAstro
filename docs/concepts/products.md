# From voxels to physics

With the voxels of the source selected, the cube is reduced to quantities with a physical meaning.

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

- **Moment 1**, the velocity field, shows the motion. In a rotating disk the velocity changes along the major
  axis and is constant along the minor axis. A bent pattern is a sign of a warp or of streaming motions.
- **Moment 2** is the width of the profile. It is the dispersion of the gas only where the profile has one
  component. In the centre of the figure it is high because the beam mixes different rotation velocities:
  this is *beam smearing*, not turbulence.

Moments 1 and 2 are averages: noise far from the line changes them strongly, much more than moment 0. They
need a [mask](masks.md).

Method: [AstroMomentMaps](../user_guide/modules/astromomentmaps.md).

## Integrated spectrum

The sum over the source in each channel gives the global profile. A rotating disk has two horns, because a
large part of the gas moves at the maximum velocity along the line of sight. From the profile come:

- the **flux** $\int S\,\mathrm{d}v$, and with the distance $D$ the HI mass,
  $M_\mathrm{HI} = 2.36\times10^{5}\,D^2 \int S\,\mathrm{d}v$ (solar masses, Mpc, Jy km/s);
- the **line widths** W50 and W20, at 50% and 20% of the peak, which measure the rotation;
- the **systemic velocity**, the middle of W50.

Method: [AstroProfiles](../user_guide/modules/astroprofiles.md).

## Position-velocity slices

A slice along the major axis shows the rotation without averaging along the line of sight: the projected
rotation curve, $v_\mathrm{rot}\sin i$, follows the ridge of the emission. In an edge-on disk it follows the outer edge. Gas at velocities that the rotation does not explain, such as
an outflow or gas above the disk, is separate here, and hidden in the velocity field.

Methods: [AstroPVSlice](../user_guide/modules/astropvslice.md) along a line,
[AstroPVDiagram](../user_guide/modules/astropvdiagram.md) along a curve.

## Models of the rotation

A structure seen in the cube is a projection of the sky and of the velocities
([The third axis is velocity](visualization.md#the-third-axis-is-velocity)). A model goes in the opposite direction: it
assumes a geometry and a motion, computes the cube that a telescope would observe, and compares it with the data. The
dynamics of the galaxy cannot be read from the shape in the cube alone: they need such a model.

A **tilted-ring model** describes the disk as concentric rings, each with its rotation velocity, inclination
and position angle (Rogstad, Lockhart & Wright 1974, ApJ 193, 309). The velocity along the line of sight is

$$
v = v_\mathrm{sys} + v_\mathrm{rot}(r)\,\cos\phi\,\sin i ,
$$

with $\phi$ the angle from the major axis in the plane of the disk. The inclination $i$ and the rotation
velocity enter as a product. The shape of the velocity field separates them for intermediate inclinations; for disks seen
nearly face-on they stay coupled, and the inclination must come from elsewhere, for example from an optical image.

[AstroModeling](../user_guide/modules/astromodeling.md) uses 3DBarolo, which compares the model with the
*cube* and not with the velocity field. The model is convolved with the beam before the comparison, so
beam smearing is part of the model and is taken into account.

The two views of the data complete each other. The 3D view suggests what a model must contain (a warp, a tail to leave out);
the model tells which part of the gas is regular rotation. The gas that the model does not explain, such as a tail or
gas above the disk, still has two axes on the sky and one in velocity: the 3D view shows where it is in the cube, not where it
is in space.

In practice: [Moment maps and spectra](../tutorials/moments_and_profiles.md) and
[Kinematics](../tutorials/kinematics.md).
