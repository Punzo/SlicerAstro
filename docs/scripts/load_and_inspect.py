# Load a data cube and read its voxels, units, noise and world coordinates.
import numpy as np
from astropy.io import fits
from astropy.wcs import WCS
from vtk.util.numpy_support import vtk_to_numpy

import AstroSampleData

# the WEIN069 sample (downloaded once, then cached); a file of your own:
# cube = slicer.util.loadNodeFromFile("/path/to/cube.fits", "AstroVolumeFile")
cube = AstroSampleData.AstroSampleDataLogic().downloadSample("WEIN069")

# the voxels as a numpy array, indexed [channel, y, x] (a view of the voxels
# of the volume, not a copy)
dims = cube.GetImageData().GetDimensions()
data = vtk_to_numpy(cube.GetImageData().GetPointData().GetScalars()).reshape(dims[2], dims[1], dims[0])
print("shape (channels, y, x):", data.shape)
print("unit:", cube.GetAttribute("SlicerAstro.BUNIT"))
print("noise (sigma):", cube.GetDisplayThreshold())
print("peak:", np.nanmax(data))

# the FITS header is kept in the attributes "SlicerAstro.<KEYWORD>": an
# astropy WCS of the cube from them
header = fits.Header()
for name in cube.GetAttributeNames():
    keyword = name[len("SlicerAstro."):]
    if name.startswith("SlicerAstro.") and keyword.isupper() and len(keyword) <= 8:
        value = cube.GetAttribute(name)
        try:
            value = float(value) if any(c in value for c in ".eE") else int(value)
        except ValueError:
            pass
        header[keyword] = value
wcs = WCS(header)
channel, y, x = np.unravel_index(np.nanargmax(data), data.shape)
print("peak at (x, y, channel):", (x, y, channel), "->", wcs.pixel_to_world(x, y, channel))
