"""SAMP client of SlicerAstro (Simple Application Messaging Protocol of the
IVOA): the data of the scene go to TOPCAT, Aladin, DS9, CARTA, Vaex and the
other applications of the Virtual Observatory, and theirs come to the scene.

Slicer (qSlicerAstroVOSamp, C++) keeps one of these processes running while
it is connected (PythonSlicer -m AstroVOLib.samp --directory <folder>
[--start-hub]): the SAMP client (XML-RPC, pyvo.samp or astropy.samp) and,
when no hub runs and the user asked for one, the hub. The process ends when
it is disconnected (the hub stops, quit, end of the standard input).

Protocol: one JSON object per line, as AstroVOLib.worker.
- requests on stdin: {"id": 7, "action": "send", "parameters": {...}};
- events on stdout: {"event": "ready"} once at start, {"event": "connected",
  "hub": {...}} or {"event": "failed", "message": "...", "kind": "no-hub"},
  {"event": "clients", "clients": [...]} when the applications change,
  {"event": "message", ...} for a message of another application (its file
  already local), {"event": "response", ...} for an answer to a message of
  Slicer, {"event": "disconnected", "reason": "..."} at the end; for each
  request {"id": 7, "event": "done", "result": {...}} or {"id": 7, "event":
  "error", "message": "..."}.

Actions:
- send {mtype, params, recipient}: a message to an application (recipient:
  its id) or to all those that accept it (recipient empty). Calls, except
  coord.pointAt.sky and the table selections (notifications): the answers of
  the applications come as "response" events;
- sendTable {name, columns, recipient, tableId}: a table (columns: name,
  unit, ucd, values) written as a VOTable and sent (table.load.votable);
- reply {msgId, ok, error, result}: the answer of Slicer to a call (the
  message was imported, or why not);
- filterTable {path, keep}: the rows of a table received that Slicer keeps
  (the sources it can place on its data);
- clients: the applications again;
- quit: disconnect (and stop the hub of SlicerAstro).

The files of the messages received are made local before the message goes
to Slicer: image.load.fits: a file URL is used as it is, an HTTP URL is
downloaded into the folder; table.load.votable and table.load.fits: the
table is read with astropy and written as a VOTable (TABLEDATA) with the
columns "ra" and "dec" in degrees (from the main position columns: UCDs,
usual names, sexagesimal values) and, if the table has one, a velocity or
frequency column, as the source catalogues of SlicerAstro read them.
"""

import argparse
import json
import os
import pathlib
import queue
import re
import sys
import threading
import time
import traceback
import urllib.parse
import urllib.request
import warnings

# the protocol has the standard output for itself (main() sends the rest to
# the error output)
PROTOCOL = sys.stdout
PROTOCOL_LOCK = threading.Lock()

NAME = "SlicerAstro"
DESCRIPTION = "3D visualization and analysis of astronomical data cubes (HI) in 3D Slicer"
HOME_PAGE = "https://github.com/Punzo/SlicerAstro"
USER_AGENT = "SlicerAstro-SAMP"

# messages of the other applications SlicerAstro takes
RECEIVED = (
    "image.load.fits",
    "table.load.votable",
    "table.load.fits",
    "coord.pointAt.sky",
    "table.highlight.row",
    "table.select.rowList",
)
# messages SlicerAstro sends (the applications are listed with those they take)
SENT = (
    "image.load.fits",
    "table.load.votable",
    "spectrum.load.ssa-generic",
    "coord.pointAt.sky",
    "table.highlight.row",
    "table.select.rowList",
)
# no answer expected (frequent, or answered by nobody)
NOTIFICATIONS = ("coord.pointAt.sky", "table.highlight.row", "table.select.rowList")
HUB_EVENTS = (
    "samp.hub.event.register",
    "samp.hub.event.unregister",
    "samp.hub.event.metadata",
    "samp.hub.event.subscriptions",
)
HUB_END = ("samp.hub.event.shutdown", "samp.hub.disconnect")

