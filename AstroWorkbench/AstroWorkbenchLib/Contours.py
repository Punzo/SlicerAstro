"""Contours of the Workbench: the datasets whose contours are drawn over a
dataset (products of its card) and HI column density. Contours are drawn only
when the user asks (Contours section): never automatically."""

import vtk

import slicer

from . import Astro

def columnDensityFactor(volume):
    """cm^-2 per unit of a map of HI integrated intensity (0 if not one)."""
    if not Astro.isAstroVolume(volume) or Astro.dimensions(volume) != 2:
        return 0.0
    return slicer.vtkSlicerAstroVolumeLogic.GetHIColumnDensityFactor(volume)


def isHICube(volume):
    return Astro.isAstroVolume(volume) and Astro.dimensions(volume) >= 3 and "HI 21 cm" in Astro.chips(volume)


def isHIMap(volume):
    return columnDensityFactor(volume) > 0 and \
        Astro.attribute(volume, "DATAMODEL", "") in ("ZEROMOMENTMAP", "") and Astro.hasBeam(volume)


def contourSources(contours):
    """Datasets whose contours are drawn in a contours segmentation: {source
    ID: number of levels} (vtkSlicerAstroVolumeLogic.GetContourSources)."""
    sourceIDs = vtk.vtkStringArray()
    levels = vtk.vtkIntArray()
    slicer.vtkSlicerAstroVolumeLogic.GetContourSources(contours, sourceIDs, levels)
    return {sourceIDs.GetValue(index): levels.GetValue(index) for index in range(sourceIDs.GetNumberOfValues())}


# The contours of a source data drawn over a dataset: a product of its card
# ("contours:<dataset ID>:<source ID>"; node IDs have no colon)
PRODUCT_PREFIX = "contours:"


def isProductID(productID):
    return bool(productID) and productID.startswith(PRODUCT_PREFIX)


def productID(volume, sourceID):
    return f"{PRODUCT_PREFIX}{volume.GetID()}:{sourceID}"


def fromProductID(productID):
    """(dataset, its contours segmentation, source ID) of a contours product;
    (None, None, None) if they are gone."""
    if not isProductID(productID):
        return None, None, None
    volumeID, _, sourceID = productID[len(PRODUCT_PREFIX):].partition(":")
    volume = slicer.mrmlScene.GetNodeByID(volumeID)
    if volume is None or not sourceID or not volume.IsA("vtkMRMLAstroVolumeNode"):
        return None, None, None
    contours = slicer.modules.astrovolume.logic().GetContoursSegmentationForVolume(volume, False)
    if contours is None or sourceID not in contourSources(contours):
        return None, None, None
    return volume, contours, sourceID


def products(volume):
    """The contours drawn over a dataset, one product per source data:
    [(product ID, name, detail)], e.g. "HI contours · NGC2403", "4 levels"."""
    contours = slicer.modules.astrovolume.logic().GetContoursSegmentationForVolume(volume, False)
    result = []
    for sourceID, levels in contourSources(contours).items():
        source = slicer.mrmlScene.GetNodeByID(sourceID)
        if source is None:
            continue
        root = Astro.parentOf(source, Astro.astroVolumes(slicer.mrmlScene)) or source
        kind = "HI contours" if isHIMap(source) or isHICube(source) else "Contours"
        name = root.GetName() if root is not volume else "self"
        result.append((productID(volume, sourceID), f"{kind} · {name}", "1 level" if levels == 1 else f"{levels} levels"))
    return result


def removeSource(contours, sourceID):
    """The contours of one source data removed from a contours segmentation."""
    segmentation = contours.GetSegmentation() if contours is not None else None
    if segmentation is None:
        return
    tag = slicer.vtkSlicerAstroVolumeLogic.GetContoursVolumeTagName()
    for segmentID in list(segmentation.GetSegmentIDs()):
        segment = segmentation.GetSegment(segmentID)
        value = vtk.reference("")
        if segment is not None and segment.GetTag(tag, value) and str(value) == sourceID:
            segmentation.RemoveSegment(segmentID)
