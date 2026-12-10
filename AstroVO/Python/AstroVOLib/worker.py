"""Worker process of the Virtual Observatory browser of SlicerAstro.

The browser (C++) keeps a few of these processes running (PythonSlicer -m
AstroVOLib.worker --database <VO.sqlite> --directory <VO folder>): each does
one job at a time with pyvo (the IVOA protocols), so the network work never
runs in the interpreter of Slicer. A job is cancelled by killing its process.

Protocol: one JSON object per line.
- requests on stdin: {"id": 7, "action": "query", "parameters": {...}};
- events on stdout: {"event": "ready", ...} once at start, then for each
  request {"id": 7, "event": "progress", "progress": 40, "message": "..."}
  and at the end {"id": 7, "event": "done", "result": {...}} or
  {"id": 7, "event": "error", "message": "...", "kind": "..."}.
Anything else the libraries print goes to stderr.

The results are written to the database (schema.sql), the only contract with
the browser: the events only say what changed.

Actions:
- resolve {target}: coordinates or a name (Sesame, then NED) -> {ra, dec};
- query {search, service}: the ObsCore query of a search on a TAP service
  -> rows in results;
- datalink {result}: the DataLink products of a result -> rows in products;
- thumbnail {result}: a picture of a result (DataLink thumbnail or preview,
  otherwise the sky at its position from the CDS hips2fits service) -> a
  file in the thumbnails folder;
- cutout {product, circle, band}: the URL of a SODA cutout;
- stage {result, circle, band}: the files of an archive that stages them
  (CASDA, with an account);
- survey {result, circle, band, path}: a cutout of a survey cube of the CDS
  (HiPS3D) built from its tiles -> a FITS file;
- check {service, url, mode}: whether a service answers (an ObsCore query
  of one row, the list of a MocServer) -> its status;
- registry {keywords, waveband}: the TAP services with an ObsCore table of
  the IVOA registry (RegTAP) -> a list (not written to the database);
- ping: {} (tests).

A service with mode "hips" is the MocServer of the CDS: its "query" lists
the survey cubes (HiPS3D) that cover the search (surveys.py).
"""

import argparse
import datetime
import io
import json
import math
import os
import re
import sqlite3
import sys
import time
import traceback
import urllib.parse
import warnings

# the protocol has the standard output for itself (main() sends the rest to
# the error output)
PROTOCOL = sys.stdout

SCHEMA_VERSION = 3
USER_AGENT = "SlicerAstro-VO"
HI_REST_WAVELENGTH = 0.21106114054160  # m
SPEED_OF_LIGHT = 299792.458  # km/s
# a service that does not answer at all is given up soon; one that answers
# slowly has the time of the job
CONNECT_TIMEOUT = 15
# (the environment variable SLICERASTRO_VO_HIPS2FITS_URL replaces it: tests)
HIPS2FITS_URL = "https://alasky.cds.unistra.fr/hips-image-services/hips2fits"
SESAME_URL = "https://cds.unistra.fr/cgi-bin/nph-sesame/-oI/SNV?"
NED_URL = "https://ned.ipac.caltech.edu/srs/ObjectLookup"
# the IVOA registry (RegTAP) of the GAVO data centre (reg.g-vo.org, the
# address of pyvo, has no valid HTTPS certificate; the variable
# SLICERASTRO_VO_REGISTRY_URL replaces it: tests)
REGISTRY_URL = "https://dc.g-vo.org/tap"
REGISTRY_WAVEBANDS = ("radio", "millimeter", "infrared", "optical", "uv", "euv", "x-ray", "gamma-ray")
MAXIMUM_THUMBNAIL_BYTES = 8 * 1024 * 1024

# ObsCore columns copied to the columns of the results table
OBSCORE_COLUMNS = (
    "obs_publisher_did", "obs_id", "obs_collection", "facility_name", "instrument_name", "target_name",
    "dataproduct_type", "calib_level", "s_ra", "s_dec", "s_fov", "s_resolution", "s_region", "em_min", "em_max",
    "em_res_power", "t_min", "t_max", "t_exptime", "access_url", "access_format", "access_estsize")


class WorkerError(Exception):
    """An error to show to the user as it is; kind: service, timeout,
    network, account, not-found, input, packages."""

    def __init__(self, message, kind="service"):
        Exception.__init__(self, message)
        self.kind = kind


def send(**event):
    PROTOCOL.write(json.dumps(event, default=str) + "\n")
    PROTOCOL.flush()


def now():
    return datetime.datetime.now(datetime.timezone.utc).replace(microsecond=0).isoformat()


# --------------------------------------------------------------------------
# database

def schemaPath():
    return os.path.join(os.path.dirname(os.path.abspath(__file__)), "schema.sql")


def connect(path):
    database = sqlite3.connect(path, timeout=30.)
    database.row_factory = sqlite3.Row
    database.execute("PRAGMA foreign_keys = ON")
    database.execute("PRAGMA busy_timeout = 30000")
    return database


def createDatabase(path, services=None):
    """A new database with the schema (the browser does this in C++; for the
    tests and scripts). services: list of dictionaries as services.json."""
    database = connect(path)
    database.execute("PRAGMA journal_mode = WAL")
    with open(schemaPath(), encoding="utf-8") as schema:
        database.executescript(schema.read())
    database.execute(f"PRAGMA user_version = {SCHEMA_VERSION}")
    for service in services or []:
        database.execute(
            "INSERT OR IGNORE INTO services (name, title, url, enabled, builtin, geometry, mode, note, account, key) "
            "VALUES (?, ?, ?, ?, 1, ?, ?, ?, ?, ?)",
            (service["name"], service.get("title"), service["url"], int(service.get("enabled", True)),
             service.get("geometry"), service.get("mode", "sync"), service.get("note"),
             json.dumps(service["account"]) if service.get("account") else None, service["name"]))
    database.commit()
    return database


def newSession():
    """An HTTP session with a default timeout (connect, read): pyvo sends its
    queries without one (run_sync passes its keywords to the service). One
    per thread when downloading in parallel."""
    import requests

    class Session(requests.Session):
        timeout = (CONNECT_TIMEOUT, 60)

        def request(self, *arguments, **keywords):
            if keywords.get("timeout") is None:
                keywords["timeout"] = self.timeout
            return requests.Session.request(self, *arguments, **keywords)

    session = Session()
    session.headers["User-Agent"] = USER_AGENT
    return session


class Context:
    """What the actions share: the database, the VO folder, the HTTP session."""

    def __init__(self, databasePath, directory):
        self.databasePath = databasePath
        self.directory = directory
        self.requestId = None
        self._database = None
        self._session = None

    @property
    def database(self):
        if self._database is None:
            if not os.path.exists(self.databasePath):
                raise WorkerError(f"No database {self.databasePath}", "input")
            self._database = connect(self.databasePath)
            version = self._database.execute("PRAGMA user_version").fetchone()[0]
            if version != SCHEMA_VERSION:
                raise WorkerError(f"The database has version {version}, the worker {SCHEMA_VERSION}", "input")
        return self._database

    @property
    def session(self):
        if self._session is None:
            self._session = newSession()
        return self._session

    def folder(self, name):
        path = os.path.join(self.directory, name)
        os.makedirs(path, exist_ok=True)
        return path


# --------------------------------------------------------------------------
# values

def plain(value):
    """A value of a VOTable cell as a JSON/SQLite value (None if masked)."""
    if value is None:
        return None
    try:
        import numpy
        if value is numpy.ma.masked:
            return None
        if isinstance(value, numpy.ma.MaskedArray):
            value = value.filled(numpy.nan) if value.dtype.kind == "f" else value.data
        if isinstance(value, numpy.ndarray):
            return [plain(item) for item in value.tolist()]
        if isinstance(value, numpy.generic):
            value = value.item()
    except ImportError:
        pass
    if isinstance(value, bytes):
        value = value.decode("utf-8", "replace")
    if isinstance(value, float) and not math.isfinite(value):
        return None
    if isinstance(value, (list, tuple)):
        return [plain(item) for item in value]
    return value


def number(value):
    value = plain(value)
    if isinstance(value, (list, tuple)) or value is None or value == "":
        return None
    try:
        value = float(value)
    except (TypeError, ValueError):
        return None
    return value if math.isfinite(value) else None


def separation(ra1, dec1, ra2, dec2):
    """Angle between two positions (deg), haversine formula."""
    if None in (ra1, dec1, ra2, dec2):
        return None
    ra1, dec1, ra2, dec2 = (math.radians(value) for value in (ra1, dec1, ra2, dec2))
    a = math.sin((dec2 - dec1) / 2.) ** 2 + math.cos(dec1) * math.cos(dec2) * math.sin((ra2 - ra1) / 2.) ** 2
    return math.degrees(2. * math.asin(min(1., math.sqrt(a))))


def wavelengthsOfVelocities(velocityMinimum, velocityMaximum, restWavelength=HI_REST_WAVELENGTH):
    """Wavelength range (m) of a line at a range of velocities (km/s,
    optical convention cz, as the HI surveys give their velocities)."""
    low, high = sorted((velocityMinimum, velocityMaximum))
    return restWavelength * (1. + low / SPEED_OF_LIGHT), restWavelength * (1. + high / SPEED_OF_LIGHT)


def parseCoordinates(text):
    """(ra, dec) in degrees of coordinates written as numbers in degrees
    ("114.21 65.60"), sexagesimal ("07:36:51.4 +65:36:09", "7h36m51.4s
    +65d36m09s") or None if the text is not coordinates (e.g. a name)."""
    text = text.strip().replace(",", " ")
    parts = text.split()
    if len(parts) == 2:
        try:
            ra, dec = float(parts[0]), float(parts[1])
        except ValueError:
            pass
        else:
            if 0. <= ra <= 360. and -90. <= dec <= 90.:
                return ra % 360., dec
            raise WorkerError("Coordinates out of range: RA 0 to 360 deg, Dec -90 to 90 deg", "input")
    if not re.fullmatch(r"[0-9hmsd:+\-.\s'\"°]+", text) or not re.search(r"\d", text):
        return None
    try:
        from astropy.coordinates import SkyCoord
        import astropy.units as u
        hours = ":" in text.split()[0] or "h" in text
        coordinates = SkyCoord(text, unit=(u.hourangle if hours else u.deg, u.deg), frame="icrs")
    except Exception:
        return None
    return float(coordinates.ra.deg), float(coordinates.dec.deg)


