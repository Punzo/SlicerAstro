# Moment maps and spectra

A cube has a spectrum at each position. The moment maps reduce it to three numbers: how much gas there is, its mean velocity, and
the width of the line ([From voxels to physics](../../concepts/products.md)). The integrated spectrum gives the flux and the line
widths of a whole source.

Both are steps of the **Process** tab. The choice that matters most is **which voxels** are used:

- **Threshold**: the voxels above a level in units of the noise, in a range of velocities;
- **Mask**: the voxels of a source. This is better for faint emission, because the noise around the source is left out.

The formulas are in [AstroMomentMaps](../modules/astromomentmaps.md) and [AstroProfiles](../modules/astroprofiles.md).

## Example: the moment maps of a galaxy

Load **WEIN069** and **WEIN069_MASK** from the Home page.

1. In **Process**, click **Moments**. Keep the maps **0th** (flux), **1st** (velocity) and **2nd** (dispersion).
2. In **Which voxels**, choose **Mask**, and in the list the segment of the largest galaxy, `SoFiA J050439.39+431804.7`.
3. Click **Compute 3 maps**.

![The moment-0 map (top left), the velocity dispersion (bottom left) and the velocity field (bottom right) of WEIN069, beside its 3D view](../../images/workbench_moments.webp)

The three maps appear in the slice views, and under the card of WEIN069. In the velocity field, blue is approaching and red is
receding: the gas rotates in a disk. The status bar gives the velocity of the pixel under the cursor. Click a map in
**Datasets** to have the cube back in its view.

## Example: the integrated spectrum

1. In **Process**, click **Profiles**.
2. Keep the velocity range found from the line (**Auto from line**), or drag its ends on the spectrum.
3. In **Integrate over**, choose the **Cube** above a threshold, or a segment of the **Mask**.
4. Click **Compute profile**.

![The integrated spectrum of WEIN069](../../images/workbench_profiles.webp)

The panel shows the profile with W50 and W20, the flux, the peak and the systemic velocity (the middle of W50). **Open in plot
view** plots it in the views, and **CSV** saves it. The file of WEIN069 has no beam, so the flux is in the unit of the data and not in
Jy km/s.

Next: [Kinematics](kinematics.md).
