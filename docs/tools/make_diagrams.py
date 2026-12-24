"""The diagrams of the architecture page, drawn with the theme of SlicerAstro:
its colours (qSlicerAstroTheme.cxx, dark mode), its fonts (a subset is
embedded in each file) and its icons. Needs fonttools and brotli:

    pip install fonttools brotli
    python3 docs/tools/make_diagrams.py [name ...]

writes docs/images/architecture_*.svg. A text wider than its box is an error.

Colours: amber, user interface; green, computation; cyan, data; grey, 3D
Slicer and the other projects.
"""

import base64
import io
import os
import re
import sys
from xml.sax.saxutils import escape

from fontTools.subset import Options, Subsetter
from fontTools.ttLib import TTFont

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
IMAGES = os.path.join(ROOT, "docs", "images")
WIDGETS = os.path.join(ROOT, "AstroVolume", "Widgets")
ICONS = os.path.join(WIDGETS, "Resources", "Icons", "Astro")
FONTS = os.path.join(WIDGETS, "Resources", "Fonts")

TOKENS = dict(re.findall(r'\{"([a-z-]+)", "(#[0-9A-F]{6})", ',
                         open(os.path.join(WIDGETS, "qSlicerAstroTheme.cxx"), encoding="utf-8").read()))
KINDS = {"ui": TOKENS["accent"], "logic": TOKENS["ok"], "data": TOKENS["data"], "base": TOKENS["subtle"]}
KIND_NAMES = {"ui": "user interface", "logic": "computation", "data": "data", "base": "3D Slicer, other projects"}

# weight -> (family, CSS weight, file)
FACES = {"regular": ("Atkinson Hyperlegible Next", 400, "AtkinsonHyperlegibleNext-Regular.ttf"),
         "bold": ("Atkinson Hyperlegible Next", 600, "AtkinsonHyperlegibleNext-SemiBold.ttf"),
         "mono": ("Atkinson Hyperlegible Mono", 400, "AtkinsonHyperlegibleMono-Regular.ttf")}
LOADED = {face: TTFont(os.path.join(FONTS, name)) for face, (family, weight, name) in FACES.items()}


def textWidth(text, size, face="regular"):
    font = LOADED[face]
    cmap, metrics = font.getBestCmap(), font["hmtx"]
    # (Greek letters and signs are not in the font: the browser takes them from another one)
    return sum(metrics[cmap[ord(c)]][0] if ord(c) in cmap else 0.62 * font["head"].unitsPerEm
               for c in text) * size / font["head"].unitsPerEm


