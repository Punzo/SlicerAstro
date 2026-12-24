# The Cloud Lasso

The largest galaxy of WEIN069 has a tidal tail. In each channel you see only a piece of it; in 3D you see that the pieces are one
structure. The Cloud Lasso selects it with one gesture: you draw a line around the emission, and the voxels inside the line that
are brighter than a level join the mask.

| The lasso drawn in | Selects |
|---|---|
| the **3D view** | through the whole cube, along the line of sight |
| a **channel map** | only the channel shown |

The level is 3 times the noise by default. In 3D you choose with the eye which emission belongs together. Remember that the line
of sight goes through all the emission behind: turn the cube and check the selection from another side, because two clouds that
overlap in one direction can be separate in velocity.

## Select the galaxy and its tail

Load **WEIN069** and **WEIN069_MASK** from the Home page.

1. In the **Mask** tab, click **Edit**. Click the eye above the list to hide
   the SoFiA segments, then **+**: a new segment, `Segment_1`, is added and
   selected.
2. Choose the **Cloud Lasso** (the lasso icon among the effects). The
   **Editable intensity range** under **Masking** is the range of the lasso.
3. In the bar of the 3D view, click **Look from** and choose **From +f**: you
   look along the spectral axis, at the sky as in the channel maps (east on
   the left).
4. Drag a lasso around the largest galaxy, the one with the tidal tail,
   following its outline. When you release the button, its emission in all
   the channels is added to the segment.

   ![A free-form lasso drawn around the largest galaxy of WEIN069 in the 3D view, seen along the spectral axis](../images/workbench_cloudlasso_3d.webp)

5. Rotate the 3D view: the segment is the galaxy and its tail in 3D. A few
   small clouds of noise above 3 times the noise are selected too: the
   **Islands** effect removes them.
6. Now a lasso in a channel map: click **+** for a second segment, and drag a
   lasso around the source to the west in a channel map. While you draw, the
   voxels of the channel that the lasso selects are shown in the colour of
   the segment; only that channel is filled. Move to another channel with the
   scrubber and draw again to add it.
7. Tune the selection: press `c` (**Update the last lasso with the intensity
   range**), then `m` to raise the minimum of the range: the last lasso, in
   the 3D view or in a channel map, is applied again and keeps only the
   brighter emission; `n` lowers the minimum again.

![The Cloud Lasso: the largest galaxy selected in the 3D view through all the channels (pink), and a lasso being drawn around the source to the west in a channel map (cyan)](../images/workbench_cloudlasso.webp)

## Compare and correct

Show the SoFiA segment of the galaxy again (its eye) to compare the two
masks. `x` switches the lasso between **Fill** and **Erase** (erase the
voxels inside the lasso), and **Undo** (or `Ctrl+Z`) undoes the last lasso;
**Redo** does it again.


| Key | |
|---|---|
| `n` `m` | lower or raise the minimum of the range |
| `k` `l` | lower or raise the maximum |
| `c` | update the last lasso when the range changes |
| `x` | fill or erase |

Next: [Moment maps and spectra](moments_and_profiles.md).
