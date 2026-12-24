# Signal and masks

Every quantity measured on a cube is a sum over some of its voxels. The choice of these voxels, the
**mask**, often changes the result more than the formula does.

![The same galaxy with three selections: all the voxels, a threshold, a mask from smoothed data](../images/scheme_mask.svg)

The three columns use the same data. The percentages are the part of the true signal of the model
inside the selection.

- **All the voxels.** Nothing is lost, but each line of sight sums the noise of all the channels, of
  which only a few contain the line. The noise of a sum over $N$ channels is $\sigma\sqrt{N}\,\Delta v$.
- **A threshold.** The noise is reduced, but so is the galaxy: the faint outer disk is below 3σ in every
  single voxel. The flux is too low, and the noise peaks above the threshold add a false positive signal.
- **A mask from smoothed data.** The threshold is applied to a smoothed copy, where the faint disk is
  above the noise, and the sum is made on the *original* data inside the mask.

The third method is called *smooth and clip*. Source finders such as
[SoFiA](https://gitlab.com/SoFiA-Admin/SoFiA-2) repeat it at several resolutions and then test whether each
detection is reliable (Westmeier et al. 2021, MNRAS 506, 3962).

## Masks in SlicerAstro

A mask is a **segmentation** on the grid of its cube, with one segment for each source or part of a source:
the disk, a tail, a companion. There are three ways to make one, and they are often used in this order:

1. **Load** the mask of a source finder. SlicerAstro places it on its cube with the coordinates.
2. **Compute** it: smooth the cube and select the voxels above a level
   ([AstroSmoothing](../user_guide/modules/astrosmoothing.md)).
3. **Correct** it by hand, in 2D, in 3D or in virtual reality: join two pieces, erase an artefact, separate
   a tail from the disk. The [Cloud Lasso](../user_guide/workbench/selection.md#mask) selects the emission
   above a level inside a line drawn around it.

An algorithm applies the same rule everywhere, and can be repeated. A person recognises a structure that
the rule does not describe. SlicerAstro is made to combine the two.

:::{tip}
Keep the mask with the results: it is part of the measurement. **Save as FITS** writes it with the
coordinates of the cube, one number for each source.
:::

Next: [From voxels to physics](products.md). In practice:
[Sources, masks and measurements](../tutorials/sources_and_masks.md).