class Diagram:
    """An SVG file: the background of the Workbench, a title bar, the parts."""

    def __init__(self, name, title, icon, width, height, description, legend=(), group="architecture"):
        self.name, self.width, self.height, self.group = name, width, height, group
        self.description = description
        self.parts = []
        self.characters = {face: set() for face in FACES}
        self.icon(icon, 26, 20, 26, TOKENS["accent"])
        self.text(62, 40, title, 21, "bold")
        x = width - 24
        for kind in reversed(legend):
            label = KIND_NAMES[kind]
            x -= textWidth(label, 14)
            self.text(x, 38, label, 14, color="muted")
            x -= 16
            self.parts.append(f'<rect x="{x:.1f}" y="28" width="10" height="10" rx="3" fill="{KINDS[kind]}"/>')
            x -= 18
        self.parts.append(f'<path d="M0 62H{width}" stroke="{TOKENS["line"]}"/>')

    # -- marks -----------------------------------------------------------
    def text(self, x, y, text, size=15, face="regular", color="text", anchor="start", fit=None):
        width = textWidth(text, size, face)
        if fit is not None and width > fit:
            raise ValueError(f"{self.name}: \"{text}\" is {width:.0f} wide, its box {fit:.0f}")
        self.characters[face].update(text)
        family, weight, _ = FACES[face]
        fill = TOKENS.get(color, color)
        style = "m" if face == "mono" else ("b" if face == "bold" else "r")
        self.parts.append(f'<text class="{style}" x="{x:.1f}" y="{y:.1f}" font-size="{size}" fill="{fill}"'
                          + (f' text-anchor="{anchor}"' if anchor != "start" else "") + f'>{escape(text)}</text>')
        return width

    def icon(self, name, x, y, size, color):
        svg = open(os.path.join(ICONS, name + ".svg"), encoding="utf-8").read()
        inner = re.search(r"<svg[^>]*>(.*)</svg>", svg, re.S).group(1)
        head = re.search(r"<svg[^>]*>", svg).group(0)
        stroke = 'stroke="currentColor" ' if 'stroke="currentColor"' in head else ""
        width = re.search(r'stroke-width="([\d.]+)"', head).group(1)
        self.parts.append(f'<g transform="translate({x:.1f} {y:.1f}) scale({size / 24:.4f})" color="{color}" fill="none" '
                          f'{stroke}stroke-width="{width}" stroke-linecap="round" stroke-linejoin="round">{inner}</g>')

    def box(self, x, y, w, h, kind=None, radius=10, fill="panel", strong=False, dashed=False):
        stroke = KINDS[kind] if kind and strong else TOKENS["line-strong"]
        dash = ' stroke-dasharray="5 4"' if dashed else ""
        fill = TOKENS.get(fill, fill)
        self.parts.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{radius}" fill="{fill}" '
                          f'stroke="{stroke}" stroke-width="{1.5 if strong else 1}"{dash}/>')

    def image(self, x, y, w, h, png, transform=None, opacity=1.):
        """A picture (the bytes of a PNG file) in a rectangle."""
        self.parts.append(f'<image x="{x:.1f}" y="{y:.1f}" width="{w:.1f}" height="{h:.1f}" preserveAspectRatio="none"'
                          + (f' transform="{transform}"' if transform else "") + (f' opacity="{opacity}"' if opacity < 1. else "")
                          + f' href="data:image/png;base64,{base64.b64encode(png).decode()}"/>')

    def tint(self, x, y, w, h, kind, opacity=0.08, radius=10):
        self.parts.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{radius}" '
                          f'fill="{KINDS[kind]}" fill-opacity="{opacity}"/>')

    def card(self, x, y, w, h, kind, title, lines=(), icon=None, size=16, lineSize=14, strong=False):
        """A card of the Workbench: an icon, a title and lines of text."""
        self.box(x, y, w, h, kind, strong=strong)
        left = x + 14
        if icon:
            self.tint(x + 12, y + 12, 34, 34, kind, 0.14, 8)
            self.icon(icon, x + 17, y + 17, 24, KINDS[kind])
            left = x + 56
        self.text(left, y + (25 if icon else 27), title, size, "bold", fit=x + w - 10 - left)
        for k, line in enumerate(lines):
            self.text(left if icon else x + 14, y + 45 + k * 19, line, lineSize, color="muted",
                      fit=x + w - 8 - left)

    def pill(self, x, y, text, kind, size=13.5):
        w = textWidth(text, size) + 20
        self.parts.append(f'<rect x="{x:.1f}" y="{y:.1f}" width="{w:.1f}" height="24" rx="12" fill="{KINDS[kind]}" '
                          f'fill-opacity="0.13" stroke="{KINDS[kind]}" stroke-opacity="0.45"/>')
        self.text(x + 10, y + 16.8, text, size, color=KINDS[kind] if kind != "base" else "muted")
        return w

    def badge(self, x, y, number, kind):
        self.parts.append(f'<circle cx="{x}" cy="{y}" r="11" fill="{KINDS[kind]}"/>')
        self.text(x, y + 4.8, str(number), 14, "bold", "on-accent", "middle")

    def line(self, points, kind="base", end="arrow", start=None, dashed=False, width=1.8, radius=10):
        """A line through points, its corners rounded. Ends: arrow, inherit (a
        hollow triangle), whole (a filled diamond, at the owner)."""
        d = f"M{points[0][0]} {points[0][1]}"
        for k in range(1, len(points) - 1):
            (x0, y0), (x1, y1), (x2, y2) = points[k - 1:k + 2]
            before, after = abs(x1 - x0) + abs(y1 - y0), abs(x2 - x1) + abs(y2 - y1)
            r = min(radius, before / 2, after / 2)
            ax, ay = x1 - (x1 - x0) / before * r, y1 - (y1 - y0) / before * r
            bx, by = x1 + (x2 - x1) / after * r, y1 + (y2 - y1) / after * r
            d += f"L{ax:.1f} {ay:.1f}Q{x1} {y1} {bx:.1f} {by:.1f}"
        d += f"L{points[-1][0]} {points[-1][1]}"
        marks = (f' marker-end="url(#{end}-{kind})"' if end else "") + (f' marker-start="url(#{start}-{kind})"' if start else "")
        dash = ' stroke-dasharray="6 5"' if dashed else ""
        self.parts.append(f'<path d="{d}" fill="none" stroke="{KINDS[kind]}" stroke-width="{width}"{dash}{marks}/>')

    def label(self, x, y, text, size=14, color="muted", anchor="middle"):
        """The text of a line, on the background."""
        w = textWidth(text, size) + 10
        left = {"middle": x - w / 2, "start": x - 5, "end": x - w + 5}[anchor]
        self.parts.append(f'<rect x="{left:.1f}" y="{y - size + 1:.1f}" width="{w:.1f}" height="{size + 5}" rx="4" '
                          f'fill="{TOKENS["bg"]}"/>')
        self.text(x, y, text, size, color=color, anchor=anchor)

    # -- UML ---------------------------------------------------------------
    def umlClass(self, x, y, w, kind, name, stereotype=None, members=(), methods=(), size=15, memberSize=13):
        """A class of a UML class diagram; its height."""
        header = 46 if stereotype else 34
        rows = [part for part in (members, methods) if part]
        h = header + sum(12 + 18 * len(part) for part in rows)
        self.box(x, y, w, h, kind, 8, strong=True)
        self.parts.append(f'<path d="M{x + 1} {y + header}V{y + 8}a7 7 0 0 1 7-7h{w - 16}a7 7 0 0 1 7 7V{y + header}z" '
                          f'fill="{KINDS[kind]}" fill-opacity="0.14"/>')
        if stereotype:
            self.text(x + w / 2, y + 17, f"\u00ab{stereotype}\u00bb", 13, color=KINDS[kind], anchor="middle", fit=w - 12)
        self.text(x + w / 2, y + header - 12, name, size, "bold", anchor="middle", fit=w - 12)
        top = y + header
        for part in rows:
            self.parts.append(f'<path d="M{x} {top}H{x + w}" stroke="{KINDS[kind]}" stroke-opacity="0.45"/>')
            for k, row in enumerate(part):
                self.text(x + 11, top + 20 + 18 * k, row, memberSize, "mono", "muted", fit=w - 18)
            top += 12 + 18 * len(part)
        return h

    # -- file --------------------------------------------------------------
    def fontFace(self, face):
        family, weight, name = FACES[face]
        font = TTFont(os.path.join(FONTS, name))
        options = Options()
        options.flavor = "woff2"
        options.layout_features = ["kern"]
        options.notdef_outline = True
        subsetter = Subsetter(options)
        subsetter.populate(text="".join(sorted(self.characters[face])))
        subsetter.subset(font)
        font.flavor = "woff2"
        # (the same file for the same diagram)
        font["head"].modified = font["head"].created
        font.recalcTimestamp = False
        data = io.BytesIO()
        font.save(data)
        return (f"@font-face{{font-family:'{family}';font-weight:{weight};"
                f"src:url(data:font/woff2;base64,{base64.b64encode(data.getvalue()).decode()}) format('woff2')}}")

    def write(self):
        markers = ""
        for kind, color in KINDS.items():
            markers += (
                f'<marker id="arrow-{kind}" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="11" markerHeight="11" '
                f'markerUnits="userSpaceOnUse" orient="auto-start-reverse"><path d="M1 1L9 5L1 9" fill="none" stroke="{color}" '
                f'stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round"/></marker>'
                f'<marker id="inherit-{kind}" viewBox="0 0 16 16" refX="15" refY="8" markerWidth="16" markerHeight="16" '
                f'markerUnits="userSpaceOnUse" orient="auto-start-reverse"><path d="M1 1L15 8L1 15z" fill="{TOKENS["bg"]}" '
                f'stroke="{color}" stroke-width="1.6" stroke-linejoin="round"/></marker>'
                f'<marker id="whole-{kind}" viewBox="0 0 20 12" refX="19" refY="6" markerWidth="20" markerHeight="12" '
                f'markerUnits="userSpaceOnUse" orient="auto-start-reverse"><path d="M1 6L10 1L19 6L10 11z" fill="{color}"/></marker>')
        faces = "".join(self.fontFace(face) for face in FACES if self.characters[face])
        body = "\n  ".join(self.parts)
        svg = (
            f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {self.width} {self.height}" role="img" '
            f'aria-label="{escape(self.description, {chr(34): "&quot;"})}">\n'
            f"  <!-- made by docs/tools/{os.path.basename(sys.argv[0])}; fonts: Atkinson Hyperlegible (SIL OFL 1.1) -->\n"
            f"  <defs><style>{faces}"
            f"text{{font-family:'Atkinson Hyperlegible Next',Lato,Helvetica,Arial,sans-serif;font-weight:400}}"
            f".b{{font-weight:600}}.m{{font-family:'Atkinson Hyperlegible Mono',Menlo,Consolas,monospace}}</style>"
            f'<radialGradient id="glow" cx="0" cy="0" r="1"><stop offset="0" stop-color="{TOKENS["accent"]}" stop-opacity="0.10"/>'
            f'<stop offset="1" stop-color="{TOKENS["accent"]}" stop-opacity="0"/></radialGradient>'
            f'<clipPath id="frame"><rect width="{self.width}" height="{self.height}" rx="14"/></clipPath>{markers}</defs>\n'
            f'  <rect width="{self.width}" height="{self.height}" rx="14" fill="{TOKENS["bg"]}"/>\n'
            f'  <ellipse cx="40" cy="0" rx="420" ry="190" fill="url(#glow)" clip-path="url(#frame)"/>\n  {body}\n</svg>\n')
        path = os.path.join(IMAGES, f"{self.group}_{self.name}.svg")
        with open(path, "w", encoding="utf-8") as file:
            file.write(svg)
        print(f"{path} {len(svg) // 1024} KB")


