# AstroVolume

AstroVolume opens the data, keeps their coordinates and units, and sets how they are shown. All the other modules work on the
data that it loads.

| | |
|---|---|
| **This page** | data, 2D and 3D display |
| [Contours](astrovolume/contours.md) | levels, and contours of other data |
| [Masks](astrovolume/masks.md) | load, copy and save masks; the names of the segments |

## Data

SlicerAstro reads FITS images and cubes, with their world coordinates (WCSLIB), brightness unit (`BUNIT`) and beam (`BMAJ`,
`BMIN`, `BPA`).

- **Coordinates.** The data are shown with the coordinates of the file. [Inspect](../coordinates.md#choose-the-coordinates-in-inspect)
  shows them in another sky frame, or as frequency, radio velocity or optical velocity. The file keeps its own axes.
- **Line.** The velocities of a cube in frequency need the rest frequency of the line. If the header does not have it
  (`RESTFRQ`), or if you look at another line, set it in Inspect. It is saved in the file.
- **Range.** `DATAMIN` and `DATAMAX` are computed when the data are loaded, because those of a header can be out of date.
- **Header.** The values that you do not change are saved exactly as they were. A value that you change is written with all its
  digits.

### The noise σ

The noise of the data is the unit of the 3D surfaces, of the contours and of the thresholds. It is estimated when the data are
loaded, from two pairs of channels near the two ends of the spectral axis, where there is usually no line:

$$
\sigma = \tfrac12\,(\sigma_\mathrm{first} + \sigma_\mathrm{last}).
$$

If the line, or a strong artefact, reaches these channels, σ is too high and the faint emission disappears from the 3D view. Then
draw a box on an empty part of the cube, and click **Noise** in [3D Display](../workbench/inspector.md#3d-display): the
standard deviation of its voxels becomes the noise of the data.

Measure σ in this way also when the cube has fewer than six channels: the estimate then uses all the voxels, those of the source
included. In data without noise, such as a model, 1% of the range of the values is taken as σ.

The unit of the data can be small, such as erg s⁻¹ cm⁻². The number fields of the panels show six decimals, so a σ of 10⁻¹⁸ reads
as zero there: do not type it, set it with **Noise** and a box. Its value is in the *Inspect* tab.

## 2D display

The slices have a colour table, a window and a level, a linear or logarithmic scale, and thresholds. Besides the colour tables
of 3D Slicer there are the astronomical ones, such as *Heat*, *Ronekers* and *VelocityField*. The axes and the beam are drawn
over the image.

## 3D display

The cube is drawn with volume rendering. A **3D colour function** gives an opacity and a colour to each value, in units of σ, so
the same function works for every cube ([Seeing in three dimensions](../../concepts/visualization.md)).

| 3D colour function | Rendering |
|---|---|
| Emission above 3σ · faint, medium, dense | all the emission above 3σ, constant opacity |
| Surface at 3σ · green, white | one surface at 3σ |
| Surfaces at 3σ, 7σ | two surfaces |
| Surfaces at 3σ, 7σ, 15σ | three surfaces, green, blue and red |
| Surfaces every 3σ · rainbow | eight surfaces, from 3σ to 24σ |
| Surfaces at 3σ, 7σ, 15σ · Observatory | three surfaces in colours safe for colour-blind people (Okabe–Ito sky blue, yellow, vermilion), bright on the dark background (default) |
| Surfaces every 3σ · Observatory | eight surfaces along the Observatory colour map |
| Emission 3σ–25σ · Observatory, magma, viridis | continuous rendering of the emission from 3σ to 25σ, opacity and colour rising with the intensity (magma and viridis are perceptually uniform colour maps) |
| Emission and absorption at ±3σ, ±7σ, ±15σ | the Observatory surfaces of the emission and three surfaces of the absorption (negative values, e.g. HI absorbed against a radio continuum source) in reddish purple, lighter for deeper absorption |

A cube up to 1 GB is shown in 3D when it becomes active; for a larger one switch on **Shown in 3D**
([Large cubes](../large_cubes_3d.md)).

- **Box**: **Show** shows it, **Crop** draws only the part of the cube inside, **Fit** fits it to the cube.
- **Advanced**: the projection (composite, maximum or minimum intensity), the curves of the opacity and of the colour, the light
  and the interpolation. The changes follow σ. Choose the function again to undo them.

```{toctree}
:hidden:

astrovolume/contours
astrovolume/masks
```