# --------------------------------------------------------------------------
# errors

def friendlyError(error, timeout=None):
    """A WorkerError with a message for the user."""
    if isinstance(error, WorkerError):
        return error
    try:
        import requests
    except ImportError:
        requests = None
    if requests is not None:
        if isinstance(error, requests.exceptions.ConnectTimeout):
            return WorkerError("The service could not be reached (no answer: server down?).", "network")
        if isinstance(error, requests.exceptions.Timeout):
            # the timeout that ran out: a stall in the TLS handshake is a
            # ReadTimeout of the connect timeout ("read timeout=15")
            fired = re.search(r"timeout=([0-9.]+)", str(error))
            if fired:
                seconds = float(fired.group(1))
                timeout = int(seconds) if seconds.is_integer() else seconds
            return WorkerError(f"The service did not answer in {timeout or ''} s.".replace(" in  s", ""), "timeout")
        if isinstance(error, requests.exceptions.ConnectionError):
            return WorkerError("The service could not be reached (network or server down).", "network")
        if isinstance(error, requests.exceptions.HTTPError) and error.response is not None:
            return httpError(error.response.status_code)
    name = type(error).__name__
    message = str(error).strip()
    if name in ("DALServiceError", "DALQueryError", "DALFormatError", "DALAccessError", "DALJobTimeoutError"):
        status = getattr(error, "code", None)
        if isinstance(status, int) and status >= 400:
            return httpError(status)
        cause = getattr(error, "cause", None)
        if cause is not None and not isinstance(cause, str) and cause is not error:
            nested = friendlyError(cause, timeout)
            if nested.kind in ("timeout", "network"):
                return nested
        if name == "DALJobTimeoutError":
            return WorkerError(f"The service did not finish the query in {timeout} s.", "timeout")
        first = message.splitlines()[0] if message else name
        if "timed out" in message.lower() or "timeout" in message.lower():
            return WorkerError(f"The service did not finish the query in time: {first}", "timeout")
        return WorkerError(f"The service answered: {first}", "service")
    return WorkerError(f"{name}: {message}" if message else name, "internal")


def httpError(status):
    if status in (401, 403):
        return WorkerError(f"The service needs an account for this (HTTP {status}).", "account")
    if status == 404:
        return WorkerError("The service does not have it (HTTP 404).", "not-found")
    if status >= 500:
        return WorkerError(f"The service has a problem (HTTP {status}); try again later.", "service")
    return WorkerError(f"The service answered HTTP {status}.", "service")


# --------------------------------------------------------------------------
# actions

def actionPing(context, **parameters):
    return {"pid": os.getpid()}


def actionCheck(context, service=None, url=None, mode=None, timeout=30, **parameters):
    """Whether a service answers: a TAP service its ObsCore table (a query
    of one row), a MocServer its list of survey cubes. url and mode: values
    not saved yet (else those of the service). The outcome is the status of
    the service (when its saved address is checked)."""
    row = None
    if service is not None:
        row = context.database.execute("SELECT * FROM services WHERE id = ?", (service,)).fetchone()
        if row is None:
            raise WorkerError("The service is not in the database.", "input")
    url = (url or (row["url"] if row is not None else "") or "").strip().rstrip("/")
    mode = mode or (row["mode"] if row is not None else "sync")
    if not url.startswith(("http://", "https://")):
        raise WorkerError("The address of a service starts with http:// or https://", "input")
    saved = row is not None and row["url"].rstrip("/") == url

    def status(state, message):
        if saved:
            context.database.execute("UPDATE services SET status = ?, status_message = ?, checked = ? WHERE id = ?",
                                     (state, message, now(), service))
            context.database.commit()

    started = time.monotonic()
    context.session.timeout = (min(CONNECT_TIMEOUT, timeout), timeout)
    send(id=context.requestId, event="progress", progress=10, message=f"Asking {url}")
    try:
        if mode == "hips":
            response = context.session.get(url, params={"expr": SURVEY_EXPRESSION, "get": "id", "fmt": "json"})
            if response.status_code >= 400:
                raise httpError(response.status_code)
            try:
                identifiers = response.json()
            except ValueError:
                identifiers = None
            if not isinstance(identifiers, list):
                raise WorkerError("The service is not a MocServer (no list of collections).", "service")
            message = f"{len(identifiers)} survey cubes (HiPS3D)"
        else:
            import pyvo
            tap = pyvo.dal.TAPService(url, session=context.session)
            if mode == "async":
                table = tap.run_async("SELECT TOP 1 * FROM ivoa.obscore", timeout=timeout)
            else:
                table = tap.run_sync("SELECT TOP 1 * FROM ivoa.obscore")
            names = {name.lower() for name in table.fieldnames}
            missing = [name for name in ("s_ra", "s_dec", "dataproduct_type", "access_url") if name not in names]
            message = f"ObsCore table ({len(names)} columns)"
            if missing:
                message += ", without " + ", ".join(missing)
    except Exception as error:
        failure = friendlyError(error, timeout)
        status("error", str(failure))
        raise failure
    seconds = time.monotonic() - started
    message += f": answered in {seconds:.1f} s"
    status("ok", message)
    return {"ok": True, "seconds": seconds, "message": message}


def adqlString(text):
    return "'" + str(text).replace("'", "''") + "'"


def registryQuery(keywords="", waveband="", maximumRows=200):
    """ADQL of the registry (RegTAP 1.1): the TAP capabilities of the
    resources that declare the ObsCore data model, with every keyword in
    their title, description, short name or identifier."""
    conditions = [
        "c.standard_id LIKE 'ivo://ivoa.net/std/tap%'",
        "i.intf_type = 'vs:paramhttp'",
        "r.ivoid IN (SELECT ivoid FROM rr.res_detail WHERE detail_xpath = '/capability/dataModel/@ivo-id' "
        "AND 1 = ivo_nocasematch(detail_value, 'ivo://ivoa.net/std/obscore%'))",
    ]
    for word in re.findall(r"[\w.+-]+", keywords or "")[:6]:
        # (a short word, e.g. HI, only as a word: not inside Hitomi)
        alternatives = [f"1 = ivo_hasword(r.res_title, {adqlString(word)})",
                        f"1 = ivo_hasword(r.res_description, {adqlString(word)})",
                        f"1 = ivo_nocasematch(r.short_name, {adqlString(word)})"]
        if len(word) >= 4:
            alternatives.append(f"1 = ivo_nocasematch(r.ivoid, {adqlString(f'%{word}%')})")
        conditions.append("(" + " OR ".join(alternatives) + ")")
    if waveband:
        if waveband not in REGISTRY_WAVEBANDS:
            raise WorkerError(f"Unknown waveband {waveband}", "input")
        conditions.append(f"1 = ivo_hashlist_has(r.waveband, {adqlString(waveband)})")
    return (f"SELECT TOP {int(maximumRows)} r.ivoid, r.short_name, r.res_title, r.res_description, r.reference_url, "
            "r.waveband, i.access_url FROM rr.resource AS r "
            "JOIN rr.capability AS c ON c.ivoid = r.ivoid "
            "JOIN rr.interface AS i ON i.ivoid = c.ivoid AND i.cap_index = c.cap_index "
            "WHERE " + " AND ".join(conditions))


def normalizedUrl(url):
    return re.sub(r"^https?://", "", (url or "").strip().rstrip("/").lower())


def actionRegistry(context, keywords="", waveband="", maximumRows=200, timeout=60, **parameters):
    """The archives of the IVOA registry: TAP services with an ObsCore table
    (keywords and waveband narrow the list). One entry per resource (its
    HTTPS address if it has one); known: a service of the database already
    has its address."""
    import pyvo
    context.session.timeout = (min(CONNECT_TIMEOUT, timeout), timeout)
    send(id=context.requestId, event="progress", progress=10, message="Asking the registry")
    url = os.environ.get("SLICERASTRO_VO_REGISTRY_URL", REGISTRY_URL)
    try:
        table = pyvo.dal.TAPService(url, session=context.session).run_sync(
            registryQuery(keywords, waveband, maximumRows))
    except Exception as error:
        raise friendlyError(error, timeout)
    known = set()
    try:
        known = {normalizedUrl(row["url"]) for row in context.database.execute("SELECT url FROM services")}
    except WorkerError:
        pass
    services = {}
    for row in table:
        ivoid = plain(row["ivoid"]) or ""
        address = (plain(row["access_url"]) or "").strip().rstrip("/")
        if not address.startswith(("http://", "https://")):
            continue
        entry = services.get(ivoid)
        if entry is not None and not (address.startswith("https://") and entry["url"].startswith("http://")):
            continue
        description = re.sub(r"\s+", " ", plain(row["res_description"]) or "").strip()
        services[ivoid] = {
            "ivoid": ivoid,
            "name": plain(row["short_name"]) or ivoid.replace("ivo://", "").split("/")[0],
            "title": plain(row["res_title"]) or "",
            "description": description[:600] + ("…" if len(description) > 600 else ""),
            "reference": plain(row["reference_url"]) or "",
            "wavebands": [band for band in (plain(row["waveband"]) or "").split("#") if band],
            "url": address,
            "known": normalizedUrl(address) in known,
        }
    result = sorted(services.values(), key=lambda entry: (entry["known"], entry["title"].lower()))
    return {"services": result, "registry": url}