#
# the diagrams
#

def layers():
    d = Diagram("layers", "The layers of SlicerAstro", "layers", 960, 800,
                "Five layers: user interface, computation, data, libraries, platform. Each layer uses only the layers below it",
                ("ui", "logic", "data", "base"))
    rows = [
        ("ui", "User interface", ("Qt widgets,", "C++ and Python"), [
            ("module-workbench", "AstroWorkbench", ("the main window", "(Python)")),
            ("tabProcess", "Module panels", ("one for each", "processing step")),
            ("settings", "Shared widgets", ("theme, sections,", "cards, settings")),
            ("module-sky-search-vo", "Sky search", ("archives, SAMP,", "downloads"))]),
        ("logic", "Computation", ("logic classes, C++,", "no widgets"), [
            ("module-moment-maps", "Module logics", ("smoothing, moment maps, profiles,", "PV diagrams, models, reprojection")),
            ("module-volume", "AstroVolume logic", ("masks, contours, display, noise,", "measurements, background jobs"))]),
        ("data", "Data", ("MRML nodes", "in one scene"), [
            ("cube3d", "Cubes, images", ("voxels, header,", "coordinates")),
            ("tabMask", "Segmentations", ("masks and", "contours")),
            ("tabMeasure", "Markups, tables", ("measurements,", "catalogues")),
            ("list", "Parameters", ("the settings of", "each panel"))]),
        ("logic", "Libraries", ("VTK classes, no", "scene, no widgets"), [
            ("file", "vtkFits", ("FITS files",)),
            ("compass", "vtkAstroCoordinates", ("sky and spectral frames",)),
            ("module-reproject", "vtkAstroReproject", ("grids, mosaics, beams",)),
            ("smoothing", "vtkAstroImageFilters", ("smoothing, CPU",)),
            ("chip", "vtkOpenGLFilters", ("smoothing, GPU",))]),
    ]
    y = 84
    for index, (kind, name, notes, cards) in enumerate(rows):
        h = 98 if index < 3 else 168
        d.tint(16, y - 8, 928, h + 16, kind, 0.05, 12)
        d.parts.append(f'<rect x="16" y="{y - 8}" width="4" height="{h + 16}" rx="2" fill="{KINDS[kind]}"/>')
        d.text(34, y + 26, name, 18, "bold")
        for k, note in enumerate(notes):
            d.text(34, y + 48 + 18 * k, note, 14, color="muted", fit=134)
        left, width, gap = 172, 764, 8
        for k, (icon, title, lines) in enumerate(cards):
            # (the five libraries on two rows)
            row, column = (0, k) if index < 3 or k < 3 else (1, k - 3)
            columns = len(cards) if index < 3 else 3 - row
            w = (width - gap * (columns - 1)) / columns
            cy = y + 6 + row * 82
            d.card(round(left + column * (w + gap), 1), cy, round(w, 1), 86 if index < 3 else 74,
                   kind, title, lines, icon, 15)
        y += h + 34
        if index < 4:
            d.line([(92, y - 25), (92, y - 9)], "base", width=1.6)
    d.tint(16, y - 8, 928, 108, "base", 0.07, 12)
    d.parts.append(f'<rect x="16" y="{y - 8}" width="4" height="108" rx="2" fill="{KINDS["base"]}"/>')
    d.text(34, y + 26, "Platform", 18, "bold")
    d.text(34, y + 48, "other projects", 14, color="muted")
    for k, (label, names) in enumerate([("application", ("3D Slicer", "VTK", "Qt", "Python", "SlicerVirtualReality")),
                                        ("astronomy", ("CFITSIO", "WCSLIB", "ERFA", "3DBarolo", "astropy", "pyvo"))]):
        d.text(172, y + 27 + 42 * k, label, 14, color="muted")
        x = 268
        for name in names:
            x += d.pill(x, y + 10 + 42 * k, name, "base", 14) + 8
    return d


