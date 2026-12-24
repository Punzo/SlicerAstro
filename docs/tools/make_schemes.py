"""The schemes of the concepts and of the user guide, with the look of the
diagrams (make_diagrams.py). The pictures in them are computed from a model
galaxy (model_galaxy.py). Needs numpy, pillow, fonttools and brotli:

    python3 docs/tools/make_schemes.py [name ...]

writes docs/images/scheme_*.svg.
"""

import functools
import sys

import numpy as np

import model_galaxy as galaxy
from make_diagrams import Diagram, KINDS, TOKENS

LEVELS = ((3., 0.30, 0x56B4E9), (7., 0.45, 0xF0E442), (15., 0.9, 0xD55E00))  # Surfaces at 3, 7, 15 sigma


def scheme(name, title, icon, height, description, legend=()):
    return Diagram(name, title, icon, 960, height, description, legend, group="scheme")


@functools.lru_cache(None)
def data():
    signal = galaxy.model()
    return signal, signal + galaxy.noise()


@functools.lru_cache(None)
def smoothedMask():
    """3 sigma in the data smoothed to twice the beam and 4 channels: the largest connected region."""
    signal, cube = data()
    fwhm = galaxy.BEAM * np.sqrt(3.)
    smoothed = galaxy.smooth(cube, fwhm, 4.)
    selected = smoothed > 3. * galaxy.smooth(cube - signal, fwhm, 4.).std()
    region = np.zeros_like(selected)
    region[np.unravel_index(np.argmax(smoothed), smoothed.shape)] = True
    while True:
        grown = region.copy()
        for axis in range(3):
            grown |= np.roll(region, 1, axis) | np.roll(region, -1, axis)
        grown &= selected
        if (grown == region).all():
            return region
        region = grown


def frame(d, x, y, w, h, color="line-strong", width=1.):
    d.parts.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" fill="none" stroke="{TOKENS.get(color, color)}" '
                   f'stroke-width="{width}"/>')


def path(d, points, color, width=1.8, close=False, fill="none", opacity=1., dash=None):
    d.parts.append('<path d="M' + "L".join(f"{x:.1f} {y:.1f}" for x, y in points) + ("z" if close else "")
                   + f'" fill="{TOKENS.get(fill, fill)}" stroke="{TOKENS.get(color, color)}" stroke-width="{width}" '
                   f'stroke-linejoin="round" stroke-linecap="round"' + (f' fill-opacity="{opacity}"' if fill != "none" else "")
                   + (f' stroke-dasharray="{dash}"' if dash else "") + "/>")


def outline(d, mask, x, y, size, color, width=1.4):
    """The border of a mask (row 0 at the bottom) drawn along its pixels."""
    n, scale = mask.shape[0], size / mask.shape[0]
    padded = np.pad(mask, 1)
    segments = []
    for j, i in zip(*np.nonzero(padded[1:, :] != padded[:-1, :])):
        segments.append(f"M{x + (i - 1) * scale:.1f} {y + size - j * scale:.1f}h{scale:.2f}")
    for j, i in zip(*np.nonzero(padded[:, 1:] != padded[:, :-1])):
        segments.append(f"M{x + i * scale:.1f} {y + size - (j - 1) * scale:.1f}v{-scale:.2f}")
    d.parts.append(f'<path d="{"".join(segments)}" fill="none" stroke="{TOKENS.get(color, color)}" stroke-width="{width}" '
                   'stroke-linecap="square"/>')


def curve(d, x, y, w, h, values, color="data", low=None, high=None, fill=0.12):
    """A spectrum in a rectangle."""
    low = min(values) if low is None else low
    high = max(values) if high is None else high
    points = [(x + w * k / (len(values) - 1), y + h - h * (v - low) / (high - low)) for k, v in enumerate(values)]
    base = y + h - h * (0. - low) / (high - low)
    path(d, points + [(x + w, base), (x, base)], "none", 0, True, color, fill)
    path(d, points, color)
    return points


#
# concepts
#