def actionResolve(context, target="", timeout=30, **parameters):
    """Coordinates of a target: coordinates as typed, or a name resolved by
    Sesame (CDS: SIMBAD, NED, VizieR), then by NED."""
    target = (target or "").strip()
    if not target:
        raise WorkerError("Type a name (e.g. NGC 2403) or coordinates (e.g. 114.21 65.60).", "input")
    coordinates = parseCoordinates(target)
    if coordinates is not None:
        return {"ra": coordinates[0], "dec": coordinates[1], "resolver": "coordinates"}
    failures = []
    try:
        response = context.session.get(SESAME_URL + urllib.parse.quote(target), timeout=timeout)
        response.raise_for_status()
        match = re.search(r"^%J\s+([-+0-9.]+)\s+([-+0-9.]+)", response.text, re.M)
        if match:
            return {"ra": float(match.group(1)), "dec": float(match.group(2)), "resolver": "Sesame"}
    except Exception as error:
        failures.append(friendlyError(error, timeout))
    try:
        response = context.session.post(NED_URL, data={"json": json.dumps({"name": {"v": target}})}, timeout=timeout)
        if response.status_code == 200:
            answer = response.json()
            position = (answer.get("Preferred") or {}).get("Position") or {}
            if answer.get("ResultCode") in (2, 3) and "RA" in position:
                return {"ra": float(position["RA"]), "dec": float(position["Dec"]), "resolver": "NED"}
    except Exception as error:
        failures.append(friendlyError(error, timeout))
    if failures and all(failure.kind in ("timeout", "network") for failure in failures):
        raise WorkerError("The name resolvers (Sesame, NED) could not be reached.", "network")
    raise WorkerError(f'"{target}" is not known to Sesame (SIMBAD, NED, VizieR) and NED.', "not-found")


def obscoreQuery(search, geometry, maximumRows):
    """ADQL of a search on the ObsCore table (geometry: intersects or
    contains)."""
    circle = "CIRCLE('ICRS', %.8f, %.8f, %.8f)" % (search["ra"], search["dec"], search["radius"])
    if geometry == "contains":
        conditions = [f"1=CONTAINS(POINT('ICRS', s_ra, s_dec), {circle})"]
    else:
        conditions = [f"1=INTERSECTS(s_region, {circle})"]
    if search["product_type"]:
        if not re.fullmatch(r"[a-z\-]+", search["product_type"]):
            raise WorkerError(f"Unknown product type {search['product_type']}", "input")
        # (some archives write it in capitals, e.g. JVO: CUBE)
        conditions.append(f"(dataproduct_type = '{search['product_type']}' OR "
                          f"dataproduct_type = '{search['product_type'].upper()}')")
    if search["em_min"] is not None and search["em_max"] is not None:
        conditions.append("em_min <= %.10g AND em_max >= %.10g" % (search["em_max"], search["em_min"]))
    return f"SELECT TOP {int(maximumRows) + 1} * FROM ivoa.obscore WHERE " + " AND ".join(conditions)


def geometryUnsupported(error):
    text = str(error).lower()
    return "intersects" in text or "s_region" in text or "unsupported" in text or "not supported" in text


def actionQuery(context, search=None, service=None, maximumRows=500, timeout=120, **parameters):
    """The ObsCore query of a search on a service: its results replace the
    previous ones of the same search and service."""
    import pyvo
    database = context.database
    searchRow = database.execute("SELECT * FROM searches WHERE id = ?", (search,)).fetchone()
    serviceRow = database.execute("SELECT * FROM services WHERE id = ?", (service,)).fetchone()
    if searchRow is None or serviceRow is None:
        raise WorkerError("The search or the service is not in the database.", "input")
    if searchRow["ra"] is None or searchRow["dec"] is None:
        raise WorkerError("The search has no position.", "input")
    database.execute("INSERT OR REPLACE INTO search_services (search_id, service_id, status) VALUES (?, ?, 'running')",
                     (search, service))
    database.commit()
    send(id=context.requestId, event="progress", progress=5, message=f"Querying {serviceRow['name']}")
    started = time.monotonic()
    context.session.timeout = (min(CONNECT_TIMEOUT, timeout), timeout)
    if serviceRow["mode"] == "hips":
        return querySurveys(context, searchRow, serviceRow, maximumRows, timeout, started)
    tap = pyvo.dal.TAPService(serviceRow["url"], session=context.session)
    geometries = [serviceRow["geometry"]] if serviceRow["geometry"] else ["intersects", "contains"]
    table = None
    try:
        for index, geometry in enumerate(geometries):
            adql = obscoreQuery(searchRow, geometry, maximumRows)
            try:
                if serviceRow["mode"] == "async":
                    table = tap.run_async(adql, timeout=timeout)
                else:
                    table = tap.run_sync(adql)
            except Exception as error:
                if index + 1 < len(geometries) and geometryUnsupported(error):
                    continue
                raise
            if not serviceRow["geometry"]:
                database.execute("UPDATE services SET geometry = ? WHERE id = ?", (geometry, service))
            break
    except Exception as error:
        raise queryFailed(database, search, service, friendlyError(error, timeout), started)
    send(id=context.requestId, event="progress", progress=80, message=f"Reading the results of {serviceRow['name']}")
    names = {name.lower(): name for name in table.fieldnames}
    links = datalinkService(table)
    rows = list(table)
    truncated = len(rows) > maximumRows
    rows = rows[:maximumRows]
    database.execute("DELETE FROM results WHERE search_id = ? AND service_id = ?", (search, service))
    for row in rows:
        values = {column: plain(row[names[column]]) if column in names else None for column in OBSCORE_COLUMNS}
        values["access_url"] = datalinkUrl(values["access_url"], links, lambda column: plain(row[column]))
        for column in ("s_ra", "s_dec", "s_fov", "s_resolution", "em_min", "em_max", "em_res_power", "t_min",
                       "t_max", "t_exptime"):
            values[column] = number(values[column])
        for column in ("calib_level", "access_estsize"):
            value = number(values[column])
            values[column] = int(value) if value is not None else None
        if isinstance(values["s_region"], list):
            values["s_region"] = " ".join(str(item) for item in values["s_region"])
        values["separation"] = separation(searchRow["ra"], searchRow["dec"], values["s_ra"], values["s_dec"])
        values["columns"] = json.dumps({name: plain(row[name]) for name in table.fieldnames}, default=str)
        insertResult(database, search, service, values)
    return queryDone(database, search, service, len(rows), truncated, started)


def queryFailed(database, search, service, failure, started):
    """Write the failure of the query of a search on a service; the error to
    raise."""
    database.execute("UPDATE search_services SET status = 'failed', message = ?, seconds = ? "
                     "WHERE search_id = ? AND service_id = ?",
                     (str(failure), time.monotonic() - started, search, service))
    database.execute("UPDATE services SET status = 'error', status_message = ?, checked = ? WHERE id = ?",
                     (str(failure), now(), service))
    database.commit()
    return failure


def queryDone(database, search, service, rows, truncated, started):
    seconds = time.monotonic() - started
    database.execute("UPDATE search_services SET status = 'done', message = NULL, rows = ?, truncated = ?, seconds = ? "
                     "WHERE search_id = ? AND service_id = ?", (rows, int(truncated), seconds, search, service))
    database.execute("UPDATE services SET status = 'ok', status_message = NULL, checked = ? WHERE id = ?",
                     (now(), service))
    database.commit()
    return {"rows": rows, "truncated": truncated, "seconds": seconds}


def insertResult(database, search, service, values):
    # (the type in lower case: some archives write it in capitals, e.g. JVO)
    if isinstance(values.get("dataproduct_type"), str):
        values = dict(values, dataproduct_type=values["dataproduct_type"].lower())
    columns = list(values.keys())
    cursor = database.execute(
        f"INSERT INTO results (search_id, service_id, {', '.join(columns)}) "
        f"VALUES (?, ?, {', '.join('?' for _ in columns)})",
        [search, service] + [values[column] for column in columns])
    return cursor.lastrowid


def isWebAddress(url):
    return isinstance(url, str) and url.strip().lower().startswith(("http://", "https://"))


def datalinkService(table):
    """The DataLink service that query results describe (a service
    descriptor of the response; CADC gives the identifiers of its data, not
    addresses, as access_url): (address, parameter, column of its value) or
    None."""
    try:
        resources = list(table.votable.resources)
        fields = table.resultstable.fields
    except Exception:
        return None
    for resource in resources:
        if resource.type != "meta" or (resource.utype or "").lower() != "adhoc:service":
            continue
        description = describeService(resource)
        if not (description.get("standardID") or "").startswith("ivo://ivoa.net/std/DataLink#links") or \
                not isWebAddress(description.get("accessURL")):
            continue
        for entry in description["parameters"]:
            field = next((field for field in fields if entry["ref"] and field.ID == entry["ref"]), None)
            if field is not None:
                return description["accessURL"], entry["name"], field.name
    return None


def datalinkUrl(accessUrl, service, value):
    """The address of the DataLink of a result whose access_url is not an
    address (e.g. ivo://cadc.nrc.ca/JCMT?...), from the DataLink service of
    the results; value(column): the value of a column of the result."""
    if isWebAddress(accessUrl) or not accessUrl or service is None:
        return accessUrl
    address, parameter, column = service
    identifier = value(column)
    if not identifier:
        return accessUrl
    separator = "&" if "?" in address else "?"
    return address + separator + urllib.parse.urlencode({parameter: identifier})


def resolveAccessUrl(context, serviceRow, row, timeout):
    """The access URL of a result found before its archive's DataLink
    service was read (results kept from an earlier search): the service from
    a query of one row."""
    accessUrl = row["access_url"]
    if isWebAddress(accessUrl) or not accessUrl or serviceRow is None or serviceRow["mode"] == "hips":
        return accessUrl
    import pyvo
    context.session.timeout = (min(CONNECT_TIMEOUT, timeout), timeout)
    try:
        table = pyvo.dal.TAPService(serviceRow["url"], session=context.session).run_sync(
            "SELECT TOP 1 * FROM ivoa.obscore")
    except Exception as error:
        sys.stderr.write(f"DataLink service of {serviceRow['url']}: {error}\n")
        return accessUrl
    try:
        columns = json.loads(row["columns"] or "{}")
    except ValueError:
        columns = {}
    resolved = datalinkUrl(accessUrl, datalinkService(table), lambda column: columns.get(column))
    if resolved != accessUrl:
        context.database.execute("UPDATE results SET access_url = ? WHERE id = ?", (resolved, row["id"]))
        context.database.commit()
    return resolved