def loop():
    d = Diagram("loop", "How the parts work together", "reset", 960, 476,
                "The scene is in the middle: the user interface writes parameters and starts logics, the logics put the results in "
                "the scene, and the views and the panels follow the events of the scene", ("ui", "logic", "data"))
    d.box(362, 92, 236, 360, "data", 12, strong=True)
    d.tint(362, 92, 236, 360, "data", 0.06, 12)
    d.icon("cube3d", 378, 106, 28, KINDS["data"])
    d.text(416, 127, "MRML scene", 19, "bold")
    for k, name in enumerate(("cubes, images, maps", "display settings, WCS", "masks and contours", "markups", "tables, catalogues",
                              "parameters")):
        d.box(378, 148 + 42 * k, 204, 34, radius=8, fill="raised")
        d.text(392, 170 + 42 * k, name, 15)
    d.text(480, 417, "one copy of the data,", 14, color="muted", anchor="middle")
    d.text(480, 436, "used by all the parts", 14, color="muted", anchor="middle")

    d.card(24, 92, 220, 112, "ui", "User interface", ("panels and Workbench:", "the user chooses the", "data and the settings"), "tabProcess", 17, strong=True)
    d.card(24, 340, 220, 112, "logic", "Logic", ("computes in a worker", "thread, with progress", "and cancel"), "run", 17, strong=True)
    d.card(716, 92, 220, 112, "ui", "Views", ("slice, 3D and plot views,", "axes, beams, colour", "bars"), "layout4", 17, strong=True)
    d.card(716, 340, 220, 112, "base", "Files", ("FITS cubes, images and", "masks, catalogues,", "scenes"), "fileData", 17, strong=True)

    d.line([(244, 122), (362, 122)], "ui")
    d.badge(303, 122, 1, "ui")
    d.text(303, 101, "parameters", 14, color="muted", anchor="middle")
    d.line([(362, 190), (244, 190)], "data")
    d.badge(303, 190, 5, "data")
    d.text(303, 217, "events", 14, color="muted", anchor="middle")
    d.line([(134, 204), (134, 340)], "ui")
    d.badge(134, 272, 2, "ui")
    d.text(152, 277, "start", 14, color="muted")
    d.line([(362, 370), (244, 370)], "data")
    d.badge(303, 370, 3, "data")
    d.text(303, 349, "voxels, WCS", 14, color="muted", anchor="middle")
    d.line([(244, 424), (362, 424)], "logic")
    d.badge(303, 424, 4, "logic")
    d.text(303, 451, "results", 14, color="muted", anchor="middle")
    d.line([(598, 156), (716, 156)], "data")
    d.badge(657, 156, 5, "data")
    d.text(657, 135, "events", 14, color="muted", anchor="middle")
    d.line([(716, 404), (598, 404)], "base", start="arrow")
    d.text(657, 390, "load, save", 14, color="muted", anchor="middle")
    return d


def modules():
    d = Diagram("modules", "The modules", "grid", 960, 890,
                "AstroWorkbench shows the panels of the processing modules. All of them use AstroVolume. The PV modules also use "
                "AstroMomentMaps, and AstroReproject gives its reprojection to AstroVolume", ("ui", "logic", "data", "base"))
    d.card(24, 84, 912, 62, "ui", "AstroWorkbench",
           ("The main window. It shows the panels of the modules below in its inspector.",), "module-workbench", 17, strong=True)
    d.line([(480, 146), (480, 182)], "ui")
    d.label(494, 169, "shows", anchor="start")
    tiles = [("module-smoothing", "AstroSmoothing", "filters that bring out faint gas", ("vtkAstroImageFilters", "vtkOpenGLFilters")),
             ("module-masking", "AstroMasking", "crop, blank, mask a cube", ()),
             ("module-statistics", "AstroStatistics", "noise, flux, extremes", ()),
             ("module-profiles", "AstroProfiles", "spectra, line widths, fluxes", ()),
             ("module-moment-maps", "AstroMomentMaps", "intensity, velocity, dispersion", ()),
             ("module-modelling", "AstroModeling", "tilted-ring models", ("3DBarolo",)),
             ("module-pv-slice", "AstroPVSlice", "PV slice along a line", ()),
             ("module-pv-diagram", "AstroPVDiagram", "PV diagram along a curve", ()),
             ("module-reproject", "AstroReproject", "grids, mosaics, beams", ("vtkAstroReproject",))]
    d.tint(16, 182, 928, 366, "logic", 0.05, 12)
    for k, (icon, name, note, uses) in enumerate(tiles):
        row, column = divmod(k, 3)
        x, y = 28 + column * 306, 194 + row * 126
        d.card(x, y, 292, 90, "logic", name, (note,), icon)
        left = x + 12
        for use in uses:
            left += d.pill(left, y + 58, use, "base" if use == "3DBarolo" else "logic", 13) + 6
    d.line([(480, 446), (480, 410)], "logic", dashed=True)
    d.line([(174, 446), (174, 428), (400, 428), (400, 410)], "logic", dashed=True, radius=8)
    d.label(494, 433, "use its logic", anchor="start")
    d.line([(300, 548), (300, 602)], "logic")
    d.label(314, 580, "all use AstroVolume", anchor="start")
    d.line([(786, 536), (786, 602)], "logic", dashed=True)
    d.label(772, 580, "reprojects the contours", anchor="end")

    d.box(24, 602, 912, 142, "data", 12, strong=True)
    d.tint(24, 602, 912, 142, "data", 0.05, 12)
    d.icon("module-volume", 40, 614, 28, KINDS["data"])
    d.text(78, 635, "AstroVolume", 18, "bold")
    d.text(196, 635, "the common part: the data, how they are drawn, and what the panels share", 15, color="muted")
    parts = [("data", "MRML", ("nodes, FITS", "reading, writing")), ("data", "MRMLDM", ("axes, beams and", "colour bars")),
             ("logic", "Logic", ("masks, contours,", "display")), ("ui", "Widgets", ("theme, sections,", "background jobs")),
             ("ui", "EditorEffects", ("Cloud Lasso",))]
    for k, (kind, name, lines) in enumerate(parts):
        x = 40 + k * 177
        d.box(x, 654, 170, 76, radius=8, fill="raised")
        d.parts.append(f'<rect x="{x}" y="662" width="3" height="60" rx="1.5" fill="{KINDS[kind]}"/>')
        d.text(x + 14, 676, name, 15, "bold")
        for n, line in enumerate(lines):
            d.text(x + 14, 696 + 18 * n, line, 14, color="muted", fit=150)
    d.line([(480, 784), (480, 744)], "ui")
    d.label(494, 769, "use", anchor="start")
    others = [("module-sky-search-vo", "AstroVO", ("sky search,", "SAMP")), ("module-sofia-sources", "AstroSoFiA-", ("Catalog: source", "catalogues")),
              ("module-sample-data", "AstroSample-", ("Data: example", "cubes")), ("module-welcome", "SlicerAstro-", ("Welcome: the", "start page")),
              ("module-data-probe", "SlicerAstro-", ("DataProbe: the", "WCS readout"))]
    for k, (icon, name, lines) in enumerate(others):
        d.card(24 + k * 184, 784, 176, 86, "ui", name, lines, icon, 15)
    return d


