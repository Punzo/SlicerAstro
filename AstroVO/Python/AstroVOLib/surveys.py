"""Survey cubes of the CDS (HiPS3D) for the Virtual Observatory browser of
SlicerAstro: their coverage and cutouts built from their tiles.

A HiPS3D (HiPS 2.0, IVOA working draft) is a survey cut into tiles in space
(HEALPix, nested) and in frequency (the frequency index of the IVOA MOC 2.0):
the tile of space order k, HEALPix cell n, frequency order l and frequency
cell m is <service>/Norder{k}_{l}/Dir{D}_{E}/Npix{n}_{m}.fits (D = n rounded
down to 10000, E = m rounded down to 10), a FITS cube of
hips_tile_depth x hips_tile_width x hips_tile_width pixels with the
celestial WCS of the tile (HPX projection). The orders go together: the
deepest tiles are (hips_order, hips_order_freq), their parents
(hips_order - 1, hips_order_freq - 1), ... The slice s of the tile m is the
frequency cell m * hips_tile_depth + s of order
l + log2(hips_tile_depth). The coverage is a space-frequency MOC
(<service>/Moc.fits).

Pure numpy and astropy (no Slicer): the worker gives the tiles.
"""

import hashlib
import math
import os
import re
import warnings

# frequency index of the MOC 2.0 (moclib Frequency): the logarithm of the
# frequency between these bounds, 2^(order + 1) cells at an order
FREQUENCY_MINIMUM = 1.e-18  # Hz
FREQUENCY_MAXIMUM = 1.e38
FREQUENCY_SCALE = math.log(FREQUENCY_MAXIMUM / FREQUENCY_MINIMUM)
SPEED_OF_LIGHT = 299792458.  # m/s
HI_REST_FREQUENCY = 1420405751.77  # Hz
# above this frequency (below 100 micron: infrared, optical, ultraviolet) a
# cutout without a line has a wavelength axis, as the data of these surveys
# (e.g. MUSE): without a rest frequency, a frequency axis would be read as HI
WAVELENGTH_FREQUENCY = 3.e12  # Hz
MOC_SPACE_ORDER = 29
# the coverage of a survey is kept at this order (3.4')
COVERAGE_ORDER = 10


class SurveyError(Exception):
    """A problem to show to the user as it is (kind as WorkerError)."""

    def __init__(self, message, kind="input"):
        Exception.__init__(self, message)
        self.kind = kind


# --------------------------------------------------------------------------
# frequency

def frequencyHash(frequency, order):
    """The frequency cell (MOC 2.0) of a frequency (Hz) at an order."""
    return int(math.log(frequency / FREQUENCY_MINIMUM) / FREQUENCY_SCALE * 2. ** (order + 1))


def frequencyOfHash(index, order):
    """The lower frequency (Hz) of a frequency cell (index may be a float:
    index + 0.5 is the middle of the cell)."""
    return FREQUENCY_MINIMUM * math.exp(index * FREQUENCY_SCALE / 2. ** (order + 1))


# --------------------------------------------------------------------------
# HEALPix (nested)

def healpixIndex(order, lon, lat):
    """The nested HEALPix cells at an order of positions (deg, arrays)."""
    import numpy
    lon = numpy.radians(numpy.asarray(lon, dtype=float))
    lat = numpy.radians(numpy.asarray(lat, dtype=float))
    nside = 1 << order
    z = numpy.sin(lat)
    za = numpy.abs(z)
    tt = numpy.mod(lon, 2. * math.pi) / (math.pi / 2.)  # [0, 4)
    # equatorial region
    temp1 = nside * (0.5 + tt)
    temp2 = nside * (z * 0.75)
    jp = (temp1 - temp2).astype(numpy.int64)
    jm = (temp1 + temp2).astype(numpy.int64)
    ifp = jp >> order
    ifm = jm >> order
    faceEquator = numpy.where(ifp == ifm, ifp | 4, numpy.where(ifp < ifm, ifp, ifm + 8))
    xEquator = jm & (nside - 1)
    yEquator = nside - (jp & (nside - 1)) - 1
    # polar caps
    ntt = numpy.minimum(3, tt.astype(numpy.int64))
    tp = tt - ntt
    tmp = nside * numpy.sqrt(3. * numpy.maximum(0., 1. - za))
    jpPolar = numpy.minimum(nside - 1, (tp * tmp).astype(numpy.int64))
    jmPolar = numpy.minimum(nside - 1, ((1. - tp) * tmp).astype(numpy.int64))
    north = z >= 0.
    facePolar = numpy.where(north, ntt, ntt + 8)
    xPolar = numpy.where(north, nside - jmPolar - 1, jpPolar)
    yPolar = numpy.where(north, nside - jpPolar - 1, jmPolar)
    equator = za <= 2. / 3.
    face = numpy.where(equator, faceEquator, facePolar).astype(numpy.int64)
    x = numpy.where(equator, xEquator, xPolar).astype(numpy.int64)
    y = numpy.where(equator, yEquator, yPolar).astype(numpy.int64)
    index = numpy.zeros_like(x)
    for bit in range(order):
        index |= ((x >> bit) & 1) << (2 * bit)
        index |= ((y >> bit) & 1) << (2 * bit + 1)
    return face * nside * nside + index


