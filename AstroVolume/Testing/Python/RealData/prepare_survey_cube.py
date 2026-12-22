"""Large cube for the tests of the 3D rendering from bricks (cubes larger than
the GPU memory), of the masks and of their editing: a synthetic HI survey made
from a real cube, with many small sources and large empty spaces.

WEIN069 (SampleData-v2) is in the centre, unchanged; around it are copies of
its emission, shrunk (smaller, more distant galaxies), rotated, mirrored and
stretched in velocity and scaled in flux. The noise has the level and the
correlations of the noise of WEIN069. The cube is blank (NaN) outside a circle,
as outside the primary beam.

  python prepare_survey_cube.py WEIN069.fits <out> [nx nz sources [seed]]

Writes <out>.fits.gz (the cube, with the header of WEIN069 and the new axes),
<out>_mask.fits.gz (its mask, one number per source) and <out>.json
(dimensions, noise, the centres and the peaks of the sources). With the
default values (512 256 120 2026) and <out> = WEIN069_survey, these are the
files of the TestingData-v1 release. Larger values make cubes of any size.
Needs numpy, scipy and astropy.

Noise model, fitted to the line-free channels of WEIN069:
- spatial: white noise convolved with a Gaussian, sigma 0.76 px along x and
  1.03 px along y (correlation 0.65, 0.15 at 1, 2 px along x; 0.79, 0.38
  along y);
- spectral: Hanning smoothing (correlation 0.66, 0.16 at 1, 2 channels).
The beam is the autocorrelation of the noise: sigma 0.76 * sqrt(2) px and
1.03 * sqrt(2) px.

Mask: the voxels above 5 times the noise after a smoothing of 1.5 voxels,
grown by one voxel; groups of fewer than 30 voxels are left out. A group has
the number of the nearest source, its index in <out>.json plus one, so the
pieces of a galaxy are one source.
"""
import gzip
import json
import sys

import numpy as np
from astropy.io import fits
from scipy import ndimage

src_path, out = sys.argv[1:3]
nx, nz, nsources = (int(value) for value in sys.argv[3:6]) if len(sys.argv) > 5 else (512, 256, 120)
seed = int(sys.argv[6]) if len(sys.argv) > 6 else 2026
ny = nx
rng = np.random.default_rng(seed)
NOISE_SX, NOISE_SY = 0.76, 1.03
BEAM_SX, BEAM_SY = NOISE_SX * np.sqrt(2), NOISE_SY * np.sqrt(2)

with fits.open(src_path) as hdul:
    header = hdul[0].header.copy()
    wein = np.squeeze(hdul[0].data).astype(np.float32)
wz, wy, wx = wein.shape


def rms(a):
    a = a[np.isfinite(a)]
    return float(np.sqrt(np.mean((a - a.mean()) ** 2)))


sigma = 0.5 * (rms(wein[2:4]) + rms(wein[wz - 4:wz - 2]))

# Emission template: voxels of the smoothed cube above 3 sigma (of the
# smoothed noise), the components of more than 200 voxels, dilated by 2.
smooth = ndimage.gaussian_filter(wein, (1.5, 1.5, 1.5))
smooth_sigma = 0.5 * (rms(smooth[2:4]) + rms(smooth[wz - 4:wz - 2]))
labels, count = ndimage.label(smooth > 3 * smooth_sigma)
sizes = ndimage.sum(np.ones_like(labels), labels, range(1, count + 1))
mask = np.isin(labels, 1 + np.flatnonzero(sizes > 200))
mask = ndimage.binary_dilation(mask, iterations=2)
template = np.where(mask, wein, 0.0).astype(np.float32)
zz, yy, xx = np.nonzero(mask)
template = template[zz.min():zz.max() + 1, yy.min():yy.max() + 1, xx.min():xx.max() + 1]
template_peak = float(template.max())
print(f"WEIN069 {wx}x{wy}x{wz}, noise {sigma * 1e3:.3f} mJy/beam, template {template.shape[::-1]} "
      f"({mask.sum()} voxels), peak {template_peak / sigma:.1f} sigma")