def moduleClasses():
    d = Diagram("module_classes", "A module: AstroMomentMaps", "module-moment-maps", 960, 760,
                "Class diagram of AstroMomentMaps: the module creates the logic and the widget; the widget edits the parameters node "
                "and starts the logic; the logic uses the AstroVolume logic", ("ui", "logic", "data", "base"))
    left, right, w = 40, 548, 372
    for x, y, kind, base in ((left, 84, "ui", "qSlicerLoadableModule"), (right, 84, "ui", "qSlicerAbstractModuleWidget"),
                             (left, 356, "logic", "vtkSlicerModuleLogic"), (right, 356, "data", "vtkMRMLNode")):
        d.umlClass(x + 56, y, w - 112, "base", base)
        d.line([(x + w / 2, y + 66), (x + w / 2, y + 34)], "base", "inherit")
    d.umlClass(left, 150, w, "ui", "qSlicerAstroMomentMapsModule", "plugin", (),
               ("setup()", "createLogic()", "createWidgetRepresentation()", "dependencies()"))
    d.umlClass(right, 150, w, "ui", "qSlicerAstroMomentMapsModuleWidget", "panel", (),
               ("setMRMLScene(scene)", "onCalculate()", "finishCalculation(success, ...)"))
    d.umlClass(left, 422, w, "logic", "vtkSlicerAstroMomentMapsLogic", "computation", (),
               ("SetAstroVolumeLogic(logic)", "StartCalculateMomentMaps(node, done)", "CalculateMomentMaps(node) : bool"))
    d.umlClass(right, 422, w, "data", "vtkMRMLAstroMomentMapsParametersNode", "saved in the scene",
               ("InputVolumeNodeID", "MaskSegmentationNodeID, MaskSegmentID", "GenerateZero, GenerateFirst, ...", "ZeroMomentVolumeNodeID, ...",
                "Status : progress, -1 to cancel"))
    d.line([(412, 190), (548, 190)], "ui", dashed=True)
    d.label(480, 181, "creates")
    d.line([(68, 280), (68, 422)], "ui", dashed=True)
    d.label(58, 340, "creates", anchor="start")
    d.line([(892, 262), (892, 422)], "ui")
    d.label(888, 340, "edits, observes")
    d.line([(548, 236), (480, 236), (480, 452), (412, 452)], "ui")
    d.label(480, 340, "starts")
    d.line([(412, 500), (548, 500)], "logic")
    d.label(480, 491, "reads, writes")
    d.umlClass(left, 640, w, "logic", "vtkSlicerAstroVolumeLogic", "shared by all the modules", (),
               ("StartInBackground(label, work, ...)",))
    d.line([(226, 534), (226, 640)], "logic")
    d.label(226, 594, "uses")
    d.box(right, 632, w, 104, radius=10, fill="panel", dashed=True)
    d.line([(right + 18, 656), (right + 62, 656)], "base", "inherit")
    d.text(right + 76, 661, "inherits from", 14, color="muted")
    d.line([(right + 18, 684), (right + 62, 684)], "base")
    d.text(right + 76, 689, "calls or refers to", 14, color="muted")
    d.line([(right + 18, 712), (right + 62, 712)], "base", dashed=True)
    d.text(right + 76, 717, "creates", 14, color="muted")
    return d


def dataClasses():
    d = Diagram("data_classes", "The data in the scene", "cube3d", 960, 850,
                "Class diagram of the MRML nodes: an astro volume has a display node with the WCS and a storage node, and refers to its "
                "mask and contours, which are segmentations of 3D Slicer", ("data", "base"))
    w, xs = 282, (16, 339, 662)
    for x, base in zip(xs, ("vtkMRMLStorageNode", "vtkMRMLScalarVolumeNode", "vtkMRMLScalarVolumeDisplayNode")):
        d.umlClass(x, 84, w, "base", base)
        d.line([(x + w / 2, 150), (x + w / 2, 118)], "base", "inherit")
    d.umlClass(xs[0], 150, w, "data", "vtkMRMLAstroVolumeStorageNode", "FITS cube or image", (),
               ("PrepareWrite(node)", "FinishWrite(node, write)"))
    d.umlClass(xs[1], 150, w, "data", "vtkMRMLAstroVolumeNode", "cube, image or map",
               ("ImageData : voxels", "attributes SlicerAstro.*", "  (FITS keywords)"),
               ("GetDisplayRange(range)", "GetROINode()"))
    d.umlClass(xs[2], 150, w, "data", "vtkMRMLAstroVolumeDisplayNode", "2D colours and coordinates",
               ("WCS : wcsprm (WCSLIB)", "sky and spectral frame", "  shown in the views"), ("GetReferenceSpace(...)",))
    d.line([(339, 200), (298, 200)], "data")
    d.text(318.5, 191, "file", 13, color="muted", anchor="middle")
    d.line([(621, 200), (662, 200)], "data")
    d.text(641.5, 191, "look", 13, color="muted", anchor="middle")
    d.line([(621, 290), (641, 290), (641, 369), (662, 369)], "data")
    d.umlClass(xs[2], 346, w, "base", "vtkMRMLVolumeRenderingDisplayNode", "3D Slicer: look in 3D", (), (), 14)

    d.umlClass(xs[1], 432, w, "base", "vtkMRMLSegmentationNode", "3D Slicer: mask or contours",
               ("one segment per source", "  or per contour level"))
    d.line([(440, 310), (440, 432)], "data")
    d.label(440, 366, "SlicerAstroMask", 13)
    d.label(440, 390, "SlicerAstroContours", 13)
    d.line([(580, 432), (580, 310)], "base")
    d.label(566, 414, "geometry", 13)
    d.umlClass(xs[0], 432, w, "data", "vtkMRMLAstroSegmentationStorageNode", "FITS mask", (), ("voxel value = segment",), 14)
    d.line([(339, 480), (298, 480)], "base")
    d.text(318.5, 471, "file", 13, color="muted", anchor="middle")
    d.umlClass(xs[2], 432, w, "base", "vtkMRMLMarkupsNode", "3D Slicer: line, angle, curve", (), ())
    d.umlClass(xs[2], 546, w, "data", "vtkMRMLAstroMeasurement", "values on the sky", ("separation, angle, ...",))
    d.line([(803, 478), (803, 546)], "base", start="whole", end=None)
    d.label(803, 520, "measurements", 13)

    d.tint(16, 652, 928, 178, "data", 0.05, 12)
    d.umlClass(28, 668, 332, "data", "vtkMRMLAstro...ParametersNode", "one class per processing module",
               ("InputVolumeNodeID", "MaskSegmentationNodeID, MaskSegmentID", "options of the panel", "IDs of the results"))
    d.text(380, 692, "Parameters nodes", 17, "bold")
    d.text(380, 716, "Masking, Modeling, MomentMaps, Profiles, PVDiagram, PVSlice, Reproject,", 14.5, color="muted", fit=556)
    d.text(380, 736, "Smoothing, Statistics. A panel shows the values of its node.", 14.5, color="muted")
    d.text(380, 770, "Products", 17, "bold")
    d.text(380, 794, "A result (a smoothed cube, a moment map, ...) refers to its input with the", 14.5, color="muted", fit=556)
    d.text(380, 814, "role SlicerAstro.ProductOf: the Workbench lists it in the card of the input.", 14.5, color="muted", fit=556)
    return d