def cellSize(order):
    """Side of a HEALPix cell at an order (deg)."""
    return math.degrees(math.sqrt(4. * math.pi / (12. * 4. ** order)))


def discPositions(ra, dec, radius, spacing):
    """Positions (deg) covering a disc: a grid with this spacing (tangent
    plane) and its edge."""
    import numpy
    steps = max(1, int(math.ceil(radius / spacing)))
    offsets = numpy.linspace(-radius, radius, 2 * steps + 1)
    x, y = numpy.meshgrid(offsets, offsets)
    x, y = x.ravel(), y.ravel()
    inside = numpy.hypot(x, y) <= radius * (1. + 1.e-9)
    x, y = x[inside], y[inside]
    angles = numpy.linspace(0., 2. * math.pi, max(16, 8 * steps), endpoint=False)
    x = numpy.concatenate([x, radius * numpy.cos(angles)])
    y = numpy.concatenate([y, radius * numpy.sin(angles)])
    # gnomonic projection, x to the east
    x, y = numpy.radians(x), numpy.radians(y)
    ra0, dec0 = math.radians(ra), math.radians(dec)
    rho = numpy.hypot(x, y)
    c = numpy.arctan(rho)
    sinc, cosc = numpy.sin(c), numpy.cos(c)
    with numpy.errstate(invalid="ignore", divide="ignore"):
        ratio = numpy.where(rho > 0., y * sinc / numpy.where(rho > 0., rho, 1.), 0.)
    lat = numpy.arcsin(numpy.clip(cosc * math.sin(dec0) + ratio * math.cos(dec0), -1., 1.))
    lon = ra0 + numpy.arctan2(x * sinc, rho * math.cos(dec0) * cosc - y * math.sin(dec0) * sinc)
    lon = numpy.where(rho > 0., lon, ra0)
    return numpy.degrees(lon) % 360., numpy.degrees(lat)


def discCells(order, ra, dec, radius, maximumPositions=200000):
    """The HEALPix cells at an order that a disc (deg) touches."""
    import numpy
    spacing = min(cellSize(order) / 3., max(radius, 1.e-6))
    spacing = max(spacing, 2. * radius / math.sqrt(maximumPositions))
    lon, lat = discPositions(ra, dec, max(radius, 1.e-6), spacing)
    return numpy.unique(healpixIndex(order, lon, lat))


# --------------------------------------------------------------------------
# coverage (MOC)

def readFitsHeaders(content):
    """The headers (dictionaries) and the offsets and sizes of the data of
    the HDUs of a FITS file (bytes)."""
    hdus = []
    position = 0
    while position + 2880 <= len(content):
        header = {}
        ended = False
        while not ended and position + 2880 <= len(content):
            block = content[position:position + 2880]
            position += 2880
            for start in range(0, 2880, 80):
                card = block[start:start + 80].decode("ascii", "replace")
                key = card[:8].strip()
                if key == "END":
                    ended = True
                    break
                if card[8:10] == "= ":
                    value = card[10:]
                    if value.strip().startswith("'"):
                        match = re.match(r"\s*'((?:[^']|'')*)'", value)
                        value = match.group(1).replace("''", "'").strip() if match else value.strip()
                    else:
                        value = value.split("/")[0].strip()
                    header[key] = value
        if not ended:
            break
        size = 0
        axes = int(header.get("NAXIS", 0) or 0)
        if axes > 0:
            size = abs(int(header.get("BITPIX", 8))) // 8
            for axis in range(1, axes + 1):
                size *= int(header.get(f"NAXIS{axis}", 0))
            size = (size + int(header.get("PCOUNT", 0) or 0)) * int(header.get("GCOUNT", 1) or 1)
        hdus.append((header, position, size))
        position += (size + 2879) // 2880 * 2880
    return hdus