def describeService(resource):
    """A DataLink service descriptor (astropy VOTable resource) as a
    dictionary: accessURL, standardID, input parameters."""
    description = {"id": resource.ID, "parameters": []}
    for param in resource.params:
        if param.name in ("accessURL", "standardID", "resourceIdentifier", "contentType"):
            description[param.name] = plain(param.value)
    for group in resource.groups:
        if group.name != "inputParams":
            continue
        for param in group.entries:
            # a value given by the service (e.g. ID) is passed as it is; the
            # others are chosen by the client (astropy reads an empty value
            # of a number as zeros: only text values are taken)
            value = plain(param.value)
            fixed = param.datatype in ("char", "unicodeChar") and isinstance(value, str) and value.strip() != ""
            entry = {"name": param.name, "ucd": param.ucd, "unit": str(param.unit) if param.unit else None,
                     "datatype": param.datatype, "arraysize": param.arraysize, "ref": getattr(param, "ref", None),
                     "value": value if fixed else None}
            values = getattr(param, "values", None)
            if values is not None:
                entry["minimum"] = plain(values.min)
                entry["maximum"] = plain(values.max)
                if values.options:
                    entry["options"] = [plain(option[1]) for option in values.options]
            description["parameters"].append(entry)
    return description


def fetch(context, url, timeout, maximumBytes=None, auth=None):
    response = context.session.get(url, timeout=timeout, stream=maximumBytes is not None, auth=auth)
    if response.status_code >= 400:
        raise httpError(response.status_code)
    if maximumBytes is None:
        return response
    content = io.BytesIO()
    for chunk in response.iter_content(65536):
        content.write(chunk)
        if content.tell() > maximumBytes:
            response.close()
            raise WorkerError("The file is larger than expected.", "service")
    response._content = content.getvalue()
    return response


# --------------------------------------------------------------------------
# accounts (e.g. CASDA: a CSIRO OPAL account). The password is given with a
# job (kept by the browser for the session only) or is in the keyring of the
# system (remembered); it is never written to the database.

KEYRING_PREFIX = "SlicerAstro VO"


def serviceAccount(serviceRow):
    try:
        return json.loads(serviceRow["account"]) if serviceRow["account"] else None
    except (ValueError, IndexError, KeyError):
        return None


def keyringName(account):
    return f"{KEYRING_PREFIX} {urllib.parse.urlparse(account.get('login', '')).netloc or account.get('kind', '')}"


def credentials(account, username, password):
    """(username, password) of an account: the password given, or the one
    remembered in the keyring; None without a user name."""
    if not account or not username:
        return None
    if not password:
        try:
            import keyring
            password = keyring.get_password(keyringName(account), username)
        except Exception:
            password = None
    return (username, password) if password else None


def actionLogin(context, service=None, username="", password="", remember=False, timeout=30, **parameters):
    """Check the user name and password of the account of a service; with
    remember, the password goes to the keyring of the system."""
    row = context.database.execute("SELECT * FROM services WHERE id = ?", (service,)).fetchone()
    account = serviceAccount(row) if row else None
    if not account:
        raise WorkerError("This archive needs no account.", "input")
    if not username or not password:
        raise WorkerError("Type the user name and the password.", "input")
    try:
        response = context.session.get(account["login"], auth=(username, password), timeout=timeout)
    except Exception as error:
        raise friendlyError(error, timeout)
    if response.status_code in (401, 403):
        raise WorkerError("The user name or the password is not right.", "account")
    if response.status_code >= 400:
        raise httpError(response.status_code)
    remembered = False
    if remember:
        try:
            import keyring
            keyring.set_password(keyringName(account), username, password)
            remembered = True
        except Exception:
            remembered = False
    return {"ok": True, "remembered": remembered}


def actionLogout(context, service=None, username="", **parameters):
    """Forget the password of an account in the keyring."""
    row = context.database.execute("SELECT * FROM services WHERE id = ?", (service,)).fetchone()
    account = serviceAccount(row) if row else None
    if account and username:
        try:
            import keyring
            keyring.delete_password(keyringName(account), username)
        except Exception:
            pass
    return {}


def isDatalink(accessFormat, accessUrl=None):
    """The access URL of a result is a DataLink service (some ObsCore tables
    cut access_format, e.g. ALMA: "applicati")."""
    if "datalink" in (accessFormat or "").lower():
        return True
    path = urllib.parse.urlparse(accessUrl or "").path.lower()
    return "/datalink" in path or path.endswith("/links")


MAXIMUM_NESTED_DATALINKS = 8


def readDatalink(context, url, timeout, auth=None):
    """The rows of a DataLink document (dictionaries) and its service
    descriptors (by id)."""
    from astropy.io import votable
    import pyvo
    response = fetch(context, url, timeout, auth=auth)
    with warnings.catch_warnings():
        warnings.simplefilter("ignore")
        table = votable.parse(io.BytesIO(response.content), verify="ignore")
    links = pyvo.dal.adhoc.DatalinkResults(table, url=url)
    services = {}
    for resource in links.iter_adhocservices():
        if resource.ID:
            services[resource.ID] = describeService(resource)
    tokens = "authenticated_id_token" in links.fieldnames
    rows = []
    for link in links:
        rows.append({
            "semantics": plain(link.semantics), "description": plain(link.description),
            "content_type": plain(link.content_type), "content_length": number(link.content_length),
            "access_url": plain(link.access_url), "service_def": plain(link.service_def),
            "error_message": plain(link.error_message),
            "token": plain(link["authenticated_id_token"]) if tokens else None, "service": None})
    for row in rows:
        if row["service_def"]:
            row["service"] = services.get(row["service_def"])
    return rows


def urlName(url):
    """The file name of a URL: its path, or its ID parameter (as the
    DataLink and SODA services name the data)."""
    parsed = urllib.parse.urlparse(url or "")
    identifier = urllib.parse.parse_qs(parsed.query).get("ID")
    name = identifier[0] if identifier else parsed.path
    return name.rstrip("/").rsplit("/", 1)[-1]


def isFitsProduct(product):
    name = urlName(product["access_url"]).lower()
    return "fits" in (product["content_type"] or "").lower() or \
        name.endswith((".fits", ".fit", ".fts", ".fits.gz", ".fit.gz", ".fz"))


def expandPackages(context, products, timeout, auth):
    """Products that are DataLinks of their own (ALMA: the contents of each
    package, a tar file of the whole observation) replaced by their rows:
    the files one by one, each with its cutout service (SODA). The rows of
    the cutout services are attached to their files."""
    expanded = []
    count = 0
    for product in products:
        nested = "content=datalink" in (product["content_type"] or "").lower() and product["access_url"]
        if not nested or count >= MAXIMUM_NESTED_DATALINKS:
            expanded.append(product)
            continue
        count += 1
        try:
            rows = readDatalink(context, product["access_url"], timeout, auth)
        except Exception as error:
            sys.stderr.write(f"Contents of {product['access_url']}: {friendlyError(error, timeout)}\n")
            expanded.append(product)
            continue
        package = urlName(product["access_url"])
        files = {urlName(row["access_url"]): row for row in rows
                 if row["access_url"] and not row["service_def"] and row["semantics"] == "#this"}
        for row in rows:
            if row["service"] and row["semantics"] == "#cutout":
                target = files.get(urlName(row["service"].get("accessURL")) or urlName(row["access_url"]))
                if target is not None and target["service"] is None:
                    target["service"] = row["service"]
                    continue
            if not row["service_def"]:
                # the name of the file without the prefix of ALMA (member.<uid>.:
                # the uid is the result), e.g. NGC4636_sci.spw16.cube.I.pbcor.fits
                name = re.sub(r"^member\.uid___[A-Za-z0-9_]+?\.", "", urlName(row["access_url"]))
                row["description"] = name + (f" (in {package})" if package else "")
                if (row["content_type"] or "application/octet-stream") == "application/octet-stream" and \
                        name.lower().endswith((".fits", ".fit", ".fts")):
                    row["content_type"] = "application/fits"
            expanded.append(row)
    return expanded, count > 0


def productRank(product, result):
    """How well a product is the data of a result (higher first): FITS data,
    a cube, corrected for the primary beam (ALMA), of the source and of the
    spectral window of the result (ALMA obs_id ...source.n4636.spw.16), not
    of a calibrator (bandpass, phase, check, flux), with a cutout service."""
    name = urlName(product["access_url"]).lower()
    identifier = (result["obs_id"] or "").lower()
    rank = 0
    if product["semantics"] == "#this":
        rank += 1
    if product["service"]:
        rank += 1
    if isFitsProduct(product):
        rank += 4
        if ".cube." in name:
            rank += 2
        if "pbcor" in name:
            rank += 2
        if re.search(r"\.pb\.", name):
            rank -= 3
        window = re.search(r"\.spw\.?(\d+)", identifier)
        if window and f"spw{window.group(1)}." in name:
            rank += 3
        source = re.search(r"\.source\.([^.]+)", identifier)
        if source and source.group(1) in name:
            rank += 3
        if re.search(r"_(bp|ph|chk|flux|pol|amp|check)[._]", name):
            rank -= 3
    return rank