class Sequence:
    """A UML sequence diagram in a Diagram."""

    def __init__(self, diagram, heads, top, bottom):
        self.d, self.x, self.kinds = diagram, {}, {}
        for key, x, w, kind, name, note in heads:
            self.x[key], self.kinds[key] = x, kind
            diagram.parts.append(f'<path d="M{x} {top + 56}V{bottom}" stroke="{TOKENS["line-strong"]}" stroke-width="1.4" '
                                 f'stroke-dasharray="4 5"/>')
            diagram.box(x - w / 2, top, w, 56, kind, 8, strong=True)
            diagram.tint(x - w / 2, top, w, 56, kind, 0.12, 8)
            diagram.text(x, top + 24, name, 15, "bold", anchor="middle", fit=w - 8)
            diagram.text(x, top + 43, note, 13, color="muted", anchor="middle", fit=w - 6)

    def active(self, key, top, bottom):
        x = self.x[key]
        self.d.parts.append(f'<rect x="{x - 6}" y="{top}" width="12" height="{bottom - top}" rx="4" fill="{TOKENS["raised"]}" '
                            f'stroke="{KINDS[self.kinds[key]]}" stroke-width="1.4"/>')

    def message(self, source, target, y, text, dashed=False, at=None):
        a, b = self.x[source], self.x[target]
        side = 1 if b > a else -1
        self.d.line([(a + 7 * side, y), (b - 7 * side, y)], self.kinds[source], dashed=dashed)
        self.d.label(at if at is not None else (a + b) / 2, y - 7, text, 14, "text")

    def itself(self, key, y, text, width=30, height=24):
        x = self.x[key]
        self.d.line([(x + 7, y), (x + 7 + width, y), (x + 7 + width, y + height), (x + 8, y + height)], self.kinds[key], radius=6)
        self.d.text(x + 14 + width, y + height / 2 + 5, text, 14)


def computation():
    d = Diagram("computation", "A computation in the background: moment maps", "run", 960, 800,
                "Sequence diagram: the panel starts the logic, which prepares the data in the GUI thread; the work runs in a worker "
                "thread; the results go to the scene in the GUI thread", ("ui", "logic", "data"))
    d.tint(664, 150, 128, 626, "logic", 0.07, 10)
    s = Sequence(d, [("panel", 100, 150, "ui", "Panel", "ModuleWidget"), ("logic", 306, 172, "logic", "Logic", "MomentMapsLogic"),
                     ("runner", 528, 178, "ui", "Background runner", "BackgroundRunner"),
                     ("worker", 728, 128, "logic", "Worker", "thread"), ("scene", 876, 124, "data", "Scene", "MRML nodes")], 84, 776)
    s.active("panel", 164, 366)
    s.active("logic", 196, 350)
    s.active("runner", 318, 734)
    s.active("worker", 392, 606)
    s.active("logic", 652, 726)
    d.text(114, 178, "the user clicks Compute 3 maps", 14, color="muted")
    s.message("panel", "logic", 204, "StartCalculateMomentMaps")
    s.itself("logic", 226, "")
    d.box(352, 220, 296, 72, radius=8, fill="raised")
    d.text(364, 241, "prepares, in the GUI thread:", 14, "bold")
    d.text(364, 261, "holds the voxels (no copy), copies", 14, color="muted", fit=280)
    d.text(364, 280, "the WCS and the parameters", 14, color="muted")
    s.message("logic", "runner", 326, "StartInBackground")
    s.message("logic", "panel", 350, "returns at once", True)
    s.message("runner", "worker", 398, "work()")
    d.box(24, 392, 334, 74, radius=8, fill="raised", dashed=True)
    d.text(38, 414, "Meanwhile the window is free", 15, "bold")
    d.text(38, 434, "The user turns the views, opens other data or", 14, color="muted")
    d.text(38, 453, "starts another computation.", 14, color="muted")
    s.message("worker", "runner", 460, "progress", True)
    s.message("runner", "panel", 500, "progress in the button, with Cancel", at=300)
    s.message("panel", "runner", 536, "Cancel (if the user asks)", True, at=300)
    s.message("runner", "worker", 554, "stop", True)
    d.box(742, 472, 116, 86, radius=8, fill="raised")
    d.text(752, 491, "computes with", 14, color="muted")
    d.text(752, 510, "all the cores;", 14, color="muted")
    d.text(752, 529, "no scene,", 14, color="muted")
    d.text(752, 548, "no widgets", 14, color="muted")
    s.message("worker", "runner", 618, "finished", True)
    s.message("runner", "logic", 658, "finished(), in the GUI thread")
    s.message("logic", "scene", 692, "maps, ranges, colours", at=618)
    s.message("logic", "panel", 720, "done(success)")
    s.message("scene", "panel", 760, "events: the views, the cards and the panels are updated", True, at=488)
    return d


def loading():
    d = Diagram("loading", "A FITS file opened in the background", "fileData", 960, 690,
                "Sequence diagram: the file loader reads the voxels in a worker thread, then the usual reader of the application makes "
                "the nodes in the GUI thread with the voxels already read", ("ui", "logic", "data", "base"))
    d.tint(388, 150, 172, 176, "logic", 0.07, 10)
    s = Sequence(d, [("page", 90, 132, "ui", "Open page", "or a drop"), ("loader", 268, 176, "ui", "File loader", "AstroFileLoader"),
                     ("read", 474, 172, "logic", "File read", "AstroFileRead"),
                     ("io", 676, 176, "base", "IO manager", "and AstroVolumeReader"), ("scene", 868, 152, "data", "Scene", "and storage nodes")], 84, 666)
    s.active("loader", 176, 576)
    s.active("read", 212, 310)
    s.active("io", 392, 530)
    s.active("scene", 432, 500)
    s.message("page", "loader", 184, "load(file)")
    s.message("loader", "read", 220, "Execute()")
    d.box(500, 208, 262, 88, radius=8, fill="raised")
    d.text(514, 229, "In a worker thread:", 14, "bold")
    d.text(514, 249, "reads the voxels, their range, the", 14, color="muted", fit=240)
    d.text(514, 268, "noise and the 2D window; uses no", 14, color="muted", fit=240)
    d.text(514, 287, "node and no scene", 14, color="muted")
    s.message("read", "loader", 264, "progress", True)
    s.message("read", "loader", 304, "finished", True)
    d.parts.append(f'<path d="M24 338H936" stroke="{TOKENS["line-strong"]}" stroke-dasharray="2 5"/>')
    d.label(480, 343, "then in the GUI thread, in a moment", 14, "accent")
    s.message("loader", "read", 374, "AddPending")
    s.message("loader", "io", 402, "loadNodes(file)", at=560)
    s.message("io", "scene", 440, "makes the nodes")
    s.message("scene", "read", 474, "TakePending", at=575)
    s.message("read", "scene", 504, "voxels, header, WCS", True, at=575)
    s.message("io", "loader", 530, "IDs of the nodes", True, at=560)
    s.message("loader", "page", 562, "loaded")
    s.message("scene", "page", 634, "events: the card of the data appears in the Workbench and the views show it", True, at=480)
    return d