def copy_of_template(scale, stretch, angle, mirror, peak):
    """The template shrunk by `scale` on the sky (anti-aliased, then
    convolved with the beam again), rotated by `angle`, stretched by
    `stretch` in velocity (mirrored if `mirror`), with the given peak."""
    t = template
    # anti-aliasing before the shrink
    t = ndimage.gaussian_filter(t, (0.0, 0.5 / scale, 0.5 / scale))
    tz, ty, tx = t.shape
    oz = max(int(np.ceil(tz * stretch)), 1)
    oyx = int(np.ceil(np.hypot(tx, ty) * scale)) + 8
    c_in = np.array([(tz - 1) / 2, (ty - 1) / 2, (tx - 1) / 2])
    c_out = np.array([(oz - 1) / 2, (oyx - 1) / 2, (oyx - 1) / 2])
    ca, sa = np.cos(angle), np.sin(angle)
    # output (z, y, x) -> input (z, y, x)
    matrix = np.array([[(-1.0 if mirror else 1.0) / stretch, 0, 0],
                       [0, ca / scale, -sa / scale],
                       [0, sa / scale, ca / scale]])
    offset = c_in - matrix @ c_out
    o = ndimage.affine_transform(t, matrix, offset, output_shape=(oz, oyx, oyx), order=1)
    o = ndimage.gaussian_filter(o, (0.0, BEAM_SY, BEAM_SX))
    m = o.max()
    return o * (peak / m) if m > 0 else o


# Noise: white, Gaussian on the sky, Hanning in velocity; normalised to
# WEIN069's noise.
ky = np.fft.fftfreq(ny)[:, None]
kx = np.fft.rfftfreq(nx)[None, :]
sky_ft = np.exp(-2 * np.pi ** 2 * ((NOISE_SX * kx) ** 2 + (NOISE_SY * ky) ** 2))
white = np.empty((nz + 2, ny, nx), np.float32)
for k in range(nz + 2):
    white[k] = np.fft.irfft2(np.fft.rfft2(rng.normal(0.0, 1.0, (ny, nx))) * sky_ft, s=(ny, nx))
cube = 0.25 * white[:-2] + 0.5 * white[1:-1] + 0.25 * white[2:]
del white
cube *= sigma / cube[: min(nz, 16)].std()

