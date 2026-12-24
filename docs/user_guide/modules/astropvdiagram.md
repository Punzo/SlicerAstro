# AstroPVDiagram

A straight slice cannot follow a spiral arm or a tidal tail. AstroPVDiagram takes the spectra of the cube along a curve and puts
them side by side: the horizontal axis is the offset along the curve, the vertical axis is the velocity. Gas that is one
structure makes a continuous track.

![A curve along a spiral arm on the moment-0 map, and the spectra along it](../../images/scheme_path.svg)

## Draw the curve

The curve is drawn on the moment-0 map, in the panel or in the red view.

- In the panel, click to add a point, drag a point to move it, and right-click a point to remove it. The first point has a ring:
  it is the offset 0.
- **Draw in views** adds the points with clicks in the views. Click the button again, or right-click, to stop.
- **Straight** joins the points with segments, **Spline** with a smooth curve (a cardinal spline).
- **Width** is the number of pixels across the curve that are averaged. A width close to the beam lowers the noise without losing
  detail.

The diagram follows the curve: it is updated at each change. Each cube has one, `<cube>_PVDiagram`, listed with its products and
shown in the yellow view.

## How it is computed

- **Columns.** The curve is sampled every pixel. Each column is the spectrum of the cube at that point, with a bilinear
  interpolation on the sky.
- **Width.** With a width of $w$ pixels, a column is the mean of $w$ spectra, one pixel apart along the normal of the curve. Blank
  values are left out.
- **Offset.** The length along the curve is the sum of the great-circle distances between the samples (`CTYPE1 = 'OFFSET'`, in
  degrees).
- **Spectral axis.** It is the one of the cube, shown as chosen in [Inspect](../coordinates.md).
- **Header.** The positions of the points, the shape and the width are written in the header (`HISTORY`), so the diagram can be
  made again.

## Scripting

```python
logic = slicer.modules.astropvdiagram.logic()
parameters = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLAstroPVDiagramParametersNode")
parameters.SetInputVolumeNodeID(cube.GetID())
logic.PreparePath(parameters)            # moment-0 map and path
path = logic.GetPath(parameters)         # Markups open curve "PVDiagramLine"
path.AddControlPoint(...)                # RAS on the moment-0 map
parameters.SetWidth(3)
logic.UpdatePVDiagram(parameters)        # synchronous
pv = logic.GetPVDiagram(cube)
```