def actionDatalink(context, result=None, timeout=60, username="", password="", **parameters):
    """The products of a result (its DataLink rows; DataLinks within them,
    as the packages of ALMA, are opened); without DataLink the access URL of
    the result is its only product. Archives with accounts (CASDA) give their
    DataLink with the user name and password."""
    database = context.database
    row = database.execute("SELECT * FROM results WHERE id = ?", (result,)).fetchone()
    if row is None:
        raise WorkerError("The result is not in the database.", "input")
    serviceRow = database.execute("SELECT * FROM services WHERE id = ?", (row["service_id"],)).fetchone()
    auth = credentials(serviceAccount(serviceRow), username, password)
    accessUrl = resolveAccessUrl(context, serviceRow, row, timeout)
    products = []
    if accessUrl and not isWebAddress(accessUrl):
        failure = WorkerError(f"The archive gives no address for the data, only their identifier ({accessUrl}).",
                              "service")
        database.execute("UPDATE results SET products_status = 'failed', products_message = ? WHERE id = ?",
                         (str(failure), result))
        database.commit()
        raise failure
    if isDatalink(row["access_format"], accessUrl):
        try:
            products = readDatalink(context, accessUrl, timeout, auth)
        except Exception as error:
            failure = friendlyError(error, timeout)
            database.execute("UPDATE results SET products_status = 'failed', products_message = ? WHERE id = ?",
                             (str(failure), result))
            database.commit()
            raise failure
        products, expanded = expandPackages(context, products, timeout, auth)
        if expanded:
            products.sort(key=lambda product: -productRank(product, row))
    elif accessUrl:
        products.append({
            "semantics": "#this", "description": "The data", "content_type": row["access_format"],
            "content_length": row["access_estsize"] * 1024 if row["access_estsize"] else None,
            "access_url": accessUrl, "service_def": None, "error_message": None, "token": None,
            "service": None})
    database.execute("DELETE FROM products WHERE result_id = ?", (result,))
    for product in products:
        length = product["content_length"]
        database.execute(
            "INSERT INTO products (result_id, semantics, description, content_type, content_length, access_url, "
            "service_def, service, error_message, token) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
            (result, product["semantics"], product["description"], product["content_type"],
             int(length) if length is not None and length > 0 else None, product["access_url"],
             product["service_def"], json.dumps(product["service"]) if product["service"] else None,
             product["error_message"], product["token"] or None))
    database.execute("UPDATE results SET products_status = ?, products_message = NULL WHERE id = ?",
                     ("done" if products else "none", result))
    # the size of the data (kB) when the archive did not give it (CADC: 0)
    sizes = [product["content_length"] for product in products
             if product["semantics"] == "#this" and product["content_length"] and not product["service_def"]]
    if sizes and not row["access_estsize"]:
        database.execute("UPDATE results SET access_estsize = ? WHERE id = ?", (int(max(sizes) / 1024), result))
    database.commit()
    return {"products": len(products)}


IMAGE_SIGNATURES = ((b"\x89PNG", "png"), (b"\xff\xd8\xff", "jpg"), (b"GIF8", "gif"))


def imageExtension(content):
    for signature, extension in IMAGE_SIGNATURES:
        if content.startswith(signature):
            return extension
    return None


def actionThumbnail(context, result=None, size=256, timeout=30, **parameters):
    """A picture of a result in the thumbnails folder: the thumbnail or
    preview of its DataLink products, otherwise the sky at its position
    (DSS2 colour from the CDS hips2fits service)."""
    database = context.database
    row = database.execute("SELECT * FROM results WHERE id = ?", (result,)).fetchone()
    if row is None:
        raise WorkerError("The result is not in the database.", "input")
    serviceRow = database.execute("SELECT mode FROM services WHERE id = ?", (row["service_id"],)).fetchone()
    folder = context.folder("thumbnails")
    surveyImage = row["access_format"] == SURVEY_IMAGE_FORMAT
    if serviceRow is not None and serviceRow["mode"] == "hips" and not surveyImage:
        content = surveyThumbnail(context, row, timeout)
        if content and imageExtension(content):
            return saveThumbnail(database, folder, result, content, imageExtension(content), "survey")
    if row["products_status"] is None:
        try:
            actionDatalink(context, result=result, timeout=timeout)
        except WorkerError:
            pass
    candidates = database.execute(
        "SELECT access_url, content_length FROM products WHERE result_id = ? AND access_url IS NOT NULL AND "
        "(semantics = '#thumbnail' OR semantics = '#preview') AND (content_type IS NULL OR content_type LIKE 'image/%') "
        "ORDER BY semantics = '#thumbnail' DESC, id", (result,)).fetchall()
    for candidate in candidates:
        if candidate["content_length"] and candidate["content_length"] > MAXIMUM_THUMBNAIL_BYTES:
            continue
        try:
            content = fetch(context, candidate["access_url"], timeout, MAXIMUM_THUMBNAIL_BYTES).content
        except Exception:
            continue
        extension = imageExtension(content)
        if extension:
            return saveThumbnail(database, folder, result, content, extension, "preview")
    if row["s_ra"] is not None and row["s_dec"] is not None:
        fov = max(min((row["s_fov"] or 0.) * 1.2, 10.), 2. / 60.)
        # (a survey image: the survey itself)
        survey = row["obs_id"] if surveyImage else "CDS/P/DSS2/color"
        query = urllib.parse.urlencode({
            "hips": survey, "width": size, "height": size, "fov": fov, "projection": "TAN",
            "coordsys": "icrs", "ra": row["s_ra"], "dec": row["s_dec"], "format": "jpg"})
        try:
            service = os.environ.get("SLICERASTRO_VO_HIPS2FITS_URL", HIPS2FITS_URL)
            content = fetch(context, f"{service}?{query}", timeout, MAXIMUM_THUMBNAIL_BYTES).content
            extension = imageExtension(content)
            if extension:
                return saveThumbnail(database, folder, result, content, extension, "sky")
        except Exception as error:
            failure = friendlyError(error, timeout)
            if failure.kind in ("timeout", "network"):
                raise failure
    database.execute("UPDATE results SET thumbnail = '', thumbnail_kind = NULL WHERE id = ?", (result,))
    database.commit()
    return {"thumbnail": ""}


def saveThumbnail(database, folder, result, content, extension, kind):
    name = f"{result}.{extension}"
    with open(os.path.join(folder, name), "wb") as file:
        file.write(content)
    database.execute("UPDATE results SET thumbnail = ?, thumbnail_kind = ? WHERE id = ?", (name, kind, result))
    database.commit()
    return {"thumbnail": name, "kind": kind}


SODA_SYNC = "ivo://ivoa.net/std/soda#sync"


def actionCutout(context, product=None, circle=None, band=None, **parameters):
    """URL of a SODA cutout of a product (a service descriptor of the
    DataLink products of its result): circle [ra, dec, radius] (deg), band
    [minimum, maximum] (m)."""
    database = context.database
    row = database.execute("SELECT * FROM products WHERE id = ?", (product,)).fetchone()
    if row is None:
        raise WorkerError("The product is not in the database.", "input")
    services = [row] if row["service"] else []
    others = database.execute(
        "SELECT * FROM products WHERE result_id = ? AND service IS NOT NULL AND id != ?",
        (row["result_id"], product)).fetchall()
    # the service of this file first (by its name); a service of another file
    # (ALMA lists one per file: the file in the ID of its URL) is not used
    name = urlName(row["access_url"])
    for other in others:
        accessUrl = json.loads(other["service"]).get("accessURL") or ""
        if "ID" not in urllib.parse.parse_qs(urllib.parse.urlparse(accessUrl).query):
            services.append(other)
        elif name and urlName(accessUrl) == name:
            services.insert(0, other)
    for candidate in services:
        service = json.loads(candidate["service"])
        if (service.get("standardID") or "").lower().startswith(SODA_SYNC) and service.get("accessURL"):
            break
    else:
        raise WorkerError("The archive offers no cutouts (SODA) of these data.", "not-found")
    query = []
    names = set()
    for parameter in service["parameters"]:
        names.add(parameter["name"].upper())
        if parameter.get("value") not in (None, ""):
            query.append((parameter["name"], str(parameter["value"])))
    if not names:
        # a descriptor without its input parameters (ALMA): those of SODA
        names = {"CIRCLE", "BAND"}
    cutout = {}
    if circle:
        if "CIRCLE" not in names:
            raise WorkerError("The cutout service of the archive does not cut on the sky (CIRCLE).", "not-found")
        cutout["CIRCLE"] = "%.8f %.8f %.8f" % tuple(circle)
    if band:
        if "BAND" not in names:
            raise WorkerError("The cutout service of the archive does not cut the spectral axis (BAND).", "not-found")
        cutout["BAND"] = "%.10g %.10g" % tuple(sorted(band))
    query += list(cutout.items())
    separator = "&" if "?" in service["accessURL"] else "?"
    return {"url": service["accessURL"] + separator + urllib.parse.urlencode(query), "cutout": cutout,
            "result": row["result_id"]}


UWS_NS = {"uws": "http://www.ivoa.net/xml/UWS/v1.0", "xlink": "http://www.w3.org/1999/xlink"}


def actionStage(context, result=None, circle=None, band=None, username="", password="", timeout=1800,
                interval=10, **parameters):
    """The data of a result of an archive that stages its files (CASDA): an
    asynchronous SODA job (UWS) with the authenticated identifiers of the
    DataLink products, a cutout if circle [ra, dec, radius] (deg) or band
    [minimum, maximum] (m); the files are brought online (minutes for large
    cubes) and their URLs returned."""
    from xml.etree import ElementTree
    database = context.database
    row = database.execute("SELECT * FROM results WHERE id = ?", (result,)).fetchone()
    if row is None:
        raise WorkerError("The result is not in the database.", "input")
    serviceRow = database.execute("SELECT * FROM services WHERE id = ?", (row["service_id"],)).fetchone()
    account = serviceAccount(serviceRow)
    auth = credentials(account, username, password)
    if auth is None:
        raise WorkerError("Sign in to the archive first (its data need an account).", "account")
    send(id=context.requestId, event="progress", progress=2, message="Reading the products")
    actionDatalink(context, result=result, timeout=min(timeout, 60), username=auth[0], password=auth[1])
    serviceName = "cutout_service" if circle or band else "async_service"
    products = database.execute("SELECT * FROM products WHERE result_id = ? AND service_def = ? AND token IS NOT NULL",
                                (result, serviceName)).fetchall()
    if not products:
        raise WorkerError("The account has no access to these data (not released, or of another project).",
                          "account")
    service = json.loads(products[0]["service"] or "{}")
    accessUrl = service.get("accessURL")
    if not accessUrl:
        raise WorkerError("The archive gives no service for these data.", "service")
    session = context.session
    try:
        response = session.post(accessUrl, params=[("ID", product["token"]) for product in products], timeout=60)
        if response.status_code >= 400:
            raise httpError(response.status_code)
        job = response.url
        cutout = {}
        if circle:
            cutout["POS"] = "CIRCLE %.8f %.8f %.8f" % tuple(circle)
        if band:
            cutout["BAND"] = "%.10g %.10g" % tuple(sorted(band))
        if cutout:
            response = session.post(job + "/parameters", data=cutout, timeout=60)
            if response.status_code >= 400:
                raise httpError(response.status_code)
        session.post(job + "/phase", data={"phase": "RUN"}, timeout=60)
        started = time.monotonic()
        while True:
            response = session.get(job, timeout=60)
            if response.status_code >= 400:
                raise httpError(response.status_code)
            details = ElementTree.fromstring(response.content)
            phase = (details.findtext("uws:phase", default="", namespaces=UWS_NS) or "").strip()
            if phase == "COMPLETED":
                break
            if phase in ("ERROR", "ABORTED"):
                message = details.findtext("uws:errorSummary/uws:message", default="", namespaces=UWS_NS) or phase
                raise WorkerError(f"The archive could not prepare the data: {message.strip()}", "service")
            elapsed = time.monotonic() - started
            if elapsed > timeout:
                raise WorkerError(f"The archive did not prepare the data in {int(timeout / 60)} minutes.", "timeout")
            send(id=context.requestId, event="progress", progress=min(90, 5 + int(85 * elapsed / timeout)),
                 message=f"The archive prepares the data ({phase.lower() or 'waiting'}, {int(elapsed)} s)")
            time.sleep(interval)
    except WorkerError:
        raise
    except Exception as error:
        raise friendlyError(error, 60)
    urls = []
    results = details.find("uws:results", UWS_NS)
    for item in results.findall("uws:result", UWS_NS) if results is not None else []:
        url = urllib.parse.unquote(item.get("{http://www.w3.org/1999/xlink}href") or "")
        if url and not url.lower().endswith(".checksum"):
            urls.append(url)
    if not urls:
        raise WorkerError("The archive prepared no files.", "service")
    return {"urls": urls, "cutout": cutout}

