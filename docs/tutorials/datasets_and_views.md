# Datasets, products and views

A cube produces many results: a smoothed cube, moment maps, spectra, masks. In this tutorial you learn to put any of them in the
view that you want, and to come back to the cube.

## Make a few products

1. Load **WEIN069** and **WEIN069_MASK** from the Home page.
2. **Process › Smooth**: keep the filter **Intensity** and click **Smooth**. The result, `WEIN069_Filtered_Gradient_1`, takes the
   place of WEIN069 in the views.
3. **Process › Moments**: choose **Mask** in **Which voxels**, and click **Compute 3 maps**. Each map appears in a slice view.
4. Click the card of WEIN069: the cube is back in every view.

![The card of WEIN069 and its products](../images/workbench_cards.webp)

The lines under the card are the **products** of WEIN069. The number with an arrow hides them or shows them.

## The active dataset

The card with the amber outline is the **active** dataset. The views, the channel scrubber and the inspector follow it.

- Click **another card** to make that dataset active. If the two have the same sky grid, the channel stays the same.
- Click the **active card** to have the dataset again in every view.

The **dot** beside a name tells where it is shown: amber in the active view, green in another view.

## Click a product

A click shows the product **in place of** the dataset. A second click brings the dataset back.

**A cube goes in all the views.** Click `WEIN069_Filtered_Gradient_1`: the channel, the zoom and the camera stay the same, so you
can compare the two cubes by clicking again and again.

![The smoothed cube in place of WEIN069: channel map, PV view and 3D view](../images/workbench_product_cube.webp)

**A map goes in one view.** Click the active card, then `WEIN069_mom1`: the velocity field takes one view, and the cube stays in
the others.

![The velocity field bottom right, WEIN069 in the other views](../images/workbench_product_map.webp)

**A mask, a catalogue or a contour** is drawn over the data: a click hides it or shows it. **A spectrum** is added to the plot.

## Drag onto one view

Drag a card or a product onto a view to show it **there only**. Drag `WEIN069_Filtered_Gradient_1` onto the 3D view, and
`WEIN069_mom2` onto the view at the bottom left:

![Dropped on single views: the smoothed cube rendered in 3D, the velocity dispersion bottom left](../images/workbench_product_drag.webp)

The channel map still shows WEIN069. In the same way you can put an optical image beside the channel maps, or a second cube in
the 3D view. Click the card of WEIN069 to go back.

## Rename or delete

**Right-click** a product to rename it or delete it. The card says what else was made from it, and will be deleted too.

All the actions are in a table in [Data](../user_guide/workbench/datasets.md#show-data-in-the-views).

Next: [Sources, masks and measurements](sources_and_masks.md).
