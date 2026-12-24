# Moment maps and spectra

A cube has a spectrum at each position. The moment maps reduce it to three numbers: how much gas there is, its mean velocity and
the width of the line ([From voxels to physics](../concepts/products.md)). In this tutorial you compute them for the largest
galaxy of WEIN069, with its SoFiA mask, and then the integrated spectrum of the cube.

Load **WEIN069** and **WEIN069_MASK** from the Home page (see
[Sources, masks and measurements](sources_and_masks.md)).

## Moment maps

1. Open **Process** in the inspector and click **Moments**.
2. In **Maps**, keep **0th** (flux), **1st** (velocity) and **2nd**
   (dispersion).
3. In **Which voxels**, choose **Mask**, and in the list the segment of the
   largest galaxy, `SoFiA J050439.39+431804.7`. The maps use the voxels of
   that source (with a mask, the velocity range does not apply). With
   **Threshold** instead, they use the voxels above a level in units of the
   noise, within the velocity range chosen on the spectrum.
4. Click **Compute 3 maps**.

The maps are added under WEIN069 in **Datasets** (`WEIN069_mom0` in
Jy/beam km/s, `WEIN069_mom1` and `WEIN069_mom2` in km/s), and each is shown
in a slice view, beside the 3D view: the moment-0 map in
place of the channel map, the velocity field in place of the cut along
declination (ZY) and the velocity dispersion in place of the cut along right
ascension (XZ):

![The moment-0 map (top left), the velocity dispersion (bottom left) and the velocity field (bottom right) of WEIN069, beside its 3D view](../images/workbench_moments.webp)

The velocity field goes from blue (approaching) to red (receding): the gas
of the galaxy rotates in a disk. Move the cursor over it: the status
bar shows the velocity of each pixel. A click on a map in **Datasets**, or
its **Hide** in the panel, puts the cube back in its view.

## The integrated spectrum

1. In **Process**, click **Profiles**.
2. Keep the **velocity range** found from the line (**Auto from line**), or
   drag its ends on the spectrum, and choose what to integrate (**Integrate
   over**): the **Cube** above a threshold (3σ by default), or a segment of
   the **Mask**.
3. Click **Compute profile**.

The **Spectrum** of the panel shows the profile with its W50 band and W20
lines, and below it the integrated flux, the peak, the systemic velocity
(the middle of W50) and W20. The file of WEIN069 has no beam, so the flux
is in the unit of the data and not in Jy km/s. **Open in plot view** plots it in the layout
with a plot (the fourth layout button of the header), and **CSV** saves it:

![The integrated spectrum of WEIN069](../images/workbench_profiles.webp)

Next: [Contours](contours.md): WEIN069 over its channel maps, and the HI of
NGC 2403 over an optical image.