def readCoverage(content):
    """The space coverage of a MOC FITS file (space, or space-frequency as
    the HiPS3D give): sorted disjoint ranges [start, end) of HEALPix cells at
    COVERAGE_ORDER, as an array (n, 2)."""
    import numpy
    tables = [(header, offset, size) for header, offset, size in readFitsHeaders(content)
              if header.get("XTENSION", "").upper() == "BINTABLE"]
    if not tables:
        raise SurveyError("The coverage of the survey is not a MOC.", "service")
    header, offset, size = tables[0]
    width = int(header.get("NAXIS1", 8))
    rows = int(header.get("NAXIS2", 0))
    dtype = ">i8" if width == 8 else ">i4"
    values = numpy.frombuffer(content, dtype=dtype, count=rows, offset=offset).astype(numpy.int64)
    dimension = header.get("MOCDIM", "SPACE").upper()
    ordering = header.get("ORDERING", "NUNIQ").upper()
    if dimension != "SPACE":
        # the frequency (or time) values have the sign bit; each frequency
        # range is followed by its space ranges
        values = values[values >= 0]
    if ordering == "RANGE":
        starts, ends = values[0::2], values[1::2]
        shift = 2 * (MOC_SPACE_ORDER - COVERAGE_ORDER)
    else:
        # NUNIQ (MOC 1.0): uniq = 4 * 4^order + cell
        orders = (numpy.floor(numpy.log2(values / 4.) / 2.)).astype(numpy.int64)
        cells = values - 4 * (numpy.int64(1) << (2 * orders))
        deeper = 2 * (MOC_SPACE_ORDER - orders)
        starts = cells << deeper
        ends = (cells + 1) << deeper
        shift = 2 * (MOC_SPACE_ORDER - COVERAGE_ORDER)
    starts = starts >> shift
    ends = ((ends - 1) >> shift) + 1
    if starts.size == 0:
        return numpy.zeros((0, 2), dtype=numpy.int64)
    order = numpy.argsort(starts, kind="stable")
    starts, ends = starts[order], ends[order]
    reach = numpy.maximum.accumulate(ends)
    breaks = starts[1:] > reach[:-1]
    first = numpy.concatenate([[True], breaks])
    last = numpy.concatenate([breaks, [True]])
    return numpy.stack([starts[first], reach[last]], axis=1)


def covers(coverage, cells):
    """Whether a coverage (readCoverage) has any of the cells (at
    COVERAGE_ORDER)."""
    import numpy
    if len(coverage) == 0 or len(cells) == 0:
        return False
    index = numpy.searchsorted(coverage[:, 0], cells, side="right") - 1
    valid = index >= 0
    return bool(numpy.any(cells[valid] < coverage[index[valid], 1]))


def coveragePath(folder, record):
    """The file that keeps the coverage of a survey (it changes with the
    release of the survey)."""
    name = re.sub(r"[^A-Za-z0-9_.-]+", "_", record.get("ID", "survey"))
    release = record.get("hips_release_date") or record.get("hips_creation_date") or record.get("TIMESTAMP") or ""
    key = hashlib.sha1(str(release).encode("utf-8")).hexdigest()[:10]
    return os.path.join(folder, f"{name}-{key}.npy"), name


def surveyOverlaps(record, emMinimum, emMaximum):
    """Whether the spectral range of a survey (m) overlaps a range."""
    try:
        low, high = float(record["em_min"]), float(record["em_max"])
    except (KeyError, TypeError, ValueError):
        return True
    if emMinimum is None or emMaximum is None:
        return True
    return low <= emMaximum and high >= emMinimum


# --------------------------------------------------------------------------
# cutouts