# sources of a table placed on the data at most (points of a markups node)
MAXIMUM_SOURCES = 20000
# seconds between two checks that the hub is still there
PING_INTERVAL = 5.

# position columns: UCDs first, then names (lower case)
RA_UCDS = ("pos.eq.ra;meta.main", "pos.eq.ra")
DEC_UCDS = ("pos.eq.dec;meta.main", "pos.eq.dec")
RA_NAMES = ("ra", "raj2000", "_raj2000", "ra_deg", "ra2000", "ra_icrs", "radeg", "ra_d", "s_ra", "alpha", "ra_j2000",
            "ra_obj")
DEC_NAMES = ("dec", "dej2000", "_dej2000", "decj2000", "dec_deg", "de2000", "dec2000", "de_icrs", "dec_icrs", "dedeg",
             "dec_d", "s_dec", "delta", "dec_j2000", "dec_obj")
# spectral columns the catalogues of SlicerAstro read (AstroSoFiACatalog)
SPECTRAL_NAMES = ("v_opt", "vopt", "cz", "v_rad", "vrad", "v_app", "vapp", "velo", "freq", "frequency")
SPECTRAL_UCDS = (
    ("spect.dopplerVeloc.opt", "v_opt"),
    ("spect.dopplerVeloc.radio", "v_rad"),
    ("spect.dopplerVeloc", "v_opt"),
    ("phys.veloc;pos.heliocentric", "v_opt"),
    ("em.freq", "freq"),
)
SPEED_OF_LIGHT = 299792.458  # km/s


class SampError(Exception):
    """An error to show as it is; kind: no-hub, input, network, table, internal."""

    def __init__(self, message, kind="input"):
        Exception.__init__(self, message)
        self.kind = kind


def send(**event):
    line = json.dumps(event, default=str) + "\n"
    with PROTOCOL_LOCK:
        PROTOCOL.write(line)
        PROTOCOL.flush()


def log(text):
    sys.stderr.write(text.rstrip() + "\n")
    sys.stderr.flush()


def sampModule():
    """pyvo.samp (astropy.samp is deprecated since astropy 8), else astropy.samp."""
    try:
        from pyvo import samp
    except ImportError:
        from astropy import samp
    # no check of the internet (a request to google.com) and the client and
    # hub only on the loopback interface
    samp.conf.use_internet = False
    return samp


# --------------------------------------------------------------------------
# files

def safeName(name, default="data"):
    name = re.sub(r"[^A-Za-z0-9._+-]+", "_", (name or "").strip()).strip("._")
    return name[:120] or default


def uniquePath(folder, name):
    os.makedirs(folder, exist_ok=True)
    stem, extension = name, ""
    for candidate in (".fits.gz", ".fits.fz", ".vot.gz", ".xml.gz"):
        if name.lower().endswith(candidate):
            stem, extension = name[:-len(candidate)], name[-len(candidate):]
            break
    else:
        stem, extension = os.path.splitext(name)
    path = os.path.join(folder, stem + extension)
    index = 1
    while os.path.exists(path):
        path = os.path.join(folder, f"{stem}_{index}{extension}")
        index += 1
    return path


def localPath(url):
    """The path of a file URL (file:///..., file://localhost/..., file:/...), None otherwise."""
    parsed = urllib.parse.urlparse(url)
    if parsed.scheme.lower() != "file":
        return None
    if parsed.netloc and parsed.netloc.lower() != "localhost":
        # file://C:/... (Windows, drive in the host part)
        if re.match(r"^[A-Za-z]:$", parsed.netloc):
            return urllib.request.url2pathname(parsed.netloc + parsed.path)
        return None
    return urllib.request.url2pathname(parsed.path)


def fileUrl(path):
    return pathlib.Path(os.path.abspath(path)).as_uri()


