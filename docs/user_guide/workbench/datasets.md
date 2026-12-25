# Data

## Home

![The Home page](../../images/workbench_home.webp)

The Home page is shown when there are no data. It opens files, scenes and the
[sky search](../modules/astrovo.md), and lists:

- **Recent**: the last 50 files and scenes. A click opens one again.
- **Sample data**: a click downloads a [sample](../sample_data.md), the first time, and opens it.

**Home** in the rail comes back to it, and **Data** returns to the views.

## Open data

Click **Open**, or drop files on the window. SlicerAstro reads FITS cubes, images and masks, SoFiA
catalogues, pictures and scenes. You can choose them all together: they are loaded in the right order.

**A part of a file.** Choose one FITS file, and a panel beside it offers its extensions (for example DATA and
STAT of a MUSE cube) and a range of pixels and channels, with the memory that they need. Only these voxels are
read. Large files offer this by themselves. See [Open a part of a cube](../large_cubes/open_a_part.md).

**A folder or a package.** **Import the folder** loads all the files that SlicerAstro reads. A tar or zip
package is unpacked beside itself, and a page lets you choose among its files.

**In the background.** Cubes and masks are read one after the other while you work on the data already open. Each
file has a card with its progress, the time left and **Cancel**. When a file cannot be read, its card says why.
The window stops for a moment when a cube enters the scene: about one second for 4 GB. Scenes, catalogues and
pictures are loaded at once, and the window waits for them.

## The list of datasets

:::{div} panel-row
Each cube, image or spectrum has a card, with a preview, the integrated spectrum, the size, the channel width, the
line and the beam. Under the card are its **products**: masks, catalogues, contours, moment maps, spectra, smoothed
or reprojected cubes, position-velocity diagrams, models.

A dot tells where something is shown: amber in the active view, green in another view. The field at the top filters
the list by name, object or line. The bin removes a dataset, and its products if you want.

![The Datasets list](../../images/workbench_datasets.webp)
:::

## Show data in the views

| Do this | To see |
|---|---|
| click a card | this dataset in all the views. Data on the same sky grid keep the channel |
| click the active card | the dataset again in every view, in place of its products |
| click a **cube** product | the product in place of the dataset; click again for the dataset |
| click a **map** product | the map in one view: the one that already shows a map, otherwise the bottom right, otherwise the top left |
| click a **mask** or a **catalogue** | it is shown or hidden in all the views |
| click **contours** | they are shown or hidden, over their dataset |
| click a **spectrum** | it is added to the plot, or removed |
| **drag** a card or a product onto a view | it is shown in that view only |
| right-click a product | rename it, or delete it with what was made from it |

What can be dropped depends on the view. The 3D view takes cubes and masks, the plot takes the spectrum of a cube,
and the slice views take everything, contours included.

A new result is shown as soon as it is ready, in the same way as with a click. If you have opened other data in the
meantime, the views stay on them. The button **Show** on the card of a result does the same as the click.

## Example: a cube and its products

1. Load **WEIN069** and **WEIN069_MASK** from the Home page.
2. **Process › Smooth**: keep the filter **Intensity** and click **Smooth**. The smoothed cube takes the place of WEIN069 in the
   views.
3. **Process › Moments**: choose **Mask** in **Which voxels**, and click **Compute 3 maps**. Each map appears in a slice view.
4. Click the card of WEIN069: the cube is back in every view.

![The card of WEIN069 and its products](../../images/workbench_cards.webp)

**Compare two cubes.** Click `WEIN069_Filtered_Gradient_1`, and click it again. The channel, the zoom and the camera stay the same, so
you see what the filter changed.

![The smoothed cube in place of WEIN069: channel map, PV view and 3D view](../../images/workbench_product_cube.webp)

**A map beside the cube.** Click the card of WEIN069, then `WEIN069_mom1`. The velocity field takes one view, and the cube stays in the
others.

![The velocity field bottom right, WEIN069 in the other views](../../images/workbench_product_map.webp)

**One thing in each view.** Drag the smoothed cube onto the 3D view, and `WEIN069_mom2` onto the view at the bottom left. The channel
map still shows WEIN069. In the same way you can put an optical image beside the channel maps.

![Dropped on single views: the smoothed cube rendered in 3D, the velocity dispersion bottom left](../../images/workbench_product_drag.webp)

Next: [Views](views.md).