def workbench():
    d = Diagram("workbench", "The Workbench and its classes", "module-workbench", 960, 760,
                "The window of the Workbench with the class of each part: header, rail, dataset drawer, view bars, axis scrubber, "
                "inspector, status bar", ("ui", "logic"))

    def part(x, y, w, h, name, note="", kind="ui", fill="panel", size=16):
        d.box(x, y, w, h, kind, 8, fill)
        d.text(x + 14, y + 25, name, size, "bold", KINDS[kind] if kind == "ui" else "text", fit=w - 18)
        if note:
            d.text(x + 14, y + 45, note, 14, color="muted", fit=w - 18)
    d.box(20, 80, 920, 470, "ui", 12, "view", strong=True)
    d.box(30, 90, 900, 42, "ui", 8)
    d.text(44, 116, "HeaderBar", 16, "bold", "accent")
    d.text(138, 116, "layouts, mouse modes, markups, settings", 14, color="muted")
    for k, icon in enumerate(("layout1", "layout4", "layoutPlot", "pointer", "ruler", "sun", "settings", "exitWorkbench")):
        d.icon(icon, 662 + 33 * k, 101, 20, TOKENS["muted"])
    d.box(30, 142, 66, 356, "ui", 8)
    d.text(63, 166, "Rail", 16, "bold", "accent", "middle")
    for k, icon in enumerate(("home", "archive", "layers", "globe")):
        d.icon(icon, 51, 186 + 48 * k, 24, TOKENS["accent"] if k == 2 else TOKENS["muted"])
    part(106, 142, 176, 356, "DatasetDrawer", "one card per dataset")
    for k, (icon, name) in enumerate((("cube3d", "cube"), ("tabMask", "mask"), ("module-moment-maps", "products"))):
        d.box(118 + (14 if k else 0), 204 + 46 * k, 152 - (14 if k else 0), 38, radius=8, fill="raised")
        d.icon(icon, 128 + (14 if k else 0), 213 + 46 * k, 20, TOKENS["accent"] if not k else TOKENS["muted"])
        d.text(156 + (14 if k else 0), 228 + 46 * k, name, 14)
    d.text(120, 368, "qSlicerAstro-", 14, color="muted")
    d.text(120, 387, "DatasetCard (C++)", 14, color="muted")
    names = (("SliceViewBar", "sky, channel map"), ("ThreeDViewBar", "volume rendering"), ("SliceViewBar", "position, velocity"),
             ("PlotViewBar", "spectra"))
    for k, (name, note) in enumerate(names):
        row, column = divmod(k, 2)
        x, y = 292 + column * 188, 142 + row * 146
        d.box(x, y, 180, 138, "ui", 8, "bg")
        d.parts.append(f'<path d="M{x + 1} {y + 32}V{y + 8}a7 7 0 0 1 7-7h164a7 7 0 0 1 7 7V{y + 32}z" fill="{TOKENS["raised"]}"/>')
        d.text(x + 12, y + 22, name, 15, "bold", "accent")
        d.text(x + 90, y + 126, note, 14, color="muted", anchor="middle")
    # what the views show: contours of a galaxy, a cloud, a PV diagram, a spectrum
    for rx, ry, o in ((46, 18, .35), (32, 12, .6), (16, 6, 1)):
        d.parts.append(f'<ellipse cx="382" cy="212" rx="{rx}" ry="{ry}" transform="rotate(-22 382 212)" fill="{KINDS["data"]}" '
                       f'fill-opacity="0.10" stroke="{KINDS["data"]}" stroke-opacity="{o}" stroke-width="1.4"/>')
    d.parts.append(f'<path d="M528 196l42-18 42 18v34l-42 18-42-18zM528 196l42 16 42-16M570 212v36" fill="none" stroke="{TOKENS["line-strong"]}" stroke-width="1.4"/>'
                   f'<ellipse cx="570" cy="214" rx="26" ry="11" transform="rotate(-20 570 214)" fill="{TOKENS["accent"]}" fill-opacity="0.75"/>')
    d.parts.append(f'<path d="M318 378C346 380 352 370 366 358S388 334 446 336" fill="none" stroke="{KINDS["data"]}" stroke-width="9" stroke-opacity="0.35" stroke-linecap="round"/>'
                   f'<path d="M318 378C346 380 352 370 366 358S388 334 446 336" fill="none" stroke="{KINDS["data"]}" stroke-width="2.4" stroke-linecap="round"/>')
    d.parts.append(f'<path d="M496 384h26l8-6 8-32 8-14 9 14 9 6 9-4 9-14 8 8 9 34 9 8h24" fill="none" stroke="{TOKENS["accent"]}" stroke-width="2" stroke-linejoin="round"/>')
    part(292, 434, 368, 64, "ScrubberBar", "the channel shown, over the spectrum")
    part(670, 142, 260, 356, "Inspector", "the tools for the active dataset")
    tabs = (("tabInspect", "Inspect"), ("tabDisplay", "2D Display"), ("tabRendering", "3D Display"), ("tabContours", "Contours"),
            ("tabMask", "Mask"), ("tabSources", "Sources"), ("tabMeasure", "Measure"), ("tabProcess", "Process"),
            ("tabModel", "Model"), ("tabExport", "Export"))
    for k, (icon, name) in enumerate(tabs):
        row, column = divmod(k, 2)
        x, y = 682 + column * 122, 202 + row * 46
        d.box(x, y, 114, 38, radius=8, fill="raised")
        d.icon(icon, x + 8, y + 9, 20, TOKENS["accent"] if name == "Process" else TOKENS["muted"])
        d.text(x + 34, y + 24, name, 14, fit=78)
    d.text(684, 452, "Tabs of C++ sections, e.g.", 14, color="muted")
    d.text(684, 471, "qSlicerAstroMasksSection", 14, color="muted", fit=240)
    d.box(30, 508, 900, 32, "ui", 8)
    d.text(44, 529, "StatusBar", 16, "bold", "accent")
    d.text(134, 529, "sky position, velocity and value under the cursor", 14, color="muted")

    # the panels of the modules in the Process and Model tabs
    d.line([(800, 550), (800, 584)], "ui")
    d.label(872, 572, "Process, Model")
    d.box(20, 584, 920, 156, "ui", 12, "panel")
    d.text(38, 612, "PipelineStep", 17, "bold", "accent")
    d.text(146, 612, "shows the panel of a module: the same panel as in 3D Slicer", 15, color="muted")
    steps = (("module-smoothing", "Smooth", "AstroSmoothing"), ("module-masking", "Crop / blank", "AstroMasking"),
             ("module-moment-maps", "Moments", "AstroMomentMaps"), ("module-profiles", "Profiles", "AstroProfiles"),
             ("module-pv-slice", "PV slice", "AstroPVSlice"), ("module-pv-diagram", "PV diagram", "AstroPVDiagram"),
             ("module-reproject", "Reproject", "AstroReproject"), ("module-modelling", "Model", "AstroModeling"))
    for k, (icon, name, module) in enumerate(steps):
        row, column = divmod(k, 4)
        x, y = 36 + column * 224, 626 + row * 54
        d.box(x, y, 216, 46, radius=8, fill="raised")
        d.icon(icon, x + 11, y + 11, 24, KINDS["logic"])
        d.text(x + 46, y + 20, name, 15, "bold")
        d.text(x + 46, y + 38, module, 13.5, color="muted")
    return d