def fetch(url, folder, name, extension, progress=None):
    """A local file with the content of a URL: (path, downloaded)."""
    path = localPath(url)
    if path is not None:
        if not os.path.isfile(path):
            raise SampError(f"The file {path} does not exist", "input")
        return path, False
    scheme = urllib.parse.urlparse(url).scheme.lower()
    if scheme not in ("http", "https", "ftp"):
        raise SampError(f"Unsupported URL: {url}", "input")
    if not name:
        name = os.path.basename(urllib.parse.urlparse(url).path) or "data"
    name = safeName(name)
    if extension and not name.lower().endswith(extension) and not name.lower().endswith(extension + ".gz"):
        name += extension
    path = uniquePath(folder, name)
    request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    try:
        with urllib.request.urlopen(request, timeout=60) as answer, open(path + ".part", "wb") as output:
            size = int(answer.headers.get("Content-Length") or 0)
            received = 0
            last = 0.
            while True:
                block = answer.read(1 << 20)
                if not block:
                    break
                output.write(block)
                received += len(block)
                if progress and time.time() - last > 0.5:
                    last = time.time()
                    progress(received, size)
    except Exception as error:
        try:
            os.remove(path + ".part")
        except OSError:
            pass
        raise SampError(f"The download of {url} failed: {error}", "network")
    os.replace(path + ".part", path)
    # a compressed FITS file without the extension saying it
    with open(path, "rb") as content:
        magic = content.read(2)
    if magic == b"\x1f\x8b" and not path.lower().endswith(".gz"):
        os.replace(path, path + ".gz")
        path += ".gz"
    return path, True


# --------------------------------------------------------------------------
# tables

def columnUcd(column):
    return str(column.meta.get("ucd", "") or "").lower() if hasattr(column, "meta") else ""


def findColumn(table, ucds, names, exclude=()):
    columns = [name for name in table.colnames if name not in exclude]
    for ucd in ucds:
        for name in columns:
            if columnUcd(table[name]) == ucd:
                return name
    for ucd in ucds:
        for name in columns:
            if ucd in columnUcd(table[name]).split(";"):
                return name
    lower = {name.lower(): name for name in columns}
    for name in names:
        if name in lower:
            return lower[name]
    return None


def filledFloats(column):
    """Floats of a numeric column, NaN where masked."""
    import numpy

    return numpy.ma.filled(numpy.ma.asarray(column, dtype=float), numpy.nan)


def degrees(column, rightAscension=False):
    """Degrees (floats, NaN where missing) of a position column: numbers in
    degrees (or radians, or hours for a RA in h), or sexagesimal strings
    (hours for a right ascension, unless its unit says degrees)."""
    import numpy

    unit = str(getattr(column, "unit", "") or "").lower()
    if numpy.asarray(column).dtype.kind in "fiu":
        result = filledFloats(column)
        if unit in ("rad", "radian", "radians"):
            result = numpy.degrees(result)
        elif unit in ("h", "hour", "hourangle", "hr"):
            result = result * 15.
        return result
    from astropy.coordinates import Angle

    hours = rightAscension and not unit.startswith(("deg", "d:m:s", "\"d:m:s"))
    mask = numpy.ma.getmaskarray(column)
    result = numpy.full(len(column), numpy.nan)
    for index, value in enumerate(numpy.asarray(column)):
        if mask[index]:
            continue
        text = value.decode() if isinstance(value, bytes) else str(value)
        text = text.strip()
        if not text or text == "--":
            continue
        try:
            sexagesimal = bool(re.search(r"[\s:hdms]", text.strip(" +-")))
            result[index] = Angle(text, unit="hourangle" if hours and sexagesimal else "deg").degree
        except Exception:
            try:
                result[index] = float(text)
            except ValueError:
                pass
    return result