def cube():
    signal, cube = data()
    d = scheme("cube", "A data cube and its cuts", "cube3d", 540,
               "A stack of channel maps, with right ascension, declination and velocity as axes; one channel is a map of the sky, "
               "a cut along the velocity axis is a position-velocity slice, and the sum over the source is its spectrum")
    size, dx, dy = 236., 34., 19.
    channels = [15, 20, 25, 30, 34, 39, 44, 49]
    left, bottom = 62., 486.
    for k in reversed(range(len(channels))):
        x, y = left + dx * k, bottom - size - dy * k
        image = np.clip(cube[channels[k]], -3., 18.)
        alpha = np.clip((cube[channels[k]] - 1.5) / 6., 0.12, 1.)
        d.parts.append(f'<rect x="{x}" y="{y}" width="{size}" height="{size}" fill="{TOKENS["view"]}" fill-opacity="0.35"/>')
        d.image(x, y, size, size, galaxy.png(galaxy.colours(image, -3., 18., alpha=alpha)))
        frame(d, x, y, size, size, "accent" if k == 2 else "line-strong", 2. if k == 2 else 1.)
        # the line of the position-velocity slice
        path(d, [(x, y + size / 2), (x + size, y + size / 2)], "data", 1.6)
    last = len(channels) - 1
    path(d, [(left, bottom - size / 2), (left + size, bottom - size / 2), (left + size + dx * last, bottom - size / 2 - dy * last),
             (left + dx * last, bottom - size / 2 - dy * last)], "data", 1.2, True, "data", 0.10)
    d.line([(left + size, bottom + 14), (left, bottom + 14)], "base")
    d.text(left + size / 2, bottom + 34, "right ascension", 15, color="muted", anchor="middle")
    d.line([(left - 14, bottom), (left - 14, bottom - size)], "base")
    d.parts.append(f'<g transform="translate({left - 24} {bottom - size / 2}) rotate(-90)">')
    d.text(0, 0, "declination", 15, color="muted", anchor="middle")
    d.parts.append("</g>")
    x0, y0 = left + size + 14, bottom + 8
    d.parts.append(f'<path d="M{x0} {y0}L{x0 + dx * last} {y0 - dy * last}" stroke="{KINDS["base"]}" stroke-width="1.8" '
                   'marker-end="url(#arrow-base)"/>')
    d.parts.append(f'<g transform="translate({x0 + dx * last / 2 + 9} {y0 - dy * last / 2 + 13}) rotate({-np.degrees(np.arctan2(dy, dx)):.1f})">')
    d.text(0, 0, "velocity (channels)", 15, color="muted", anchor="middle")
    d.parts.append("</g>")

    side, px = 132, 596
    rows = [(84, "accent", "Channel map", ("the sky at one velocity:", "one channel of the cube")),
            (232, "data", "Position-velocity slice", ("one line on the sky,", "at all the velocities")),
            (380, "ok", "Spectrum", ("the sum over the source", "in each channel"))]
    for y, color, title, lines in rows:
        d.text(px + side + 18, y + 40, title, 17, "bold", color)
        for n, line in enumerate(lines):
            d.text(px + side + 18, y + 64 + 20 * n, line, 14.5, color="muted", fit=960 - px - side - 26)
    d.image(px, 84, side, side, galaxy.png(galaxy.colours(cube[channels[2]], -3., 18.)))
    frame(d, px, 84, side, side, "accent", 1.6)
    d.image(px, 232, side, side, galaxy.png(galaxy.colours(cube[:, galaxy.N // 2, :], -3., 18.)))
    frame(d, px, 232, side, side, "data", 1.6)
    d.box(px, 380, side, side, radius=0, fill="view")
    spectrum = np.where(smoothedMask().any(0), cube, 0.).sum((1, 2))
    curve(d, px + 6, 392, side - 12, side - 30, spectrum, "ok", spectrum.min(), spectrum.max())
    frame(d, px, 380, side, side, "ok", 1.6)
    return d


def mask():
    signal, cube = data()
    d = scheme("mask", "Which voxels belong to the galaxy?", "tabMask", 660,
               "The same channel and the same moment-0 map with three selections: all the voxels, the voxels above 3 sigma, and a mask "
               "made on smoothed data. The mask keeps the faint outer disk and leaves the noise out")
    channel, size = 22, 220
    everything = np.ones_like(cube, bool)
    clip, region = cube > 3., smoothedMask()
    columns = [("All the voxels", everything, None, "the noise of every channel adds up"),
               ("Above 3σ", clip, "warn", "the faint disk is lost, noise peaks stay"),
               ("Mask from smoothed data", region, "ok", "the faint disk is kept, noise is left out")]
    top = np.nanmax(galaxy.moments(cube, region)[0])
    d.parts.append(f'<g transform="translate(30 {112 + size / 2}) rotate(-90)">')
    d.text(0, 0, "one channel", 15, color="muted", anchor="middle")
    d.parts.append(f'</g><g transform="translate(30 {112 + size * 1.5 + 12}) rotate(-90)">')
    d.text(0, 0, "moment-0 map", 15, color="muted", anchor="middle")
    d.parts.append("</g>")
    for k, (title, selection, color, note) in enumerate(columns):
        x = 50 + k * 304
        d.text(x, 98, title, 17, "bold", color or "text")
        d.image(x, 112, size, size, galaxy.png(galaxy.colours(cube[channel], -3., 12.)))
        if color:
            outline(d, selection[channel], x, 112, size, color)
        frame(d, x, 112, size, size)
        d.image(x, 112 + size + 12, size, size, galaxy.png(galaxy.colours(galaxy.moments(cube, selection)[0], -0.12 * top, 0.55 * top)))
        frame(d, x, 112 + size + 12, size, size)
        kept = 100. * signal[selection].sum() / signal.sum()
        d.text(x, 592, f"{kept:.0f}% of the signal", 17, "bold")
        d.text(x, 614, f"in {selection.sum() / 1e3:,.0f} thousand voxels", 14.5, color="muted")
        d.text(x, 636, note, 14.5, color="muted", fit=296)
    return d


def products():
    signal, cube = data()
    region = smoothedMask()
    zero, first, second = galaxy.moments(cube, region)
    v = galaxy.velocities()
    d = scheme("products", "From the cube to the physical quantities", "module-moment-maps", 640,
               "The moment-0, moment-1 and moment-2 maps, the integrated spectrum with its widths and the position-velocity slice along "
               "the major axis, computed from the voxels of the mask")
    size = 196
    crop = slice(14, 114)

    def picture(x, y, png, title, formula, meaning):
        d.image(x, y, size, size, png)
        frame(d, x, y, size, size)
        d.text(x, y + size + 24, title, 16, "bold")
        d.text(x, y + size + 45, formula, 14.5, "mono", "data", fit=290)
        d.text(x, y + size + 65, meaning, 14.5, color="muted", fit=290)

    def bar(x, y, name, low, high):
        ramp = np.repeat(np.linspace(0., 1., 64)[:, None], 2, 1)
        d.image(x + size + 12, y, 12, size, galaxy.png(galaxy.colours(ramp, 0., 1., name)))
        d.text(x + size + 30, y + 12, high, 13.5, color="muted")
        d.text(x + size + 30, y + size, low, 13.5, color="muted")

    y = 84
    peak = np.nanmax(zero)
    picture(24, y, galaxy.png(galaxy.colours(zero[crop, crop], 0., 0.8 * peak)), "Moment 0: how much gas", "Σ I Δv", "integrated intensity")
    bar(24, y, "Observatory", "0", "max")
    picture(336, y, galaxy.png(galaxy.colours(first[crop, crop], -160., 160., "Doppler")), "Moment 1: how it moves", "Σ I v / Σ I",
            "velocity field")
    bar(336, y, "Doppler", "−160", "+160")
    d.text(336 + size + 30, y + size / 2 + 4, "km/s", 13.5, color="muted")
    picture(648, y, galaxy.png(galaxy.colours(second[crop, crop], 0., 45., "Ember")), "Moment 2: how it spreads",
            "√(Σ I (v − M1)² / Σ I)", "velocity dispersion")
    bar(648, y, "Ember", "0", "45")
    d.text(648 + size + 30, y + size / 2 + 4, "km/s", 13.5, color="muted")

    # the spectrum, with W50 and W20
    y, w = 392, 420
    spectrum = np.where(region.any(0), cube, 0.).sum((1, 2))
    low, high = min(spectrum.min(), 0.), spectrum.max()
    d.box(24, y, w, 150, radius=0, fill="view")
    x0, y0, width, height = 34, y + 14, w - 74, 122

    def crossing(level):
        above = np.nonzero(spectrum >= level * high)[0]
        a, b = above[0], above[-1]
        first = a - (spectrum[a] - level * high) / (spectrum[a] - spectrum[a - 1])
        last = b + (spectrum[b] - level * high) / (spectrum[b] - spectrum[b + 1])
        return first, last

    def at(channel):
        return x0 + width * channel / (len(spectrum) - 1)

    def level(value):
        return y0 + height - height * (value - low) / (high - low)

    a, b = crossing(0.5)
    d.parts.append(f'<rect x="{at(a):.1f}" y="{y + 1}" width="{at(b) - at(a):.1f}" height="148" fill="{TOKENS["accent"]}" fill-opacity="0.12"/>')
    curve(d, x0, y0, width, height, spectrum, "data", low, high)
    middle = at((a + b) / 2)
    path(d, [(middle, y + 1), (middle, y + 149)], "accent", 1.4, dash="4 4")
    for value, name in ((0.5, "W50"), (0.2, "W20")):
        first_, last_ = crossing(value)
        path(d, [(at(first_), level(value * high)), (at(last_), level(value * high))], "accent" if value == 0.5 else "text", 1.4,
             dash=None if value == 0.5 else "3 4")
        d.text(at(last_) + 8, level(value * high) + 5, f"{name} {abs(last_ - first_) * galaxy.WIDTH:.0f} km/s", 13.5,
               color="accent" if value == 0.5 else "text")
    frame(d, 24, y, w, 150)
    d.text(24, y + 174, "Integrated spectrum", 16, "bold")
    d.text(24, y + 195, "Σ over the source, in each channel", 14.5, "mono", "data")
    d.text(24, y + 215, "flux, line widths, systemic velocity (middle of W50)", 14.5, color="muted", fit=430)

    # the position-velocity slice along the major axis
    t = np.arange(-56., 56.5, 0.5)
    px, py = (galaxy.N - 1) / 2. + t * np.cos(galaxy.AXIS), (galaxy.N - 1) / 2. + t * np.sin(galaxy.AXIS)
    i, j = px.astype(int), py.astype(int)
    fx, fy = px - i, py - j
    pv = (cube[:, j, i] * (1 - fx) * (1 - fy) + cube[:, j, i + 1] * fx * (1 - fy) + cube[:, j + 1, i] * (1 - fx) * fy
          + cube[:, j + 1, i + 1] * fx * fy)[4:60]
    d.image(490, y, 446, 150, galaxy.png(galaxy.colours(pv, -3., 16.)))
    rotation = galaxy.VROT * np.sin(galaxy.INCLINATION) * np.tanh(np.abs(t) / galaxy.RTURN) * np.sign(t)
    points = [(490 + 446 * k / (len(t) - 1), y + 150 - 150 * ((value - v[4]) / galaxy.WIDTH + 0.5) / 56) for k, value in enumerate(rotation)]
    path(d, points, "text", 1.6, dash="2 5")
    frame(d, 490, y, 446, 150)
    d.text(490, y + 174, "Position-velocity slice, major axis", 16, "bold")
    d.text(490, y + 195, "v = Vrot(r) sin i", 14.5, "mono", "data")
    d.text(490, y + 215, "the rotation curve (dotted), projected by sin i", 14.5, color="muted", fit=440)
    return d


@functools.lru_cache(None)
def rays(size=230, steps=230):
    """Samples of the cube along parallel rays (depth, y, x), seen from a side, and their gradient."""
    signal, cube = data()
    volume = galaxy.smooth(cube, 0.01)
    yaw, pitch = np.radians(52.), np.radians(24.)
    right = np.array([np.cos(yaw), 0., np.sin(yaw)])
    forward = np.array([-np.sin(yaw) * np.cos(pitch), -np.sin(pitch), np.cos(yaw) * np.cos(pitch)])
    up = np.cross(forward, right)
    s = np.linspace(-1., 1., size)
    depth = np.linspace(-1.1, 1.1, steps)
    gx, gy = np.meshgrid(s * 62., s * 62.)
    samples = np.zeros((steps, size, size), np.float32)
    shape = np.array(volume.shape[::-1])
    stretch = np.array([1., 1., 62. / 31.])   # the velocity axis as long as the sky axes
    for k, t in enumerate(depth):
        points = [(gx * right[a] + gy * up[a] + t * 66. * forward[a]) / stretch[a] + (shape[a] - 1) / 2. for a in range(3)]
        inside = np.ones_like(gx, bool)
        for a in range(3):
            inside &= (points[a] >= 0) & (points[a] < shape[a] - 1)
        q = [np.where(inside, p, 0.) for p in points]
        i, j, l = [p.astype(int) for p in q]
        fx, fy, fz = q[0] - i, q[1] - j, q[2] - l
        value = 0.
        for c in (0, 1):
            for b in (0, 1):
                for a in (0, 1):
                    value = value + volume[l + c, j + b, i + a] * (fx if a else 1 - fx) * (fy if b else 1 - fy) * (fz if c else 1 - fz)
        samples[k] = np.where(inside, value, -9.)
    return samples


def opacity(values, mode="surfaces"):
    """The opacity functions of the application: "Surfaces at 3, 7, 15 sigma" (SetPresetShells, with the interpolation
    of vtkPiecewiseFunction, midpoint 0.5 and sharpness 0.2) and "Emission 3-25 sigma" (SetPresetEmission)."""
    if mode == "emission":
        t = np.arange(9) / 8.
        return np.interp(values, np.r_[2.55, 3. * (25. / 3.) ** t], np.r_[0., 0.04 + 0.66 * t ** 1.3])
    result = np.zeros_like(values)
    for level, top, _ in LEVELS:
        half = 0.2 * level if level < 10. else 0.5
        s = np.clip(1. - np.abs(values - level) / half, 0., 1.)
        s = np.where(s < 0.5, 0.5 * (2. * s) ** 3, 1. - 0.5 * (2. * (1. - s)) ** 3)
        result += top * (s * s * (3. - 2. * s) + 0.8 * (2. * s ** 3 - 3. * s ** 2 + s))
    return np.clip(result, 0., 1.)


def composite(mode, fine=4):
    samples = rays()
    if mode == "maximum":
        return galaxy.colours(samples.max(0), 1.5, 18.)
    if mode == "surfaces":
        stops = [(level, rgb) for level, _, rgb in LEVELS]
    else:
        stops = [(3. * (25. / 3.) ** t, rgb) for t, rgb in
                 ((0., 0x2B3F8C), (0.25, 0x1F8FA6), (0.5, 0x7FD3C4), (0.75, 0xF2B24C), (1., 0xFFF3D6))]
    inside = samples > -8.
    values = np.where(inside, samples, 0.)
    gz, gy, gx = np.gradient(values)
    light = np.abs(-0.45 * gx + 0.55 * gy + 0.7 * gz) / (np.sqrt(gx ** 2 + gy ** 2 + gz ** 2) + 1e-6)
    light = 0.3 + 0.7 * light + 0.2 * light ** 10   # ambient, diffuse, specular: the defaults of the 3D views
    color = np.zeros(samples.shape[1:] + (3,))
    through = np.ones(samples.shape[1:])
    step = 2.2 * 66. / len(samples) / fine   # voxels: the opacity is per voxel
    for k in range(1, len(samples)):
        for part in range(fine):
            sample = values[k - 1] + (values[k] - values[k - 1]) * part / fine
            alpha = 1. - (1. - np.minimum(opacity(sample, mode), 0.999)) ** step
            alpha = np.where(inside[k] & inside[k - 1], alpha, 0.)
            for c, shift in enumerate((16, 8, 0)):
                channel = np.interp(sample, [s[0] for s in stops], [(s[1] >> shift) & 255 for s in stops])
                color[..., c] += through * alpha * channel * light[k]
            through = through * (1. - alpha)
    background = np.array([7., 10., 18.])
    return np.clip(color + through[..., None] * background, 0, 255).astype(np.uint8)


def rendering():
    d = scheme("rendering", "Volume rendering: from the values to the picture", "volume", 640,
               "Each pixel of the 3D view is a ray through the cube. A colour function gives a colour and an opacity to the values along "
               "the ray, in units of the noise. Three pictures of the same cube: surfaces, emission, maximum intensity")
    samples = rays()
    size = samples.shape[1]
    # a ray through all the levels
    count = sum((samples > level).any(0).astype(int) for level, _, _ in LEVELS)
    peak = samples.max(0)
    row, column = np.unravel_index(np.argmax(np.where(count == 3, -np.abs(peak - 17.), -99.)), peak.shape)
    values = samples[:, row, column]
    keep = np.nonzero(values > -8.)[0]
    values = values[keep[0]:keep[-1] + 1]
    d.text(24, 96, "Along one ray", 17, "bold")
    d.text(152, 96, "the values of the cube, in units of the noise σ", 14.5, color="muted")
    x, y, w, h = 66, 112, 510, 176
    low, high = -4., 20.
    d.box(x, y, w, h, radius=0, fill="view")
    for value, _, rgb in LEVELS:
        ly = y + h - h * (value - low) / (high - low)
        path(d, [(x, ly), (x + w, ly)], f"#{rgb:06X}", 1.4, dash="5 4")
        d.text(x - 8, ly + 5, f"{value:.0f}σ", 14, color=f"#{rgb:06X}", anchor="end")
    d.text(x - 8, y + h - h * (0. - low) / (high - low) + 5, "0", 14, color="muted", anchor="end")
    points = curve(d, x, y, w, h, values, "data", low, high, 0.)
    for value, _, rgb in LEVELS:
        for k in range(1, len(values)):
            if (values[k - 1] - value) * (values[k] - value) < 0.:
                ly = y + h - h * (value - low) / (high - low)
                d.parts.append(f'<circle cx="{points[k][0]:.1f}" cy="{ly:.1f}" r="4.5" fill="#{rgb:06X}" stroke="{TOKENS["view"]}"/>')
    frame(d, x, y, w, h)
    d.text(x, y + h + 20, "eye", 14, color="muted")
    d.line([(x + 32, y + h + 15), (x + w - 34, y + h + 15)], "base", width=1.4)
    d.text(x + w, y + h + 20, "far", 14, color="muted", anchor="end")

    d.text(616, 96, "The colour function", 17, "bold")
    x, w = 616, 320
    d.box(x, y, w, h, radius=0, fill="view")
    grid_ = np.linspace(0., 18., 721)
    curve_ = opacity(grid_)
    base = y + h - 1
    points = list(zip(x + w * grid_ / 18., base - (h - 34) * curve_))
    for value, top, rgb in LEVELS:
        half = 0.2 * value if value < 10. else 0.5
        part = [q for q, g in zip(points, grid_) if abs(g - value) <= half + 0.02]
        path(d, part, "none", 0, True, f"#{rgb:06X}", 0.45)
        d.text(x + w * value / 18., base - (h - 34) * top - 9, f"{value:.0f}σ", 14, color=f"#{rgb:06X}", anchor="middle")
    path(d, points, "text", 1.6)
    d.text(x + 8, y + 18, "opacity", 14, color="muted")
    frame(d, x, y, w, h)
    d.text(x, y + h + 20, "value of the voxel", 14, color="muted")

    for k, (mode, title, note) in enumerate((("surfaces", "Surfaces", "at 3, 7 and 15σ: the shape"),
                                             ("emission", "Emission", "opacity grows with the value"),
                                             ("maximum", "Maximum intensity", "the brightest value of each ray"))):
        x = 24 + k * 310
        d.image(x, 330, 292, 230, galaxy.png(composite(mode)[25:205]))
        frame(d, x, 330, 292, 230)
        d.text(x, 586, title, 16, "bold")
        d.text(x, 608, note, 14.5, color="muted", fit=292)
    return d


def grid():
    d = scheme("grid", "The grid of the file and the sky", "compass", 470,
               "On the left the straight grid of pixels of the file. On the right the same pixels with the curved lines of right ascension "
               "and declination, computed from the header, in a wide field near the celestial pole")
    signal, cube = data()
    region = smoothedMask()
    size, y = 320, 84
    image = galaxy.png(galaxy.colours(galaxy.moments(cube, region)[0], 0., 0.8 * np.nanmax(galaxy.moments(cube, region)[0])))
    for x in (56, 584):
        d.image(x, y, size, size, image)
    cells = 16
    for k in range(cells + 1):
        t = size * k / cells
        d.parts.append(f'<path d="M{56 + t} {y}V{y + size}M56 {y + t}H{56 + size}" stroke="{TOKENS["data"]}" stroke-opacity="0.4" stroke-width="1"/>')
    # gnomonic projection, field of 9 degrees centred on Dec +84
    dec0, half = np.radians(84.), np.radians(4.5)
    d.parts.append(f'<clipPath id="sky"><rect x="584" y="{y}" width="{size}" height="{size}"/></clipPath><g clip-path="url(#sky)">')

    def project(ra, dec):
        cosine = np.sin(dec0) * np.sin(dec) + np.cos(dec0) * np.cos(dec) * np.cos(ra)
        px = np.cos(dec) * np.sin(ra) / cosine
        py = (np.cos(dec0) * np.sin(dec) - np.sin(dec0) * np.cos(dec) * np.cos(ra)) / cosine
        return 584 + size / 2 - px / np.tan(half) * size / 2, y + size / 2 - py / np.tan(half) * size / 2

    for ra in np.arange(0., 360., 15.):
        dec = np.radians(np.linspace(76., 89., 40))
        px, py = project(np.radians(ra), dec)
        path(d, list(zip(px, py)), "accent", 1.1)
    for dec in np.arange(78., 90., 2.):
        ra = np.radians(np.linspace(-180., 180., 181))
        px, py = project(ra, np.radians(dec))
        path(d, list(zip(px, py)), "accent", 1.1)
    d.parts.append("</g>")
    for dec in (80, 82, 84, 86):
        px, py = project(0., np.radians(dec))
        d.label(px, py + 5, f"+{dec}°", 13.5, "accent")
    frame(d, 56, y, size, size, "data", 1.4)
    frame(d, 584, y, size, size, "accent", 1.4)
    d.text(56, y + size + 28, "In the file", 17, "bold", "data")
    d.text(56, y + size + 50, "voxels (i, j, k): straight, all of one size", 14.5, color="muted")
    d.text(584, y + size + 28, "On the sky", 17, "bold", "accent")
    d.text(584, y + size + 50, "RA, Dec, velocity: curved, not equally spaced", 14.5, color="muted")
    d.text(480, y + 118, "WCS", 19, "bold", anchor="middle")
    d.line([(396, y + 138), (564, y + 138)], "ui")
    d.line([(564, y + 160), (396, y + 160)], "data")
    for k, line in enumerate(("the keywords of", "the header: CTYPE,", "CRVAL, CDELT, PC")):
        d.text(480, y + 188 + 20 * k, line, 14.5, color="muted", anchor="middle")
    return d


def bricks():
    d = scheme("bricks", "Large cubes: what is where", "layers", 500,
               "The cube and its coarser levels in the RAM; the bricks in view, each at the resolution that the screen can show, "
               "in the memory of the graphics card; the picture on the screen.")
    _, cube = data()
    peak = cube.max(0)
    levels = [peak] + [peak.reshape(128 // f, f, 128 // f, f).mean((1, 3)) for f in (2, 4, 8)]

    def picture(tile, level, x, y, size):
        voxel = np.ones((2 ** (level + 1),) * 2 + (1,), np.uint8)
        d.image(x, y, size, size, galaxy.png(np.kron(galaxy.colours(tile, 1.5, 16.), voxel)))

    def lines(x, y, size, n):
        for k in range(n + 1):
            d.parts.append(f'<path d="M{x + k * size / n:.1f} {y}v{size}M{x} {y + k * size / n:.1f}h{size}" stroke="{TOKENS["line-strong"]}" '
                           'stroke-width="1" fill="none"/>')

    def column(x, w, kind, title, note):
        d.box(x, 84, w, 388, kind)
        d.text(x + 18, 112, title, 17, "bold")
        d.text(x + 18, 134, note, 13.5, color="muted")

    column(24, 356, "data", "RAM", "the cube and its coarser levels")
    x = 42
    for level, (size, text, extra) in enumerate(((172, "full resolution", "the cube"), (86, "1/2", "+ 12.5%"), (43, "1/4", "+ 1.6%"))):
        top = 152
        picture(levels[level], level, x, top, size)
        lines(x, top, size, 8 >> level)
        d.text(x, top + size + 20, text, 13.5, "bold")
        d.text(x, top + size + 38, extra, 12.5, color="muted")
        x += size + 12
    d.text(42, 392, "Computed once, in the background,", 13.5, color="muted")
    d.text(42, 412, "on all the processor cores.", 13.5, color="muted")
    d.text(42, 438, "Limit: the RAM of the computer.", 13.5, "bold", color="data")

    column(424, 252, "ui", "Graphics card", "only the bricks in view")
    ox, oy, size = 442, 152, 216
    d.parts.append(f'<rect x="{ox}" y="{oy}" width="{size}" height="{size}" fill="#05070D"/>')
    signal = galaxy.smooth(cube, 6., 2.).max(0)
    unit = size / 128.

    def split(i, j, n, level):
        near = np.hypot(i + n / 2 - 52, j + n / 2 - 52)
        if level > 0 and near < n * 1.25:
            for a in (0, n // 2):
                for b in (0, n // 2):
                    split(i + a, j + b, n // 2, level - 1)
            return
        tile = levels[level][j // 2 ** level:(j + n) // 2 ** level, i // 2 ** level:(i + n) // 2 ** level]
        x, y, w = ox + i * unit, oy + size - (j + n) * unit, n * unit
        if signal[j:j + n, i:i + n].max() < 2.2:
            d.parts.append(f'<rect x="{x:.1f}" y="{y:.1f}" width="{w:.1f}" height="{w:.1f}" fill="none" stroke="{TOKENS["line-strong"]}" '
                           'stroke-dasharray="2 3"/>')
            return
        picture(tile, level, x, y, w)
        frame(d, round(x, 1), round(y, 1), round(w, 1), round(w, 1), "ui", 0.8)

    for i in range(0, 128, 32):
        for j in range(0, 128, 32):
            split(i, j, 32, 2)
    d.text(442, 392, "Fine where you look, coarse far", 13.5, color="muted")
    d.text(442, 412, "away. Empty bricks are skipped.", 13.5, color="muted")
    d.text(442, 438, "Limit: 3/4 of its memory.", 13.5, "bold", color="accent")

    column(720, 216, "logic", "Screen", "the picture")
    pixels = composite("surfaces", 2)
    side = min(pixels.shape[:2])
    left = (pixels.shape[1] - side) // 2
    d.image(738, 152, 180, 180, galaxy.png(pixels[:side, left:left + side]))
    frame(d, 738, 152, 180, 180)
    d.text(738, 392, "It sharpens over a few", 13.5, color="muted")
    d.text(738, 412, "frames after a zoom.", 13.5, color="muted")
    d.line([(384, 246), (420, 246)], "ui")
    d.line([(680, 246), (716, 246)], "logic")
    return d


def depth():
    d = scheme("depth", "The third axis is velocity, not distance", "cube3d", 470,
               "A flat inclined disk in space, the same disk in the data cube, where it is a twisted surface, and two clouds "
               "at different distances that have the same place in the cube.")
    yaw, pitch = np.radians(52.), np.radians(24.)   # the point of view of rays()
    right = np.array([np.cos(yaw), 0., np.sin(yaw)])
    forward = np.array([-np.sin(yaw) * np.cos(pitch), -np.sin(pitch), np.cos(yaw) * np.cos(pitch)])
    up = np.cross(forward, right)

    def segments(third):
        """The rings and the spokes of the disk: (sky x, sky y, third axis), with the velocity."""
        def point(r, angle):
            along, across = r * np.cos(angle), r * np.sin(angle)
            v = galaxy.VROT * np.tanh(r / galaxy.RTURN) * np.sin(galaxy.INCLINATION) * np.cos(angle)
            sky = across * np.cos(galaxy.INCLINATION)
            x = along * np.cos(galaxy.AXIS) - sky * np.sin(galaxy.AXIS)
            y = along * np.sin(galaxy.AXIS) + sky * np.cos(galaxy.AXIS)
            return np.array([x, y, across * np.sin(galaxy.INCLINATION) if third == "distance" else v * 50. / 160.]), v
        for r in (4., 12., 20., 28., 36., 44., 52.):
            for k in range(90):
                yield point(r, k * np.pi / 45.), point(r, (k + 1) * np.pi / 45.)
        for k in range(24):
            for r in np.arange(4., 52., 4.):
                yield point(r, k * np.pi / 12.), point(r + 4., k * np.pi / 12.)

    def wires(cx, cy, scale, third):
        def project(q):
            return cx + scale * (q @ right), cy - scale * (q @ up)
        corner = np.array([-56., -56., -56.])
        for axis, name in enumerate(("RA", "Dec", third)):
            end = corner.copy()
            end[axis] = 60.
            (x0, y0), (x1, y1) = project(corner), project(end)
            d.line([(x0, y0), (x1, y1)], "ui" if axis == 2 else "base", width=1.6)
            if axis == 2:
                d.text((x0 + x1) / 2 + 6, (y0 + y1) / 2 + 24, name, 14, "bold", "accent")
            else:
                d.text(x1 + (10 if axis == 0 else 2), y1 + (6 if axis == 0 else -8), name, 13.5, color="muted",
                       anchor="start" if axis == 0 else "middle")
        colours = {}
        for (a, v), (b, w) in sorted(segments(third), key=lambda s: -(s[0][0] @ forward)):
            t = round((np.clip((v + w) / 320., -1., 1.) + 1.) * 12.) / 24.
            rgb = [int(np.interp(t, [s[0] for s in galaxy.MAPS["Doppler"]], [(s[1] >> shift) & 255 for s in galaxy.MAPS["Doppler"]]))
                   for shift in (16, 8, 0)]
            (x0, y0), (x1, y1) = project(a), project(b)
            colours.setdefault("#%02X%02X%02X" % tuple(rgb), []).append(f"M{x0:.1f} {y0:.1f}L{x1:.1f} {y1:.1f}")
        for color, parts in colours.items():
            d.parts.append(f'<path d="{"".join(parts)}" stroke="{color}" stroke-width="1.1" stroke-linecap="round" fill="none"/>')

    for x, kind, title, notes in (
            (24, "base", "In space", ("a flat disk that rotates", "")),
            (336, "ui", "In the cube", ("the same disk: a twisted surface", "")),
            (648, "data", "Two clouds, one voxel", ("same position, same velocity:", "the cube does not tell them apart"))):
        d.box(x, 84, 288, 358, kind)
        d.text(x + 18, 112, title, 17, "bold")
        for k, note in enumerate(notes):
            d.text(x + 18, 396 + 21 * k, note, 14, color="muted")
    wires(164, 246, 1.4, "distance")
    wires(476, 246, 1.4, "velocity")
    d.text(42, 417, "blue: approaching, red: receding", 14, color="muted")
    d.text(354, 417, "its depth is not a distance", 14, color="muted")

    # The side view: the observer on the left, the line of sight to the right.
    y = 246
    d.icon("eye", 662, y - 11, 22, TOKENS["text"])
    d.parts.append(f'<path d="M690 {y}H924" stroke="{TOKENS["muted"]}" stroke-width="1.2" stroke-dasharray="4 4"/>')
    d.parts.append(f'<path d="M766 {y + 92}L838 {y - 92}" stroke="{TOKENS["data"]}" stroke-width="7" stroke-linecap="round" '
                   'stroke-opacity="0.55"/>')
    d.text(846, y - 88, "disk", 14, color="data")
    for x, name, lines, side in ((730, "A", ("in front:", "falls in"), 1), (858, "B", ("behind:", "flows out"), -1)):
        d.parts.append(f'<circle cx="{x}" cy="{y}" r="11" fill="#E5672E" fill-opacity="0.9"/>')
        d.text(x, y + 5, name, 14, "bold", "#FFFFFF", "middle")
        d.parts.append(f'<path d="M{x + 14} {y}h26m-7 -5l7 5l-7 5" stroke="#E5672E" stroke-width="2.2" fill="none" '
                       'stroke-linecap="round" stroke-linejoin="round"/>')
        for k, line in enumerate(lines):
            d.text(x + (0 if side > 0 else 12), y - side * 46 + (18 * k if side > 0 else 18 * k + 0), line, 14,
                   "bold" if k else "regular", "text" if k else "muted", "middle")
    return d


def interpolated(image, x, y):
    """Bilinear interpolation of an image, or of each channel of a cube; NaN outside."""
    inside = (x >= 0) & (y >= 0) & (x < image.shape[-1] - 1) & (y < image.shape[-2] - 1)
    i, j = np.where(inside, x, 0).astype(int), np.where(inside, y, 0).astype(int)
    fx, fy = np.where(inside, x - i, 0.), np.where(inside, y - j, 0.)
    values = (image[..., j, i] * (1 - fx) * (1 - fy) + image[..., j, i + 1] * fx * (1 - fy)
              + image[..., j + 1, i] * (1 - fx) * fy + image[..., j + 1, i + 1] * fx * fy)
    return np.where(inside, values, np.nan)


#
# modules
#

def rings():
    signal, cube = data()
    # a cloud that the rotation of the disk does not explain
    y, x = np.mgrid[0:galaxy.N, 0:galaxy.N]
    k = np.arange(galaxy.CHANNELS)[:, None, None]
    cloud = 9. * np.exp(-0.5 * (((x - 40.) / 5.) ** 2 + ((y - 84.) / 3.5) ** 2 + ((k - 40.) / 1.8) ** 2))
    d = scheme("rings", "A tilted-ring model", "module-modelling", 436,
               "Concentric inclined rings, coloured by their velocity along the line of sight; the cube computed from them with the beam of "
               "the data; the observed cube; and the difference, where a cloud that does not rotate with the disk is left")
    size, top, channel = 204, 126, 40
    xs = (24, 260, 496, 732)
    crop = slice(14, 114)

    d.box(xs[0], top, size, size, radius=0, fill="view")
    cx, cy, scale = xs[0] + size / 2, top + size / 2, size / 100.
    for r in range(4, 50, 5):
        angles = np.linspace(0., 2. * np.pi, 49)
        for a, b in zip(angles[:-1], angles[1:]):
            v = galaxy.VROT * np.tanh(r / galaxy.RTURN) * np.sin(galaxy.INCLINATION) * np.cos((a + b) / 2)
            points = []
            for angle in (a, b):
                along, sky = r * np.cos(angle), r * np.sin(angle) * np.cos(galaxy.INCLINATION)
                points.append((cx + scale * (along * np.cos(galaxy.AXIS) - sky * np.sin(galaxy.AXIS)),
                               cy - scale * (along * np.sin(galaxy.AXIS) + sky * np.cos(galaxy.AXIS))))
            path(d, points, "#%02X%02X%02X" % tuple(galaxy.colours(np.array([[v]]), -160., 160., "Doppler")[0, 0]), 3.2)
    frame(d, xs[0], top, size, size, "accent", 1.4)
    observed = cube + cloud
    for x0, image, color in ((xs[1], signal[channel], "accent"), (xs[2], observed[channel], "data"),
                             (xs[3], (observed - signal)[channel], "ok")):
        d.image(x0, top, size, size, galaxy.png(galaxy.colours(image[crop, crop], -3., 14.)))
        frame(d, x0, top, size, size, color, 1.4)
    for x0, sign in ((xs[0] + size, "arrow"), (xs[1] + size, "≈"), (xs[2] + size, "arrow")):
        if sign == "arrow":
            d.line([(x0 + 5, top + size / 2), (x0 + 28, top + size / 2)], "ui")
        else:
            d.text(x0 + 16, top + size / 2 + 8, sign, 26, "bold", "muted", "middle")
    for x0, color, title, lines in (
            (xs[0], "accent", "Rings", ("rotation, inclination,", "position angle, dispersion")),
            (xs[1], "accent", "Model cube", ("one channel, with the", "beam of the data")),
            (xs[2], "data", "Data", ("the same channel", "of the observed cube")),
            (xs[3], "ok", "Data − model cube", ("noise, and gas that does", "not rotate with the disk"))):
        d.text(x0, top + size + 28, title, 17, "bold", color)
        for n, line in enumerate(lines):
            d.text(x0, top + size + 50 + 20 * n, line, 14.5, color="muted", fit=size + 24)
    # the fit goes back to the rings
    d.line([(xs[3] + size / 2, top - 6), (xs[3] + size / 2, 96), (cx, 96), (cx, top - 6)], "ui", dashed=True)
    d.label((cx + xs[3] + size / 2) / 2, 101, "the fit changes the rings until the difference is smallest", 14.5, "accent")
    return d


def curved():
    signal, cube = data()
    region = smoothedMask()
    zero = galaxy.moments(cube, region)[0]
    d = scheme("path", "A position-velocity diagram along a curve", "module-pv-diagram", 420,
               "On the left a curve along a spiral arm on the moment-0 map, with five points; on the right the spectra of the cube along the "
               "curve side by side, with the same five points on the axis of the offset")
    size, top = 280, 84
    centre = (galaxy.N - 1) / 2.
    # the crest of an arm of the model: angle = 2.6 ln(1 + r / 6)
    r = np.linspace(10., 48., 400)
    angle = 2.6 * np.log1p(r / 6.)
    along, sky = r * np.cos(angle), r * np.sin(angle) * np.cos(galaxy.INCLINATION)
    x = centre + along * np.cos(galaxy.AXIS) - sky * np.sin(galaxy.AXIS)
    y = centre + along * np.sin(galaxy.AXIS) + sky * np.cos(galaxy.AXIS)
    length = np.concatenate([[0.], np.cumsum(np.hypot(np.diff(x), np.diff(y)))])
    samples = np.arange(0., length[-1], 0.5)
    sx, sy = np.interp(samples, length, x), np.interp(samples, length, y)
    pv = interpolated(cube, sx, sy)[4:60]

    low, high = 14, 114
    d.image(24, top, size, size, galaxy.png(galaxy.colours(zero[low:high, low:high], 0., 0.8 * np.nanmax(zero))))
    at = lambda a, b: (24 + size * (a + 0.5 - low) / (high - low), top + size - size * (b + 0.5 - low) / (high - low))
    path(d, [at(a, b) for a, b in zip(sx, sy)], "accent", 2.4)
    frame(d, 24, top, size, size, "accent", 1.4)
    left, width = 392, 544
    d.image(left, top, width, size, galaxy.png(galaxy.colours(pv, -3., 14.)))
    frame(d, left, top, width, size, "data", 1.4)
    for n in range(5):
        t = n / 4. * samples[-1]
        px, py = at(np.interp(t, length, x), np.interp(t, length, y))
        offset = left + width * n / 4.
        if 0 < n < 4:
            path(d, [(offset, top), (offset, top + size)], "accent", 1., dash="3 5")
        for bx, by in ((px, py), (offset, top + size)):
            d.parts.append(f'<circle cx="{bx:.1f}" cy="{by:.1f}" r="10" fill="{TOKENS["accent"]}"/>')
            d.text(bx, by + 5, str(n + 1), 13.5, "bold", "#070A12", "middle")
    d.text(24, top + size + 32, "The curve on the map", 17, "bold", "accent")
    d.text(left + width / 2, top + size + 32, "offset along the curve", 15, color="muted", anchor="middle")
    d.parts.append(f'<g transform="translate({left - 16} {top + size / 2}) rotate(-90)">')
    d.text(0, 0, "velocity", 15, color="muted", anchor="middle")
    d.parts.append("</g>")
    return d


def regrid():
    signal, cube = data()
    zero = np.nan_to_num(galaxy.moments(cube, smoothedMask())[0])
    d = scheme("reproject", "From one grid to another", "module-reproject", 456,
               "Each pixel of the output grid is converted to a position on the sky, and this position to a place in the input grid, where "
               "the value is interpolated from the pixels around it")
    size, top, peak = 296, 84, 0.8 * zero.max()
    turn, cells = np.radians(35.), 14
    centre, half = (galaxy.N - 1) / 2., 44.           # the output covers a square of half side 44 pixels
    a, b = np.meshgrid(np.linspace(-half, half, 160), np.linspace(-half, half, 160))
    output = interpolated(zero, centre + a * np.cos(turn) - b * np.sin(turn), centre + a * np.sin(turn) + b * np.cos(turn))
    left, right = 24, 960 - 24 - size
    d.image(left, top, size, size, galaxy.png(galaxy.colours(zero, 0., peak)))
    d.image(right, top, size, size, galaxy.png(galaxy.colours(output, 0., peak)))
    step = size / cells
    for x0, color in ((left, "data"), (right, "accent")):
        lines = "".join(f"M{x0 + step * k:.1f} {top}v{size}M{x0} {top + step * k:.1f}h{size}" for k in range(1, cells))
        d.parts.append(f'<path d="{lines}" stroke="{TOKENS[color]}" stroke-opacity="0.35" stroke-width="1" fill="none"/>')
        frame(d, x0, top, size, size, color, 1.4)

    def place(u, v):
        """A point of the output (-1 to 1) in the picture of the input."""
        px = centre + half * (u * np.cos(turn) - v * np.sin(turn))
        py = centre + half * (u * np.sin(turn) + v * np.cos(turn))
        return left + size * (px + 0.5) / galaxy.N, top + size - size * (py + 0.5) / galaxy.N

    path(d, [place(u, v) for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1))], "accent", 1.6, True, dash="6 5")
    column, row = 4, 4                                 # the pixel followed, from the top left corner
    d.parts.append(f'<rect x="{right + step * column:.1f}" y="{top + step * row:.1f}" width="{step:.1f}" height="{step:.1f}" '
                   f'fill="{TOKENS["accent"]}"/>')
    u, v = 2. * (column + 0.5) / cells - 1., 1. - 2. * (row + 0.5) / cells
    e = 1. / cells
    path(d, [place(u + i * e, v + j * e) for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1))], "accent", 1.4, True, "accent")
    middle = 480
    d.icon("module-sky-search-vo", middle - 17, top + 64, 34, TOKENS["text"])
    d.text(middle, top + 124, "RA, Dec, frequency", 15, "bold", anchor="middle")
    d.line([(right - 8, top + 82), (middle + 34, top + 82)], "ui")
    d.line([(middle - 34, top + 82), (left + size + 8, top + 82)], "data")
    d.text((right + middle + 26) / 2, top + 70, "WCS", 13.5, color="accent", anchor="middle")
    d.text((left + size + middle - 26) / 2, top + 70, "WCS", 13.5, color="data", anchor="middle")
    d.line([(left + size + 8, top + 200), (right - 8, top + 200)], "data")
    d.text(middle, top + 226, "the value, interpolated", 14.5, color="muted", anchor="middle")
    d.text(middle, top + 246, "from the pixels around", 14.5, color="muted", anchor="middle")
    for x0, color, title, line in ((left, "data", "Input", "dashed: the field of the output"),
                                   (right, "accent", "Output", "for each pixel: its place in the input")):
        d.text(x0, top + size + 30, title, 17, "bold", color)
        d.text(x0, top + size + 52, line, 14.5, color="muted", fit=size + 8)
    return d


#
# a server
#

@functools.lru_cache(None)
def smallPictures():
    """A channel map and the moment-0 map, small: a cube and what a window shows."""
    signal, cube = data()
    zero = galaxy.moments(cube, smoothedMask())[0]
    crop = slice(14, 114, 2)
    return (galaxy.png(galaxy.colours(cube[39][crop, crop], -3., 16.), 64),
            galaxy.png(galaxy.colours(zero[crop, crop], 0., 0.8 * np.nanmax(zero)), 64))


def smallCube(d, x, y, size, layers=3):
    """A stack of channels; x and y are the corner of the front one."""
    for k in reversed(range(layers)):
        a, b = x + k * size * 0.13, y - k * size * 0.10
        d.image(a, b, size, size, smallPictures()[0])
        frame(d, round(a, 1), round(b, 1), size, size, "data")


def window(d, x, y, w, h):
    """A web browser with the 3D view."""
    d.box(x, y, w, h, "ui", 6, strong=True)
    for k in range(3):
        d.parts.append(f'<circle cx="{x + 10 + 8 * k}" cy="{y + 8}" r="2.2" fill="{TOKENS["muted"]}"/>')
    d.parts.append(f'<rect x="{x + 6}" y="{y + 16}" width="{w - 12}" height="{h - 22}" rx="3" fill="{TOKENS["view"]}"/>')
    side = h - 26
    d.image(x + (w - side) / 2, y + 18, side, side, smallPictures()[1])


def server():
    d = scheme("server", "What travels: the data, or the picture", "globe", 440,
               "Without a server each person downloads a copy of the cube. With a server the cube stays next to SlicerAstro and only the "
               "video of the window goes to the web browser of each person", ("data", "ui"))
    for x, title in ((24, "Without a server"), (492, "With a server")):
        d.text(x, 94, title, 18, "bold")
    d.tint(24, 112, 196, 306, "data", 0.05)
    d.box(24, 112, 196, 306, "data", 10, "none")
    d.text(122, 140, "Archive", 16, "bold", anchor="middle")
    smallCube(d, 62, 190, 100)
    d.text(122, 322, "100 GB", 16, "bold", "data", "middle")
    for k, line in enumerate(("each person needs the", "disk, the RAM and the GPU")):
        d.text(122, 366 + 20 * k, line, 14, color="muted", anchor="middle", fit=192)
    d.tint(492, 112, 262, 306, "data", 0.05)
    d.box(492, 112, 262, 306, "data", 10, "none")
    d.text(623, 140, "Server, near the data", 16, "bold", anchor="middle")
    smallCube(d, 508, 200, 82)
    d.text(560, 306, "100 GB", 16, "bold", "data", "middle")
    d.line([(618, 236), (640, 236)], "data")
    d.box(644, 186, 98, 100, "ui", 10, strong=True)
    d.icon("module-workbench", 681, 196, 24, TOKENS["accent"])
    d.text(693, 240, "SlicerAstro", 14, "bold", anchor="middle", fit=94)
    d.text(693, 260, "CPU, RAM,", 13.5, color="muted", anchor="middle")
    d.text(693, 277, "GPU", 13.5, color="muted", anchor="middle")
    for k, line in enumerate(("the cube is read, analysed", "and drawn here")):
        d.text(623, 366 + 20 * k, line, 14, color="muted", anchor="middle")
    for k, y in enumerate((116, 222, 328)):
        d.line([(228, 265), (268, 265), (268, y + 42), (300, y + 42)], "data", width=3.2)
        smallCube(d, 308, y + 26, 40, 2)
        window(d, 368, y, 100, 84)
        d.line([(746, 236), (786, 236), (786, y + 42), (826, y + 42)], "ui", width=1.6)
        window(d, 834, y, 102, 84)
    d.label(268, 412, "3 × 100 GB", 14.5, "data")
    d.label(790, 412, "video", 14.5, "accent")
    d.parts.append(f'<path d="M480 80V424" stroke="{TOKENS["line"]}"/>')
    return d


def hardware():
    d = scheme("hardware", "The path of a cube in the server", "drive", 416,
               "The cube goes from the disk to the memory, its bricks to the graphics card, and the picture as a video to the browser; the "
               "mouse and the keyboard go back; the processor computes", ("ui", "logic", "data"))
    d.box(24, 110, 716, 282, "base", 12, "none")
    d.text(42, 100, "Server", 17, "bold")
    d.parts.append(f'<rect x="196" y="126" width="530" height="250" rx="10" fill="none" stroke="{TOKENS["accent"]}" '
                   'stroke-opacity="0.7" stroke-dasharray="6 5"/>')
    d.label(210, 131, "one container for each person", 14, "accent", "start")
    cards = [(40, 140, "data", "drive", "Disk", ("the FITS", "files")),
             (212, 154, "data", "layers", "RAM", ("the whole cube,", "masks, results")),
             (392, 154, "logic", "chip", "GPU", ("draws the bricks", "that are in view")),
             (572, 140, "ui", "film", "Video", ("of the", "window"))]
    y, h = 156, 104
    for x, w, kind, icon, title, lines in cards:
        d.box(x, y, w, h, kind, strong=True)
        d.tint(x + 12, y + 12, 34, 34, kind, 0.14, 8)
        d.icon(icon, x + 17, y + 17, 24, KINDS[kind])
        d.text(x + 56, y + 35, title, 17, "bold")
        for k, line in enumerate(lines):
            d.text(x + 14, y + 68 + 19 * k, line, 14, color="muted", fit=w - 20)
    for (x, w, *_), (following, *_) in zip(cards[:-1], cards[1:]):
        d.line([(x + w + 3, y + h / 2), (following - 4, y + h / 2)], "data" if x < 300 else "logic")
    d.card(212, 288, 500, 72, "logic", "CPU", ("reads the file, computes maps, spectra, smoothing and models",), "module-moment-maps", 17)
    d.line([(289, 286), (289, y + h + 3)], "logic", start="arrow")
    d.text(806, 100, "Your computer", 17, "bold")
    window(d, 806, 144, 130, 116)
    d.text(871, 290, "a web browser", 15, "bold", anchor="middle")
    d.text(871, 311, "nothing to install", 14, color="muted", anchor="middle")
    d.line([(716, 192), (800, 192)], "ui", width=2.4)
    d.line([(800, 226), (716, 226)], "base", dashed=True)
    d.label(771, 184, "video", 13.5, "accent")
    d.text(771, 246, "mouse,", 13.5, color="muted", anchor="middle")
    d.text(771, 263, "keys", 13.5, color="muted", anchor="middle")
    return d


def people():
    d = scheme("people", "One person, a group, a data centre", "monitor", 470,
               "One person with one graphics card; three people who share a graphics card; three people with a graphics card each. In the "
               "last two all the containers read the same data folder", ("ui", "logic", "data"))
    columns = ((24, 212, "A. One person", 1, 1, ("a workstation,", "or a small server")),
               (252, 334, "B. A group, one GPU", 3, 1, ("small and medium cubes,", "a course, a research group")),
               (602, 334, "C. Several GPUs", 3, 3, ("large cubes, many people,", "a survey team, a data centre")))
    for x, w, title, persons, gpus, notes in columns:
        d.box(x, 84, w, 362, "base", 12, "none")
        d.text(x + 16, 112, title, 17, "bold")
        inner, gap = w - 28, 8
        each = (inner - gap * (persons - 1)) / persons if persons > 1 else 110
        first = x + 14 if persons > 1 else x + (w - each) / 2
        for k in range(persons):
            cx = first + k * (each + gap)
            middle = cx + each / 2
            window(d, round(middle - 40, 1), 128, 80, 64)
            d.line([(middle, 220), (middle, 196)], "ui")
            d.box(round(cx, 1), 224, round(each, 1), 46, "ui", 8, strong=True)
            d.text(middle, 243, "SlicerAstro", 14, "bold", anchor="middle", fit=each)
            d.text(middle, 261, f"person {k + 1}" if persons > 1 else "container", 13.5, color="muted", anchor="middle")
            d.line([(middle, 298), (middle, 274)], "logic")
            if gpus > 1 or persons == 1:
                d.box(round(cx, 1), 302, round(each, 1), 32, "logic", 8, strong=True)
                d.text(middle, 323, f"GPU {k + 1}" if gpus > 1 else "GPU", 14.5, "bold", "ok", "middle")
        if gpus < persons:
            d.box(x + 14, 302, inner, 32, "logic", 8, strong=True)
            d.text(x + w / 2, 323, "one GPU, shared", 14.5, "bold", "ok", "middle")
        d.box(x + 14, 346, inner, 32, "data", 8, strong=True)
        d.text(x + w / 2, 367, "the data" if persons == 1 else "the same data, read only", 14.5, "bold", "data", "middle")
        for k, note in enumerate(notes):
            d.text(x + w / 2, 406 + 20 * k, note, 14, color="muted", anchor="middle", fit=w - 12)
    return d


def integration():
    d = scheme("ci", "From a change to a release", "tabProcess", 452,
               "A push to SlicerAstro is built by GitHub Actions on Linux and every night by the factory of Kitware on Linux, Windows and "
               "macOS, for 3D Slicer. A push to SlicerAstroApp is built on four systems and as a web image; the packages that pass the "
               "tests are the release")
    d.card(24, 100, 208, 96, "data", "SlicerAstro", ("the extension:", "modules and tests"), "module-workbench", 16)
    d.card(24, 296, 208, 116, "data", "SlicerAstroApp", ("a fixed commit of", "SlicerAstro and of the", "forks of Slicer, VTK"), "layers", 16)
    d.line([(128, 200), (128, 292)], "data")
    d.label(128, 252, "pinned commit", 14, "data")

    def jobs(y, h, title, note, names):
        d.box(296, y, 384, h, "logic", 10, strong=True)
        d.text(312, y + 25, title, 16, "bold")
        d.text(664, y + 25, note, 14, color="muted", anchor="end")
        x, top = 312, y + 40
        for name in names:
            if name is None:
                x, top = 312, top + 32
            else:
                x += d.pill(x, top, name, "logic") + 8

    jobs(84, 80, "GitHub Actions", "each push", ("Linux, Qt 6", "Linux, Qt 5"))
    jobs(180, 80, "Kitware factory", "every night", ("Linux", "Windows", "macOS"))
    jobs(296, 116, "GitHub Actions", "each push", ("Linux", "Windows", "macOS arm64", None, "macOS Intel", "web image"))
    d.line([(236, 124), (291, 124)], "data")
    d.line([(236, 166), (264, 166), (264, 220), (291, 220)], "data")
    d.line([(236, 354), (291, 354)], "data")
    d.card(752, 176, 184, 88, "ui", "3D Slicer", ("the extensions", "manager"), "module-volume", 16)
    d.card(752, 306, 184, 96, "ui", "Release", ("the same files", "that were tested"), "download", 16)
    d.line([(684, 220), (747, 220)], "logic")
    d.line([(684, 354), (747, 354)], "logic")
    d.label(714, 340, "all green", 13.5, "ok")
    return d


SCHEMES = {"cube": cube, "mask": mask, "products": products, "rendering": rendering, "grid": grid,
           "bricks": bricks, "depth": depth, "rings": rings, "path": curved, "reproject": regrid,
           "server": server, "hardware": hardware, "people": people, "ci": integration}

if __name__ == "__main__":
    for name in sys.argv[1:] or SCHEMES:
        SCHEMES[name]().write()