def tilePath(spaceOrder, cell, frequencyOrder, frequencyCell, extension="fits"):
    return (f"Norder{spaceOrder}_{frequencyOrder}/Dir{cell // 10000 * 10000}_{frequencyCell // 10 * 10}/"
            f"Npix{cell}_{frequencyCell}.{extension}")


def integer(record, key, default=None):
    try:
        return int(float(record[key]))
    except (KeyError, TypeError, ValueError):
        if default is None:
            raise SurveyError(f"The survey does not give {key}.", "service")
        return default


def surveyLayout(record):
    """The orders and tile sizes of a HiPS3D (properties)."""
    layout = {
        "order": integer(record, "hips_order"),
        "frequencyOrder": integer(record, "hips_order_freq"),
        "minimumOrder": integer(record, "hips_order_min", 0),
        "width": integer(record, "hips_tile_width", 512),
        "depth": integer(record, "hips_tile_depth", 1),
    }
    for key in ("width", "depth"):
        value = layout[key]
        if value < 1 or value & (value - 1):
            raise SurveyError(f"The tiles of the survey have an unexpected size ({key} {value}).", "service")
    layout["widthOrder"] = layout["width"].bit_length() - 1
    layout["depthOrder"] = layout["depth"].bit_length() - 1
    return layout


def planCutout(record, ra, dec, radius, frequencyMinimum, frequencyMaximum, maximumBytes=2.e9,
               maximumPixels=1024, order=None):
    """The tiles and the grid of a cutout: the deepest orders within
    maximumBytes of tiles (a coarser order halves the pixels on the sky and
    on the spectral axis), or the space order given."""
    layout = surveyLayout(record)
    width, depth = layout["width"], layout["depth"]
    try:
        bitpix = abs(int(float(record.get("hips_pixel_bitpix", -32))))
    except (TypeError, ValueError):
        bitpix = 32
    orders = [order] if order is not None else range(layout["order"], layout["minimumOrder"] - 1, -1)
    for order in orders:
        frequencyOrder = layout["frequencyOrder"] - (layout["order"] - order)
        channelOrder = frequencyOrder + layout["depthOrder"]
        first = frequencyHash(frequencyMinimum, channelOrder)
        last = frequencyHash(frequencyMaximum, channelOrder)
        pixel = cellSize(order + layout["widthOrder"])
        cells = discCells(order, ra, dec, radius + pixel)
        frequencyCells = list(range(first >> layout["depthOrder"], (last >> layout["depthOrder"]) + 1))
        tilesBytes = len(cells) * len(frequencyCells) * width * width * depth * bitpix // 8
        if tilesBytes <= maximumBytes or order <= layout["minimumOrder"]:
            break
    if tilesBytes > maximumBytes:
        raise SurveyError("The cutout is too large: make the radius or the spectral range smaller "
                          f"({tilesBytes / 1.e9:.1f} GB of tiles).", "input")
    size = int(math.ceil(2. * radius / pixel)) + 1
    if size > maximumPixels:
        pixel = 2. * radius / (maximumPixels - 1)
        size = maximumPixels
    size += 1 - size % 2  # odd: the centre on a pixel
    cubeBytes = (last - first + 1) * size * size * 4
    if cubeBytes > maximumBytes:
        raise SurveyError("The cutout is too large: make the radius or the spectral range smaller "
                          f"({cubeBytes / 1.e9:.1f} GB).", "input")
    return {
        "order": order, "frequencyOrder": frequencyOrder, "channelOrder": channelOrder,
        "firstChannel": first, "channels": last - first + 1, "cells": [int(cell) for cell in cells],
        "frequencyCells": frequencyCells, "pixel": pixel, "size": size, "tilesBytes": tilesBytes,
        "ra": ra, "dec": dec, "radius": radius, "depth": depth, "depthOrder": layout["depthOrder"],
    }


def outputWcs(plan):
    from astropy.wcs import WCS
    wcs = WCS(naxis=2)
    wcs.wcs.ctype = ["RA---TAN", "DEC--TAN"]
    wcs.wcs.cunit = ["deg", "deg"]
    wcs.wcs.crval = [plan["ra"], plan["dec"]]
    wcs.wcs.crpix = [(plan["size"] + 1) / 2., (plan["size"] + 1) / 2.]
    wcs.wcs.cdelt = [-plan["pixel"], plan["pixel"]]
    return wcs