def readTable(path, mtype):
    """The first table of a VOTable or FITS file (astropy Table, with the UCDs)."""
    from astropy.table import Table

    if mtype == "table.load.fits":
        return Table.read(path, format="fits")
    from astropy.io import votable

    document = votable.parse(path, verify="ignore")
    for resource in document.iter_tables():
        return resource.to_table(use_names_over_ids=True)
    raise SampError("The VOTable has no table", "table")


def prepareTable(table):
    """The table for the source catalogues of SlicerAstro: rows with a
    position, columns ra and dec in degrees, a spectral column if there is
    one. Returns (table, rows kept: indices in the table sent, positions:
    the ra, dec of each row)."""
    import numpy

    raName = findColumn(table, RA_UCDS, RA_NAMES)
    decName = findColumn(table, DEC_UCDS, DEC_NAMES, exclude=(raName,))
    if raName is None or decName is None:
        raise SampError("The table has no sky positions (columns of right ascension and declination)", "table")
    ra = degrees(table[raName], rightAscension=True)
    dec = degrees(table[decName])
    kept = numpy.flatnonzero(numpy.isfinite(ra) & numpy.isfinite(dec))
    if len(kept) == 0:
        raise SampError("No row of the table has a sky position", "table")
    if len(kept) > MAXIMUM_SOURCES:
        raise SampError(f"The table has {len(kept)} sources: SlicerAstro shows at most {MAXIMUM_SOURCES} "
                        "(select a part of it)", "table")
    allRows = len(kept) == len(table)
    if not allRows:
        table = table[kept]
        ra, dec = ra[kept], dec[kept]
    # the position columns as the catalogues read them ("ra", "dec" in
    # degrees, first)
    for name, values, original, ucd in (("ra", ra, raName, "pos.eq.ra;meta.main"),
                                        ("dec", dec, decName, "pos.eq.dec;meta.main")):
        lower = {column.lower(): column for column in table.colnames}
        if original.lower() == name and table[original].dtype.kind in "fiu" and \
                str(table[original].unit or "deg").lower() in ("deg", "degree", "degrees"):
            continue
        if name in lower:
            table.rename_column(lower[name], lower[name] + "_table")
        table.add_column(values, name=name, index=0 if name == "ra" else 1)
        table[name].unit = "deg"
        table[name].meta["ucd"] = ucd
    # a spectral position (velocity or frequency) under a name the catalogues
    # know, if every source has one (the sources are placed with all three)
    def complete(name):
        return name is not None and table[name].dtype.kind in "fiu" and \
            bool(numpy.all(numpy.isfinite(filledFloats(table[name]))))

    lower = {name.lower(): name for name in table.colnames}
    known = [lower[name] for name in SPECTRAL_NAMES if name in lower]
    if known and not complete(known[0]):
        # (the catalogues would read the empty values) not a spectral column
        table.rename_column(known[0], known[0] + "_table")
        known = []
    if not known:
        added = False
        for ucd, name in SPECTRAL_UCDS:
            column = findColumn(table, (ucd,), ())
            if complete(column):
                table.rename_column(column, name)
                added = True
                break
        if not added:
            redshift = findColumn(table, ("src.redshift",), ("z", "redshift"))
            if complete(redshift):
                # optical velocity: c z (its definition)
                table.add_column(filledFloats(table[redshift]) * SPEED_OF_LIGHT, name="cz")
                table["cz"].unit = "km/s"
                table["cz"].meta["ucd"] = "spect.dopplerVeloc.opt"
    positions = [[float(r), float(d)] for r, d in zip(ra, dec)]
    return table, (None if allRows else [int(index) for index in kept]), positions


def writeVOTable(table, path):
    from astropy.io.votable import from_table

    # the masked values as empty cells; the catalogues read TABLEDATA
    document = from_table(table)
    for field in document.get_first_table().fields:
        if field.ID and field.name and field.ID != field.name:
            field.ID = None
    document.to_xml(path, tabledata_format="tabledata")


