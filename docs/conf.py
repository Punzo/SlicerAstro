# Configuration of the SlicerAstro documentation (Sphinx, MyST Markdown, Furo).
import os
import re

from docutils import nodes

project = "SlicerAstro"
author = "Davide Punzo and the SlicerAstro contributors"
copyright = "2016-2026, the SlicerAstro contributors"

# version from the top-level CMakeLists.txt
_cmake = open(os.path.join(os.path.dirname(__file__), "..", "CMakeLists.txt")).read()
version = ".".join(re.search(r'SLICERASTRO_VERSION_%s "(\d+)"' % part, _cmake).group(1)
                   for part in ("MAJOR", "MINOR", "PATCH"))
release = version

extensions = [
    "myst_parser",
    "sphinx_design",
]
myst_enable_extensions = [
    "colon_fence",
    "dollarmath",
    "attrs_inline",
]
myst_heading_anchors = 4
source_suffix = {".md": "markdown"}
root_doc = "index"
exclude_patterns = ["_build", "Thumbs.db", ".DS_Store", "requirements.txt", "404.html"]

# The pages look like SlicerAstro: its fonts, and its colours in the light
# (Daylight) and dark (Observatory) modes, read from the theme of the widgets.
_widgets = os.path.join(os.path.dirname(__file__), "..", "AstroVolume", "Widgets")
_tokens = {name: (dark, light) for name, dark, light in
           re.findall(r'\{"([a-z-]+)", "(#[0-9A-F]{6})", "(#[0-9A-F]{6})"\}',
                      open(os.path.join(_widgets, "qSlicerAstroTheme.cxx"), encoding="utf-8").read())}


def _variables(mode):
    color = {name: values[mode] for name, values in _tokens.items()}
    variables = {
        "font-stack": "'Atkinson Hyperlegible Next', Lato, Helvetica, Arial, sans-serif",
        "font-stack--monospace": "'Atkinson Hyperlegible Mono', Menlo, Consolas, monospace",
        "font-stack--headings": "var(--font-stack)",
        "color-foreground-primary": color["text"],
        "color-foreground-secondary": color["muted"],
        "color-foreground-muted": color["subtle"],
        "color-foreground-border": color["line-strong"],
        "color-background-primary": color["bg"] if mode == 0 else color["panel"],
        "color-background-secondary": color["panel"] if mode == 0 else color["raised"],
        "color-background-hover": color["hover"],
        "color-background-hover--transparent": color["hover"] + "00",
        "color-background-border": color["line"],
        "color-background-item": color["line-strong"],
        "color-brand-primary": color["accent-ink"],
        "color-brand-content": color["data"],
        "color-brand-visited": color["data"],
        "color-api-background": color["raised"],
        "color-card-background": color["panel"],
        "color-card-border": color["line"],
        "color-inline-code-background": color["raised"],
        "color-problematic": color["accent-ink"],
        "color-sidebar-caption-text": color["accent-ink"],
        "color-sidebar-link-text--top-level": color["text"],
        "color-sidebar-item-background--current": color["hover"],
        "color-table-header-background": color["raised"],
        "astro-ok": color["ok"],
        # (the cards of sphinx-design)
        "sd-color-primary": color["accent"],
        "sd-color-card-background": color["panel"],
        "sd-color-card-border": color["line"],
        "sd-color-card-border-hover": color["accent"],
        "sd-color-card-text": color["text"],
        "sd-color-tabs-label-active": color["accent-ink"],
        "sd-color-tabs-label-hover": color["accent-ink"],
        "sd-color-tabs-underline-active": color["accent-ink"],
        "sd-color-tabs-underline-hover": color["accent-ink"],
    }
    return variables