def channelFrequencies(plan):
    """The middle frequencies (Hz) of the channels of a cutout."""
    return [frequencyOfHash(plan["firstChannel"] + channel + 0.5, plan["channelOrder"])
            for channel in range(plan["channels"])]


def assembleCutout(plan, tiles, progress=None):
    """The cube (channels, size, size; NaN where no data) of a cutout from
    its tiles: tiles(cell, frequencyCell) is an iterable of (cell,
    frequencyCell, header, data) with data None for a missing tile (any
    order: e.g. as they are downloaded). Nearest pixel of the tiles."""
    import numpy
    from astropy.wcs import WCS
    size, channels, depth = plan["size"], plan["channels"], plan["depth"]
    cube = numpy.full((channels, size, size), numpy.nan, dtype=numpy.float32)
    columns, rows = numpy.meshgrid(numpy.arange(size), numpy.arange(size))
    columns, rows = columns.ravel(), rows.ravel()
    ra, dec = outputWcs(plan).pixel_to_world_values(columns, rows)
    owners = healpixIndex(plan["order"], ra, dec)
    places = {}
    total = len(plan["cells"]) * len(plan["frequencyCells"])
    done = 0
    for cell, frequencyCell, header, data in tiles:
        done += 1
        if progress:
            progress(done, total)
        if data is None:
            continue
        if cell not in places:
            # the pixels of the cutout in this cell, in the pixels of the
            # tile (celestial WCS of the tile: HPX)
            where = numpy.flatnonzero(owners == cell)
            with warnings.catch_warnings():
                warnings.simplefilter("ignore")
                x, y = WCS(header, naxis=2).world_to_pixel_values(ra[where], dec[where])
            x = numpy.clip(numpy.rint(x), 0, data.shape[-1] - 1).astype(numpy.int64)
            y = numpy.clip(numpy.rint(y), 0, data.shape[-2] - 1).astype(numpy.int64)
            places[cell] = (rows[where], columns[where], y, x)
        outputRows, outputColumns, tileRows, tileColumns = places[cell]
        if data.ndim == 2:
            data = data[numpy.newaxis]
        for plane in range(min(depth, data.shape[0])):
            channel = frequencyCell * depth + plane - plan["firstChannel"]
            if 0 <= channel < channels:
                cube[channel, outputRows, outputColumns] = data[plane, tileRows, tileColumns]
    return cube


def restFrequency(record):
    """The rest frequency (Hz) of a survey: obs_restfreq, or the HI line
    for a survey of HI (21 cm, also redshifted); None if not known."""
    try:
        return float(record["obs_restfreq"])
    except (KeyError, TypeError, ValueError):
        pass
    try:
        low = SPEED_OF_LIGHT / float(record["em_max"])
        high = SPEED_OF_LIGHT / float(record["em_min"])
    except (KeyError, TypeError, ValueError, ZeroDivisionError):
        return None
    if 1.0e9 < low <= HI_REST_FREQUENCY * 1.001 and high > HI_REST_FREQUENCY * 0.95:
        return HI_REST_FREQUENCY
    return None


def wavelengthAxis(plan, record):
    """True if a cutout has a wavelength axis: a survey of the infrared,
    optical or ultraviolet (above WAVELENGTH_FREQUENCY) without a rest
    frequency. Its channels are then in increasing wavelength (the cube of
    assembleCutout reversed: cutoutData)."""
    return restFrequency(record) is None and min(channelFrequencies(plan)) > WAVELENGTH_FREQUENCY


def cutoutData(plan, record, cube):
    """The cube of assembleCutout in the channel order of cutoutHeader."""
    return cube[::-1] if wavelengthAxis(plan, record) else cube


