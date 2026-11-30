"""Network checks of the sky search of SlicerAstro: do the archives and the
services it uses answer as the sky browser asks them?

For each archive of SlicerAstro (Resources/services.json) an ObsCore query
of one row (as Test in the archives page), then a search around a target
(as the browser: the geometry, the columns, the rows); the name resolvers
(Sesame, NED), the pictures (CDS hips2fits) and the IVOA registry (RegTAP).
The archives searched by default and the shared services are required; the
others (off in the list, e.g. a service known to be down) are reported only.

Run with Python and pyvo, astropy, requests, numpy (no Slicer needed):

    PYTHONPATH=AstroVO/Python python -m AstroVOLib.network [--all]
        [--services AstroVO/Resources/services.json] [--summary file.md]
        [--json file.json] [--timeout 120]

Exit code 1 if a required check fails. The scheduled workflow
.github/workflows/vo-services.yml runs it every week, and AstroVOTest runs it
in Slicer when SLICERASTRO_VO_NETWORK_TESTS=1.
"""

import argparse
import datetime
import json
import os
import shutil
import sys
import tempfile
import time

from . import worker

TARGET = "NGC 4636"  # ALMA, CASDA (WALLABY) and ESO data
RADIUS = 10. / 60.  # deg


def servicesPath():
    here = os.path.dirname(os.path.abspath(__file__))
    for candidate in (os.path.join(here, "..", "..", "Resources", "services.json"),
                      os.path.join(here, "services.json")):
        if os.path.isfile(candidate):
            return os.path.normpath(candidate)
    return None


class Checks:
    def __init__(self):
        self.results = []

    def run(self, name, function, required=True, service=""):
        started = time.monotonic()
        try:
            message = function()
            ok = True
        except Exception as error:
            message = str(worker.friendlyError(error))
            ok = False
        entry = {"check": name, "service": service, "required": required, "ok": ok,
                 "seconds": round(time.monotonic() - started, 1), "message": message}
        self.results.append(entry)
        state = "ok" if ok else ("FAILED" if required else "failed (not required)")
        sys.stderr.write(f"{state:>22}  {name}: {message} [{entry['seconds']} s]\n")
        return ok


def run(services=None, includeAll=True, timeout=120, target=TARGET, radius=RADIUS):
    """The checks (list of dictionaries: check, service, required, ok,
    seconds, message)."""
    if services is None:
        with open(servicesPath(), encoding="utf-8") as file:
            services = json.load(file)
    directory = tempfile.mkdtemp(prefix="slicerastro-vo-network-")
    protocol = worker.PROTOCOL
    worker.PROTOCOL = open(os.devnull, "w")
    checks = Checks()
    try:
        path = os.path.join(directory, "VO.sqlite")
        worker.createDatabase(path, services).close()
        context = worker.Context(path, directory)
        position = {}

        def resolve():
            answer = worker.actionResolve(context, target=target, timeout=timeout)
            position.update(answer)
            return f"{target} at {answer['ra']:.4f}, {answer['dec']:.4f} ({answer['resolver']})"

        checks.run("Name resolver (Sesame, NED)", resolve)
        if not position:
            position.update({"ra": 190.7077, "dec": 2.6878})

        def pictures():
            url = os.environ.get("SLICERASTRO_VO_HIPS2FITS_URL", worker.HIPS2FITS_URL)
            response = context.session.get(url, params={
                "hips": "CDS/P/DSS2/color", "width": 64, "height": 64, "fov": 0.1, "projection": "TAN",
                "ra": position["ra"], "dec": position["dec"], "format": "png"}, timeout=timeout)
            if response.status_code >= 400:
                raise worker.httpError(response.status_code)
            if not response.content.startswith(b"\x89PNG"):
                raise worker.WorkerError("The answer is not a picture.", "service")
            return f"a picture of {len(response.content)} bytes"

        checks.run("Pictures of the sky (CDS hips2fits)", pictures)

        def registry():
            answer = worker.actionRegistry(context, waveband="radio", timeout=timeout)
            if not answer["services"]:
                raise worker.WorkerError("The registry lists no radio archive with an ObsCore table.", "service")
            return f"{len(answer['services'])} radio archives with an ObsCore table"

        checks.run("IVOA registry (RegTAP)", registry)

        database = context.database
        database.execute(
            "INSERT INTO searches (created, target, ra, dec, radius, product_type, status) VALUES (?, ?, ?, ?, ?, '', "
            "'running')", (worker.now(), target, position["ra"], position["dec"], radius))
        database.commit()
        search = database.execute("SELECT max(id) FROM searches").fetchone()[0]
        for row in database.execute("SELECT * FROM services ORDER BY id").fetchall():
            required = bool(row["enabled"])
            if not required and not includeAll:
                continue
            name = row["name"]

            def available(row=row):
                return worker.actionCheck(context, service=row["id"], timeout=min(timeout, 60))["message"]

            def query(row=row):
                answer = worker.actionQuery(context, search=search, service=row["id"], maximumRows=20,
                                            timeout=timeout)
                geometry = context.database.execute("SELECT geometry FROM services WHERE id = ?",
                                                    (row["id"],)).fetchone()[0]
                text = f"{answer['rows']}{'+' if answer['truncated'] else ''} results around {target}"
                if geometry and row["mode"] != "hips":
                    text += f" ({geometry.upper()})"
                return text

            if checks.run(f"{name}: answers", available, required, name):
                checks.run(f"{name}: search", query, required, name)
    finally:
        worker.PROTOCOL.close()
        worker.PROTOCOL = protocol
        shutil.rmtree(directory, ignore_errors=True)
    return checks.results


def markdown(results):
    lines = ["| | Check | Answer | Time |", "|---|---|---|---|"]
    for entry in results:
        mark = "✅" if entry["ok"] else ("❌" if entry["required"] else "⚠️")
        message = entry["message"].replace("|", "\\|").replace("\n", " ")
        lines.append(f"| {mark} | {entry['check']} | {message} | {entry['seconds']} s |")
    failed = [entry for entry in results if entry["required"] and not entry["ok"]]
    lines.append("")
    lines.append(f"{len(failed)} required check(s) failed, "
                 f"{datetime.datetime.now(datetime.timezone.utc):%Y-%m-%d %H:%M} UTC.")
    return "\n".join(lines) + "\n"


def main(argv=None):
    parser = argparse.ArgumentParser(description="Network checks of the sky search of SlicerAstro")
    parser.add_argument("--services", default=None, help="services.json (default: the one of AstroVO)")
    parser.add_argument("--enabled-only", action="store_true", help="only the archives searched by default")
    parser.add_argument("--timeout", type=float, default=120.)
    parser.add_argument("--summary", default=None, help="write a Markdown table (e.g. $GITHUB_STEP_SUMMARY)")
    parser.add_argument("--json", default=None, help="write the results as JSON")
    arguments = parser.parse_args(argv)
    services = None
    if arguments.services:
        with open(arguments.services, encoding="utf-8") as file:
            services = json.load(file)
    results = run(services, includeAll=not arguments.enabled_only, timeout=arguments.timeout)
    text = markdown(results)
    print(text)
    if arguments.summary:
        with open(arguments.summary, "a", encoding="utf-8") as file:
            file.write("## Archives of the sky search\n\n" + text)
    if arguments.json:
        with open(arguments.json, "w", encoding="utf-8") as file:
            json.dump(results, file, indent=1)
    return 1 if any(entry["required"] and not entry["ok"] for entry in results) else 0


if __name__ == "__main__":
    sys.exit(main())