html_theme = "furo"
html_baseurl = "https://www.davidepunzo.com/SlicerAstro/"
html_title = "SlicerAstro %s" % version
html_logo = "../AstroVolume/Widgets/Resources/Logo/SlicerAstroLogo.svg"
html_favicon = "../SlicerAstroIcon.png"
html_extra_path = ["404.html"]  # the page of the addresses that do not exist
html_static_path = ["_static", "../AstroVolume/Widgets/Resources/Fonts"]
html_css_files = ["custom.css"]
html_theme_options = {
    "dark_css_variables": _variables(0),
    "light_css_variables": _variables(1),
    "source_repository": "https://github.com/Punzo/SlicerAstro/",
    "source_branch": "main",
    "source_directory": "docs/",
}
# the ebook (published with the pages, warnings are errors): it has no type
# for the text files next to the fonts, their licence is in the fonts as well
epub_exclude_files = ["_static/" + name for name in os.listdir(os.path.join(_widgets, "Resources", "Fonts"))
                      if name.endswith(".txt")] + ["404.html"]
pygments_style = "a11y-light"
pygments_dark_style = "a11y-dark"


# {icon}`name`: an icon of SlicerAstro, in the colour of the text (web pages only).
# {tile}`name kind`: the same on a coloured square, for the cards. Kinds: the
# colours of the diagrams (ui, logic, data, base).
def _icon(style):
    def role(role_name, rawtext, text, lineno, inliner, options=None, content=None):
        name, _, kind = text.partition(" ")
        path = os.path.join(_widgets, "Resources", "Icons", "Astro", name + ".svg")
        if not os.path.exists(path):
            return [], [inliner.reporter.error('no icon "%s"' % name, line=lineno)]
        with open(path, encoding="utf-8") as file:
            svg = re.sub(r' width="24" height="24"', "", file.read().strip(), count=1)
        html = '<span class="astro-%s %s" aria-hidden="true">%s</span>' % (style, "astro-" + (kind or "ui"), svg)
        return [nodes.raw("", html, format="html")], []
    return role


# The old addresses of pages that moved: each one opens the new page.
_moved = {
    "tutorials/index": "user_guide/workbench",
    "tutorials/first_cube": "user_guide/getting_started",
    "tutorials/datasets_and_views": "user_guide/workbench/datasets",
    "tutorials/sources_and_masks": "user_guide/workbench/selection",
    "tutorials/cloud_lasso": "user_guide/workbench/selection",
    "tutorials/moments_and_profiles": "user_guide/workbench/moments_and_spectra",
    "tutorials/contours": "user_guide/workbench/contours",
    "tutorials/kinematics": "user_guide/workbench/kinematics",
    "tutorials/sky_search": "user_guide/workbench/sky_search",
    "tutorials/reproject": "user_guide/workbench/reprojection",
    "tutorials/large_cubes": "user_guide/large_cubes/open_a_part",
    "tutorials/samp": "user_guide/workbench/samp",
    "tutorials/astrovr": "user_guide/virtual_reality",
    "user_guide/workbench/analysis": "user_guide/workbench/inspector",
}


def _redirects(app, exception):
    if exception or app.builder.name != "html":
        return
    for old, new in _moved.items():
        if new not in app.env.found_docs:
            raise ValueError("no page %s for the old address %s" % (new, old))
        page = os.path.join(app.outdir, *old.split("/")) + ".html"
        address = os.path.relpath(new, os.path.dirname(old)).replace(os.sep, "/") + ".html"
        os.makedirs(os.path.dirname(page), exist_ok=True)
        with open(page, "w", encoding="utf-8") as file:
            file.write('<!DOCTYPE html>\n<html lang="en"><head><meta charset="utf-8"><title>SlicerAstro</title>'
                       '<meta name="robots" content="noindex"><meta http-equiv="refresh" content="0; url=%s"></head>'
                       '<body><p>This page moved: <a href="%s">open the new page</a>.</p></body></html>\n'
                       % (address, address))


def setup(app):
    app.connect("build-finished", _redirects)
    app.add_role("icon", _icon("icon"))
    app.add_role("tile", _icon("tile"))