def skySearch():
    d = Diagram("sky_search", "The processes of the sky search", "module-sky-search-vo", 960, 560,
                "The sky browser in SlicerAstro sends jobs to Python worker processes; they ask the archives and write the results in a "
                "SQLite database, which the browser shows", ("ui", "logic", "data", "base"))
    d.box(20, 84, 372, 452, "ui", 12, "panel", strong=True)
    d.text(36, 112, "SlicerAstro", 18, "bold")
    d.text(142, 112, "one process", 14, color="muted")
    d.card(36, 130, 340, 82, "ui", "qSlicerAstroVOBrowser", ("the Sky page: search,", "results, archives"), "globe")
    d.card(36, 236, 340, 82, "ui", "qSlicerAstroVOJobManager", ("one queue: workers, downloads,", "progress, cancel, retry"), "list")
    d.card(36, 342, 340, 82, "data", "qSlicerAstroVODatabase", ("reads and updates the tables", "for the browser"), "table")
    d.card(36, 442, 340, 82, "ui", "qSlicerAstroVOSamp", ("exchange with TOPCAT, Aladin,", "DS9 and others"), "share")
    d.line([(120, 212), (120, 236)], "ui")

    d.box(496, 146, 222, 150, "logic", 12, "panel", strong=True)
    for k in range(2):
        d.parts.append(f'<path d="M{506 + 8 * k} {146 - 6 * (k + 1)}H{710 + 6 * k - 6}" stroke="{KINDS["logic"]}" stroke-opacity="{0.6 - 0.25 * k}" stroke-width="1.5" stroke-linecap="round"/>')
    d.icon("terminal", 510, 160, 26, KINDS["logic"])
    d.text(544, 180, "Worker processes", 16, "bold", fit=166)
    for k, line in enumerate(("AstroVOLib/worker.py", "with pyvo and astropy;", "3 by default, one job", "at a time each")):
        d.text(512, 208 + 20 * k, line, 14, color="text" if not k else "muted", fit=198)
    d.box(496, 342, 222, 82, "data", 12, "panel", strong=True)
    d.icon("drive", 510, 356, 26, KINDS["data"])
    d.text(544, 376, "VO.sqlite", 16, "bold")
    d.text(544, 398, "searches, results,", 14, color="muted")
    d.text(544, 416, "products, files, jobs", 14, color="muted")
    d.box(496, 442, 222, 82, "logic", 12, "panel", strong=True)
    d.icon("terminal", 510, 456, 26, KINDS["logic"])
    d.text(544, 476, "SAMP process", 16, "bold")
    d.text(544, 498, "AstroVOLib/samp.py", 14, color="muted")
    for y, h, icon, title, lines in ((146, 150, "telescope", "Archives", ("TAP, DataLink,", "SODA (IVOA)", "ESO, ALMA, ...")),
                                     (442, 82, "monitor", "Other", ("applications",))):
        d.box(800, y, 140, h, "base", 12, "panel", strong=True)
        d.icon(icon, 812, y + 14, 24, KINDS["base"])
        d.text(844, y + 32, title, 16, "bold")
        for k, line in enumerate(lines):
            d.text(812, y + 62 + 20 * k, line, 14, color="muted", fit=126)
    d.line([(376, 262), (496, 262)], "ui", start="arrow")
    d.label(452, 252, "JSON lines", 14)
    d.line([(718, 216), (800, 216)], "logic", start="arrow")
    d.text(759, 206, "HTTPS", 14, color="muted", anchor="middle")
    d.line([(607, 296), (607, 342)], "logic")
    d.label(607, 324, "writes the results")
    d.line([(376, 383), (496, 383)], "data", start="arrow")
    d.label(444, 373, "SQL", 14)
    d.line([(376, 483), (496, 483)], "ui", start="arrow")
    d.label(444, 473, "JSON lines", 14)
    d.line([(718, 483), (800, 483)], "logic", start="arrow")
    d.text(759, 473, "SAMP", 14, color="muted", anchor="middle")
    d.line([(376, 296), (404, 296), (404, 116), (870, 116), (870, 146)], "ui", dashed=True)
    d.label(640, 111, "downloads of the files chosen by the user (Qt network)", 14)
    return d


DIAGRAMS = {"layers": layers, "loop": loop, "modules": modules, "module_classes": moduleClasses, "data_classes": dataClasses,
            "computation": computation, "loading": loading, "workbench": workbench, "sky_search": skySearch}

if __name__ == "__main__":
    for name in sys.argv[1:] or DIAGRAMS:
        DIAGRAMS[name]().write()
