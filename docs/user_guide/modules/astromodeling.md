# AstroModeling

A cube shows where the gas is on the sky and how fast it moves along the line of sight. It does not show the geometry of the
disk, nor its rotation. AstroModeling finds them with a tilted-ring model, fitted by
[3DBarolo](https://bbarolo.readthedocs.io) (Di Teodoro & Fraternali 2015).

![The rings, the cube computed from them, the data and the difference](../../images/scheme_rings.svg)

3DBarolo compares the model with the **cube**, not with the velocity field. The model has the beam of the data, so *beam
smearing* is included. What the model assumes, and where it stops being unique, is in
[From voxels to physics](../../concepts/products.md#models-of-the-rotation).

## From the data to the rotation curve

1. **Galaxy.** Choose which emission is modelled: **Find source** takes the largest source that 3DBarolo finds, **Mask** takes a
   segment of the mask.
2. **Estimate.** 3DBarolo proposes the centre, the systemic velocity, the inclination, the position angle and the rings. Check
   them: a fit that starts far from the solution can stop at a wrong one.
3. **Free parameters.** Mark with **free** what is fitted. The rotation velocity and the inclination are partly degenerate: if the
   inclination is known, for example from an optical image, keep it fixed.
4. **Fit.** It runs in the background and can be cancelled. **Create model** makes the cube of the parameters as they are, without
   a fit.
5. **Compare.** Before you use the rotation curve, put the contours of the model over the data, channel by channel, and look at the
   emission outside the model.

Tutorial: [Kinematics](../../tutorials/kinematics.md#a-tilted-ring-model-with-3dbarolo).

## Parameters

| | |
|---|---|
| **Beam** | from the header. If there is none it is estimated from the noise and highlighted: check it |
| **Rings** | number and width, in arcsec. Rings narrower than the beam are not independent |
| **Geometry** | centre, inclination, position angle, scale height |
| **Kinematics** | systemic velocity (optical), rotation velocity, dispersion |
| **Advanced** | the other parameters of 3DBarolo: radial and vertical motions, normalisation, weights, side, errors, second stage, asymmetric drift, source search |

In **Automatic** mode 3DBarolo estimates the starting values; in **Manual** mode it uses those of the panel.

## Results

- **Rings**: a plot of each parameter against the radius, and a table. The table can be edited or pasted, and saved as CSV;
  **Calculate model** makes the cube of the edited rings.
- **PV slices**: the yellow view is along the major axis and the green view along the minor axis, through the centre of the
  rings. The points are the velocities of the model.
- **Display**: contours of the data and of the model in 2D, the model in 3D.
- **Cube**: the model, `<cube>_model_N`. A new fit replaces it. The
  output of 3DBarolo is in the *3DBarolo log*.

## Licence

3DBarolo and FFTW have the GPL-2 licence, the rest of SlicerAstro the BSD 3-Clause ([Licence](../../about/license.md)). The
extension of 3D Slicer asks once to accept the GPL-2 before the first model; SlicerAstroApp does not ask.

## Scripting

```python
logic = slicer.modules.astromodeling.logic()
parameters = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLAstroModelingParametersNode")
parameters.SetInputVolumeNodeID(cube.GetID())
parameters.SetMode("Manual")
parameters.SetNumberOfRings(6)
parameters.SetRadSep(120.)
# ... initial values and free parameters
logic.StartOperation(parameters, parameters.FIT, True)   # synchronous
print(logic.GetLastOperationResult(), logic.GetLastError())
logic.ShowResults(parameters, True)                       # views
chart = logic.UpdateRingPlot(parameters, "VRot")
```
