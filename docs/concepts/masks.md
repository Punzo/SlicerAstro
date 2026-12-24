# Signal and masks

Every quantity measured on a cube is a sum over some of its voxels. The set of these voxels is the **mask**. The
choice of the mask often changes the result more than the formula does.

![The same galaxy with three selections: all the voxels, a threshold, a mask from smoothed data](../images/scheme_mask.svg)

The three columns show the same data with three selections. The percentages are the part of the true signal of the
model inside each selection.

- **All the voxels.** No signal is lost, but each line of sight sums the noise of all the channels, and only a few of
  them contain the line. The noise of a sum over $N$ channels is $\sigma\sqrt{N}\,\Delta v$.
- **A threshold.** The noise is lower, but the faint outer disk is lost, because it is below 3σ in every single voxel.
  The flux of the galaxy is too low, and the noise peaks above the threshold add a false positive signal.
- **A mask from smoothed data.** The threshold is applied to a smoothed copy, in which the faint disk is above the
  noise. The sum is then made on the *original* data inside this mask.

The third method is called *smooth and clip*. Source finders such as [SoFiA](https://gitlab.com/SoFiA-Admin/SoFiA-2)
repeat it with several filters, merge the results and test the reliability of each detection (Westmeier et al. 2021,
MNRAS 506, 3962).

The size of the filter is a compromise. A small filter does not bring the faint gas above the noise; a filter larger
than the gas dilutes it, and lowers the resolution of the bright disk. An adaptive filter, driven by the intensity,
smooths the faint gas and keeps the resolution where the signal is high ([Punzo et al.
2016](https://arxiv.org/abs/1609.03782)).

## Masks in SlicerAstro

A mask is a **segmentation** on the grid of its cube. It has one segment for each source, or for each part of a
source: the disk, a tail, a companion. There are three ways to make a mask, often used one after the other:

1. **Load** the mask of a source finder. SlicerAstro places it on its cube with the coordinates.
2. **Compute** it: smooth the cube and select the voxels above a level
   ([AstroSmoothing](../user_guide/modules/astrosmoothing.md)).
3. **Correct** it by hand, in 2D, in 3D or in virtual reality: join two pieces, erase an artefact, separate
   a tail from the disk. The [Cloud Lasso](../user_guide/workbench/selection.md#mask) selects the emission
   above a level inside a line drawn around it.

Algorithms and corrections by hand complete each other. An algorithm applies the same rule to all the data and can be
repeated, so it is necessary for large surveys. But it is difficult for an algorithm to recognise a tidal tail and to
separate it from the disk, while the human mind naturally recognises such structures ([Punzo et al.
2015](https://arxiv.org/abs/1505.06976)). In SlicerAstro you check the mask of the algorithm on the data, in 2D and in
3D, and you correct it only where it is needed.

:::{tip}
Keep the mask with the results: it is part of the measurement. **Save as FITS** writes it with the
coordinates of the cube, one number for each source.
:::

Next: [From voxels to physics](products.md). In practice:
[Sources, masks and measurements](../tutorials/sources_and_masks.md).
