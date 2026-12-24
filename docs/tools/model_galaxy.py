"""A model HI cube for the schemes of the documentation: a rotating, inclined
gas disk, observed with a Gaussian beam and noise. Everything drawn from it in
the schemes (channel maps, moment maps, spectra, masks, fluxes) is computed.
"""

import io

import numpy as np
from PIL import Image

N = 128           # pixels on a side
PIXEL = 10.       # arcsec
BEAM = 4.         # FWHM, pixels
CHANNELS = 64
WIDTH = 8.        # km/s
INCLINATION = np.radians(60.)
AXIS = np.radians(35.)   # major axis, from the x axis
VROT, RTURN = 170., 5.   # km/s, pixels
SIGMA = 10.       # velocity dispersion, km/s

MAPS = {"Observatory": ((0., 0x070A12), (0.17, 0x1B1F4A), (0.33, 0x2B3F8C), (0.5, 0x1F8FA6), (0.67, 0x7FD3C4),
                        (0.83, 0xF2B24C), (1., 0xFFF3D6)),
        "Doppler": ((0., 0x2F6BFF), (0.25, 0x4FD1E0), (0.5, 0xE8ECF4), (0.75, 0xF2B24C), (1., 0xE5672E)),
        "Ember": ((0., 0x12081F), (0.2, 0x45155E), (0.4, 0x8E2470), (0.6, 0xD24A4F), (0.8, 0xF59A3B), (1., 0xFCEFB4))}


def smooth(cube, fwhm, channels=0.):
    """Convolution with a Gaussian of unit integral: FWHM in pixels, in channels."""
    transfer = 1.
    for axis, width in ((0, channels), (1, fwhm), (2, fwhm)):
        f = np.fft.fftfreq(cube.shape[axis])
        shape = [1, 1, 1]
        shape[axis] = -1
        transfer = transfer * np.exp(-2. * (np.pi * f * width / 2.3548) ** 2).reshape(shape)
    return np.fft.ifftn(np.fft.fftn(cube) * transfer).real


def velocities():
    return (np.arange(CHANNELS) - (CHANNELS - 1) / 2.) * WIDTH


def model():
    """The signal (channel, y, x), in units of the noise of the data."""
    y, x = np.mgrid[0:N, 0:N] - (N - 1) / 2.
    along = x * np.cos(AXIS) + y * np.sin(AXIS)
    across = (-x * np.sin(AXIS) + y * np.cos(AXIS)) / np.cos(INCLINATION)
    r = np.hypot(along, across)
    arms = 1. + 0.55 * np.cos(2. * (np.arctan2(across, along) - 2.6 * np.log1p(r / 6.)))
    density = np.exp(-r / 17.) * (1. - 0.75 * np.exp(-(r / 7.) ** 2)) * arms * (r < 58.)
    field = VROT * np.tanh(r / RTURN) * np.sin(INCLINATION) * along / np.maximum(r, 1e-6)
    v = velocities()[:, None, None]
    cube = density * np.exp(-0.5 * ((v - field) / SIGMA) ** 2)
    cube = smooth(cube, BEAM)
    return cube * 22. / cube.max()


def noise(seed=2026):
    """Noise of unit standard deviation, correlated on the beam."""
    values = smooth(np.random.default_rng(seed).normal(size=(CHANNELS, N, N)), BEAM)
    return values / values.std()


def moments(cube, mask):
    v = velocities()[:, None, None]
    kept = np.where(mask, cube, 0.)
    total = kept.sum(0)
    empty = (mask.sum(0) == 0) | (total <= 0.)
    safe = np.where(empty, 1., total)
    first = (kept * v).sum(0) / safe
    second = np.sqrt(np.maximum((kept * (v - first) ** 2).sum(0) / safe, 0.))
    return [np.where(empty, np.nan, values) for values in (total * WIDTH, first, second)]


def colours(values, low, high, name="Observatory", blank=(7, 10, 18), alpha=None):
    """RGB(A) of an image (row 0 at the bottom), drawn with a colour map."""
    stops = MAPS[name]
    t = np.clip((np.nan_to_num(values, nan=low) - low) / (high - low), 0., 1.)
    t = np.round(127. * t) / 127.   # (few colours: small files)
    rgb = np.stack([np.interp(t, [s[0] for s in stops], [(s[1] >> shift) & 255 for s in stops])
                    for shift in (16, 8, 0)], -1)
    rgb[np.isnan(values)] = blank
    if alpha is not None:
        rgb = np.concatenate([rgb, 17. * np.round(15. * alpha[..., None])], -1)
    return np.clip(np.round(rgb), 0, 255).astype(np.uint8)


def png(rgb, colors=256):
    """A PNG file of an image whose row 0 is at the bottom."""
    image = Image.fromarray(rgb[::-1].copy())
    if rgb.shape[-1] == 3:
        image = image.quantize(colors, dither=Image.Dither.NONE)
    data = io.BytesIO()
    image.save(data, "PNG", optimize=True)
    return data.getvalue()
