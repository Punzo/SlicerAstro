# 2. Datasets, products and views

In this tutorial you learn how the **Datasets** list on the left drives the
views: what a click on a card does, what a click on one of its products
does, and how to put any dataset or product in a single view by dragging
it there. It takes about ten minutes.

## Prepare WEIN069 and a few products

1. Load **WEIN069** and **WEIN069_MASK** from the Home page. The card of
   WEIN069 lists the mask and the catalogue under it.
2. **Process › Smooth**: keep the default filter (intensity-driven
   gradient) and click **Smooth**. `WEIN069_Filtered_Gradient_1` is added.
3. **Process › Moments**: choose **Mask** in **Which voxels** (the SoFiA
   mask, all its segments) and click **Compute 3 maps**. `WEIN069_mom0`, `_mom1`
   and `_mom2` are added.
4. Choose the layout with four views (the third layout button of the
   header).

![The card of WEIN069 and its products](../images/workbench_cards.webp)

Each line under the card is a **product** of WEIN069: data computed from it
(the smoothed cube, the moment maps) or loaded with it (the mask, the
catalogue). The products are listed under the active card only.

## Click a card: the dataset in all the views

The **active** card (amber outline) is the dataset shown in the views:
the channel map, the position-velocity view, the 3D view and the map view
follow it, and so do the channel scrubber and the **Inspect** tab.

- **Click another card** to make that dataset active: it replaces the
  previous one in all the views. Data on the same sky grid keep the zoom,
  the pan, the channel and the 3D camera.
- **Click the active card** to get the dataset back in every view: the
  products shown in its place and the data dropped on single views go
  away (zoom, channel and cameras are kept).

## Click a product: in place of the dataset

A click on a product shows it **in place of** the dataset, while the
dataset stays the active one (the scrubber and Inspect stay with it).

**A cube** (smoothed, blanked or cropped cube, reprojected cube, model)
replaces the dataset in all its views. Click `WEIN069_Filtered_Gradient_1`:
the channel map, the position-velocity view and the 3D view show the
smoothed cube, at the same channel and with the same zoom and camera. The
bars of the views name the data shown.

![The smoothed cube in place of WEIN069: channel map, PV view and 3D view](../images/workbench_product_cube.webp)

**A map** (moment map, PV diagram) goes in one view: the view that
already shows a map, otherwise the yellow view, otherwise the red one. Click
the active card to go back, then click `WEIN069_mom1`: the velocity field
replaces the moment-0 map, and the cube stays in the other views.

![The velocity field in the map view, WEIN069 in the other views](../images/workbench_product_map.webp)

**Click the product again** (or the card of WEIN069) to get the dataset
back. The **Show** buttons of the result cards in the Process panels do the
same as a click on the product.

**A mask** is shown or hidden with a click: it is drawn in the views
showing its cube (over the slices, and as surfaces in 3D).

**A catalogue** opens the **Sources** tab with its table: a click on a
source moves the views to it.

## Drag a dataset or a product onto one view

Drag a card or a product and drop it on a view: it is shown **in that view
only**, and the other views keep what they show.

- **A slice view** (channel map, position-velocity view, map view) shows
  the dropped data; a map dropped on the position-velocity view replaces
  the cut with the map;
- **the 3D view** renders a dropped cube (a map can't be rendered). On the
  same sky grid the camera is kept, so you can compare the smoothed and
  the original cube from the same point of view;
- **the plot view** (layouts with a plot) shows the spectrum of a dropped
  cube;
- **a mask** dropped on a view is shown there too, e.g. over a view that
  shows another cube.

Drag `WEIN069_Filtered_Gradient_1` onto the 3D view and `WEIN069_mom2`
onto the position-velocity view (bottom left). The channel map still shows
WEIN069, the 3D view renders the smoothed cube and the bottom views show
the velocity dispersion and the moment-0 map.

![Dropped on single views: the smoothed cube rendered in 3D, the velocity dispersion bottom left](../images/workbench_product_drag.webp)

A product dropped on a view keeps its dataset active. A cube of **another
dataset** dropped on a view makes that dataset the active one. An image of
another dataset leaves the cube active: drag an optical image onto the map
view to see it next to the channel maps of an HI cube.

Click the card of WEIN069 to get the four views back.

## In short

| Action | Result |
|---|---|
| click a card | the dataset in all the views (zoom, channel and cameras kept) |
| click the active card | the dataset back in every view |
| click a cube product | in place of the dataset in all its views; click again: back |
| click a map product | in one map view; click again: back |
| click a mask | shown or hidden |
| click a catalogue | its sources in the Sources tab |
| drag a card or product onto a view | shown in that view only (3D: rendered; plot: spectrum) |

The same list is in **About › Shortcuts** (`F1`).

Next: [Sources, masks and measurements](sources_and_masks.md).
