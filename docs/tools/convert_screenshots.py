"""The screenshots of make_screenshots.py (PNG) as the WebP images of
docs/images, the overview of the Workbench with its parts numbered, and the
picture of the READMEs and of the documentation (docs/_static).
Needs ImageMagick (magick):

    python3 convert_screenshots.py /tmp/astro-shots/raw
"""

import json
import os
import subprocess
import sys

RAW = sys.argv[1]
IMAGES = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "images")
STATIC = os.path.join(os.path.dirname(IMAGES), "_static")
SCALE = 2  # QT_SCALE_FACTOR of the screenshots

# (raw name, width of the image in pixels; None: the raw width, sharp crops)
IMAGES_WIDTH = {
    "workbench_home": 1600, "workbench_overview": 1600, "workbench_mask": 1600, "workbench_cloudlasso": 1600, "workbench_cloudlasso_3d": 1600, "workbench_sources": 1600,
    "workbench_subcube": 1000, "workbench_subcube_loaded": 1600,
    "workbench_measure": 1600, "workbench_measure_path": 1600, "workbench_measure_region": 1600, "workbench_measure_angle": 1600,
    "workbench_moments": 1600, "workbench_profiles": 1600, "workbench_pvslice": 1600,
    "workbench_contours": 1600, "workbench_contours_cube": 1600, "workbench_contours_dss": 1600, "workbench_scenes": 1600, "workbench_light": 1600, "workbench_export": 1600, "workbench_coordinates": 1600, "workbench_axes": None, "workbench_model": 1600, "workbench_error_log": 1600,
    "workbench_product_cube": 1600, "workbench_product_map": 1600, "workbench_product_drag": 1600, "workbench_two_3d_views": 1600,
    "workbench_reproject_galactic": 1600, "workbench_reproject_mosaic": 1600,
    "hero_3d": 1200, "hero_mask": 1200, "astrovr_scene": 1200, "astrovr_mask": 1200,
    "workbench_header": None, "workbench_scrubber": None, "workbench_datasets": None,
    "workbench_inspector_display": None, "workbench_inspector_rendering": None, "workbench_model_rings": None, "workbench_about_shortcuts": None, "workbench_vr_button": None,
    "workbench_cards": None,
    "workbench_bricks": 1600, "workbench_bricks_progress": None, "workbench_settings_memory": None,
    "astrovr_panel_view": 512, "astrovr_panel_paint": 512, "astrovr_panel_measure": 512,
    "astrovr_panel_session": 512,
    "sky_results": 1600, "sky_alma_cube": 1600, "sky_cutout": 1600, "sky_muse_cube": 1600, "sky_images": 1600,
    "sky_history": 1600, "sky_activity": 1600, "sky_archives": 1600, "samp_tab": 1600,
    # the whole screen: SlicerAstro, Aladin and TOPCAT (ASTRO_SHOTS_SAMP_SCREEN)
    "samp_screen": 2400,
    # not from make_screenshots.py: the web image (Docker/web of SlicerAstroApp)
    # in Chrome, at 1x (WEIN069 with its mask in the Workbench)
    "web_browser": 1600,
}

# crops of full-height panels: cut below their content (the bottom margin as
# the top one)
TRIM_BOTTOM = {"workbench_datasets", "workbench_cards", "workbench_inspector_display", "workbench_inspector_rendering"}

# figures of several 3D views: (panels per row, the top and the bottom
# of the part kept of each view as fractions, [(raw name, title)])
PANELS = {
    "large_cubes_levels": (3, (0.0, 0.86), [
        ("levels_whole", "Standard rendering"), ("levels_0", "Bricks, full resolution"),
        ("levels_1", "1/2 resolution"), ("levels_2", "1/4 resolution"),
        ("levels_3", "1/8 resolution"), ("levels_4", "1/16 resolution")]),
    "large_cubes_mask": (2, (0.1, 0.82), [
        ("bricksmask_cube", "The cube"), ("bricksmask_opaque", "The mask, opaque"),
        ("bricksmask_half", "The mask at 50% opacity"), ("bricksmask_erased", "A part of a source erased")]),
}

# the parts of the Workbench, numbered on the overview
PARTS = ["header", "rail", "datasets", "views", "scrubber", "inspector", "status"]
ACCENT = "#f5b84a"
# where each badge goes, as fractions of the width and height of its part:
# empty spots of the overview (the gap between the tools and the buttons of
# the header, below the tabs of the rail, the card and the inspector, the
# black of the 3D view, the top edge of the scrubber over its flat spectrum)
BADGE_SPOTS = {"header": (0.68, 0.5), "rail": (0.5, 0.955), "datasets": (0.5, 0.955),
               "views": (0.955, 0.46), "scrubber": (0.17, 0.04), "inspector": (0.5, 0.935),
               "status": (0.5, 0.5)}


def magick(*args):
    subprocess.run(["magick", *args], check=True)