# --------------------------------------------------------------------------
# survey cubes of the CDS (HiPS3D, surveys.py): the MocServer lists them,
# their own coverage (Moc.fits) says where they have data (the MocServer has
# no coverage of the HiPS3D), the cutouts are made of their tiles

MAXIMUM_MOC_BYTES = 256 * 1024 * 1024
SURVEY_EXPRESSION = "hips_order_freq=*"


def surveysModule():
    try:
        from . import surveys
    except ImportError:
        from AstroVOLib import surveys
    return surveys


def surveyUrls(record):
    """The URLs of a survey: its service and its mirrors."""
    urls = []
    for key in sorted(record):
        if re.fullmatch(r"hips_service_url(_\d+)?", key) and record[key] and record[key] not in urls:
            urls.append(record[key].rstrip("/"))
    return urls


def surveyGet(session, record, path, timeout, maximumBytes=None):
    """A file of a survey (from its service or a mirror); None if it does not
    have it (404)."""
    failure = None
    for base in surveyUrls(record):
        try:
            response = session.get(f"{base}/{path}", timeout=(min(CONNECT_TIMEOUT, timeout), timeout),
                                   stream=maximumBytes is not None)
            if response.status_code == 404:
                return None
            if response.status_code >= 400:
                raise httpError(response.status_code)
            if maximumBytes is None:
                return response.content
            content = io.BytesIO()
            for chunk in response.iter_content(1 << 20):
                content.write(chunk)
                if content.tell() > maximumBytes:
                    response.close()
                    raise WorkerError("The file of the survey is larger than expected.", "service")
            return content.getvalue()
        except Exception as error:
            failure = friendlyError(error, timeout)
            if failure.kind not in ("timeout", "network", "service"):
                raise failure
    if failure is not None:
        raise failure
    raise WorkerError("The survey gives no service URL.", "service")


def surveyCoverage(context, record, timeout, session=None):
    """The space coverage of a survey (surveys.readCoverage), kept in the
    surveys folder until the survey is released again."""
    import numpy
    surveys = surveysModule()
    folder = context.folder("surveys")
    path, name = surveys.coveragePath(folder, record)
    if os.path.exists(path):
        try:
            return numpy.load(path)
        except Exception:
            pass
    content = surveyGet(session or context.session, record, "Moc.fits", timeout, MAXIMUM_MOC_BYTES)
    if content is None:
        raise WorkerError(f"The survey {record.get('ID')} has no coverage (Moc.fits).", "not-found")
    try:
        coverage = surveys.readCoverage(content)
    except surveys.SurveyError as error:
        raise WorkerError(str(error), error.kind)
    temporary = path[:-len(".npy")] + ".part.npy"
    numpy.save(temporary, coverage)
    os.replace(temporary, path)
    for old in os.listdir(folder):
        if old.startswith(name + "-") and old.endswith(".npy") and os.path.join(folder, old) != path:
            try:
                os.remove(os.path.join(folder, old))
            except OSError:
                pass
    return coverage


def querySurveys(context, searchRow, serviceRow, maximumRows, timeout, started):
    """The survey cubes (HiPS3D) of the MocServer that have data in the disc
    and the spectral range of a search (searches of cubes), and the survey
    images (2D HiPS) that cover it (searches of images): one result each,
    with a cutout as its product."""
    import concurrent.futures
    import threading
    surveys = surveysModule()
    database = context.database
    search, service = searchRow["id"], serviceRow["id"]
    matches = []
    images = []
    try:
        if searchRow["product_type"] in (None, "", "image"):
            images = surveyImageRecords(context, serviceRow["url"], searchRow, timeout)
        records = []
        if searchRow["product_type"] in (None, "", "cube"):
            response = context.session.get(serviceRow["url"], params={
                "expr": SURVEY_EXPRESSION, "get": "record", "fmt": "json"}, timeout=(CONNECT_TIMEOUT, timeout))
            if response.status_code >= 400:
                raise httpError(response.status_code)
            records = [record for record in response.json() if isinstance(record, dict) and record.get("ID")]
        candidates = [record for record in records if surveyUrls(record) and record.get("hips_order_freq") and
                      surveys.surveyOverlaps(record, searchRow["em_min"], searchRow["em_max"])]
        cells = surveys.discCells(surveys.COVERAGE_ORDER, searchRow["ra"], searchRow["dec"],
                                  searchRow["radius"] or 0.)
        local = threading.local()

        def coverage(record):
            if not hasattr(local, "session"):
                local.session = newSession()
            return surveyCoverage(context, record, timeout, local.session)

        failures = []
        with concurrent.futures.ThreadPoolExecutor(4) as pool:
            futures = {pool.submit(coverage, record): record for record in candidates}
            for count, future in enumerate(concurrent.futures.as_completed(futures)):
                record = futures[future]
                send(id=context.requestId, event="progress", progress=10 + int(75 * (count + 1) / len(futures)),
                     message=f"Coverage of {record.get('obs_title') or record['ID']}")
                try:
                    if surveys.covers(future.result(), cells):
                        matches.append(record)
                except Exception as error:
                    failures.append(friendlyError(error, timeout))
                    sys.stderr.write(f"Coverage of {record['ID']}: {failures[-1]}\n")
        if candidates and len(failures) == len(candidates):
            raise failures[0]
    except Exception as error:
        raise queryFailed(database, search, service, friendlyError(error, timeout), started)

    def pixelScale(record):
        return number(record.get("s_pixel_scale")) or number(record.get("hips_pixel_scale")) or 1.

    matches.sort(key=lambda record: (pixelScale(record), record.get("obs_title") or record["ID"]))
    truncated = len(matches) + len(images) > maximumRows
    matches = matches[:maximumRows]
    images = images[:max(0, maximumRows - len(matches))]
    database.execute("DELETE FROM results WHERE search_id = ? AND service_id = ?", (search, service))
    for record in matches:
        # no resolution (the HiPS gives the pixel of the data, not the beam)
        # and no distance: a survey is around the position searched
        values = {column: None for column in OBSCORE_COLUMNS}
        values.update({
            "obs_publisher_did": record.get("creator_did") or f"ivo://{record['ID']}",
            "obs_id": record["ID"],
            "obs_collection": record.get("obs_title") or record["ID"],
            "dataproduct_type": "cube",
            "s_ra": searchRow["ra"],
            "s_dec": searchRow["dec"],
            "em_min": number(record.get("em_min")),
            "em_max": number(record.get("em_max")),
            "t_min": number(record.get("t_min")),
            "t_max": number(record.get("t_max")),
            "access_url": surveyUrls(record)[0],
            "access_format": "application/x-hips3d",
            "columns": json.dumps(record, default=str),
            "products_status": "done",
        })
        result = insertResult(database, search, service, values)
        database.execute(
            "INSERT INTO products (result_id, semantics, description, content_type, access_url, service_def, service) "
            "VALUES (?, '#cutout', ?, 'application/fits', NULL, 'hips3d', ?)",
            (result, "A cube cut out of the survey (its HiPS3D tiles)",
             json.dumps({"standardID": "hips3d", "accessURL": values["access_url"]})))
    for record in images:
        insertSurveyImage(database, searchRow, service, record)
    return queryDone(database, search, service, len(matches) + len(images), truncated, started)


# --------------------------------------------------------------------------
# survey images of the CDS (HiPS, as Aladin shows them): the MocServer lists
# those that cover the search disc, hips2fits cuts a FITS image of them

# the classic survey images (those of the image servers of DS9 and Aladin),
# in this order; only HiPS of FITS tiles (the colour ones are pictures)
SURVEY_IMAGES = (
    "CDS/P/DSS2/red", "CDS/P/DSS2/blue", "CDS/P/DSS2/NIR",
    "CDS/P/SDSS9/u", "CDS/P/SDSS9/g", "CDS/P/SDSS9/r", "CDS/P/SDSS9/i", "CDS/P/SDSS9/z",
    "CDS/P/PanSTARRS/DR1/g", "CDS/P/PanSTARRS/DR1/r", "CDS/P/PanSTARRS/DR1/i", "CDS/P/PanSTARRS/DR1/z",
    "CDS/P/PanSTARRS/DR1/y",
    "CDS/P/DESI-Legacy-Surveys/DR10/g", "CDS/P/DESI-Legacy-Surveys/DR10/r", "CDS/P/DESI-Legacy-Surveys/DR10/i",
    "CDS/P/DESI-Legacy-Surveys/DR10/z",
    "CDS/P/Skymapper/DR4/g", "CDS/P/Skymapper/DR4/i",
    "CDS/P/GALEXGR6_7/FUV", "CDS/P/GALEXGR6_7/NUV",
    "CDS/P/2MASS/J", "CDS/P/2MASS/H", "CDS/P/2MASS/K",
    "CDS/P/allWISE/W1", "CDS/P/allWISE/W2", "CDS/P/allWISE/W3", "CDS/P/allWISE/W4",
    # radio, with the SKA precursors and pathfinders (ASKAP RACS, MeerKAT,
    # MWA GLEAM, LOFAR LoTSS)
    "CDS/P/NVSS", "NRAO/P/VLASS-Quicklook-MedianStack", "CSIRO/P/RACS/mid/I", "CSIRO/P/RACS/low/I",
    "CDS/P/MeerKAT/Galactic-Centre-1284MHz-StokesI", "CDS/P/SUMSS", "CDS/P/WENSS", "Leiden/P/TGSSADR",
    "astron.nl/P/lotss_dr3_high", "astron.nl/P/lotss_dr3_low",
    "ov-gso/P/GLEAM/170-231", "ov-gso/P/GLEAM/139-170", "ov-gso/P/GLEAM/103-134", "ov-gso/P/GLEAM/072-103",
    "CDS/P/VLSSr",
    "CDS/P/HI4PI/NHI",
    "CDS/P/RASS",
)


