"""The old address of the documentation (slicerastro.readthedocs.io): each page
opens the same page of the new site. Read the Docs runs it (.readthedocs.yaml).

    python docs/tools/old_site.py <output directory>
"""
import pathlib
import sys

SITE = "https://www.davidepunzo.com/SlicerAstro/"
PAGE = """<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>SlicerAstro</title>
<link rel="canonical" href="{address}">
<script>
// the same page, search and section, without the /en/latest/ of the old address
location.replace("{site}" + location.pathname.replace(/^\\/(en\\/[^\\/]+\\/?)?/, "") + location.search + location.hash);
</script>
<noscript><meta http-equiv="refresh" content="0; url={address}"></noscript>
</head>
<body><p>The documentation moved to <a href="{address}">{address}</a>.</p></body>
</html>
"""

docs = pathlib.Path(__file__).resolve().parent.parent
output = pathlib.Path(sys.argv[1])
pages = [page.relative_to(docs).with_suffix(".html") for page in docs.rglob("*.md") if "_build" not in page.parts]
# (404.html: the page of every other address, e.g. of the tutorials)
for page in pages + [pathlib.Path("404.html")]:
    address = SITE + ("" if page.name == "404.html" or str(page) == "index.html" else page.as_posix())
    file = output / page
    file.parent.mkdir(parents=True, exist_ok=True)
    file.write_text(PAGE.format(site=SITE, address=address), encoding="utf-8")
print("%d pages open %s" % (len(pages), SITE))