def width(path):
    return int(subprocess.run(["magick", "identify", "-format", "%w", path], check=True,
                              capture_output=True, text=True).stdout)


def height(path):
    return int(subprocess.run(["magick", "identify", "-format", "%h", path], check=True,
                              capture_output=True, text=True).stdout)


def contentCrop(path):
    """The crop of the panel down to its content: the inside of the panel
    (without the border lines down its sides) trimmed of the background."""
    w, h = (int(value) for value in subprocess.run(
        ["magick", "identify", "-format", "%w %h", path], check=True,
        capture_output=True, text=True).stdout.split())
    top, height = (int(value) for value in subprocess.run(
        ["magick", path, "-crop", f"{w - 60}x{h}+30+0", "+repage", "-fuzz", "4%", "-trim",
         "-format", "%Y %h", "info:"], check=True, capture_output=True, text=True).stdout.split())
    return f"{w}x{min(h, top + height + top)}+0+0"


def annotate(source, target):
    """The overview with a frame and a number on each part."""
    with open(os.path.join(RAW, "geometry.json")) as file:
        geometry = json.load(file)["overview"]
    draw = []
    for number, part in enumerate(PARTS, 1):
        x, y, w, h = (value * SCALE for value in geometry[part])
        inset = 6
        draw += ["-fill", "none", "-stroke", ACCENT, "-strokewidth", "6",
                 "-draw", f"roundrectangle {x + inset},{y + inset} {x + w - inset},{y + h - inset} 14,14"]
        # the badge on an empty spot of the part, not on its labels
        fx, fy = BADGE_SPOTS[part]
        cx, cy = x + fx * w, y + fy * h
        draw += ["-fill", ACCENT, "-stroke", "#0b0f19", "-strokewidth", "4",
                 "-draw", f"circle {cx},{cy} {cx + 34},{cy}",
                 "-fill", "#0b0f19", "-stroke", "none", "-font", "DejaVu-Sans-Bold", "-pointsize", "44",
                 "-draw", f"text {cx - 13},{cy + 16} '{number}'"]
    magick(source, *draw, "-resize", f"{IMAGES_WIDTH['workbench_overview']}x", "-quality", "86",
           "-define", "webp:method=6", target)


def panels(target, perRow, keep, views):
    """The views side by side, each one with its title."""
    sources = [os.path.join(RAW, name + ".png") for name, _ in views]
    if not all(os.path.exists(source) for source in sources):
        print("missing", ", ".join(source for source in sources if not os.path.exists(source)))
        return
    size = 1600 // perRow
    rows = []
    for first in range(0, len(views), perRow):
        row = []
        for source, (_, title) in list(zip(sources, views))[first:first + perRow]:
            scale = (size - 12) / width(source)
            top, bottom = (round(fraction * height(source) * scale) for fraction in keep)
            row += ["(", source, "-resize", f"{size - 12}x",
                    "-crop", f"{size - 12}x{bottom - top}+0+{top}", "+repage",
                    "-font", "DejaVu-Sans", "-pointsize", "24", "-fill", ACCENT,
                    "-gravity", "NorthWest", "-annotate", "+16+12", title,
                    "-bordercolor", "#25304a", "-border", "2", "-bordercolor", "#0b0f19", "-border", "4", ")"]
        rows += ["(", *row, "+append", ")"]
    magick(*rows, "-append", "-quality", "86", "-define", "webp:method=6", target)


os.makedirs(IMAGES, exist_ok=True)
for name, (perRow, keep, views) in PANELS.items():
    panels(os.path.join(IMAGES, name + ".webp"), perRow, keep, views)
for name, size in IMAGES_WIDTH.items():
    source = os.path.join(RAW, name + ".png")
    if not os.path.exists(source):
        print("missing", source)
        continue
    target = os.path.join(IMAGES, name + ".webp")
    size = size or width(source)
    crop = ["-crop", contentCrop(source), "+repage"] if name in TRIM_BOTTOM else []
    magick(source, *crop, "-resize", f"{size}x", "-quality", "86", "-define", "webp:method=6", target)
    print(target, os.path.getsize(target) // 1024, "KiB")
if os.path.exists(os.path.join(RAW, "geometry.json")):
    target = os.path.join(IMAGES, "workbench_parts.webp")
    annotate(os.path.join(RAW, "workbench_overview.png"), target)
    print(target, os.path.getsize(target) // 1024, "KiB")
# the picture of the READMEs (PNG: also the screenshot of the Extensions
# Manager): the Workbench with the 2D Display tab
source = os.path.join(RAW, "workbench_overview_display.png")
if os.path.exists(source):
    target = os.path.join(STATIC, "AstroWorkbench.png")
    magick(source, "-resize", "1600x", "-strip", "-define", "png:compression-level=9", target)
    print(target, os.path.getsize(target) // 1024, "KiB")