def surveyImagesExpression():
    return "(" + "||".join(f"ID={identifier}" for identifier in SURVEY_IMAGES) + ")&&hips_tile_format=*fits*"


SURVEY_IMAGE_FORMAT = "application/x-hips"


def surveyImageRecords(context, url, searchRow, timeout):
    """The survey images (2D HiPS) that cover the disc of a search (and its
    spectral range), in the order of SURVEY_IMAGES."""
    response = context.session.get(url, params={
        "RA": searchRow["ra"], "DEC": searchRow["dec"], "SR": max(searchRow["radius"] or 0., 1. / 3600.),
        "intersect": "overlaps", "expr": surveyImagesExpression(), "get": "record", "fmt": "json"},
        timeout=(CONNECT_TIMEOUT, timeout))
    if response.status_code >= 400:
        raise httpError(response.status_code)
    records = [record for record in response.json() if isinstance(record, dict) and record.get("ID")]
    if searchRow["em_min"] is not None and searchRow["em_max"] is not None:
        def overlaps(record):
            low, high = number(record.get("em_min")), number(record.get("em_max"))
            return low is None or high is None or (low <= searchRow["em_max"] and high >= searchRow["em_min"])
        records = [record for record in records if overlaps(record)]
    order = {identifier: index for index, identifier in enumerate(SURVEY_IMAGES)}
    records.sort(key=lambda record: order.get(record["ID"], len(order)))
    return records


def insertSurveyImage(database, searchRow, service, record):
    """A survey image as a result, with a cutout (hips2fits) as its product."""
    scale = surveyPixelScale(record)
    values = {column: None for column in OBSCORE_COLUMNS}
    values.update({
        "obs_publisher_did": record.get("creator_did") or f"ivo://{record['ID']}",
        "obs_id": record["ID"],
        "obs_collection": record.get("obs_title") or record["ID"],
        "dataproduct_type": "image",
        "s_ra": searchRow["ra"],
        "s_dec": searchRow["dec"],
        "s_fov": 2. * (searchRow["radius"] or 0.1),
        "s_resolution": scale * 3600. if scale else None,
        "em_min": number(record.get("em_min")),
        "em_max": number(record.get("em_max")),
        "t_min": number(record.get("t_min")),
        "t_max": number(record.get("t_max")),
        "access_url": HIPS2FITS_URL,
        "access_format": SURVEY_IMAGE_FORMAT,
        "columns": json.dumps(record, default=str),
        "products_status": "done",
    })
    result = insertResult(database, searchRow["id"], service, values)
    database.execute(
        "INSERT INTO products (result_id, semantics, description, content_type, access_url, service_def, service) "
        "VALUES (?, '#cutout', ?, 'application/fits', NULL, 'hips2fits', ?)",
        (result, "An image cut out of the survey (hips2fits of the CDS)",
         json.dumps({"standardID": "hips2fits", "accessURL": HIPS2FITS_URL})))


def surveyPixelScale(record):
    """The pixel of a survey (deg): its pixel scale, or that of its deepest
    tiles when finer (some HiPS declare a wrong scale)."""
    scales = []
    declared = number(record.get("hips_pixel_scale"))
    if declared:
        scales.append(declared)
    order, width = number(record.get("hips_order")), number(record.get("hips_tile_width"))
    if order is not None and width:
        pixels = 12. * 4. ** (order + math.log2(width))
        scales.append(math.degrees(math.sqrt(4. * math.pi / pixels)))
    return min(scales) if scales else None


def surveyImageCutout(context, row, circle, path, timeout, maximumPixels=2048):
    """A FITS image of a survey (2D HiPS) around a position, cut by hips2fits
    (TAN projection, the pixel of the survey, at most maximumPixels a side)."""
    try:
        record = json.loads(row["columns"] or "{}")
    except ValueError:
        record = {}
    search = context.database.execute("SELECT * FROM searches WHERE id = ?", (row["search_id"],)).fetchone()
    if circle:
        ra, dec, radius = (float(value) for value in circle)
    else:
        ra, dec, radius = search["ra"], search["dec"], search["radius"] or 0.1
    fov = 2. * max(radius, 1. / 3600.)
    scale = surveyPixelScale(record) or fov / 512.
    pixels = int(min(maximumPixels, max(64, math.ceil(fov / scale))))
    query = {"hips": row["obs_id"], "ra": ra, "dec": dec, "fov": fov, "width": pixels, "height": pixels,
             "projection": "TAN", "coordsys": "icrs", "format": "fits"}
    service = os.environ.get("SLICERASTRO_VO_HIPS2FITS_URL", HIPS2FITS_URL)
    send(id=context.requestId, event="progress", progress=10,
         message=f"Cutting {pixels} x {pixels} pixels of {row['obs_collection']}")
    try:
        response = context.session.get(service, params=query, timeout=(CONNECT_TIMEOUT, timeout), stream=True)
        if response.status_code >= 400:
            raise httpError(response.status_code)
        os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
        temporary = path + ".part"
        with open(temporary, "wb") as output:
            for chunk in response.iter_content(1 << 20):
                output.write(chunk)
    except WorkerError:
        raise
    except Exception as error:
        raise friendlyError(error, timeout)
    with open(temporary, "rb") as file:
        if not file.read(9).startswith(b"SIMPLE"):
            os.remove(temporary)
            raise WorkerError(f"The survey {row['obs_collection']} gave no FITS image there.", "not-found")
    os.replace(temporary, path)
    cutout = {"CIRCLE": "%.8f %.8f %.8f" % (ra, dec, radius), "HIPS": row["obs_id"], "PIXELS": pixels}
    return {"path": path, "url": f"{service}?{urllib.parse.urlencode(query)}", "size": os.path.getsize(path),
            "cutout": cutout, "pixels": pixels}


def surveyResult(database, result):
    row = database.execute("SELECT * FROM results WHERE id = ?", (result,)).fetchone()
    if row is None:
        raise WorkerError("The result is not in the database.", "input")
    try:
        record = json.loads(row["columns"] or "{}")
    except ValueError:
        record = {}
    if not record.get("hips_order_freq"):
        raise WorkerError("The result is not a survey cube (HiPS3D).", "input")
    search = database.execute("SELECT * FROM searches WHERE id = ?", (row["search_id"],)).fetchone()
    return row, record, search


def surveyFrequencies(record, band):
    """The frequency range (Hz) of a cutout: the band (m) within the survey,
    or the whole survey."""
    surveys = surveysModule()
    low, high = number(record.get("em_min")), number(record.get("em_max"))
    if band:
        emMinimum, emMaximum = sorted(float(value) for value in band)
        if low is not None and high is not None:
            if emMinimum > high or emMaximum < low:
                raise WorkerError("The spectral range is outside the survey.", "input")
            emMinimum, emMaximum = max(emMinimum, low), min(emMaximum, high)
    elif low is not None and high is not None:
        emMinimum, emMaximum = low, high
    else:
        raise WorkerError("The survey gives no spectral range: choose one.", "input")
    return surveys.SPEED_OF_LIGHT / emMaximum, surveys.SPEED_OF_LIGHT / emMinimum