def cutoutHeader(plan, record, target=None):
    """The FITS header of a cutout: TAN on the sky, linear frequency (radio)
    or vacuum wavelength (infrared, optical and ultraviolet surveys without a
    line: wavelengthAxis). The HiPS3D channels are uniform in log frequency:
    the largest error of the linear axis is written in the history."""
    from astropy.io import fits
    header = outputWcs(plan).to_header()
    frequencies = channelFrequencies(plan)
    wavelength = wavelengthAxis(plan, record)
    if wavelength:
        values = [SPEED_OF_LIGHT / frequency for frequency in reversed(frequencies)]
    else:
        values = frequencies
    first = values[0]
    if len(values) > 1:
        step = (values[-1] - first) / (len(values) - 1)
    else:
        # one channel: the width of a channel (the next one, in frequency)
        nextFrequency = frequencyOfHash(plan["firstChannel"] + 1.5, plan["channelOrder"])
        step = nextFrequency - first if not wavelength else first - SPEED_OF_LIGHT / nextFrequency
    error = max(abs(first + index * step - value) for index, value in enumerate(values)) / abs(step)
    header = fits.Header([card for card in header.cards if card.keyword not in ("DATEREF", "MJDREF", "MJDREFI",
                                                                               "MJDREFF", "LATPOLE", "LONPOLE",
                                                                               "WCSAXES")])
    if wavelength:
        header["CTYPE3"] = ("WAVE", "vacuum wavelength (linear; the HiPS has log frequency)")
        header["CUNIT3"] = "m"
    else:
        header["CTYPE3"] = ("FREQ", "frequency (linear; the HiPS has log frequency)")
        header["CUNIT3"] = "Hz"
    header["CRPIX3"] = 1.
    header["CRVAL3"] = first
    header["CDELT3"] = step
    rest = restFrequency(record)
    if rest:
        header["RESTFRQ"] = (rest, "Hz")
    if target:
        header["OBJECT"] = str(target)[:68]
    header["ORIGIN"] = "SlicerAstro (cutout of a CDS HiPS3D)"
    header["HIPS_ID"] = str(record.get("ID", ""))[:68]
    header["HIPSORD"] = (plan["order"], "space order of the tiles")
    header["HIPSFORD"] = (plan["frequencyOrder"], "frequency order of the tiles")
    for key, keyword in (("obs_title", "TITLE"), ("bib_reference", "REFERENC")):
        if record.get(key):
            header[keyword] = str(record[key])[:68]
    header["HISTORY"] = "Cut out of the HiPS3D tiles (nearest pixel) of " + str(record.get("hips_service_url", ""))
    header["HISTORY"] = f"Linear {'wavelength' if wavelength else 'frequency'} axis: largest error {error:.3f} channel"
    header["COMMENT"] = "The HiPS gives no unit of the values (e.g. K for HI surveys, Jy/beam for interferometers)."
    return header


# --------------------------------------------------------------------------
# pictures

# a dark to light colour map (magma-like): anchors (value, r, g, b)
COLOURS = ((0., 0, 0, 4), (0.13, 28, 16, 68), (0.25, 79, 18, 123), (0.38, 129, 37, 129), (0.5, 181, 54, 122),
           (0.63, 229, 80, 100), (0.75, 251, 135, 97), (0.88, 254, 194, 135), (1., 252, 253, 191))


def peakPicture(cube):
    """An RGB picture (rows from the north, uint8) of the peak along the
    spectral axis of a cube (channels, rows from the south, columns):
    square root stretch between percentiles, magma-like colours."""
    import numpy
    with warnings.catch_warnings():
        warnings.simplefilter("ignore")
        peak = numpy.nanmax(cube, axis=0) if cube.ndim == 3 else cube
    finite = numpy.isfinite(peak)
    if not finite.any():
        return None
    low, high = numpy.percentile(peak[finite], [1., 99.7])
    scaled = numpy.zeros(peak.shape)
    if high > low:
        scaled = numpy.sqrt(numpy.clip((numpy.where(finite, peak, low) - low) / (high - low), 0., 1.))
    anchors = numpy.array(COLOURS, dtype=float)
    picture = numpy.stack([numpy.interp(scaled, anchors[:, 0], anchors[:, channel]) for channel in (1, 2, 3)], axis=-1)
    return numpy.ascontiguousarray(picture[::-1].round().astype(numpy.uint8))


def encodePng(picture):
    """PNG bytes of an RGB picture (rows, columns, 3; uint8)."""
    import struct
    import zlib
    height, width = picture.shape[:2]
    raw = b"".join(b"\x00" + picture[row].tobytes() for row in range(height))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff)

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))