def tableFromColumns(columns):
    """An astropy Table from columns (name, unit, ucd, values) of Slicer."""
    import numpy
    from astropy.table import Column, Table

    table = Table()
    for column in columns:
        values = column.get("values") or []
        if values and all(isinstance(value, (int, float)) or value is None for value in values):
            data = numpy.array([numpy.nan if value is None else float(value) for value in values])
        else:
            data = numpy.array(["" if value is None else str(value) for value in values])
        table.add_column(Column(data, name=str(column.get("name") or f"col{len(table.colnames) + 1}"),
                                unit=column.get("unit") or None))
        if column.get("ucd"):
            table[table.colnames[-1]].meta["ucd"] = column["ucd"]
    return table


# --------------------------------------------------------------------------
# client

class Client:
    def __init__(self, directory, startHub, icon=None):
        self.directory = directory
        self.startHub = startHub
        self.icon = icon
        self.samp = sampModule()
        self.client = None
        self.hub = None
        self.hubId = None
        self.selfId = None
        self.names = {}
        self.queue = queue.Queue()
        self.closing = False
        self.tags = {}
        # the list of the applications asked again once for a burst of hub events
        self.clientsPending = threading.Event()

    # ---- connection

    def metadata(self):
        metadata = {
            "samp.name": NAME,
            "samp.description.text": DESCRIPTION,
            "samp.documentation.url": HOME_PAGE,
            "home.page": HOME_PAGE,
            "author.name": "Davide Punzo",
            "author.affiliation": "Kapteyn Astronomical Institute",
        }
        if self.icon and os.path.isfile(self.icon):
            metadata["samp.icon.url"] = fileUrl(self.icon)
        return metadata

    def hubLockFile(self):
        lockUrl = os.environ.get("SAMP_HUB", "")
        if lockUrl.startswith("std-lockurl:"):
            return localPath(lockUrl[len("std-lockurl:"):])
        return os.path.join(os.path.expanduser("~"), ".samp")

    def hubLabel(self):
        try:
            lockfile = self.samp.lockfile_helpers.read_lockfile(self.hubLockFile())
        except Exception:
            return ""
        return lockfile.get("hub.label", "")

    def connect(self):
        samp = self.samp
        self.client = samp.SAMPIntegratedClient(metadata=self.metadata(), addr="127.0.0.1")
        try:
            self.client.connect()
        except samp.SAMPHubError:
            if not self.startHub:
                raise SampError("No SAMP hub is running (start TOPCAT, Aladin or another application with a hub, "
                                "or connect from SlicerAstro: it starts a hub)", "no-hub")
            # the hub of SlicerAstro: standard profile only (the web profile
            # asks the user on the terminal), on the loopback interface
            # The lock file of SAMP_HUB (std-lockurl:file:...) given as a path,
            # without SAMP_HUB while the hub starts: pyvo takes the path of
            # its URL as it is, /C:/... on Windows, which cannot be opened (the
            # clients find the hub from the URL, which they read correctly)
            lockUrl = os.environ.get("SAMP_HUB", "")
            lockPath = localPath(lockUrl[len("std-lockurl:"):]) if lockUrl.startswith("std-lockurl:") else None
            self.hub = samp.SAMPHubServer(web_profile=False, label="SlicerAstro", addr="127.0.0.1", lockfile=lockPath)
            if lockPath:
                del os.environ["SAMP_HUB"]
            try:
                self.hub.start(wait=False)
            finally:
                if lockPath:
                    os.environ["SAMP_HUB"] = lockUrl
            self.client.connect()
        for mtype in RECEIVED:
            self.client.bind_receive_message(mtype, self.received)
        for mtype in HUB_EVENTS:
            self.client.bind_receive_notification(mtype, self.hubEvent)
        for mtype in HUB_END:
            self.client.bind_receive_message(mtype, self.hubEnd)
        self.selfId = self.client.get_public_id()
        self.hubId = getattr(self.client.client, "_hub_id", None)
        send(event="connected", hub={
            "own": self.hub is not None,
            "label": "SlicerAstro" if self.hub is not None else self.hubLabel(),
            "lockfile": self.hubLockFile(),
        }, selfId=self.selfId)
        self.requestClients()

    def disconnect(self, reason):
        if self.closing:
            return
        self.closing = True
        try:
            if self.client is not None and self.client.is_connected:
                self.client.disconnect()
        except Exception:
            pass
        try:
            if self.hub is not None:
                self.hub.stop()
        except Exception:
            pass
        send(event="disconnected", reason=reason)

    # ---- the other applications

    def accepts(self, subscriptions, mtype):
        for pattern in subscriptions:
            if pattern == mtype or pattern == "*" or (pattern.endswith(".*") and mtype.startswith(pattern[:-1])):
                return True
        return False

    def clients(self):
        result = []
        for identifier in self.client.get_registered_clients():
            if identifier in (self.hubId, self.selfId, "hub"):
                continue
            try:
                metadata = self.client.get_metadata(identifier)
                subscriptions = list(self.client.get_subscriptions(identifier).keys())
            except Exception:
                continue
            name = str(metadata.get("samp.name") or identifier)
            self.names[identifier] = name
            result.append({
                "id": identifier,
                "name": name,
                "description": str(metadata.get("samp.description.text") or ""),
                "icon": str(metadata.get("samp.icon.url") or ""),
                "accepts": [mtype for mtype in SENT if self.accepts(subscriptions, mtype)],
            })
        result.sort(key=lambda client: client["name"].lower())
        return result

    def senderName(self, identifier):
        if identifier not in self.names:
            try:
                self.names[identifier] = str(self.client.get_metadata(identifier).get("samp.name") or identifier)
            except Exception:
                return identifier
        return self.names[identifier]

    # ---- callbacks (threads of the XML-RPC server: the work goes to the queue)

    def received(self, privateKey, senderId, msgId, mtype, params, extra):
        self.queue.put(("message", senderId, msgId, mtype, dict(params or {})))

    def hubEvent(self, privateKey, senderId, mtype, params, extra):
        self.requestClients()

    def requestClients(self):
        if not self.clientsPending.is_set():
            self.clientsPending.set()
            self.queue.put(("clients",))

    def hubEnd(self, privateKey, senderId, msgId, mtype, params, extra):
        self.queue.put(("end", "The SAMP hub stopped" if mtype == "samp.hub.event.shutdown"
                        else "The SAMP hub disconnected SlicerAstro"))

    def response(self, privateKey, responderId, msgTag, response):
        identifier, mtype = self.tags.get(msgTag, (None, ""))
        status = str(response.get("samp.status", ""))
        error = response.get("samp.error") or {}
        send(event="response", request=identifier, mtype=mtype, client=responderId,
             clientName=self.senderName(responderId), ok=status != "samp.error",
             warning=status == "samp.warning", message=str(error.get("samp.errortxt", "")))

    # ---- the queue (one thread)

    def work(self):
        failures = 0
        while not self.closing:
            try:
                item = self.queue.get(timeout=PING_INTERVAL)
            except queue.Empty:
                # the hub may have gone without a word
                try:
                    self.client.ping()
                    failures = 0
                except Exception:
                    failures += 1
                    if failures >= 2:
                        self.end("The SAMP hub no longer answers")
                continue
            try:
                if item[0] == "clients":
                    # (an application registers, then declares its metadata
                    # and subscriptions)
                    time.sleep(0.3)
                    self.clientsPending.clear()
                    send(event="clients", clients=self.clients())
                elif item[0] == "message":
                    self.message(*item[1:])
                elif item[0] == "end":
                    self.end(item[1])
            except Exception:
                log(traceback.format_exc())

    def end(self, reason):
        self.disconnect(reason)
        os._exit(0)

    def message(self, senderId, msgId, mtype, params):
        event = {"event": "message", "msgId": msgId, "sender": senderId, "senderName": self.senderName(senderId),
                 "mtype": mtype, "params": params}
        try:
            if mtype == "image.load.fits":
                url = str(params.get("url") or "")
                if not url:
                    raise SampError("The message has no URL", "input")
                name = str(params.get("name") or "")

                def progress(received, size):
                    send(event="receiving", sender=senderId, senderName=event["senderName"], name=name or url,
                         received=received, size=size)

                path, downloaded = fetch(url, self.directory, name, ".fits", progress)
                event.update(path=path, downloaded=downloaded)
            elif mtype in ("table.load.votable", "table.load.fits"):
                url = str(params.get("url") or "")
                if not url:
                    raise SampError("The message has no URL", "input")
                name = str(params.get("name") or "") or os.path.splitext(
                    os.path.basename(urllib.parse.urlparse(url).path))[0] or "table"
                source, downloaded = fetch(url, os.path.join(self.directory, "tables"), "", "")
                try:
                    table = readTable(source, mtype)
                    rowCount = len(table)
                    table, rows, positions = prepareTable(table)
                finally:
                    if downloaded:
                        os.remove(source)
                # the catalogues read *_cat.xml as SoFiA catalogues: another ending
                path = uniquePath(os.path.join(self.directory, "tables"), safeName(name, "table") + ".vot")
                writeVOTable(table, path)
                event.update(path=path, name=name, rowCount=rowCount, sources=len(table), rows=rows,
                             positions=positions)
            elif mtype == "coord.pointAt.sky":
                event.update(ra=float(params["ra"]), dec=float(params["dec"]))
            elif mtype == "table.highlight.row":
                event.update(row=int(params["row"]))
            elif mtype == "table.select.rowList":
                event.update(rowList=[int(row) for row in params.get("row-list") or []])
        except Exception as error:
            message = str(error) if isinstance(error, (SampError, KeyError, ValueError)) else \
                f"{type(error).__name__}: {error}"
            if isinstance(error, KeyError):
                message = f"The message has no {error}"
            if not isinstance(error, SampError):
                log(traceback.format_exc())
            send(event="failed", msgId=msgId, sender=senderId, senderName=event["senderName"], mtype=mtype,
                 params=params, message=message)
            if msgId is not None:
                self.reply(msgId, False, message)
            return
        send(**event)

    # ---- requests of Slicer (main thread)

    def reply(self, msgId, ok, error="", result=None):
        if ok:
            response = {"samp.status": "samp.ok", "samp.result": result or {}}
        else:
            response = {"samp.status": "samp.error", "samp.error": {"samp.errortxt": error or "Not loaded"}}
        try:
            self.client.reply(msgId, response)
        except Exception:
            log(traceback.format_exc())

    def recipients(self, mtype, recipient):
        if recipient:
            return [recipient]
        return [identifier for identifier in self.client.get_subscribed_clients(mtype).keys()
                if identifier not in (self.selfId, self.hubId)]

    def sendMessage(self, request, mtype, params, recipient=""):
        message = {"samp.mtype": mtype, "samp.params": {key: str(value) if isinstance(value, (int, float)) else value
                                                         for key, value in params.items()}}
        recipients = self.recipients(mtype, recipient)
        if not recipients:
            raise SampError(f"No application takes {mtype}", "input")
        if mtype in NOTIFICATIONS:
            for identifier in recipients:
                self.client.notify(identifier, message)
        else:
            tag = f"slicerastro-{request}-{time.time():.6f}"
            self.tags[tag] = (request, mtype)
            self.client.bind_receive_response(tag, self.response)
            if recipient:
                self.client.call(recipient, tag, message)
            else:
                self.client.call_all(tag, message)
        return {"recipients": [{"id": identifier, "name": self.senderName(identifier)} for identifier in recipients]}

    def actionSend(self, request, mtype="", params=None, recipient="", **parameters):
        if not mtype:
            raise SampError("No message type", "input")
        return self.sendMessage(request, mtype, params or {}, recipient)

    def actionSendTable(self, request, name="table", columns=None, recipient="", tableId="", **parameters):
        table = tableFromColumns(columns or [])
        folder = os.path.join(self.directory, "sent")
        path = uniquePath(folder, safeName(name, "table") + ".vot")
        writeVOTable(table, path)
        params = {"url": fileUrl(path), "name": name}
        if tableId:
            params["table-id"] = tableId
        result = self.sendMessage(request, "table.load.votable", params, recipient)
        result.update(path=path, url=params["url"])
        return result

    def actionFilterTable(self, request, path="", keep=None, **parameters):
        """Keep some rows of a table received (those Slicer can place on its data)."""
        table = readTable(path, "table.load.votable")
        table = table[[int(index) for index in keep or []]]
        writeVOTable(table, path)
        return {"sources": len(table)}

    def actionClients(self, request, **parameters):
        clients = self.clients()
        send(event="clients", clients=clients)
        return {"count": len(clients)}

    def actionReply(self, request, msgId="", ok=True, error="", result=None, **parameters):
        self.reply(msgId, ok, error, result)
        return {}

    def handle(self, request):
        identifier = request.get("id")
        action = request.get("action")
        parameters = request.get("parameters") or {}
        if action == "quit":
            self.disconnect("quit")
            os._exit(0)
        actions = {
            "send": self.actionSend,
            "sendTable": self.actionSendTable,
            "filterTable": self.actionFilterTable,
            "clients": self.actionClients,
            "reply": self.actionReply,
            "ping": lambda request, **parameters: {"pong": True},
        }
        function = actions.get(action)
        try:
            if function is None:
                raise SampError(f"Unknown action {action}", "input")
            result = function(identifier, **parameters)
        except Exception as error:
            if not isinstance(error, SampError):
                log(traceback.format_exc())
            if identifier is not None:
                send(id=identifier, event="error", kind=getattr(error, "kind", "internal"), message=str(error))
            return
        if identifier is not None:
            send(id=identifier, event="done", result=result)


