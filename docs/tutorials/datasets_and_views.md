# 2. Datasets, products and views

In this tutorial you learn how the **Datasets** list on the left drives the
views: what a click on a card does, what a click on one of its products
does, and how to put any dataset or product in a single view by dragging
it there. It takes about ten minutes.

## Prepare WEIN069 and a few products

1. Load **WEIN069** and **WEIN069_MASK** from the Home page. The card of
   WEIN069 lists the mask and the catalogue under it.
2. **Process › Smooth**: keep the default filter (intensity-driven
   gradient) and click **Smooth**. `WEIN069_Filtered_Gradient_1` is added
   and takes the place of WEIN069 in the views.
3. **Process › Moments**: choose **Mask** in **Which voxels** (the SoFiA
   mask, all its segments) and click **Compute 3 maps**. `WEIN069_mom0`, `_mom1`
   and `_mom2` are added, each shown in a slice view.
4. Click the card of WEIN069: the cube is back in every view.

![The card of WEIN069 and its products](../images/workbench_cards.webp)

Each line under the card is a **product** of WEIN069: data computed from it
(the smoothed cube, the moment maps) or loaded with it (the mask, the
catalogue). The active card lists its products; the **number and arrow**
at the end of the chips of a card show or hide them, also on another card,
which stays as it is (not active). They are amber while the products are
hidden.

## Click a card: the dataset in all the views

The **active** card (amber outline) is the dataset shown in the views:
the channel map, the two position-velocity views and the 3D view
follow it, and so do the channel scrubber and the inspector.

- **Click another card** to make that dataset active: it replaces the
  previous one in all the views. Data on the same sky grid keep the
  channel.
- **Click the active card** to get the dataset back in every view: the
  products shown in its place and the data dropped on single views go
  away (the channel is kept).

A click on a card also fits the views to the data: the slice views to the
dataset, the 3D view to what it shows.

A **dot** on the right of the card and of each product says where it is
shown: **amber** in the active view (the view clicked last), **green** in
another view, no dot when it is in no view.

## Click a product: in place of the dataset

A click on a product shows it **in place of** the dataset, while the
dataset stays the active one (the scrubber and the inspector stay with it).

**A cube** (smoothed, blanked or cropped cube, reprojected cube, model)
replaces the dataset in all its views. Click `WEIN069_Filtered_Gradient_1`:
the channel map, the position-velocity views and the 3D view show the
smoothed cube, at the same channel and with the same zoom and camera. The
bars of the views name the data shown.

![The smoothed cube in place of WEIN069: channel map, PV view and 3D view](../images/workbench_product_cube.webp)

**A map** (moment map, PV diagram) goes in one view: the view that
already shows a map, otherwise the yellow view, otherwise the red one. Click
the active card to go back, then click `WEIN069_mom1`: the velocity field
replaces the cut along declination (bottom right), and the cube stays in
the other views.

![The velocity field bottom right, WEIN069 in the other views](../images/workbench_product_map.webp)

**Click the product again** (or the card of WEIN069) to get the dataset
back, also after dragging the product onto every view. The **Show**
buttons of the result cards in the Process panels do the same as a click on
the product.

**A mask** is shown or hidden with a click: it is drawn in the views
showing its cube (over the slices, and as surfaces in 3D).

**A profile** is added to the plot of the views with a click, or taken
out of it; each profile of the plot has its own colour.

**A catalogue** shows or hides its sources in all the views, with their
names. Its table is in the **Sources** tab: a click on a
source moves the views to it.

## Rename or delete a product

**Right-click a product** for **Rename** and **Delete**. A renamed
product is still a product of its data: the panels still find a renamed
moment-0 map or smoothed cube. **Delete** asks in the card first, and names
the products made from it, which are deleted with it.

## Drag a dataset or a product onto one view

Drag a card or a product and drop it on a view: it is shown **in that view
only**, and the other views keep what they show.

- **A slice view** (channel map, position-velocity view) shows the dropped
  data; a map dropped on a position-velocity view replaces the cut with the
  map;
- **the 3D view** renders a dropped cube (a map can't be rendered). On the
  same sky grid the camera is kept, so you can compare the smoothed and
  the original cube from the same point of view;
- **the plot view** (layouts with a plot) shows the spectrum of a dropped
  cube;
- **a mask** is shown in that view too, over its cube or a copy of it on
  the same grid (e.g. the smoothed cube): a hidden mask dragged onto a view
  is shown there only, and each view it is dragged onto is added; a click
  on it shows it in all the views again (or hides it);
- **a catalogue** shows its sources in that view too, in the same way.

Drag `WEIN069_Filtered_Gradient_1` onto the 3D view and `WEIN069_mom2`
onto the position-velocity view (bottom left). The channel map still shows
WEIN069, the 3D view renders the smoothed cube and the bottom left view
shows the velocity dispersion.

![Dropped on single views: the smoothed cube rendered in 3D, the velocity dispersion bottom left](../images/workbench_product_drag.webp)

A card or a product dropped on a view keeps the active dataset: drag an
optical image onto the bottom right view to see it next to the channel maps of an
HI cube, or a second cube onto the 3D view to compare them.

Click the card of WEIN069 to get the four views back.

All the actions in one table:
[Show data in the views](../user_guide/workbench.md#show-data-in-the-views)
of the AstroWorkbench page (and **About › Shortcuts**, `F1`).

Next: [Sources, masks and measurements](sources_and_masks.md).
