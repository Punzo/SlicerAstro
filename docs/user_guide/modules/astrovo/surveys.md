# Surveys of the CDS

The CDS in Strasbourg serves whole surveys, cubes and images, cut into tiles ([HiPS](https://aladin.cds.unistra.fr/hips/)). A
survey has no file to download: **Cutout** makes a FITS file of the region that you need. The surveys that cover the circle
searched are listed with the other [results](../astrovo.md#results), as the archive *CDS*.

## Cubes

The survey cubes ([HiPS3D](https://aladin.cds.unistra.fr/hips/), the cubes of HiPS 2.0, an
IVOA working draft) are HI4PI, GALFA-HI, CGPS, DHIGLS, WALLABY (pilot), MUSE,
MaNGA, PHANGS-ALMA, SEDIGISM and more. The *CDS* archive lists the ones with
data in the circle searched and in its spectral range (from the coverage of
each survey, kept in the VO folder until the survey changes). Their picture
is the peak of a few channels of the survey at the position, from its
tiles.

**Cutout** takes a circle on the sky and a spectral range (without one, the
whole range of the survey). The file has the pixels of the survey on a TAN
grid centred on the position, and its channels on a frequency axis, or on a
wavelength axis for the optical and infrared surveys. A cutout of a large region or a long
spectral range uses coarser tiles (half the pixels on the sky and on the
spectral axis at each step) to stay within 2 GB. The surveys do not give the
unit of their values (e.g. K for the HI surveys).

## Images

Searches of images list the survey images that Aladin shows: DSS2, SDSS, Pan-STARRS,
DESI Legacy Surveys, SkyMapper, GALEX, 2MASS, WISE, NVSS, VLASS, SUMSS,
WENSS, TGSS, VLSSr, the SKA precursors and pathfinders (ASKAP RACS, MeerKAT
Galactic Centre, MWA GLEAM, LOFAR LoTSS DR3), the HI4PI column density and
the ROSAT all-sky survey, those that cover the circle searched. (Their
cubes: the ASKAP cubes, e.g. WALLABY, come from CASDA; the Apertif HI cubes
from ASTRON.) **Cutout** downloads a FITS image of the
region, at the pixel of the survey (at most 2048 pixels a side), cut by the
[hips2fits](https://alasky.cds.unistra.fr/hips-image-services/hips2fits)
service of the CDS.
