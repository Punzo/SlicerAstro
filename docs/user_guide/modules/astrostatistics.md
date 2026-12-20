# AstroStatistics

Statistics of the voxels in a region of interest (ROI) or in the segments of
a mask: number of pixels, minimum, maximum, mean, standard deviation, median,
sum and total flux. The results are a table (copy and paste to a spreadsheet).

The total flux (Jy) is the sum of the intensities times the pixel area divided
by the beam area (pi / (4 ln 2) BMAJ BMIN), converted to Jy from the unit of the
data (mJy/beam, uJy/beam, Jy beam-1...); for data in Jy/pixel it is their sum,
for data per solid angle (MJy/sr, Jy/arcsec²) their sum times the solid angle
of a pixel. The pixel area is |CDELT1 CDELT2 det(PC)|. It needs data per beam
with a beam in the FITS header (or per pixel, or per solid angle):
otherwise its check box is disabled (e.g. WEIN069, whose header has BMAJ = -1).