def actionSurveyCutout(context, result=None, circle=None, band=None, path=None, maximumBytes=2.e9,
                       maximumPixels=1024, threads=6, timeout=120, **parameters):
    """A cutout of a survey cube (HiPS3D) made of its tiles: circle [ra, dec,
    radius] (deg; the search if not given), band [minimum, maximum] (m; the
    whole survey if not given) -> the FITS file path."""
    import concurrent.futures
    import threading
    import numpy
    from astropy.io import fits
    surveys = surveysModule()
    if not path:
        raise WorkerError("No file for the cutout.", "input")
    imageRow = context.database.execute("SELECT * FROM results WHERE id = ?", (result,)).fetchone()
    if imageRow is not None and imageRow["access_format"] == SURVEY_IMAGE_FORMAT:
        return surveyImageCutout(context, imageRow, circle, path, timeout)
    row, record, search = surveyResult(context.database, result)
    if circle:
        ra, dec, radius = (float(value) for value in circle)
    else:
        ra, dec, radius = search["ra"], search["dec"], search["radius"] or 0.1
    frequencyMinimum, frequencyMaximum = surveyFrequencies(record, band)
    try:
        plan = surveys.planCutout(record, ra, dec, radius, frequencyMinimum, frequencyMaximum, maximumBytes,
                                  maximumPixels)
    except surveys.SurveyError as error:
        raise WorkerError(str(error), error.kind)
    total = len(plan["cells"]) * len(plan["frequencyCells"])
    send(id=context.requestId, event="progress", progress=3,
         message=f"Reading {total} tiles ({plan['tilesBytes'] / 1.e6:.0f} MB) of {row['obs_collection']}")
    local = threading.local()

    def tile(cell, frequencyCell):
        if not hasattr(local, "session"):
            local.session = newSession()
        content = surveyGet(local.session, record, surveys.tilePath(plan["order"], cell, plan["frequencyOrder"],
                                                                     frequencyCell), timeout)
        if content is None:
            return cell, frequencyCell, None, None
        with warnings.catch_warnings():
            warnings.simplefilter("ignore")
            with fits.open(io.BytesIO(content), memmap=False) as hdus:
                return cell, frequencyCell, hdus[0].header.copy(), numpy.array(hdus[0].data, dtype=numpy.float32)

    def progress(done, count):
        if done % max(1, count // 50) == 0 or done == count:
            send(id=context.requestId, event="progress", progress=5 + int(85 * done / count),
                 message=f"Tiles of {row['obs_collection']}: {done} of {count}")

    try:
        with concurrent.futures.ThreadPoolExecutor(max(1, int(threads))) as pool:
            futures = [pool.submit(tile, cell, frequencyCell) for cell in plan["cells"]
                       for frequencyCell in plan["frequencyCells"]]
            cube = surveys.assembleCutout(
                plan, (future.result() for future in concurrent.futures.as_completed(futures)), progress)
    except WorkerError:
        raise
    except Exception as error:
        raise friendlyError(error, timeout)
    if not numpy.isfinite(cube).any():
        raise WorkerError("The survey has no data there (in this spectral range).", "not-found")
    send(id=context.requestId, event="progress", progress=95, message="Writing the cutout")
    header = surveys.cutoutHeader(plan, record, search["target"] if search is not None else None)
    cube = surveys.cutoutData(plan, record, cube)
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    temporary = path + ".part"
    fits.PrimaryHDU(cube, header).writeto(temporary, overwrite=True)
    os.replace(temporary, path)
    cutout = {"CIRCLE": "%.8f %.8f %.8f" % (ra, dec, radius),
              "BAND": "%.10g %.10g" % (surveys.SPEED_OF_LIGHT / frequencyMaximum,
                                       surveys.SPEED_OF_LIGHT / frequencyMinimum),
              "HIPS_ORDER": "%d %d" % (plan["order"], plan["frequencyOrder"])}
    return {"path": path, "url": surveyUrls(record)[0], "size": os.path.getsize(path), "cutout": cutout,
            "channels": plan["channels"], "pixels": plan["size"]}


def surveyThumbnail(context, row, timeout):
    """A picture of a survey cube at the position of a result: the peak of
    the channels of one tile (the frequency tile in the middle of the range
    searched, the sky tile that holds the search disc) on a small grid
    (PNG); None if no data there."""
    surveys = surveysModule()
    try:
        record = json.loads(row["columns"] or "{}")
        layout = surveys.surveyLayout(record)
    except (ValueError, surveys.SurveyError):
        return None
    search = context.database.execute("SELECT * FROM searches WHERE id = ?", (row["search_id"],)).fetchone()
    radius = max((search["radius"] if search is not None else None) or 0.1, 1. / 60.)
    band = None
    if search is not None and search["em_min"] is not None and search["em_max"] is not None:
        band = (search["em_min"], search["em_max"])
    try:
        low, high = surveyFrequencies(record, band)
    except WorkerError:
        low, high = surveyFrequencies(record, None)
    order = layout["minimumOrder"]
    for candidate in range(layout["order"], layout["minimumOrder"] - 1, -1):
        order = candidate
        if surveys.cellSize(candidate) >= 2. * radius:
            break
    frequencyOrder = layout["frequencyOrder"] - (layout["order"] - order)
    channelOrder = frequencyOrder + layout["depthOrder"]
    first = surveys.frequencyHash(math.sqrt(low * high), frequencyOrder) * layout["depth"]
    try:
        plan = surveys.planCutout(record, row["s_ra"], row["s_dec"], radius,
                                  surveys.frequencyOfHash(first + 0.5, channelOrder),
                                  surveys.frequencyOfHash(first + layout["depth"] - 0.5, channelOrder),
                                  maximumBytes=128.e6, maximumPixels=256, order=order)
    except surveys.SurveyError:
        return None
    from astropy.io import fits
    import numpy

    def tiles():
        for cell in plan["cells"]:
            for frequencyCell in plan["frequencyCells"]:
                content = surveyGet(context.session, record, surveys.tilePath(
                    plan["order"], cell, plan["frequencyOrder"], frequencyCell), timeout)
                if content is None:
                    yield cell, frequencyCell, None, None
                    continue
                with warnings.catch_warnings():
                    warnings.simplefilter("ignore")
                    with fits.open(io.BytesIO(content), memmap=False) as hdus:
                        yield (cell, frequencyCell, hdus[0].header.copy(),
                               numpy.array(hdus[0].data, dtype=numpy.float32))

    try:
        picture = surveys.peakPicture(surveys.assembleCutout(plan, tiles()))
    except WorkerError:
        return None
    return surveys.encodePng(picture) if picture is not None else None


def decompress(path):
    """A file compressed by bzip2 (.bz2) or compress (.Z) written next to it
    without the extension (cfitsio reads .gz itself); the path of the file
    written, or the path given."""
    import bz2
    import gzip
    lower = path.lower()
    if lower.endswith(".bz2"):
        target, opener = path[:-4], bz2.open
    elif lower.endswith(".z") and not lower.endswith(".gz"):
        # (Unix compress: gzip reads it)
        target, opener = path[:-2], gzip.open
    else:
        return path
    temporary = target + ".part"
    with opener(path, "rb") as source, open(temporary, "wb") as output:
        while True:
            chunk = source.read(1 << 22)
            if not chunk:
                break
            output.write(chunk)
    os.replace(temporary, target)
    return target


def actionUnpack(context, path=None, **parameters):
    """The files of a package: a tar file (.tar, .tar.gz, .tgz, .tar.xz) or
    a zip file (extracted into the folder <name>_files next to it, only
    regular files, never out of it) or a compressed file (.bz2, .Z); the
    compressed files inside are decompressed. -> {"files": [paths]}"""
    import tarfile
    import zipfile
    if not path or not os.path.isfile(path):
        raise WorkerError("No file to unpack.", "input")
    files = []
    if tarfile.is_tarfile(path):
        name = os.path.basename(path)
        for suffix in (".tar.gz", ".tgz", ".tar.bz2", ".tar.xz", ".txz", ".tar"):
            if name.lower().endswith(suffix):
                name = name[:-len(suffix)]
                break
        folder = os.path.join(os.path.dirname(path), name + "_files")
        os.makedirs(folder, exist_ok=True)
        with tarfile.open(path) as archive:
            members = [member for member in archive.getmembers() if member.isfile()]
            for index, member in enumerate(members):
                target = os.path.realpath(os.path.join(folder, member.name))
                if not target.startswith(os.path.realpath(folder) + os.sep):
                    continue
                os.makedirs(os.path.dirname(target), exist_ok=True)
                with archive.extractfile(member) as source, open(target, "wb") as output:
                    while True:
                        chunk = source.read(1 << 22)
                        if not chunk:
                            break
                        output.write(chunk)
                files.append(target)
                send(id=context.requestId, event="progress", progress=int(90 * (index + 1) / max(1, len(members))),
                     message=f"{index + 1} of {len(members)} files")
    elif zipfile.is_zipfile(path):
        name = os.path.basename(path)
        if name.lower().endswith(".zip"):
            name = name[:-4]
        folder = os.path.join(os.path.dirname(path), name + "_files")
        os.makedirs(folder, exist_ok=True)
        with zipfile.ZipFile(path) as archive:
            members = [member for member in archive.infolist() if not member.is_dir()]
            for index, member in enumerate(members):
                target = os.path.realpath(os.path.join(folder, member.filename))
                if not target.startswith(os.path.realpath(folder) + os.sep):
                    continue
                os.makedirs(os.path.dirname(target), exist_ok=True)
                with archive.open(member) as source, open(target, "wb") as output:
                    while True:
                        chunk = source.read(1 << 22)
                        if not chunk:
                            break
                        output.write(chunk)
                files.append(target)
                send(id=context.requestId, event="progress", progress=int(90 * (index + 1) / max(1, len(members))),
                     message=f"{index + 1} of {len(members)} files")
    else:
        files.append(path)
    return {"files": [decompress(file) for file in files]}


ACTIONS = {
    "login": actionLogin,
    "logout": actionLogout,
    "stage": actionStage,
    "ping": actionPing,
    "check": actionCheck,
    "registry": actionRegistry,
    "resolve": actionResolve,
    "query": actionQuery,
    "datalink": actionDatalink,
    "thumbnail": actionThumbnail,
    "cutout": actionCutout,
    "survey": actionSurveyCutout,
    "unpack": actionUnpack,
}


def packages():
    versions, missing = {}, []
    for name in ("pyvo", "astropy", "requests", "numpy"):
        try:
            module = __import__(name)
            versions[name] = getattr(module, "__version__", "")
        except Exception:
            missing.append(name)
    return versions, missing


def handle(context, request):
    identifier = request.get("id")
    context.requestId = identifier
    if context._session is not None:
        context._session.timeout = (CONNECT_TIMEOUT, 60)
    action = ACTIONS.get(request.get("action"))
    if action is None:
        send(id=identifier, event="error", kind="input", message=f"Unknown action {request.get('action')}")
        return
    try:
        result = action(context, **(request.get("parameters") or {}))
    except Exception as error:
        failure = friendlyError(error, (request.get("parameters") or {}).get("timeout"))
        details = "" if isinstance(error, WorkerError) else traceback.format_exc()
        if details:
            sys.stderr.write(details)
        send(id=identifier, event="error", kind=failure.kind, message=str(failure), details=details)
        return
    send(id=identifier, event="done", result=result)


def main(argv=None):
    parser = argparse.ArgumentParser(description="Worker process of the VO browser of SlicerAstro")
    parser.add_argument("--database", required=True)
    parser.add_argument("--directory", required=True)
    arguments = parser.parse_args(argv)
    sys.stdout = sys.stderr
    for stream in (sys.stdin, PROTOCOL):
        try:
            stream.reconfigure(encoding="utf-8")
        except (AttributeError, ValueError):
            pass
    warnings.simplefilter("ignore")
    versions, missing = packages()
    send(event="ready", pid=os.getpid(), packages=versions, missing=missing)
    context = Context(arguments.database, arguments.directory)
    for line in sys.stdin:
        line = line.strip()
        if not line:
            continue
        try:
            request = json.loads(line)
        except ValueError:
            send(event="error", kind="input", message="Request not in JSON")
            continue
        handle(context, request)


if __name__ == "__main__":
    main()
