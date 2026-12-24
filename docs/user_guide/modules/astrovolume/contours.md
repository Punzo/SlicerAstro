# Contours

Contours draw levels of one dataset over another. They are used to compare two sets of data, such as HI over an optical image,
or to compare data with a model. They are drawn in the 2D views.

## Levels

Type the levels separated by commas, e.g. `3, 7, 15`, and choose their unit:

| Unit | The levels are |
|---|---|
| **σ** | multiples of the noise of the data |
| **N_HI** | column densities in 10¹⁹ cm⁻², for a moment-0 map of HI with a beam |
| **value** | values in the unit of the data |

Levels in σ are the most useful ones: they say how significant each line is. `-3, 3, 7, 15` draws also the negative level. Noise is symmetric: where the negative contours are as many as the positive ones, the positive ones can be noise
too.

## Contours of other data

The data and the contours can have different grids. The other dataset is reprojected on the grid of the data shown (bilinear, with
[AstroReproject](../astroreproject.md)), and then the levels are computed. Both steps run in the background.

The contours of a cube over a 2D image are a channel map: the slider **Channel** chooses the channel.

## In the scene

The contours are segments, one for each level. They can be hidden, smoothed or deleted like the other segments.