# Sources: away from WEIN069 (centre) and from the blank edge, not on top
# of each other.
yc, xc, zc = ny // 2, nx // 2, nz // 2
centre_box = (zc - wz // 2, yc - wy // 2, xc - wx // 2)
placed = []
sources = []
attempts = 0
while len(sources) < nsources and attempts < 100 * nsources:
    attempts += 1
    scale = float(np.exp(rng.uniform(np.log(0.2), np.log(0.7))))
    stretch = float(rng.uniform(0.5, 1.4))
    angle = float(rng.uniform(0, 2 * np.pi))
    mirror = bool(rng.integers(2))
    peak_sigma = float(np.exp(rng.uniform(np.log(4.0), np.log(25.0))))
    x, y = rng.uniform(0.0, 1.0, 2) * [nx, ny]
    z = rng.uniform(0.1, 0.9) * nz
    if np.hypot(x - xc, y - yc) > 0.45 * nx:
        continue
    if abs(x - xc) < 0.6 * wx and abs(y - yc) < 0.6 * wy:
        continue
    if any(np.hypot(x - px, y - py) < 25 and abs(z - pz) < 40 for px, py, pz in placed):
        continue
    o = copy_of_template(scale, stretch, angle, mirror, peak_sigma * sigma)
    oz, oy, ox = o.shape
    z0, y0, x0 = int(z) - oz // 2, int(y) - oy // 2, int(x) - ox // 2
    if z0 < 4 or z0 + oz > nz - 4 or y0 < 0 or y0 + oy > ny or x0 < 0 or x0 + ox > nx:
        continue
    cube[z0:z0 + oz, y0:y0 + oy, x0:x0 + ox] += o
    placed.append((x, y, z))
    sources.append(dict(x=x0 + ox / 2, y=y0 + oy / 2, z=z0 + oz / 2, peak_sigma=peak_sigma, scale=scale,
                        stretch=stretch))

# WEIN069 itself in the centre
cube[centre_box[0]:centre_box[0] + wz, centre_box[1]:centre_box[1] + wy, centre_box[2]:centre_box[2] + wx] = wein
sources.append(dict(x=xc, y=yc, z=zc, peak_sigma=float(wein.max() / sigma), scale=1.0, stretch=1.0, name="WEIN069"))

# Blank outside the primary beam
gy, gx = np.mgrid[0:ny, 0:nx]
cube[:, np.hypot(gx - nx / 2, gy - ny / 2) > 0.5 * nx] = np.nan

noise = 0.5 * (rms(cube[2:4]) + rms(cube[nz - 4:nz - 2]))
header["NAXIS1"], header["NAXIS2"], header["NAXIS3"] = nx, ny, nz
header["CRPIX1"] = header["CRPIX1"] + (xc - wx // 2)
header["CRPIX2"] = header["CRPIX2"] + (yc - wy // 2)
header["CRPIX3"] = header["CRPIX3"] + (zc - wz // 2)
for key in ("BLANK", "DATAMIN", "DATAMAX"):
    header.remove(key, ignore_missing=True, remove_all=True)
header["DATAMIN"] = float(np.nanmin(cube))
header["DATAMAX"] = float(np.nanmax(cube))
header["HISTORY"] = "Synthetic survey cube for tests: WEIN069 in the centre,"
header["HISTORY"] = "copies of its emission around it, synthetic noise"


def write(data, name):
    """Compressed FITS file; no name or date in the gzip header, so the same
    data give the same file."""
    with open(name, "wb") as raw, gzip.GzipFile("", "wb", 6, raw, mtime=0) as stream:
        fits.PrimaryHDU(data, header).writeto(stream)


write(cube, out + ".fits.gz")

# Mask
blank = np.isnan(cube)
smooth = ndimage.gaussian_filter(np.where(blank, 0.0, cube).astype(np.float32), 1.5)
detected = ndimage.binary_dilation(smooth > 5.0 * rms(smooth[2:4][~blank[2:4]])) & ~blank
labels, count = ndimage.label(detected, np.ones((3, 3, 3)))
sizes = np.bincount(labels.ravel())
numbers = np.zeros(count + 1, np.int16)
kept = 1 + np.flatnonzero(sizes[1:] >= 30)
centres = np.array([[source["z"], source["y"], source["x"]] for source in sources])
for group, position in zip(kept, ndimage.center_of_mass(detected, labels, kept)):
    numbers[group] = 1 + np.argmin(((centres - position) ** 2).sum(axis=1))
mask = numbers[labels]
for key in ("BUNIT", "DATAMIN", "DATAMAX"):
    header.remove(key, ignore_missing=True)
write(mask, out + "_mask.fits.gz")
print(f"mask: {len(np.unique(numbers[kept]))} sources of {len(sources)}, {np.count_nonzero(mask)} voxels")
meta = dict(nx=nx, ny=ny, nz=nz, noise=noise, datamin=float(np.nanmin(cube)), datamax=float(np.nanmax(cube)),
            sources=sources)
json.dump(meta, open(out + ".json", "w"), indent=1)
print(f"{nx}x{ny}x{nz}: noise {noise * 1e3:.3f} mJy/beam ({noise / sigma:.3f} of WEIN069's), "
      f"{len(sources) - 1} copies, NaN {np.isnan(cube).mean() * 100:.1f}%, "
      f"voxels > 3 sigma {np.nanmean(cube > 3 * noise) * 100:.2f}%")