def main(argv=None):
    parser = argparse.ArgumentParser(description="SAMP client of SlicerAstro")
    parser.add_argument("--directory", required=True, help="folder of the files received and sent")
    parser.add_argument("--start-hub", action="store_true", help="start a hub if none runs")
    parser.add_argument("--icon", default="", help="PNG icon of SlicerAstro for the other applications")
    arguments = parser.parse_args(argv)
    sys.stdout = sys.stderr
    for stream in (sys.stdin, PROTOCOL):
        try:
            stream.reconfigure(encoding="utf-8")
        except (AttributeError, ValueError):
            pass
    warnings.simplefilter("ignore")
    os.makedirs(arguments.directory, exist_ok=True)
    try:
        client = Client(arguments.directory, arguments.start_hub, arguments.icon)
    except ImportError as error:
        send(event="failed", kind="packages", message=f"SAMP needs pyvo or astropy: {error}")
        return
    send(event="ready", pid=os.getpid())
    try:
        client.connect()
    except Exception as error:
        if not isinstance(error, SampError):
            log(traceback.format_exc())
        send(event="failed", kind=getattr(error, "kind", "internal"), message=str(error))
        try:
            if client.hub is not None:
                client.hub.stop()
        except Exception:
            pass
        return
    threading.Thread(target=client.work, daemon=True).start()
    for line in sys.stdin:
        line = line.strip()
        if not line:
            continue
        try:
            request = json.loads(line)
        except ValueError:
            continue
        client.handle(request)
    # the standard input closed: Slicer is gone
    client.disconnect("quit")
    os._exit(0)


if __name__ == "__main__":
    main()
