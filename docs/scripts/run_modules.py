# Run modules from Python: smooth WEIN069, then the moment maps and the
# integrated spectrum of the smoothed cube. Each module has a parameters node
# (its settings) and runs with the Apply button of its panel; the long
# computations run in the background: waitForJobs() waits for them.
import os

import AstroSampleData

cube = AstroSampleData.AstroSampleDataLogic().downloadSample("WEIN069")


def runModule(name):
    """Click Apply in the panel of a module and wait for the result."""
    panel = getattr(slicer.modules, name.lower()).widgetRepresentation()
    slicer.util.findChild(panel, "ApplyButton").click()
    slicer.qSlicerAstroBackgroundRunner().waitForJobs()
    slicer.app.processEvents()


# 1. AstroSmoothing: a Gaussian filter (FWHM 3 pixels on the sky, 2 channels)
slicer.util.selectModule("AstroSmoothing")
smoothing = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLAstroSmoothingParametersNode")
smoothing.SetInputVolumeNodeID(cube.GetID())
smoothing.SetFilter(1)  # 0 box, 1 Gaussian, 2 intensity-driven gradient
smoothing.SetParameterX(3)
smoothing.SetParameterY(3)
smoothing.SetParameterZ(2)
smoothing.SetGaussianKernels()
runModule("AstroSmoothing")
smoothed = slicer.mrmlScene.GetNodeByID(smoothing.GetOutputVolumeNodeID())
print("smoothed cube:", smoothed.GetName(), "noise", smoothed.GetDisplayThreshold())

# 2. AstroMomentMaps: moments 0, 1 and 2 of the voxels above 3 sigma of the
#    smoothed cube
slicer.util.selectModule("AstroMomentMaps")
moments = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLAstroMomentMapsParametersNode")
moments.SetInputVolumeNodeID(smoothed.GetID())
moments.SetMaskActive(False)
moments.SetGenerateZero(True)
moments.SetGenerateFirst(True)
moments.SetGenerateSecond(True)
moments.SetIntensityMin(3 * smoothed.GetDisplayThreshold())
runModule("AstroMomentMaps")
for node in slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode"):
    if node.GetAttribute("SlicerAstro.DATAMODEL") in ("ZEROMOMENTMAP", "FIRSTMOMENTMAP", "SECONDMOMENTMAP"):
        print("moment map:", node.GetName(), node.GetAttribute("SlicerAstro.BUNIT"))

# 3. AstroProfiles: the integrated spectrum, as a table
slicer.util.selectModule("AstroProfiles")
profiles = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLAstroProfilesParametersNode")
profiles.SetInputVolumeNodeID(smoothed.GetID())
runModule("AstroProfiles")
for table in slicer.util.getNodesByClass("vtkMRMLTableNode"):
    print("table:", table.GetName(), table.GetNumberOfRows(), "rows")

# save a product as FITS
mom0 = next(node for node in slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode")
            if node.GetAttribute("SlicerAstro.DATAMODEL") == "ZEROMOMENTMAP")
outputPath = os.path.join(slicer.app.temporaryPath, mom0.GetName() + ".fits")
slicer.util.saveNode(mom0, outputPath)
print("saved:", outputPath)
