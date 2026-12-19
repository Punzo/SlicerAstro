import importlib.util
import json
import os
import re
import shutil
import sqlite3
import threading
import time
import unittest
import urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import numpy as np
import qt
import slicer
import vtk
from slicer.ScriptedLoadableModule import (
    ScriptedLoadableModule,
    ScriptedLoadableModuleLogic,
    ScriptedLoadableModuleTest,
    ScriptedLoadableModuleWidget,
)


class AstroVOTest(ScriptedLoadableModule):
    def __init__(self, parent):
        ScriptedLoadableModule.__init__(self, parent)
        self.parent.title = "Astro VO Test"
        self.parent.categories = ["Testing.TestCases"]
        self.parent.dependencies = ["AstroVO"]
        self.parent.contributors = ["Davide Punzo (Kapteyn Astronomical Institute)"]
        self.parent.helpText = """
Sky search (Virtual Observatory) against a local server that plays the
archives (TAP with an ObsCore table, DataLink, SODA cutouts, files): the
worker functions, the database, the jobs (worker processes, downloads,
cancel) and the sky browser from the search to the data in the scene;
SAMP with another application (a SAMP client in another process) through
the hub of SlicerAstro.
"""
        self.parent.hidden = True


class AstroVOTestWidget(ScriptedLoadableModuleWidget):
    pass


class AstroVOTestLogic(ScriptedLoadableModuleLogic):
    pass


#
# local archive
#

OBSCORE_FIELDS = (
    ("obs_publisher_did", "char"), ("obs_collection", "char"), ("facility_name", "char"),
    ("instrument_name", "char"), ("target_name", "char"), ("dataproduct_type", "char"), ("calib_level", "int"),
    ("s_ra", "double"), ("s_dec", "double"), ("s_fov", "double"), ("s_resolution", "double"),
    ("s_region", "char"), ("em_min", "double"), ("em_max", "double"), ("access_url", "char"),
    ("access_format", "char"), ("access_estsize", "long"))


def votable(fields, rows, status="OK", message=""):
    def cell(value):
        return "" if value is None else str(value).replace("&", "&amp;").replace("<", "&lt;")
    lines = ['<?xml version="1.0" encoding="UTF-8"?>',
             '<VOTABLE version="1.3" xmlns="http://www.ivoa.net/xml/VOTable/v1.3">',
             '<RESOURCE type="results">', f'<INFO name="QUERY_STATUS" value="{status}">{cell(message)}</INFO>']
    if status == "OK":
        lines.append("<TABLE>")
        for name, datatype in fields:
            arraysize = ' arraysize="*"' if datatype == "char" else ""
            lines.append(f'<FIELD name="{name}" datatype="{datatype}"{arraysize}/>')
        lines.append("<DATA><TABLEDATA>")
        for row in rows:
            lines.append("<TR>" + "".join(f"<TD>{cell(value)}</TD>" for value in row) + "</TR>")
        lines.append("</TABLEDATA></DATA></TABLE>")
    lines += ["</RESOURCE>", "</VOTABLE>"]
    return "\n".join(lines).encode("utf-8")


def png(width, height, colour):
    """A PNG image of one colour."""
    import struct
    import zlib

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff)
    rows = b"".join(b"\x00" + bytes(colour) * width for _ in range(height))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


# survey cubes (HiPS3D) of the local archive: one of HI everywhere, one only
# in the south, one optical (outside the HI searches)
SURVEY_TILE_HEADER = {
    # the celestial WCS of the tile 102 of order 2 (as the CDS writes it)
    "CTYPE1": "RA---HPX", "CTYPE2": "DEC--HPX", "CRVAL1": 0., "CRVAL2": 0., "CRPIX1": -1791.5, "CRPIX2": -1791.5,
    "CD1_1": -4.39453125e-02, "CD1_2": -4.39453125e-02, "CD2_1": 4.39453125e-02, "CD2_2": -4.39453125e-02,
    "PV2_1": 4, "PV2_2": 3}


def surveyRecords(base):
    common = {"hips_order": "2", "hips_order_freq": "20", "hips_order_min": "0", "hips_tile_width": "256",
              "hips_tile_depth": "16", "hips_frame": "equatorial", "dataproduct_type": "spectral-cube",
              "hips_release_date": "2026-01-01T00:00Z", "hips_pixel_bitpix": "-32", "s_pixel_scale": "0.08333"}
    hi = dict(common, ID="Fixture/C/HI", obs_title="Fixture HI survey", creator_did="ivo://Fixture/C/HI",
              em_min="0.2106277794508675", em_max="0.21148425483324654", obs_restfreq="1.42040575177E9",
              obs_description="An HI survey of the whole sky.", bib_reference="2016A&A...594A.116H",
              bib_reference_url="https://ui.adsabs.harvard.edu/abs/2016A%26A...594A.116H",
              hips_service_url=f"{base}/hips3d/HI")
    south = dict(hi, ID="Fixture/C/South", obs_title="Fixture southern survey", creator_did="ivo://Fixture/C/South",
                 hips_service_url=f"{base}/hips3d/South")
    optical = dict(common, ID="Fixture/C/Optical", obs_title="Fixture optical cubes", em_min="4.6E-7",
                   em_max="9.3E-7", hips_service_url=f"{base}/hips3d/Optical")
    return [hi, south, optical]


def surveyImageRecords():
    """The survey images (2D HiPS) of the MocServer covering a position."""
    return [{"ID": "CDS/P/DSS2/red", "obs_title": "DSS2 Red (F+R)", "dataproduct_type": "image",
             "hips_tile_format": "jpeg fits", "hips_pixel_scale": "2.236E-4", "hips_order": "9",
             "hips_tile_width": "512", "em_min": "5.9E-7", "em_max": "7.1E-7", "creator_did": "ivo://CDS/P/DSS2/red"}]


def surveyImage(parameters):
    """The FITS image hips2fits cuts (a small TAN image around the position)."""
    import io
    from astropy.io import fits
    size = 32
    header = fits.Header()
    header.update({"CTYPE1": "RA---TAN", "CTYPE2": "DEC--TAN", "CRVAL1": float(parameters["ra"]),
                   "CRVAL2": float(parameters["dec"]), "CRPIX1": size / 2., "CRPIX2": size / 2.,
                   "CDELT1": -float(parameters["fov"]) / size, "CDELT2": float(parameters["fov"]) / size,
                   "BUNIT": "counts"})
    data = np.arange(size * size, dtype=np.float32).reshape(size, size)
    output = io.BytesIO()
    fits.PrimaryHDU(data, header).writeto(output)
    return output.getvalue()


def spaceFrequencyMoc(frequencyRanges, spaceRanges):
    """A space-frequency MOC (FITS, ranges): the frequency values with the
    sign bit, each followed by the space ranges (order 29)."""
    def header(cards):
        text = "".join(f"{key:<8}= {value:>20}".ljust(80) if key else "".ljust(80) for key, value in cards)
        text += "END".ljust(80)
        return (text + " " * (-len(text) % 2880)).encode("ascii")
    values = []
    for low, high in frequencyRanges:
        values += [low | (1 << 63), high | (1 << 63)]
        for start, end in spaceRanges:
            values += [start, end]
    data = np.array(values, dtype=">u8").tobytes()
    primary = header([("SIMPLE", "T"), ("BITPIX", "8"), ("NAXIS", "0"), ("EXTEND", "T")])
    table = header([("XTENSION", "'BINTABLE'"), ("BITPIX", "8"), ("NAXIS", "2"), ("NAXIS1", "8"),
                    ("NAXIS2", str(len(values))), ("PCOUNT", "0"), ("GCOUNT", "1"), ("TFIELDS", "1"),
                    ("TFORM1", "'1K      '"), ("MOCVERS", "'2.1     '"), ("MOCDIM", "'FREQUENCY.SPACE'"),
                    ("ORDERING", "'RANGE   '"), ("MOCORD_F", "20"), ("MOCORD_S", "7")])
    return primary + table + data + b"\0" * (-len(data) % 2880)


def surveyTile(frequencyCell):
    """A tile (16 channels of 256 x 256): the value of a pixel is its
    channel (frequency cell of order 24) modulo 4096."""
    import io
    from astropy.io import fits
    channels = (frequencyCell * 16 + np.arange(16)) % 4096
    data = np.repeat(channels.astype(np.float32), 256 * 256).reshape(16, 256, 256)
    header = fits.Header()
    for key, value in SURVEY_TILE_HEADER.items():
        header[key] = value
    output = io.BytesIO()
    fits.PrimaryHDU(data, header).writeto(output)
    return output.getvalue()


class Archive:
    """A local HTTP server playing a VO archive: /tap (ObsCore; INTERSECTS
    unsupported, as some services), /slowtap (never answers in time),
    /datalink, /soda, /files, /hips2fits; /mocserver and /hips3d (survey
    cubes of the CDS: HiPS3D)."""

    def __init__(self, cube, picture):
        self.cube = cube
        self.picture = picture
        self.requests = []
        self.polls = 0
        # an HTTP status of the DataLink service (an archive down), or None
        self.datalinkStatus = None
        archive = self

        class Handler(BaseHTTPRequestHandler):
            def log_message(self, *arguments):
                pass

            def do_GET(self):
                self.answer(urllib.parse.urlparse(self.path).query)

            def do_POST(self):
                length = int(self.headers.get("Content-Length", 0))
                body = self.rfile.read(length).decode("utf-8")
                query = urllib.parse.urlparse(self.path).query
                self.answer("&".join(part for part in (query, body) if part))

            def signedIn(self):
                import base64
                header = self.headers.get("Authorization", "")
                return header == "Basic " + base64.b64encode(b"user:secret").decode()

            def answer(self, query):
                path = urllib.parse.urlparse(self.path).path
                parameters = {key: values[0] for key, values in urllib.parse.parse_qs(query).items()}
                archive.requests.append((path, parameters))
                base = archive.url
                # an archive with accounts that stages its files (as CASDA)
                if path == "/casda/login":
                    return self.send(200 if self.signedIn() else 401, "text/plain", b"")
                if path == "/casda/tap/sync":
                    rows = [("ivo://fixture/casda?cube-9", "Fixture WALLABY", "ASKAP", "", "NGC 4636", "cube", 4,
                             190.7077, 2.6878, 1.0, 30.0, "", 0.2108, 0.2131, f"{base}/casda/datalink?ID=cube-9",
                             "application/x-votable+xml;content=datalink", 2000)]
                    return self.send(200, "application/x-votable+xml", votable(OBSCORE_FIELDS, rows))
                # an archive whose access_url is the identifier of the data,
                # its DataLink service in a descriptor of the response (as CADC)
                if path == "/cadc/tap/sync":
                    rows = [("ivo://fixture/cadc?cube-5", "Fixture JCMT", "JCMT", "HARP", "NGC 4636", "cube", 2,
                             190.7077, 2.6878, 0.3, 10.0, "", 0.000866, 0.000869, "ivo://fixture/cadc?cube-5",
                             "application/x-votable+xml;content=datalink", None)]
                    table = votable(OBSCORE_FIELDS, rows).decode("utf-8").replace(
                        '<FIELD name="obs_publisher_did"', '<FIELD ID="publisherID" name="obs_publisher_did"').replace(
                        "</VOTABLE>",
                        '<RESOURCE type="meta" utype="adhoc:service">'
                        '<PARAM name="standardID" datatype="char" arraysize="*" '
                        'value="ivo://ivoa.net/std/DataLink#links-1.1"/>'
                        f'<PARAM name="accessURL" datatype="char" arraysize="*" value="{base}/datalink"/>'
                        '<GROUP name="inputParams"><PARAM name="ID" datatype="char" arraysize="*" '
                        'ref="publisherID" value=""/></GROUP></RESOURCE></VOTABLE>')
                    return self.send(200, "application/x-votable+xml", table.encode("utf-8"))
                if path == "/casda/datalink":
                    if not self.signedIn():
                        return self.send(401, "text/html", b"<html>401</html>")
                    return self.send(200, "application/x-votable+xml;content=datalink", archive.casdaDatalink())
                if path == "/casda/async" and self.command == "POST":
                    archive.polls = 0
                    self.send_response(303)
                    self.send_header("Location", f"{base}/casda/async/job1")
                    self.send_header("Content-Length", "0")
                    self.end_headers()
                    return
                if path in ("/casda/async/job1/parameters", "/casda/async/job1/phase"):
                    return self.send(200, "text/plain", b"")
                if path == "/casda/async/job1":
                    archive.polls += 1
                    return self.send(200, "text/xml", archive.uwsJob("EXECUTING" if archive.polls < 2 else "COMPLETED"))
                # the IVOA registry (RegTAP): an archive with two addresses
                # (HTTPS kept) and the archive of this server (known)
                if path == "/registry/sync":
                    fields = (("ivoid", "char"), ("short_name", "char"), ("res_title", "char"),
                              ("res_description", "char"), ("reference_url", "char"), ("waveband", "char"),
                              ("access_url", "char"))
                    rows = [("ivo://fixture/evn", "EVN TAP", "Fixture EVN archive", "VLBI data of the EVN.",
                             "https://evn.example/", "radio", "http://evn.example/tap"),
                            ("ivo://fixture/evn", "EVN TAP", "Fixture EVN archive", "VLBI data of the EVN.",
                             "https://evn.example/", "radio", "https://evn.example/tap/"),
                            ("ivo://fixture/tap", "Fixture", "Fixture archive", "This server.", "", "radio#optical",
                             f"{base}/tap")]
                    return self.send(200, "application/x-votable+xml", votable(fields, rows))
                if path == "/tap/sync":
                    adql = parameters.get("QUERY", "")
                    if "INTERSECTS" in adql.upper():
                        return self.send(200, "application/x-votable+xml",
                                         votable((), (), "ERROR", "Unsupported ADQL feature: INTERSECTS"))
                    rows = [
                        ("ivo://fixture/hi?cube-1", "Fixture HI survey", "ASKAP", "", "NGC 4636", "cube", 3, 190.7077,
                         2.6878, 0.5, 30.0, "", 0.2108, 0.2131, f"{base}/datalink?ID=cube-1",
                         "application/x-votable+xml;content=datalink", 120),
                        ("ivo://fixture/hi?cube-2", "Fixture HI survey", "ASKAP", "", "NGC 4636 field", "cube", 3,
                         190.9, 2.8, 0.5, 30.0, "", 0.2108, 0.2131, f"{base}/files/cube2.fits", "application/fits", 120),
                        ("ivo://fixture/co?cube-3", "Fixture CO", "ALMA", "Band 3", "NGC 4636", "cube", 2, 190.71,
                         2.69, 0.01, 1.0, "", 0.0025, 0.0026, f"{base}/files/cube3.fits", "application/fits", 120)]
                    if "dataproduct_type = 'image'" in adql:
                        rows = []
                    if "dataproduct_type = 'spectrum'" in adql:
                        # more rows than a model fetches at once (256)
                        rows = [(f"ivo://fixture/spectra?{index}", "Fixture spectra", "WSRT", "", f"S{index}", "spectrum",
                                 2, 190.7 + index * 1e-4, 2.69, 0.01, 10.0, "", 0.2108, 0.2131,
                                 f"{base}/files/spectrum{index}.fits", "application/fits", 10) for index in range(300)]
                    return self.send(200, "application/x-votable+xml", votable(OBSCORE_FIELDS, rows))
                # an archive that delivers packages (as ALMA): the DataLink of a
                # package lists its files, each with its cutout service
                if path == "/alma/tap/sync":
                    rows = [("ivo://fixture/alma?pkg", "Fixture ALMA", "ALMA", "", "NGC 4636", "cube", 2, 190.7077,
                             2.6878, 0.01, 1.0, "", 0.0013, 0.00131, f"{base}/alma/datalink?ID=pkg", "applicati", 0)]
                    fields = OBSCORE_FIELDS + (("obs_id", "char"),)
                    rows = [row + ("uid://A001/X1/X2.source.n4636.spw.16",) for row in rows]
                    return self.send(200, "application/x-votable+xml", votable(fields, rows))
                if path == "/alma/datalink":
                    return self.send(200, "application/x-votable+xml;content=datalink",
                                     archive.almaDatalink(parameters.get("ID", "")))
                if path == "/alma/files/pkg_001_of_001.tar":
                    return self.send(200, "application/x-tar", archive.almaPackage())
                if path == "/alma/soda" or (path.startswith("/alma/files/") and ".fits" in path):
                    return self.send(200, "application/octet-stream", archive.cube)
                if path == "/mocserver":
                    # (with a position: the survey images that cover it)
                    records = surveyImageRecords() if "RA" in parameters else surveyRecords(base)
                    return self.send(200, "application/json", json.dumps(records).encode("utf-8"))
                if path == "/hips2fits" and parameters.get("format") == "fits":
                    return self.send(200, "application/fits", surveyImage(parameters))
                if path.startswith("/hips3d/") and path.endswith("/Moc.fits"):
                    from AstroVOLib import surveys
                    low = surveys.frequencyHash(1.4174e9, 20) << 31
                    high = (surveys.frequencyHash(1.4234e9, 20) + 1) << 31
                    sky = 12 << 58
                    space = [(11 << 58, sky)] if "/South/" in path else [(0, sky)]
                    return self.send(200, "application/fits", spaceFrequencyMoc([(low, high)], space))
                tile = re.fullmatch(r"/hips3d/HI/Norder2_20/Dir0_\d+/Npix102_(\d+)\.fits", path)
                if tile:
                    return self.send(200, "application/fits", surveyTile(int(tile.group(1))))
                if path == "/slowtap/sync":
                    time.sleep(20)
                    return self.send(200, "application/x-votable+xml", votable(OBSCORE_FIELDS, ()))
                if path == "/datalink":
                    if archive.datalinkStatus:
                        return self.send(archive.datalinkStatus, "text/html", b"<html>down</html>")
                    return self.send(200, "application/x-votable+xml;content=datalink", archive.datalink())
                if path == "/soda":
                    return self.send(200, "application/fits", archive.cube,
                                     {"Content-Disposition": 'inline; filename="cube1_cutout.fits"'})
                if path.startswith("/files/") and path.endswith(".fits"):
                    return self.send(200, "application/fits", archive.cube)
                if path in ("/files/thumb.png", "/hips2fits"):
                    return self.send(200, "image/png", archive.picture)
                return self.send(404, "text/plain", b"not here")

            def send(self, status, contentType, content, headers=None):
                self.send_response(status)
                self.send_header("Content-Type", contentType)
                self.send_header("Content-Length", str(len(content)))
                for name, value in (headers or {}).items():
                    self.send_header(name, value)
                self.end_headers()
                self.wfile.write(content)

        self.server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.server.daemon_threads = True
        self.url = f"http://127.0.0.1:{self.server.server_address[1]}"
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.thread.start()

    def datalink(self):
        base = self.url
        fields = (("ID", "char"), ("access_url", "char"), ("service_def", "char"), ("error_message", "char"),
                  ("semantics", "char"), ("description", "char"), ("content_type", "char"),
                  ("content_length", "long"))
        rows = (("ivo://fixture/hi?cube-1", f"{base}/files/cube1.fits", "", "", "#this", "The cube",
                 "application/fits", len(self.cube)),
                ("ivo://fixture/hi?cube-1", f"{base}/files/thumb.png", "", "", "#thumbnail", "Thumbnail",
                 "image/png", len(self.picture)),
                ("ivo://fixture/hi?cube-1", "", "soda-1", "", "#cutout", "Cutout of the cube", "application/fits",
                 None))
        table = votable(fields, rows).decode("utf-8")
        service = f"""<RESOURCE type="meta" utype="adhoc:service" ID="soda-1">
<PARAM name="standardID" datatype="char" arraysize="*" value="ivo://ivoa.net/std/SODA#sync-1.0"/>
<PARAM name="accessURL" datatype="char" arraysize="*" value="{base}/soda"/>
<GROUP name="inputParams">
<PARAM name="ID" datatype="char" arraysize="*" ucd="meta.id;meta.dataset" value="cube-1"/>
<PARAM name="POS" datatype="char" arraysize="*" ucd="obs.field" value=""/>
<PARAM name="CIRCLE" datatype="double" arraysize="3" xtype="circle" unit="deg" ucd="obs.field" value=""/>
<PARAM name="BAND" datatype="double" arraysize="2" xtype="interval" unit="m" ucd="em.wl;stat.interval" value=""/>
</GROUP>
</RESOURCE>
</VOTABLE>"""
        return table.replace("</VOTABLE>", service).encode("utf-8")

    ALMA_FILES = ("member.uid___A001_X1_X2.J1229p0203_bp.spw16.cube.I.pbcor.fits",
                  "member.uid___A001_X1_X2.n4636_sci.spw16.cube.I.pb.fits.gz",
                  "member.uid___A001_X1_X2.n4636_sci.spw16.cube.I.pbcor.fits")

    def almaPackage(self):
        """The tar package of the observation: its files (the cube of the
        result and others)."""
        import io
        import tarfile
        output = io.BytesIO()
        with tarfile.open(fileobj=output, mode="w") as archive:
            for name in self.ALMA_FILES:
                if name.endswith(".fits.gz"):
                    continue
                info = tarfile.TarInfo(f"2015.1.X/science_goal/member.uid___A001_X1_X2/product/{name}")
                info.size = len(self.cube)
                archive.addfile(info, io.BytesIO(self.cube))
            # an entry out of the package folder is not extracted
            info = tarfile.TarInfo("../outside.fits")
            info.size = len(self.cube)
            archive.addfile(info, io.BytesIO(self.cube))
        return output.getvalue()

    def almaDatalink(self, identifier):
        base = self.url
        fields = (("ID", "char"), ("access_url", "char"), ("service_def", "char"), ("error_message", "char"),
                  ("semantics", "char"), ("description", "char"), ("content_type", "char"),
                  ("content_length", "long"))
        services = ""
        if identifier == "pkg":
            rows = (("pkg", f"{base}/alma/files/README.txt", "", "", "#documentation", "README", "text/plain", 100),
                    ("pkg", f"{base}/alma/files/pkg_001_of_001.tar", "", "", "#this", "Package",
                     "application/x-tar", 5000000),
                    ("pkg", f"{base}/alma/datalink?ID=pkg_001_of_001.tar", "DataLink.pkg", "", "#this", "",
                     "application/x-votable+xml;content=datalink", None))
        else:
            rows = []
            for index, name in enumerate(self.ALMA_FILES):
                rows.append((identifier, f"{base}/alma/files/{name}", "", "", "#this", "Download dataset",
                             "application/octet-stream", 1000 + index))
                if name.endswith(".pbcor.fits"):
                    rows.append((identifier, f"{base}/alma/soda?ID={name}", f"SODA.{name}", "", "#cutout",
                                 "Synchronous SODA sub-image", "image/fits", 0))
                    services += f"""<RESOURCE type="meta" utype="adhoc:service" ID="SODA.{name}">
<PARAM name="standardID" datatype="char" arraysize="*" value="ivo://ivoa.net/std/SODA#sync-1.0"/>
<PARAM name="accessURL" datatype="char" arraysize="*" value="{base}/alma/soda?ID={name}"/>
</RESOURCE>
"""
        table = votable(fields, rows).decode("utf-8")
        return table.replace("</VOTABLE>", services + "</VOTABLE>").encode("utf-8")

    def casdaDatalink(self):
        base = self.url
        fields = (("ID", "char"), ("access_url", "char"), ("service_def", "char"), ("error_message", "char"),
                  ("semantics", "char"), ("description", "char"), ("content_type", "char"),
                  ("content_length", "long"), ("authenticated_id_token", "char"))
        rows = (("ivo://fixture/casda?cube-9", "", "async_service", "", "#this", "The cube (staged)",
                 "application/fits", 2048000, "token-9"),
                ("ivo://fixture/casda?cube-9", "", "cutout_service", "", "#cutout", "Cutout of the cube",
                 "application/fits", None, "token-9-cutout"))
        table = votable(fields, rows).decode("utf-8")
        services = "".join(f"""<RESOURCE type="meta" utype="adhoc:service" ID="{name}">
<PARAM name="standardID" datatype="char" arraysize="*" value="ivo://ivoa.net/std/SODA#async-1.0"/>
<PARAM name="accessURL" datatype="char" arraysize="*" value="{base}/casda/async"/>
<GROUP name="inputParams"><PARAM name="ID" datatype="char" arraysize="*" value=""/></GROUP>
</RESOURCE>
""" for name in ("async_service", "cutout_service"))
        return table.replace("</VOTABLE>", services + "</VOTABLE>").encode("utf-8")

    def uwsJob(self, phase):
        base = self.url
        results = "" if phase != "COMPLETED" else f"""<uws:results>
<uws:result id="1" xlink:href="{base}/files/casda9.fits"/>
<uws:result id="2" xlink:href="{base}/files/casda9.fits.checksum"/>
</uws:results>"""
        return f"""<?xml version="1.0" encoding="UTF-8"?>
<uws:job xmlns:uws="http://www.ivoa.net/xml/UWS/v1.0" xmlns:xlink="http://www.w3.org/1999/xlink">
<uws:jobId>job1</uws:jobId><uws:phase>{phase}</uws:phase>{results}</uws:job>""".encode("utf-8")

    def stop(self):
        self.server.shutdown()
        self.server.server_close()


# another application of the Virtual Observatory (a process): it writes the
# messages it receives (one JSON per line) and sends those asked on its input
SAMP_PEER = r"""
import json, sys, time
try:
    from pyvo import samp
except ImportError:
    from astropy import samp
samp.conf.use_internet = False
received = open(sys.argv[1], "a", buffering=1)
client = samp.SAMPIntegratedClient(name="Peer", addr="127.0.0.1")
client.connect()

def receive(privateKey, sender, msgId, mtype, params, extra):
    received.write(json.dumps({"mtype": mtype, "params": params, "sender": sender}) + "\n")
    if msgId:
        client.reply(msgId, {"samp.status": "samp.ok", "samp.result": {}})

def response(privateKey, responder, tag, answer):
    received.write(json.dumps({"response": tag, "status": answer.get("samp.status")}) + "\n")

for mtype in ("image.load.fits", "table.load.votable", "coord.pointAt.sky", "table.highlight.row",
              "table.select.rowList", "samp.hub.event.shutdown"):
    client.bind_receive_message(mtype, receive)
print("ready", client.get_public_id(), flush=True)
for line in sys.stdin:
    request = json.loads(line)
    if request.get("quit"):
        break
    target = [identifier for identifier in client.get_registered_clients()
              if client.get_metadata(identifier).get("samp.name") == "SlicerAstro"][0]
    message = {"samp.mtype": request["mtype"], "samp.params": request["params"]}
    if request.get("call"):
        client.bind_receive_response(request["call"], response)
        client.call(target, request["call"], message)
    else:
        client.notify(target, message)
try:
    client.disconnect()
except Exception:
    pass
"""


class AstroVOTestTest(ScriptedLoadableModuleTest):
    def setUp(self):
        slicer.mrmlScene.Clear(0)
        # one folder per test (the tests run in parallel)
        self.directory = os.path.join(slicer.app.temporaryPath, "AstroVOTest", self._testMethodName)
        shutil.rmtree(self.directory, ignore_errors=True)
        os.makedirs(self.directory)
        from AstroFITSIOTest import beamCards, celestialWCS, radioVelocityWCS, writeFITS
        cubePath = os.path.join(self.directory, "cube.fits")
        data = np.arange(8 * 12 * 10, dtype=np.float32).reshape(8, 12, 10)
        writeFITS(cubePath, data, -32, celestialWCS(crval=(190.7077, 2.6878), crpix=(5.0, 6.0)) +
                  radioVelocityWCS() + beamCards())
        with open(cubePath, "rb") as file:
            cube = file.read()
        self.archive = Archive(cube, png(32, 24, (51, 102, 170)))
        os.environ["SLICERASTRO_VO_HIPS2FITS_URL"] = self.archive.url + "/hips2fits"

    def tearDown(self):
        self.archive.stop()

    def runTest(self):
        for test in (self.test_Worker, self.test_Database, self.test_Jobs, self.test_Account, self.test_Surveys,
                     self.test_SurveyWavelengths, self.test_Packages, self.test_Archives, self.test_Browser, self.test_Samp,
                     self.test_Registry):
            self.setUp()
            try:
                test()
            except unittest.SkipTest as skipped:
                print(f"{test.__name__} skipped: {skipped}")
            finally:
                self.tearDown()

    #
    # helpers
    #

    # the Python packages of the sky search (Resources/requirements.txt)
    PACKAGES = ("pyvo", "astropy")

    def requirePackages(self):
        """Skip the test without pyvo or astropy: 3D Slicer does not have
        them (the sky browser of the extension installs them on request, e.g.
        not on the Slicer factory); SlicerAstroApp bundles them and the CI
        installs them."""
        missing = [name for name in self.PACKAGES if importlib.util.find_spec(name) is None]
        if missing:
            self.skipTest(f"needs {' and '.join(missing)} (installed on request in 3D Slicer)")

    @staticmethod
    def wait(jobs, timeout=60., job=None):
        """Wait for the jobs (or one job) in Python: the local archive is a
        thread of this process, which needs the interpreter (C++ waits keep it)."""
        start = time.time()
        while time.time() - start < timeout:
            slicer.app.processEvents()
            if job is None:
                finished = jobs.activeJobs() == 0
            else:
                finished = jobs.job(job)["state"] not in ("queued", "running")
            if finished:
                slicer.app.processEvents()
                return True
            time.sleep(0.01)
        return False

    def workerDatabase(self):
        from AstroVOLib import worker
        path = os.path.join(self.directory, "worker", "VO.sqlite")
        os.makedirs(os.path.dirname(path), exist_ok=True)
        database = worker.createDatabase(path, [
            {"name": "Fixture", "url": self.archive.url + "/tap", "enabled": True}])
        database.close()
        return path

    def openBrowser(self):
        browser = slicer.modules.astrovo.browser()
        browser.jobManager().setMaximumWorkers(2)
        self.assertTrue(browser.openDatabase(os.path.join(self.directory, "VO")), browser.database().lastError())
        database = browser.database()
        for service in database.services():
            database.setServiceEnabled(service["id"], False)
        self.serviceId = database.addService("Fixture", self.archive.url + "/tap")
        self.assertGreater(self.serviceId, 0)
        return browser

    #
    # tests
    #

    def test_Worker(self):
        """The protocol work of the workers, in this process: coordinates,
        ObsCore query (INTERSECTS refused: CONTAINS), DataLink products with
        the SODA descriptor, picture, cutout URL."""
        self.requirePackages()
        self.delayDisplay("Worker functions")
        from AstroVOLib import worker
        self.assertEqual(worker.parseCoordinates("190.7077 2.6878"), (190.7077, 2.6878))
        ra, dec = worker.parseCoordinates("12:42:49.85 +02:41:16.1")
        self.assertAlmostEqual(ra, 190.70771, places=4)
        self.assertAlmostEqual(dec, 2.68781, places=4)
        self.assertIsNone(worker.parseCoordinates("NGC 4636"))
        low, high = worker.wavelengthsOfVelocities(3000., 0.)
        self.assertAlmostEqual(low, worker.HI_REST_WAVELENGTH, places=10)
        self.assertAlmostEqual(high / worker.HI_REST_WAVELENGTH, 1. + 3000. / 299792.458, places=10)
        self.assertAlmostEqual(worker.separation(10., 0., 10., 1.), 1., places=9)

        path = self.workerDatabase()
        context = worker.Context(path, os.path.dirname(path))
        resolved = worker.actionResolve(context, target="190.7077 2.6878")
        self.assertEqual(resolved["resolver"], "coordinates")
        database = sqlite3.connect(path)
        search = database.execute(
            "INSERT INTO searches (created, target, ra, dec, radius, product_type, em_min, em_max, status) "
            "VALUES ('now', 'NGC 4636', 190.7077, 2.6878, 0.2, 'cube', 0.21, 0.212, 'running')").lastrowid
        database.commit()
        service = database.execute("SELECT id FROM services").fetchone()[0]
        answer = worker.actionQuery(context, search=search, service=service, timeout=20)
        self.assertEqual(answer["rows"], 3)
        self.assertEqual(database.execute("SELECT geometry FROM services").fetchone()[0], "contains")
        queries = [parameters.get("QUERY", "") for route, parameters in self.archive.requests if route == "/tap/sync"]
        self.assertIn("INTERSECTS", queries[0])
        self.assertIn("CONTAINS", queries[1])
        self.assertIn("dataproduct_type = 'cube'", queries[1])
        self.assertIn("em_min <=", queries[1])
        rows = database.execute("SELECT id, obs_publisher_did, separation, access_estsize, columns FROM results "
                                "ORDER BY separation").fetchall()
        self.assertEqual(rows[0][1], "ivo://fixture/hi?cube-1")
        self.assertAlmostEqual(rows[0][2], 0., places=6)
        self.assertEqual(rows[0][3], 120)
        self.assertEqual(json.loads(rows[0][4])["target_name"], "NGC 4636")
        status = database.execute("SELECT status, rows FROM search_services").fetchone()
        self.assertEqual(tuple(status), ("done", 3))
        # the same query again replaces the results
        worker.actionQuery(context, search=search, service=service, timeout=20)
        self.assertEqual(database.execute("SELECT COUNT(*) FROM results").fetchone()[0], 3)

        result = rows[0][0]
        self.assertEqual(worker.actionDatalink(context, result=result, timeout=20)["products"], 3)
        products = database.execute("SELECT id, semantics, access_url, service FROM products ORDER BY id").fetchall()
        self.assertEqual([product[1] for product in products], ["#this", "#thumbnail", "#cutout"])
        descriptor = json.loads(products[2][3])
        self.assertEqual(descriptor["accessURL"], self.archive.url + "/soda")
        values = {parameter["name"]: parameter["value"] for parameter in descriptor["parameters"]}
        self.assertEqual(values, {"ID": "cube-1", "POS": None, "CIRCLE": None, "BAND": None})
        # a result without DataLink: its access URL is its product
        direct = rows[1][0]
        worker.actionDatalink(context, result=direct, timeout=20)
        self.assertEqual(database.execute("SELECT semantics, content_type FROM products WHERE result_id = ?",
                                          (direct,)).fetchall(), [("#this", "application/fits")])

        picture = worker.actionThumbnail(context, result=result, timeout=20)
        self.assertEqual(picture, {"thumbnail": f"{result}.png", "kind": "preview"})
        self.assertTrue(os.path.exists(os.path.join(os.path.dirname(path), "thumbnails", f"{result}.png")))
        sky = worker.actionThumbnail(context, result=direct, timeout=20)
        self.assertEqual(sky["kind"], "sky")
        self.assertIn("/hips2fits", [route for route, parameters in self.archive.requests])

        cutout = worker.actionCutout(context, product=products[0][0], circle=[190.7, 2.69, 0.05],
                                     band=[0.2112, 0.2110])
        query = urllib.parse.parse_qs(urllib.parse.urlparse(cutout["url"]).query)
        self.assertEqual(cutout["url"].split("?")[0], self.archive.url + "/soda")
        self.assertEqual(query["ID"], ["cube-1"])
        self.assertEqual(query["CIRCLE"], ["190.70000000 2.69000000 0.05000000"])
        self.assertEqual(query["BAND"], ["0.211 0.2112"])
        self.assertNotIn("POS", query)
        with self.assertRaises(worker.WorkerError):
            worker.actionCutout(context, product=database.execute(
                "SELECT id FROM products WHERE result_id = ?", (direct,)).fetchone()[0], circle=[190.7, 2.69, 0.05])

        # an archive whose access_url is the identifier of the data (as CADC):
        # the address of its DataLink from the service descriptor of the
        # results, also for a result kept from before (its identifier)
        cadc = database.execute("INSERT INTO services (name, url) VALUES ('CADC', ?)",
                                (self.archive.url + "/cadc/tap",)).lastrowid
        database.commit()
        worker.actionQuery(context, search=search, service=cadc, timeout=20)
        identified, address = database.execute("SELECT id, access_url FROM results WHERE service_id = ?",
                                               (cadc,)).fetchone()
        self.assertEqual(address, self.archive.url + "/datalink?ID=ivo%3A%2F%2Ffixture%2Fcadc%3Fcube-5")
        self.assertEqual(worker.actionDatalink(context, result=identified, timeout=20)["products"], 3)
        self.assertEqual([parameters for route, parameters in self.archive.requests if route == "/datalink"][-1],
                         {"ID": "ivo://fixture/cadc?cube-5"})
        database.execute("UPDATE results SET access_url = 'ivo://fixture/cadc?cube-5' WHERE id = ?", (identified,))
        database.commit()
        self.assertEqual(worker.actionDatalink(context, result=identified, timeout=20)["products"], 3)
        self.assertEqual(database.execute("SELECT access_url FROM results WHERE id = ?", (identified,)).fetchone()[0],
                         address)

        # an archive with accounts that stages its files (as CASDA)
        account = {"kind": "casda", "title": "Fixture account", "login": self.archive.url + "/casda/login"}
        casda = database.execute("INSERT INTO services (name, url, account) VALUES ('CASDA', ?, ?)",
                                 (self.archive.url + "/casda/tap", json.dumps(account))).lastrowid
        database.commit()
        worker.actionQuery(context, search=search, service=casda, timeout=20)
        staged = database.execute("SELECT id FROM results WHERE service_id = ?", (casda,)).fetchone()[0]
        with self.assertRaises(worker.WorkerError) as failure:
            worker.actionDatalink(context, result=staged, timeout=20)
        self.assertEqual(failure.exception.kind, "account")
        with self.assertRaises(worker.WorkerError) as failure:
            worker.actionLogin(context, service=casda, username="user", password="wrong")
        self.assertEqual(failure.exception.kind, "account")
        self.assertTrue(worker.actionLogin(context, service=casda, username="user", password="secret")["ok"])
        with self.assertRaises(worker.WorkerError) as failure:
            worker.actionStage(context, result=staged, timeout=20)
        self.assertEqual(failure.exception.kind, "account")
        answer = worker.actionStage(context, result=staged, username="user", password="secret", circle=[190.7, 2.69, 0.05],
                                    band=[0.2112, 0.2110], timeout=20, interval=0.05)
        self.assertEqual(answer["urls"], [self.archive.url + "/files/casda9.fits"])
        self.assertEqual(answer["cutout"], {"POS": "CIRCLE 190.70000000 2.69000000 0.05000000", "BAND": "0.211 0.2112"})
        self.assertEqual(self.archive.polls, 2)
        created = [parameters for route, parameters in self.archive.requests if route == "/casda/async"]
        self.assertEqual(created[-1], {"ID": "token-9-cutout"})
        cut = [parameters for route, parameters in self.archive.requests if route == "/casda/async/job1/parameters"]
        self.assertEqual(cut[-1]["POS"], "CIRCLE 190.70000000 2.69000000 0.05000000")
        tokens = database.execute("SELECT token FROM products WHERE result_id = ? ORDER BY id", (staged,)).fetchall()
        self.assertEqual([token[0] for token in tokens], ["token-9", "token-9-cutout"])
        database.close()

        # the timeout that ran out: a stalled TLS handshake is a ReadTimeout
        # of the connect timeout, not of the read timeout of the query
        import requests
        stalled = requests.exceptions.ReadTimeout("HTTPSConnectionPool(host='archive.example', port=443): "
                                                  "Read timed out. (read timeout=15)")
        self.assertEqual(str(worker.friendlyError(stalled, 60)), "The service did not answer in 15 s.")
        self.assertEqual(str(worker.friendlyError(requests.exceptions.ReadTimeout("Read timed out."), 60)),
                         "The service did not answer in 60 s.")

    def test_Database(self):
        """The database of the VO folder: schema, services of SlicerAstro,
        searches, files and the cleanup of the retrieved data."""
        self.delayDisplay("Database")
        database = slicer.qSlicerAstroVODatabase()
        folder = os.path.join(self.directory, "database")
        self.assertTrue(database.open(folder), database.lastError())
        self.assertEqual(database.schemaVersion(), 3)
        names = [service["name"] for service in database.services()]
        for name in ("CADC", "CASDA", "ALMA", "ESO"):
            self.assertIn(name, names)
        cadc = [service for service in database.services() if service["name"] == "CADC"][0]
        database.setServiceEnabled(cadc["id"], False)
        database.close()
        # opened again: the choice of the user stays
        self.assertTrue(database.open(folder))
        self.assertEqual(database.service(cadc["id"])["enabled"], 0)
        self.assertLess(database.addService("", "ftp://example.org/tap"), 0)
        added = database.addService("", "https://example.org/tap/")
        self.assertEqual(database.service(added)["url"], "https://example.org/tap")
        self.assertEqual(database.addService("", "https://example.org/tap"), added)
        # an archive of SlicerAstro can be removed too
        mast = [service for service in database.services() if service["name"] == "MAST"][0]
        self.assertTrue(database.removeService(mast["id"]))
        self.assertTrue(database.removeService(added))

        search = database.createSearch({"target": "NGC 4636", "radius": 0.1, "product_type": "cube"})
        self.assertGreater(search, 0)
        self.assertEqual(database.search(search)["status"], "running")
        database.setSearchPosition(search, 190.7, 2.69)
        self.assertAlmostEqual(database.search(search)["ra"], 190.7)

        data = database.dataDirectory()
        sizes = []
        for index in range(3):
            path = os.path.join(data, f"file{index}.fits")
            with open(path, "wb") as file:
                file.write(b"x" * 1000 * (index + 1))
            sizes.append(database.addFile({"path": path, "did": f"ivo://x?{index}"}))
        self.assertEqual(database.filesSize(), 6000)
        self.assertEqual(database.file(sizes[0])["path"], "data/file0.fits")
        # the oldest first, the kept file never: file1 goes, then the total is under the limit
        removed = database.trimFiles(4500, [os.path.join(data, "file0.fits")])
        self.assertEqual(removed, 1)
        self.assertTrue(os.path.exists(os.path.join(data, "file0.fits")))
        self.assertFalse(os.path.exists(os.path.join(data, "file1.fits")))
        self.assertTrue(os.path.exists(os.path.join(data, "file2.fits")))
        self.assertEqual(database.filesSize(), 4000)
        self.assertEqual(database.trimFiles(0, [os.path.join(data, "file0.fits")]), 1)
        self.assertEqual(database.filesSize(), 1000)
        self.assertTrue(database.removeSearch(search))
        self.assertEqual(database.searchCount(), 0)
        casda = [service for service in database.services() if service["name"] == "CASDA"][0]
        self.assertEqual(database.serviceAccount(casda["id"])["kind"], "casda")
        self.assertEqual(database.serviceAccount(cadc["id"]), {})
        database.close()

        # a database of version 1 (without accounts, tokens and keys of the
        # services) is migrated
        connection = sqlite3.connect(os.path.join(folder, "VO.sqlite"))
        connection.execute("ALTER TABLE services DROP COLUMN account")
        connection.execute("ALTER TABLE services DROP COLUMN key")
        connection.execute("ALTER TABLE products DROP COLUMN token")
        connection.execute("PRAGMA user_version = 1")
        connection.commit()
        connection.close()
        self.assertTrue(database.open(folder), database.lastError())
        self.assertEqual(database.serviceAccount(casda["id"])["kind"], "casda")
        self.assertEqual(database.service(cadc["id"])["enabled"], 0)
        database.close()
        connection = sqlite3.connect(os.path.join(folder, "VO.sqlite"))
        self.assertEqual(connection.execute("PRAGMA user_version").fetchone()[0], 3)
        self.assertIn("token", [row[1] for row in connection.execute("PRAGMA table_info(products)")])
        # the services of SlicerAstro found again by their address get their key
        self.assertEqual(connection.execute("SELECT key FROM services WHERE name = 'CASDA'").fetchone()[0], "CASDA")
        connection.close()

    def test_Jobs(self):
        """Jobs in the worker processes: done, failed, cancelled (the worker
        is killed and the next jobs run in a new one); downloads."""
        self.requirePackages()
        self.delayDisplay("Jobs")
        browser = self.openBrowser()
        jobs = browser.jobManager()
        ping = jobs.submitJob("ping", "ping", {})
        self.assertTrue(self.wait(jobs, 60, ping), jobs.workerLog())
        self.assertEqual(jobs.job(ping)["state"], "done", jobs.workerLog())
        # the waits of scripts (C++; nothing of the local archive)
        again = jobs.submitJob("ping", "ping", {})
        self.assertTrue(jobs.waitForJob(again, 60000))
        self.assertTrue(jobs.waitForIdle(60000))
        self.assertEqual(jobs.job(again)["result"]["pid"], jobs.job(ping)["result"]["pid"])
        unknown = jobs.submitJob("nothing", "unknown", {})
        self.assertTrue(self.wait(jobs, 30, unknown))
        self.assertEqual(jobs.job(unknown)["state"], "failed")

        database = browser.database()
        slow = database.addService("Slow", self.archive.url + "/slowtap")
        search = database.createSearch({"target": "x", "ra": 190.7, "dec": 2.69, "radius": 0.1})
        query = jobs.submitJob("query", "slow query", {"search": search, "service": slow, "timeout": 60})
        start = time.time()
        while jobs.job(query)["state"] != "running" and time.time() - start < 30:
            slicer.app.processEvents()
            time.sleep(0.02)
        jobs.cancel(query)
        self.assertEqual(jobs.job(query)["state"], "cancelled")
        after = jobs.submitJob("ping", "ping after cancel", {})
        self.assertTrue(self.wait(jobs, 60, after))
        self.assertEqual(jobs.job(after)["state"], "done")
        self.assertLess(time.time() - start, 20.)

        path = os.path.join(self.directory, "download", "cube.fits")
        download = jobs.downloadFile(self.archive.url + "/files/cube1.fits", path, "download")
        self.assertTrue(self.wait(jobs, 30, download))
        self.assertEqual(jobs.job(download)["state"], "done", jobs.job(download)["message"])
        self.assertEqual(os.path.getsize(path), len(self.archive.cube))
        missing = jobs.downloadFile(self.archive.url + "/files/none.txt", path + ".none", "missing")
        self.assertTrue(self.wait(jobs, 30, missing))
        self.assertEqual(jobs.job(missing)["state"], "failed")
        self.assertEqual(jobs.job(missing)["errorKind"], "not-found")
        # a file that cannot be written (its folder is a file): the error of
        # the file, not of the network
        blocked = jobs.downloadFile(self.archive.url + "/files/cube1.fits", os.path.join(path, "cube.fits"), "blocked")
        self.assertTrue(self.wait(jobs, 30, blocked))
        self.assertEqual(jobs.job(blocked)["state"], "failed", jobs.job(blocked)["message"])
        self.assertEqual(jobs.job(blocked)["errorKind"], "internal", jobs.job(blocked)["message"])
        self.assertIn("cannot be written", jobs.job(blocked)["message"])
        self.assertTrue(self.wait(jobs, 30))

    def test_Account(self):
        """An archive with accounts that stages its files (as CASDA): its
        products need the account, a wrong password is refused, the password
        stays out of the database, the files are prepared then downloaded
        (whole and cutout), sign out."""
        self.requirePackages()
        self.delayDisplay("Accounts")
        browser = self.openBrowser()
        browser.show()
        database = browser.database()
        jobs = browser.jobManager()
        database.setServiceEnabled(self.serviceId, False)
        casda = database.addService("FixtureCASDA", self.archive.url + "/casda/tap")
        database.setServiceAccount(casda, {"kind": "casda", "title": "Fixture account",
                                           "login": self.archive.url + "/casda/login",
                                           "signup": "https://example.org/signup"})
        search = browser.search("190.7077 2.6878", 10., "cube")
        self.assertTrue(self.wait(jobs, 60), jobs.workerLog())
        ids = browser.resultIds()
        self.assertEqual(len(ids), 1)
        result = ids[0]
        browser.selectResult(result)
        self.assertTrue(self.wait(jobs, 60))
        self.assertEqual(database.result(result)["products_status"], "failed")
        self.assertTrue(slicer.util.findChild(browser, "AstroVOAccountFrame").visible)
        self.assertTrue(slicer.util.findChild(browser, "AstroVOSignInButton").visible)
        self.assertFalse(slicer.util.findChild(browser, "AstroVODownloadButton").enabled)

        answers = []
        browser.connect("signedIn(int,bool,QString)", lambda service, ok, message: answers.append((ok, message)))
        # the sign in form in the account card (no dialog): a wrong password
        slicer.util.findChild(browser, "AstroVOSignInButton").click()
        form = slicer.util.findChild(browser, "AstroVOSignInForm")
        self.assertTrue(form.visible)
        self.assertFalse(slicer.util.findChild(browser, "AstroVOSignInButton").visible)
        slicer.util.findChild(form, "AstroVOSignInUser").text = "user"
        slicer.util.findChild(form, "AstroVOSignInPassword").text = "wrong"
        slicer.util.findChild(form, "AstroVOSignInRemember").checked = False
        slicer.util.findChild(form, "AstroVOSignInOk").click()
        self.assertTrue(self.wait(jobs, 30))
        self.assertFalse(answers[-1][0])
        self.assertEqual(browser.accountUser(casda), "")
        self.assertTrue(form.visible)
        self.assertEqual(slicer.util.findChild(form, "AstroVOSignInMessage").kind, "error")
        slicer.util.findChild(form, "AstroVOSignInCancel").click()
        self.assertFalse(form.visible)
        login = browser.signIn(casda, "user", "secret", False)
        self.assertTrue(self.wait(jobs, 60), jobs.workerLog())
        self.assertTrue(answers[-1][0], answers)
        self.assertEqual(browser.accountUser(casda), "user")
        self.assertNotIn("password", jobs.job(login)["parameters"])
        # the products with the account
        self.assertEqual(database.result(result)["products_status"], "done")
        self.assertFalse(slicer.util.findChild(browser, "AstroVOSignInButton").visible)
        self.assertTrue(slicer.util.findChild(browser, "AstroVODownloadButton").enabled)
        self.assertTrue(slicer.util.findChild(browser, "AstroVOCutoutFrame").visible)

        browser.downloadStaged(result, 0., 0., -1., -1., -1., True)
        self.assertTrue(self.wait(jobs, 60), jobs.workerLog())
        files = database.files(result)
        self.assertEqual(len(files), 1)
        self.assertEqual(os.path.basename(files[0]["absolute_path"]), "casda9.fits")
        browser.downloadStaged(result, 190.7, 2.69, 0.05, -1., -1., True)
        self.assertTrue(self.wait(jobs, 60), jobs.workerLog())
        files = database.files(result)
        self.assertEqual(len(files), 2)
        self.assertEqual(json.loads(files[0]["cutout"])["POS"], "CIRCLE 190.70000000 2.69000000 0.05000000")
        self.assertEqual(len(slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode")), 2)

        browser.signOut(casda)
        self.assertTrue(self.wait(jobs, 30))
        self.assertEqual(browser.accountUser(casda), "")
        self.assertTrue(slicer.util.findChild(browser, "AstroVOSignInButton").visible)
        # the password is not in the jobs of the database (read when the
        # browser has closed it: see test_Surveys)
        path = database.databasePath()
        browser.close()
        database.close()
        connection = sqlite3.connect(path)
        stored = connection.execute("SELECT parameters FROM jobs").fetchall()
        connection.close()
        self.assertTrue(stored)
        self.assertFalse([row for row in stored if "secret" in (row[0] or "")], stored)

    def test_SurveyWavelengths(self):
        """A cutout of an optical survey cube (no line): a vacuum wavelength
        axis in increasing order, read as wavelengths (not as HI velocities,
        as a frequency axis without a rest frequency would be); radio
        surveys keep their frequency axis."""
        self.requirePackages()
        self.delayDisplay("Survey cubes: wavelength axis of the optical cutouts")
        from astropy.io import fits
        from AstroVOLib import surveys
        hi, _, optical = surveyRecords("http://localhost")
        c = surveys.SPEED_OF_LIGHT
        # Halpha near the Antennae: 660.0 to 660.5 nm
        plan = surveys.planCutout(optical, 180.4708, -18.8676, 0.01, c / 660.5e-9, c / 660.0e-9)
        self.assertGreater(plan["channels"], 10)
        self.assertTrue(surveys.wavelengthAxis(plan, optical))
        header = surveys.cutoutHeader(plan, optical, "NGC 4038")
        self.assertEqual((header["CTYPE3"], header["CUNIT3"]), ("WAVE", "m"))
        self.assertNotIn("RESTFRQ", header)
        self.assertGreater(header["CDELT3"], 0.)
        frequencies = surveys.channelFrequencies(plan)
        for channel in range(plan["channels"]):
            # channel k: the wavelength of the frequency channel n - 1 - k
            expected = c / frequencies[plan["channels"] - 1 - channel]
            wavelength = header["CRVAL3"] + (channel + 1 - header["CRPIX3"]) * header["CDELT3"]
            self.assertLess(abs(wavelength - expected), 0.5 * header["CDELT3"])
        self.assertTrue(660.0e-9 - header["CDELT3"] < header["CRVAL3"] < 660.5e-9)
        cube = np.zeros((plan["channels"], plan["size"], plan["size"]), dtype=np.float32)
        cube += np.arange(plan["channels"], dtype=np.float32)[:, np.newaxis, np.newaxis]
        data = surveys.cutoutData(plan, optical, cube)
        self.assertEqual(data[0, 0, 0], plan["channels"] - 1)
        self.assertEqual(data[-1, 0, 0], 0)
        # radio: the frequency axis (HI with its rest frequency; CO without a
        # line: frequencies too)
        planHI = surveys.planCutout(hi, 190.7077, 2.6878, 0.5, 1.4198e9, 1.4204e9)
        self.assertFalse(surveys.wavelengthAxis(planHI, hi))
        self.assertEqual(surveys.cutoutHeader(planHI, hi)["CTYPE3"], "FREQ")
        radio = dict(optical, em_min=str(c / 231.e9), em_max=str(c / 229.e9))
        planRadio = surveys.planCutout(radio, 180.4708, -18.8676, 0.01, 229.30e9, 229.31e9)
        self.assertFalse(surveys.wavelengthAxis(planRadio, radio))
        self.assertIs(surveys.cutoutData(planRadio, radio, cube), cube)
        # read by SlicerAstro: wavelengths, no line assumed
        path = os.path.join(self.directory, "optical-cutout.fits")
        fits.PrimaryHDU(data, header).writeto(path, overwrite=True)
        volume = slicer.util.loadVolume(path)
        self.assertIsNotNone(volume)
        self.assertEqual(volume.GetAttribute("SlicerAstro.CTYPE3").strip(" '"), "WAVE")
        self.assertEqual(float(volume.GetAttribute("SlicerAstro.RESTFREQ")), 0.)
        slicer.mrmlScene.RemoveNode(volume)

    def test_Surveys(self):
        """Survey cubes of the CDS (HiPS3D): the surveys that have data in a
        search (coverage kept), a cutout made of their tiles (channels,
        frequencies), the picture; then in the browser to the scene."""
        self.requirePackages()
        self.delayDisplay("Survey cubes")
        from astropy.io import fits
        from AstroVOLib import surveys, worker
        path = os.path.join(self.directory, "worker", "VO.sqlite")
        os.makedirs(os.path.dirname(path))
        database = worker.createDatabase(path, [
            {"name": "Surveys", "url": self.archive.url + "/mocserver", "mode": "hips"}])
        low, high = worker.wavelengthsOfVelocities(500., 1500.)
        database.execute("INSERT INTO searches (created, target, ra, dec, radius, product_type, em_min, em_max, "
                         "status) VALUES ('now', 'NGC 4636', 190.7077, 2.6878, 0.2, 'cube', ?, ?, 'running')",
                         (low, high))
        database.commit()
        database.close()
        context = worker.Context(path, os.path.dirname(path))
        answer = worker.actionQuery(context, search=1, service=1)
        self.assertEqual(answer["rows"], 1)
        result = context.database.execute("SELECT * FROM results").fetchone()
        self.assertEqual(result["obs_id"], "Fixture/C/HI")
        self.assertEqual(result["obs_collection"], "Fixture HI survey")
        self.assertEqual(result["products_status"], "done")
        self.assertIsNone(result["separation"])
        product = context.database.execute("SELECT * FROM products WHERE result_id = ?", (result["id"],)).fetchone()
        self.assertEqual((product["semantics"], product["service_def"]), ("#cutout", "hips3d"))
        mocs = [route for route, parameters in self.archive.requests if route.endswith("/Moc.fits")]
        # the optical survey is outside the spectral range: its coverage is not read
        self.assertEqual(sorted(mocs), ["/hips3d/HI/Moc.fits", "/hips3d/South/Moc.fits"])
        self.assertEqual(len(os.listdir(os.path.join(os.path.dirname(path), "surveys"))), 2)
        worker.actionQuery(context, search=1, service=1)
        self.assertEqual(len([route for route, parameters in self.archive.requests if route.endswith("/Moc.fits")]), 2)

        # a cutout: the channels of the tiles, the frequencies of the channels
        cutoutPath = os.path.join(self.directory, "worker", "data", "HI-cutout.fits")
        bandLow, bandHigh = worker.wavelengthsOfVelocities(-50., 50.)
        answer = worker.actionSurveyCutout(context, result=result["id"], circle=[190.7077, 2.6878, 0.5],
                                           band=[bandLow, bandHigh], path=cutoutPath)
        self.assertEqual(answer["path"], cutoutPath)
        with fits.open(cutoutPath) as hdus:
            header, data = hdus[0].header, hdus[0].data
        first = surveys.frequencyHash(surveys.SPEED_OF_LIGHT / bandHigh, 24)
        last = surveys.frequencyHash(surveys.SPEED_OF_LIGHT / bandLow, 24)
        self.assertEqual(data.shape[0], last - first + 1)
        self.assertEqual(answer["channels"], data.shape[0])
        self.assertEqual(data.shape[1], data.shape[2])
        self.assertFalse(np.isnan(data).any())
        centre = data.shape[1] // 2
        np.testing.assert_array_equal(data[:, centre, centre], (first + np.arange(data.shape[0])) % 4096)
        self.assertEqual(header["CTYPE3"], "FREQ")
        self.assertEqual(header["CTYPE1"], "RA---TAN")
        self.assertAlmostEqual(header["RESTFRQ"], 1.42040575177e9, 0)
        for channel in (0, data.shape[0] - 1):
            expected = surveys.frequencyOfHash(first + channel + 0.5, 24)
            frequency = header["CRVAL3"] + (channel + 1 - header["CRPIX3"]) * header["CDELT3"]
            self.assertLess(abs(frequency - expected), 0.5 * header["CDELT3"])
        # outside the survey, too large
        with self.assertRaises(worker.WorkerError) as failure:
            worker.actionSurveyCutout(context, result=result["id"], band=[1.e-6, 2.e-6], path=cutoutPath)
        self.assertEqual(failure.exception.kind, "input")
        with self.assertRaises(worker.WorkerError) as failure:
            worker.actionSurveyCutout(context, result=result["id"], path=cutoutPath, maximumBytes=1.e6)
        self.assertEqual(failure.exception.kind, "input")
        # the picture: the peak of the channels of a tile
        answer = worker.actionThumbnail(context, result=result["id"])
        self.assertEqual(answer["kind"], "survey")
        with open(os.path.join(os.path.dirname(path), "thumbnails", answer["thumbnail"]), "rb") as file:
            self.assertTrue(file.read(8).startswith(b"\x89PNG"))

        # survey images (2D HiPS, e.g. DSS2): those covering the position, in
        # searches of images; a FITS image cut by hips2fits at the pixel of
        # the survey; the picture of the survey itself
        context.database.execute(
            "INSERT INTO searches (created, target, ra, dec, radius, product_type, status) "
            "VALUES ('now', 'NGC 4636', 190.7077, 2.6878, 0.2, 'image', 'running')")
        context.database.commit()
        self.assertEqual(worker.actionQuery(context, search=2, service=1)["rows"], 1)
        image = context.database.execute("SELECT * FROM results WHERE search_id = 2").fetchone()
        self.assertEqual((image["obs_id"], image["dataproduct_type"], image["access_format"]),
                         ("CDS/P/DSS2/red", "image", "application/x-hips"))
        self.assertAlmostEqual(image["s_resolution"], 2.236e-4 * 3600., 1)
        product = context.database.execute("SELECT * FROM products WHERE result_id = ?", (image["id"],)).fetchone()
        self.assertEqual((product["semantics"], product["service_def"]), ("#cutout", "hips2fits"))
        imagePath = os.path.join(self.directory, "worker", "data", "DSS2-cutout.fits")
        answer = worker.actionSurveyCutout(context, result=image["id"], circle=[190.7077, 2.6878, 0.1],
                                           path=imagePath)
        with fits.open(imagePath) as hdus:
            self.assertEqual(hdus[0].header["NAXIS"], 2)
            self.assertEqual(hdus[0].header["CTYPE1"], "RA---TAN")
        cut = [parameters for route, parameters in self.archive.requests
               if route == "/hips2fits" and parameters.get("format") == "fits"][-1]
        self.assertEqual(cut["hips"], "CDS/P/DSS2/red")
        self.assertEqual(int(cut["width"]), round(0.2 / 2.236e-4 + 0.5))
        self.assertEqual(answer["cutout"]["HIPS"], "CDS/P/DSS2/red")
        answer = worker.actionThumbnail(context, result=image["id"])
        self.assertEqual(answer["kind"], "sky")
        self.assertEqual([parameters for route, parameters in self.archive.requests
                          if route == "/hips2fits"][-1]["hips"], "CDS/P/DSS2/red")
        # (a search of cubes: no survey images)
        self.assertNotIn("RA", [parameters for route, parameters in self.archive.requests if route == "/mocserver"][0])
        context.database.close()

        # in the browser: a search, the cutout card, the cutout in the scene
        browser = self.openBrowser()
        browser.show()
        database = browser.database()
        jobs = browser.jobManager()
        database.setServiceEnabled(self.serviceId, False)
        # (not with sqlite3 here: the SQLite of Python and the one of Qt in one
        # process do not see each other's locks; closing a Python connection
        # would remove the WAL file the browser writes to)
        self.assertGreater(database.addService("Surveys", self.archive.url + "/mocserver", "", "hips"), 0)
        search = browser.search("190.7077 2.6878", 6., "cube")
        self.assertTrue(self.wait(jobs, 120), jobs.workerLog())
        # without a spectral range: the optical survey too (no data in its tiles)
        surveyIds = {database.result(identifier)["obs_id"]: identifier for identifier in browser.resultIds()}
        self.assertEqual(set(surveyIds), {"Fixture/C/HI", "Fixture/C/Optical"},
                         (database.searchServices(search), jobs.workerLog()))
        result = surveyIds["Fixture/C/HI"]
        browser.selectResult(result)
        self.assertTrue(self.wait(jobs, 60), jobs.workerLog())
        self.assertTrue(slicer.util.findChild(browser, "AstroVOCutoutFrame").visible)
        self.assertFalse(slicer.util.findChild(browser, "AstroVODownloadButton").enabled)
        # the rows ask their pictures as they are painted
        end = time.time() + 1.
        while time.time() < end:
            slicer.app.processEvents()
            time.sleep(0.02)
        self.assertTrue(self.wait(jobs, 60), jobs.workerLog())
        self.assertEqual(database.result(result)["thumbnail_kind"], "survey")
        browser.downloadSurveyCutout(result, 190.7077, 2.6878, 0.3, bandLow, bandHigh, True)
        self.assertTrue(self.wait(jobs, 120), jobs.workerLog())
        files = database.files(result)
        self.assertEqual(len(files), 1, jobs.workerLog())
        self.assertEqual(os.path.basename(files[0]["absolute_path"]), "HI-cutout.fits")
        self.assertIn("HIPS_ORDER", json.loads(files[0]["cutout"]))
        volumes = slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode")
        self.assertEqual(len(volumes), 1)
        self.assertEqual(volumes[0].GetAttribute("SlicerAstro.VO.DID"), "ivo://Fixture/C/HI")
        browser.close()

    def test_Packages(self):
        """An archive that delivers packages (ALMA): the files of a package
        listed one by one (its DataLink), the cube of the result first, the
        cutout service of each file; in the browser, the cutout of the cube."""
        self.requirePackages()
        self.delayDisplay("Packages")
        from AstroVOLib import worker
        path = os.path.join(self.directory, "worker", "VO.sqlite")
        os.makedirs(os.path.dirname(path))
        database = worker.createDatabase(path, [
            {"name": "ALMA", "url": self.archive.url + "/alma/tap", "geometry": "intersects"}])
        database.execute("INSERT INTO searches (created, target, ra, dec, radius, product_type, status) "
                         "VALUES ('now', 'NGC 4636', 190.7077, 2.6878, 0.1, 'cube', 'running')")
        database.commit()
        database.close()
        context = worker.Context(path, os.path.dirname(path))
        self.assertEqual(worker.actionQuery(context, search=1, service=1)["rows"], 1)
        result = context.database.execute("SELECT id FROM results").fetchone()[0]
        self.assertEqual(worker.actionDatalink(context, result=result)["products"], 5)
        products = context.database.execute(
            "SELECT id, semantics, description, access_url, service FROM products ORDER BY id").fetchall()
        target, *others = products
        # the cube of the source and of the spectral window of the result first
        self.assertTrue(target["access_url"].endswith("n4636_sci.spw16.cube.I.pbcor.fits"))
        self.assertIn("(in pkg_001_of_001.tar)", target["description"])
        self.assertEqual(json.loads(target["service"])["accessURL"],
                         self.archive.url + "/alma/soda?ID=member.uid___A001_X1_X2.n4636_sci.spw16.cube.I.pbcor.fits")
        # the package and its README stay; the DataLink of the package and the
        # rows of the cutout services do not
        names = [os.path.basename(row["access_url"]) for row in others]
        self.assertIn("pkg_001_of_001.tar", names)
        self.assertIn("README.txt", names)
        self.assertFalse([row for row in products if "datalink" in row["access_url"] or "/soda" in row["access_url"]])
        # a zip package: unpacked as the tar ones (only files, never out of its folder)
        import io
        import zipfile
        zipPath = os.path.join(os.path.dirname(path), "pkg.zip")
        with zipfile.ZipFile(zipPath, "w") as archive:
            archive.writestr("product/cube.fits", self.archive.cube)
            archive.writestr("README.txt", "notes")
            archive.writestr("../outside.fits", self.archive.cube)
        output = io.StringIO()
        protocol, worker.PROTOCOL = worker.PROTOCOL, output
        try:
            unpacked = worker.actionUnpack(context, path=zipPath)["files"]
        finally:
            worker.PROTOCOL = protocol
        # (the worker gives the real paths: on macOS the temporary folder
        # /var/folders is /private/var/folders)
        folder = os.path.realpath(os.path.dirname(path))
        self.assertEqual(sorted(os.path.relpath(os.path.realpath(file), folder) for file in unpacked),
                         [os.path.join("pkg_files", "README.txt"), os.path.join("pkg_files", "product", "cube.fits")])
        self.assertFalse(os.path.exists(os.path.join(os.path.dirname(path), "outside.fits")))
        answer = worker.actionCutout(context, product=target["id"], circle=[190.7, 2.69, 0.01], band=[0.0013, 0.00131])
        self.assertTrue(answer["url"].startswith(
            self.archive.url + "/alma/soda?ID=member.uid___A001_X1_X2.n4636_sci.spw16.cube.I.pbcor.fits&CIRCLE="))
        self.assertIn("BAND=", answer["url"])
        # a file without a cutout service: not the service of another file
        beam = [row for row in others if row["access_url"].endswith(".pb.fits.gz")][0]
        with self.assertRaises(worker.WorkerError) as failure:
            worker.actionCutout(context, product=beam["id"], circle=[190.7, 2.69, 0.01])
        self.assertEqual(failure.exception.kind, "not-found")
        context.database.close()

        browser = self.openBrowser()
        browser.show()
        database = browser.database()
        jobs = browser.jobManager()
        database.setServiceEnabled(self.serviceId, False)
        self.assertGreater(database.addService("ALMA", self.archive.url + "/alma/tap"), 0)
        browser.search("190.7077 2.6878", 6., "cube")
        self.assertTrue(self.wait(jobs, 120), jobs.workerLog())
        ids = browser.resultIds()
        self.assertEqual(len(ids), 1, jobs.workerLog())
        browser.selectResult(ids[0])
        self.assertTrue(self.wait(jobs, 60), jobs.workerLog())
        products = slicer.util.findChild(browser, "AstroVOProductsList")
        self.assertEqual(products.currentRow, 0)
        self.assertTrue(slicer.util.findChild(browser, "AstroVOCutoutFrame").visible)
        self.assertTrue(slicer.util.findChild(browser, "AstroVOCutoutRadiusField").enabled)
        first = database.products(ids[0])[0]
        browser.downloadCutout(first["id"], 190.7, 2.69, 0.01, 0.0013, 0.00131, True)
        self.assertTrue(self.wait(jobs, 60), jobs.workerLog())
        files = database.files(ids[0])
        self.assertEqual(len(files), 1, jobs.workerLog())
        self.assertEqual(os.path.basename(files[0]["absolute_path"]),
                         "member.uid___A001_X1_X2.n4636_sci.spw16.cube.I.pbcor-cutout.fits")
        volumes = slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode")
        self.assertEqual(len(volumes), 1)
        self.assertEqual(volumes[0].GetName(), "uid___A001_X1_X2.n4636_sci.spw16.cube.I.pbcor-cutout")
        # the package (tar): unpacked, its files retrieved, the cube of the
        # result imported (not the calibrator), nothing out of its folder
        package = [product for product in database.products(ids[0])
                   if (product["access_url"] or "").endswith("pkg_001_of_001.tar")][0]
        browser.downloadProduct(package["id"], True)
        self.assertTrue(self.wait(jobs, 60), jobs.workerLog())
        # the user chooses the files to import (a page): the cube of the
        # result ticked, not the calibrator
        packagePage = slicer.util.findChild(browser.window(), "AstroPackagePage")
        self.assertTrue(packagePage.isVisible())
        self.assertEqual(len(slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode")), 1)
        self.assertEqual([os.path.basename(path) for path in packagePage.chosenFiles()],
                         ["member.uid___A001_X1_X2.n4636_sci.spw16.cube.I.pbcor.fits"])
        self.assertIn("member.uid___A001_X1_X2.J1229p0203_bp.spw16.cube.I.pbcor.fits",
                      [os.path.basename(path) for path in packagePage.files()])
        packagePage.importChosen()
        self.assertFalse(packagePage.isVisible())
        names = [os.path.basename(file["absolute_path"]) for file in database.files(ids[0])]
        self.assertIn("pkg_001_of_001.tar", names)
        self.assertIn("member.uid___A001_X1_X2.J1229p0203_bp.spw16.cube.I.pbcor.fits", names)
        self.assertNotIn("outside.fits", names)
        self.assertFalse(os.path.exists(os.path.join(self.directory, "VO", "data", "ALMA", "outside.fits")))
        volumes = slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode")
        self.assertEqual(sorted(volume.GetName() for volume in volumes),
                         ["uid___A001_X1_X2.n4636_sci.spw16.cube.I.pbcor",
                          "uid___A001_X1_X2.n4636_sci.spw16.cube.I.pbcor-cutout"])
        browser.close()

    def test_Archives(self):
        """The archives: a service checked (an ObsCore query, a MocServer, an
        address that does not answer), changes kept in the settings (an INI
        file here: never the settings of the user) for every VO folder,
        reset, validation; the page of the browser: edit, save, test, remove
        (asked inline)."""
        self.requirePackages()
        self.delayDisplay("Archives")
        from AstroVOLib import worker
        # the worker: check
        path = os.path.join(self.directory, "worker", "VO.sqlite")
        os.makedirs(os.path.dirname(path))
        database = worker.createDatabase(path, [{"name": "Fixture", "url": self.archive.url + "/tap"},
                                                {"name": "Surveys", "url": self.archive.url + "/mocserver",
                                                 "mode": "hips"}])
        database.close()
        context = worker.Context(path, os.path.dirname(path))
        answer = worker.actionCheck(context, service=1)
        self.assertTrue(answer["ok"])
        self.assertIn("ObsCore table", answer["message"])
        row = context.database.execute("SELECT status, status_message, checked FROM services WHERE id = 1").fetchone()
        self.assertEqual(row["status"], "ok")
        self.assertIsNotNone(row["checked"])
        self.assertIn("3 survey cubes", worker.actionCheck(context, service=2)["message"])
        # values not saved yet: the status of the service stays
        with self.assertRaises(worker.WorkerError) as failure:
            worker.actionCheck(context, service=1, url=self.archive.url + "/nothing", timeout=10)
        self.assertEqual(context.database.execute("SELECT status FROM services WHERE id = 1").fetchone()[0], "ok")
        with self.assertRaises(worker.WorkerError):
            worker.actionCheck(context, url="ftp://example.org")
        context.database.close()

        # the database: changes in the settings, for every VO folder
        browser = slicer.modules.astrovo.browser()
        browser.jobManager().setMaximumWorkers(2)
        database = browser.database()
        settings = os.path.join(self.directory, "settings.ini")
        database.setSettingsFile(settings)
        try:
            self.assertTrue(browser.openDatabase(os.path.join(self.directory, "VO")), database.lastError())
            services = {service["name"]: service for service in database.services()}
            cadc = services["CADC"]["id"]
            self.assertFalse(database.isServiceChanged(cadc))
            self.assertTrue(database.updateService(cadc, {"title": "CADC (mirror)", "enabled": False}),
                            database.lastError())
            self.assertTrue(database.isServiceChanged(cadc))
            self.assertFalse(database.updateService(cadc, {"url": "not an address"}))
            self.assertFalse(database.updateService(cadc, {"mode": "soap"}))
            self.assertFalse(database.updateService(cadc, {"url": services["ALMA"]["url"]}))
            added = database.addService("Fixture", self.archive.url + "/tap")
            self.assertGreater(added, 0)
            self.assertTrue(database.updateService(added, {"note": "The local archive", "geometry": "contains"}))
            stored = json.loads(qt.QSettings(settings, qt.QSettings.IniFormat).value("SlicerAstro/VOServices"))
            self.assertEqual(stored["builtin"]["CADC"], {"title": "CADC (mirror)", "enabled": False})
            self.assertEqual([service["note"] for service in stored["added"]], ["The local archive"])
            # another VO folder: the same archives
            browser.openDatabase(os.path.join(self.directory, "VO2"))
            services = {service["name"]: service for service in database.services()}
            self.assertEqual(services["CADC"]["title"], "CADC (mirror)")
            self.assertEqual(services["CADC"]["enabled"], 0)
            self.assertEqual(services["Fixture"]["geometry"], "contains")
            cadc = services["CADC"]["id"]
            self.assertTrue(database.resetService(cadc), database.lastError())
            self.assertEqual(database.service(cadc)["title"], "Canadian Astronomy Data Centre")
            self.assertEqual(database.service(cadc)["enabled"], 1)
            self.assertFalse(database.isServiceChanged(cadc))
            stored = json.loads(qt.QSettings(settings, qt.QSettings.IniFormat).value("SlicerAstro/VOServices"))
            self.assertNotIn("CADC", stored["builtin"])
            self.assertFalse(database.resetService(services["Fixture"]["id"]))
            # an archive of SlicerAstro removed: not added again; Restore
            self.assertTrue(database.removeService(services["ALMA"]["id"]), database.lastError())
            browser.openDatabase(os.path.join(self.directory, "VO3"))
            self.assertNotIn("ALMA", [service["name"] for service in database.services()])
            self.assertTrue(database.restoreServices(), database.lastError())
            self.assertIn("ALMA", [service["name"] for service in database.services()])
            # an entry of an older list of SlicerAstro (an address that
            # changed) is removed when the folder opens
            path = database.databasePath()
            database.close()
            connection = sqlite3.connect(path)
            connection.execute("INSERT INTO services (name, title, url, enabled, builtin) "
                               "VALUES ('ASTRON', 'ASTRON VO', 'https://vo.astron.nl/tap', 0, 1)")
            connection.commit()
            connection.close()
            self.assertTrue(database.open(os.path.join(self.directory, "VO3")), database.lastError())
            self.assertEqual([service["name"] for service in database.services()].count("ASTRON"), 1)
            # an archive SlicerAstro switched off (ASTRON): off in a folder made
            # when it was on, the user not having chosen
            path = database.databasePath()
            database.close()
            connection = sqlite3.connect(path)
            connection.execute("UPDATE services SET enabled = 1 WHERE key = 'ASTRON'")
            connection.commit()
            connection.close()
            self.assertTrue(database.open(os.path.join(self.directory, "VO3")), database.lastError())
            self.assertEqual({service["name"]: service for service in database.services()}["ASTRON"]["enabled"], 0)
            browser.openDatabase(os.path.join(self.directory, "VO2"))
            services = {service["name"]: service for service in database.services()}

            # the page: edit, save, test, remove (asked inline)
            browser.show()
            browser.showArchives()
            page = browser.servicesPage()
            self.assertTrue(page.visible)
            fixture = services["Fixture"]["id"]
            page.selectService(fixture)
            self.assertEqual(page.currentService(), fixture)
            title = slicer.util.findChild(browser, "AstroVOServiceTitleEdit")
            title.text = "Local fixture archive"
            self.assertTrue(page.hasChanges())
            self.assertTrue(slicer.util.findChild(browser, "AstroVOServiceSaveButton").enabled)
            self.assertTrue(page.save())
            self.assertEqual(database.service(fixture)["title"], "Local fixture archive")
            self.assertFalse(page.hasChanges())
            # searched or not: the switch of the editor and the one of the row
            # save at once, each follows the other, the row keeps its place
            servicesList = slicer.util.findChild(browser, "AstroVOServicesList")
            enabledSwitch = slicer.util.findChild(browser, "AstroVOServiceEnabled")
            order = [service["id"] for service in database.services()]

            def rowOf(serviceId):
                return [row for row in range(servicesList.count)
                        if servicesList.item(row).data(qt.Qt.UserRole + 1) == serviceId][0]

            self.assertTrue(enabledSwitch.checked)
            enabledSwitch.click()
            self.assertEqual(database.service(fixture)["enabled"], 0)
            self.assertFalse(page.hasChanges())
            self.assertEqual([service["id"] for service in database.services()], order)
            stored = json.loads(qt.QSettings(settings, qt.QSettings.IniFormat).value("SlicerAstro/VOServices"))
            self.assertFalse([service for service in stored["added"] if service["name"] == "Fixture"][0]["enabled"])
            row = rowOf(fixture)
            rect = servicesList.visualItemRect(servicesList.item(row))
            point = qt.QPointF(rect.right() - 1 - 46 + 17, rect.top() + 2 + 8 + 9)
            for kind in (qt.QEvent.MouseButtonPress, qt.QEvent.MouseButtonRelease):
                globalPoint = qt.QPointF(servicesList.viewport().mapToGlobal(point.toPoint()))
                qt.QApplication.sendEvent(servicesList.viewport(), qt.QMouseEvent(
                    kind, point, point, globalPoint, qt.Qt.LeftButton,
                    qt.Qt.LeftButton if kind == qt.QEvent.MouseButtonPress else qt.Qt.NoButton, qt.Qt.NoModifier))
            slicer.app.processEvents()
            self.assertEqual(database.service(fixture)["enabled"], 1)
            self.assertTrue(enabledSwitch.checked)
            self.assertEqual(rowOf(fixture), row)
            self.assertEqual(page.currentService(), fixture)
            # (switched elsewhere, e.g. by a search on one archive: the editor
            # follows, nothing to save)
            database.setServiceEnabled(fixture, False)
            self.assertFalse(enabledSwitch.checked)
            self.assertFalse(page.hasChanges())
            title.text = "Being edited"
            database.setServiceEnabled(fixture, True)
            self.assertTrue(enabledSwitch.checked)
            self.assertEqual(title.text, "Being edited")
            title.text = "Local fixture archive"
            self.assertFalse(page.hasChanges())
            job = page.test()
            self.assertGreater(job, 0)
            self.assertTrue(self.wait(browser.jobManager(), 60, job), browser.jobManager().workerLog())
            slicer.app.processEvents()
            message = slicer.util.findChild(browser, "AstroVOServiceMessage")
            self.assertEqual(message.kind, "success", message.text)
            self.assertEqual(database.service(fixture)["status"], "ok")
            slicer.util.findChild(browser, "AstroVOServiceRemoveButton").click()
            self.assertEqual(message.kind, "warning")
            slicer.util.findChild(message, "yes").click()
            self.assertEqual(database.service(fixture), {})
            # a new service: an empty editor (not the fields of the archive shown)
            fields = [slicer.util.findChild(browser, name) for name in
                      ("AstroVOServiceName", "AstroVOServiceTitleEdit", "AstroVOServiceUrl")]
            page.selectService(database.services()[0]["id"])
            self.assertTrue(fields[0].text)
            page.addService()
            self.assertEqual(page.currentService(), 0)
            self.assertEqual([field.text for field in fields], ["", "", ""])
            self.assertEqual(slicer.util.findChild(browser, "AstroVOServiceNote").plainText, "")
            self.assertEqual(slicer.util.findChild(browser, "AstroVOServiceTitle").text, "New service")
            # (with changes not saved: discarded, then the empty editor)
            page.selectService(database.services()[0]["id"])
            fields[0].text = "Changed"
            page.addService()
            self.assertEqual(message.kind, "warning")
            slicer.util.findChild(message, "yes").click()
            self.assertEqual(page.currentService(), 0)
            self.assertEqual([field.text for field in fields], ["", "", ""])
            self.assertFalse(page.hasChanges())
            slicer.util.findChild(browser, "AstroVOServiceUrl").text = self.archive.url + "/tap"
            slicer.util.findChild(browser, "AstroVOServiceName").text = "Again"
            self.assertTrue(page.save())
            self.assertIn("Again", [service["name"] for service in database.services()])
            # a search shows the results again (on the local archive only)
            for service in database.services():
                database.setServiceEnabled(service["id"], service["name"] == "Again")
            browser.search("190.7077 2.6878", 1., "cube")
            self.assertFalse(page.visible)
            self.assertTrue(self.wait(browser.jobManager(), 60))
            browser.close()
        finally:
            database.setSettingsFile("")

    def test_Browser(self):
        """The sky browser from a search to the data in the scene: search on
        the local archive, products of a result, download (imported with its
        provenance), cutout."""
        self.requirePackages()
        self.delayDisplay("Sky browser")
        browser = self.openBrowser()
        browser.show()
        database = browser.database()
        jobs = browser.jobManager()
        # the DataLink service of the archive down at first
        self.archive.datalinkStatus = 503
        search = browser.search("190.7077 2.6878", 10., "cube")
        self.assertGreater(search, 0)
        self.assertTrue(self.wait(jobs, 120), jobs.workerLog())
        self.assertEqual(database.search(search)["status"], "done", database.searchServices(search))
        ids = browser.resultIds()
        self.assertEqual(len(ids), 3)
        dids = {database.result(identifier)["obs_publisher_did"]: identifier for identifier in ids}
        result = dids["ivo://fixture/hi?cube-1"]
        # the nearest first
        self.assertEqual(ids[0], result)

        # products not given: no data to download (said so), and try again
        browser.selectResult(result)
        self.assertTrue(self.wait(jobs, 60), jobs.workerLog())
        self.assertEqual(database.result(result)["products_status"], "failed")
        message = slicer.util.findChild(browser, "AstroVODetailsMessage")
        text = " ".join(label.text for label in message.findChildren("QLabel"))
        self.assertIn("No data to download: Fixture does not give the products", text)
        self.assertIn("HTTP 503", text)
        self.assertFalse(slicer.util.findChild(browser, "AstroVODownloadButton").enabled)
        retry = [button for button in message.findChildren("QPushButton") if button.text == "Try again"]
        self.assertEqual(len(retry), 1)
        self.archive.datalinkStatus = None
        retry[0].click()
        self.assertTrue(self.wait(jobs, 60), jobs.workerLog())
        self.assertEqual(database.result(result)["products_status"], "done")
        products = {product["semantics"]: product for product in database.products(result)}
        self.assertEqual(set(products), {"#this", "#thumbnail", "#cutout"})
        cutoutFrame = slicer.util.findChild(browser, "AstroVOCutoutFrame")
        self.assertTrue(cutoutFrame.visible)
        # the cutout service is the Cutout card (folded), not a product
        self.assertEqual(slicer.util.findChild(browser, "AstroVOProductsList").count, 2)
        self.assertFalse(slicer.util.findChild(browser, "AstroVOCutoutBody").visible)
        slicer.util.findChild(browser, "AstroVOCutoutToggle").click()
        self.assertTrue(slicer.util.findChild(browser, "AstroVOCutoutBody").visible)
        self.assertIn("cube1.fits", slicer.util.findChild(browser, "AstroVOCutoutNote").text)
        # the cutout is of the data: not shown for the thumbnail
        productsList = slicer.util.findChild(browser, "AstroVOProductsList")
        dataRow = productsList.currentRow
        thumbnailRow = [row for row in range(productsList.count)
                        if productsList.item(row).data(qt.Qt.UserRole) == products["#thumbnail"]["id"]][0]
        productsList.setCurrentRow(thumbnailRow)
        self.assertFalse(cutoutFrame.visible)
        productsList.setCurrentRow(dataRow)
        self.assertTrue(cutoutFrame.visible)
        # the chip of an archive hides and shows its results; their number a badge
        chip = slicer.util.findChild(browser, "AstroVOServiceChip_Fixture")
        self.assertTrue(chip.checkable)
        self.assertEqual(chip.property("astroBadge"), "3")
        self.assertEqual(chip.text, "Fixture")
        chip.click()
        self.assertEqual(len(browser.resultIds()), 0)
        slicer.util.findChild(browser, "AstroVOServiceChip_Fixture").click()
        self.assertEqual(len(browser.resultIds()), 3)

        # the tabs: one page each in the same place (results, activity,
        # archives, SAMP); the activity and SAMP are cards
        stack = slicer.util.findChild(browser, "AstroVOMainStack")
        for index, name in enumerate(("AstroVOResultsTab", "AstroVOJobsButton", "AstroVOServicesButton",
                                      "AstroVOSampButton")):
            slicer.util.findChild(browser, name).click()
            self.assertEqual(stack.currentIndex, index)
        # the selection slides under the tab chosen (then stays under it)
        tabs = slicer.util.findChild(browser, "AstroVOTabs")
        selection = slicer.util.findChild(tabs, "AstroSlidingSelection")
        sampTab = slicer.util.findChild(browser, "AstroVOSampButton")
        self.assertEqual(sampTab.property("astroSliding"), True)
        start = time.time()
        while selection.geometry != sampTab.geometry and time.time() - start < 5:
            slicer.app.processEvents()
        self.assertEqual(selection.geometry, sampTab.geometry)
        self.assertEqual(slicer.util.findChild(browser, "AstroVOJobsPanel").property("astroRole"), "card")
        self.assertEqual(slicer.util.findChild(browser, "AstroVOSampCard").property("astroRole"), "card")
        # (an archive searched or not from the switch of its row)
        servicesList = slicer.util.findChild(browser, "AstroVOServicesList")
        self.assertGreater(servicesList.count, 0)
        browser.showArchives(False)
        self.assertEqual(stack.currentIndex, 0)
        # the searches in a panel under the title (no popup), opened and
        # closed by the History button, closed when a search is chosen
        historyButton = slicer.util.findChild(browser, "AstroVOHistoryButton")
        historyPanel = slicer.util.findChild(browser, "AstroVOHistoryExpander")
        self.assertIsNone(historyButton.menu())
        self.assertTrue(historyPanel.isHidden())
        historyButton.click()
        self.assertFalse(historyPanel.isHidden())
        searchesView = slicer.util.findChild(browser, "AstroVOSearchesView")
        self.assertEqual(searchesView.model().rowCount(), 1)
        # (a click on the row: its signal)
        searchesView.clicked(searchesView.model().index(0, 0))
        self.assertFalse(historyButton.checked)
        start = time.time()
        while not historyPanel.isHidden() and time.time() - start < 5:
            slicer.app.processEvents()
        self.assertTrue(historyPanel.isHidden())
        # SAMP messages: newest first, the empty note hidden
        sampPanel = slicer.util.findChild(browser, "AstroVOSampPanel")
        sampPanel.addActivity("TOPCAT sent a table", "received")
        activity = slicer.util.findChild(sampPanel, "AstroVOSampActivityList")
        self.assertEqual(activity.item(0).text(), "TOPCAT sent a table")
        self.assertTrue(slicer.util.findChild(sampPanel, "AstroVOSampActivityEmpty").isHidden())
        # the card of the data: its own download button (then its progress)
        actionRole = qt.Qt.UserRole + 12
        productsList.setCurrentRow(dataRow)
        self.assertEqual(productsList.item(dataRow).data(actionRole), "download")

        browser.downloadProduct(products["#this"]["id"], True)
        self.assertTrue(self.wait(jobs, 60), jobs.workerLog())
        files = database.files(result)
        self.assertEqual(len(files), 1)
        self.assertTrue(os.path.exists(files[0]["absolute_path"]))
        volumes = slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode")
        self.assertEqual(len(volumes), 1)
        volume = volumes[0]
        self.assertEqual(volume.GetAttribute("SlicerAstro.VO.DID"), "ivo://fixture/hi?cube-1")
        self.assertEqual(volume.GetAttribute("SlicerAstro.VO.Service"), "Fixture")
        self.assertEqual(volume.GetImageData().GetDimensions(), (10, 12, 8))

        from AstroVOLib import worker
        low, high = worker.wavelengthsOfVelocities(1000., 2000.)
        productsList = slicer.util.findChild(browser, "AstroVOProductsList")
        rows = productsList.count
        browser.downloadCutout(products["#this"]["id"], 190.7, 2.69, 0.05, low, high, True)
        # its row at once, with a bar and a cancel button, until retrieved
        pendingRole = qt.Qt.UserRole + 13
        self.assertEqual(productsList.count, rows + 1)
        pending = productsList.item(productsList.count - 1)
        self.assertEqual(pending.text(), "Cutout")
        self.assertGreater(pending.data(pendingRole), 0)
        self.assertEqual(pending.data(qt.Qt.UserRole + 10), 0)
        self.assertEqual(pending.data(qt.Qt.UserRole + 12), "cancel")
        self.assertTrue(self.wait(jobs, 60), jobs.workerLog())
        files = database.files(result)
        self.assertEqual(len(files), 2)
        # then the retrieved cutout (a green check), the pending row gone
        self.assertEqual(productsList.count, rows + 1)
        self.assertFalse([row for row in range(productsList.count) if productsList.item(row).data(pendingRole)])
        self.assertTrue([row for row in range(productsList.count) if productsList.item(row).text() == "Cutout" and
                         productsList.item(row).data(qt.Qt.UserRole + 9) == files[0]["id"]])
        cutout = files[0]
        # named after the data (not the name of the archive, cube1_cutout.fits)
        self.assertEqual(os.path.basename(cutout["absolute_path"]), "cube1-cutout.fits")
        self.assertEqual(json.loads(cutout["cutout"])["CIRCLE"], "190.70000000 2.69000000 0.05000000")
        soda = [parameters for route, parameters in self.archive.requests if route == "/soda"]
        self.assertEqual(soda[-1]["ID"], "cube-1")
        self.assertIn("BAND", soda[-1])
        # a job double clicked in Activity: the results, with its result and
        # the file it retrieved chosen
        productsList.setCurrentRow(0)
        slicer.util.findChild(browser, "AstroVOJobsButton").click()
        mainStack = slicer.util.findChild(browser, "AstroVOMainStack")
        self.assertEqual(mainStack.currentIndex, 1)
        jobsView = slicer.util.findChild(browser, "AstroVOJobsView")
        jobsModel = jobsView.model()
        cutoutJobs = [jobsModel.index(row, 0) for row in range(jobsModel.rowCount())
                      if "Download the cutout" in str(jobsModel.index(row, 0).data())]
        self.assertTrue(cutoutJobs)
        jobsView.doubleClicked(cutoutJobs[-1])
        self.assertEqual(mainStack.currentIndex, 0)
        self.assertEqual(browser.currentResult(), result)
        self.assertEqual(productsList.currentItem().data(qt.Qt.UserRole + 9), cutout["id"])
        self.assertEqual(len(slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode")), 2)

        # a picture of the archive: an AstroVolume (its 2D FITS image, the
        # luminance of its colour), shown
        browser.downloadProduct(products["#thumbnail"]["id"], True)
        self.assertTrue(self.wait(jobs, 60), jobs.workerLog())
        thumbnail = slicer.util.getNode("thumb")
        self.assertTrue(thumbnail.IsA("vtkMRMLAstroVolumeNode"))
        self.assertEqual(thumbnail.GetImageData().GetDimensions(), (32, 24, 1))
        self.assertAlmostEqual(thumbnail.GetImageData().GetScalarComponentAsDouble(5, 5, 0, 0),
                               0.2126 * 51. + 0.7152 * 102. + 0.0722 * 170., places=2)
        self.assertEqual(thumbnail.GetAttribute("SlicerAstro.VO.Service"), "Fixture")
        self.assertEqual(slicer.app.applicationLogic().GetSelectionNode().GetActiveVolumeID(), thumbnail.GetID())
        self.assertEqual(len(slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode")), 3)

        # the retrieved files are rows of the products: the data with a green
        # check (the bar imports it), the cutout a row of its own; a product
        # not retrieved: Download
        fileRole = qt.Qt.UserRole + 9
        productsList = slicer.util.findChild(browser, "AstroVOProductsList")
        rows = {productsList.item(row).data(qt.Qt.UserRole): row for row in range(productsList.count)}
        dataRow = rows[products["#this"]["id"]]
        self.assertGreater(productsList.item(dataRow).data(fileRole), 0)
        # (retrieved: no download button on its card)
        self.assertFalse(productsList.item(dataRow).data(qt.Qt.UserRole + 12))
        productsList.setCurrentRow(dataRow)
        self.assertTrue(slicer.util.findChild(browser, "AstroVOImportButton").visible)
        self.assertTrue(slicer.util.findChild(browser, "AstroVORemoveFileButton").visible)
        self.assertFalse(slicer.util.findChild(browser, "AstroVODownloadButton").visible)
        self.assertEqual([productsList.item(row).text() for row in range(productsList.count)
                          if productsList.item(row).data(qt.Qt.UserRole) == -1], ["Cutout"])
        # (the subtitle: the name of the file, not "download ...")
        self.assertNotIn("download", productsList.item(dataRow).data(qt.Qt.UserRole + 2).lower())

        # a job chosen in the list: its result chosen (list and cards)
        other = [identifier for identifier in browser.resultIds() if identifier != result][0]
        browser.selectResult(other)
        self.assertEqual(browser.currentResult(), other)
        jobsView = slicer.util.findChild(browser, "AstroVOJobsView")
        model = jobsView.model()
        downloads = [row for row in range(model.rowCount())
                     if browser.resultOfJob(model.index(row, 0).data(qt.Qt.UserRole + 1)) == result]
        self.assertTrue(downloads)
        jobsView.setCurrentIndex(model.index(downloads[-1], 0))
        self.assertEqual(browser.currentResult(), result)
        cards = slicer.util.findChild(browser, "AstroVOResultsCards")
        self.assertEqual(cards.selectionModel().currentIndex.row(), list(browser.resultIds()).index(result))

        # a search with nothing found; the history
        empty = browser.search("190.7077 2.6878", 10., "image")
        self.assertTrue(self.wait(jobs, 60))
        self.assertEqual(database.search(empty)["status"], "done")
        self.assertEqual(len(browser.resultIds()), 0)
        browser.showSearch(search)
        self.assertEqual(len(browser.resultIds()), 3)
        browser.setResultsView("cards")
        self.assertEqual(browser.resultsView(), "cards")
        browser.setResultsView("table")
        self.assertEqual(browser.resultsView(), "list")

        # many results: the model pages through them (its query stays open)
        # while the workers write the pictures; the browser still writes
        many = browser.search("190.7077 2.6878", 10., "spectrum")
        self.assertTrue(self.wait(jobs, 60))
        self.assertEqual(database.resultCount(many), 300)
        # the list refreshes, then its rows ask their pictures
        end = time.time() + 2.
        while time.time() < end:
            slicer.app.processEvents()
            time.sleep(0.02)
        self.assertTrue(self.wait(jobs, 120), jobs.workerLog())
        self.assertGreater(len(os.listdir(database.thumbnailsDirectory())), 3)
        after = browser.search("190.7077 2.6878", 10., "cube")
        self.assertGreater(after, 0, database.lastError())
        self.assertTrue(self.wait(jobs, 60))
        self.assertEqual(database.search(after)["status"], "done")
        self.assertEqual(slicer.util.findChild(browser, "AstroVOSearchMessage").text, "")
        # the history shows the searches as they are now (no stale snapshot)
        end = time.time() + 1.
        while time.time() < end:
            slicer.app.processEvents()
            time.sleep(0.02)
        history = slicer.util.findChild(browser, "AstroVOSearchesView").model()
        subtitles = [history.index(row, 0).data(qt.Qt.UserRole + 2) for row in range(history.rowCount())]
        self.assertEqual(len(subtitles), 4)
        self.assertFalse([subtitle for subtitle in subtitles if "searching" in subtitle], subtitles)
        self.assertIn("300 results", subtitles[1])
        # the menu of a search (right-click) also from the button of its row
        searchesView = slicer.util.findChild(browser, "AstroVOSearchesView")
        rowButton = slicer.util.findChild(searchesView, "AstroRowMenuButton")
        rowButton.showOnRow(history.index(1, 0))
        self.assertFalse(rowButton.isHidden())
        menus = []

        def closeMenu():
            menu = qt.QApplication.activePopupWidget()
            menus.append([action.text for action in menu.actions()] if menu else [])
            if menu:
                menu.close()

        qt.QTimer.singleShot(100, closeMenu)
        rowButton.openMenu()
        self.assertEqual(len(menus), 1)
        self.assertTrue([text for text in menus[0] if text], menus)
        browser.close()

    def test_Samp(self):
        """SAMP through the hub of SlicerAstro (its own lock file) with another
        application: a cube, a table of sources (one without a position, one
        on the other side of the sky), a position and a selection received; the cube, a point list, a selection and a position sent;
        the hub stopped at the end."""
        self.requirePackages()
        import subprocess

        from AstroVOLib import samp as sampLib

        lockFile = os.path.join(self.directory, "samp-hub")
        sampClient = slicer.modules.astrovo.samp()
        sampClient.setHubLockFile(lockFile)
        sampClient.setDirectory(os.path.join(self.directory, "SAMP"))
        self.assertEqual(sampClient.state(), "disconnected")
        self.assertFalse(sampClient.autoConnect())

        def until(condition, timeout=30.):
            start = time.time()
            while time.time() - start < timeout:
                slicer.app.processEvents()
                if condition():
                    return True
                time.sleep(0.02)
            return False

        # SlicerAstro starts the hub
        sampClient.connectToHub(True)
        self.assertTrue(until(lambda: sampClient.state() == "connected"), sampClient.lastError() + "\n" +
                        sampClient.processLog())
        self.assertTrue(sampClient.ownsHub())
        self.assertTrue(os.path.isfile(lockFile))

        # another application joins
        receivedPath = os.path.join(self.directory, "peer-received.jsonl")
        peerScript = os.path.join(self.directory, "peer.py")
        with open(peerScript, "w") as script:
            script.write(SAMP_PEER)
        environment = dict(os.environ, SAMP_HUB="std-lockurl:" + sampLib.fileUrl(lockFile))
        peerErrors = open(os.path.join(self.directory, "peer-errors.txt"), "w")
        peer = subprocess.Popen([shutil.which("PythonSlicer") or "PythonSlicer", peerScript, receivedPath],
                                stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=peerErrors, text=True,
                                env=environment)

        def peerSends(mtype, params, call=None):
            request = {"mtype": mtype, "params": params}
            if call:
                request["call"] = call
            peer.stdin.write(json.dumps(request) + "\n")
            peer.stdin.flush()

        def peerReceived():
            if not os.path.exists(receivedPath):
                return []
            with open(receivedPath) as lines:
                return [json.loads(line) for line in lines if line.strip()]

        def state(step):
            """The step that failed and what each side did."""
            peerErrors.flush()
            with open(peerErrors.name) as errors:
                errorText = errors.read()[-3000:]
            return (f"{step}\nSlicerAstro: {sampClient.state()} {sampClient.lastError()}\n"
                    f"peer received: {peerReceived()}\npeer exit code: {peer.poll()}\npeer errors: {errorText}\n"
                    f"activity: {sampClient.activity()}\nhub log: {sampClient.processLog()}")

        try:
            ready = peer.stdout.readline()
            self.assertTrue(ready.startswith("ready"), state("the peer is ready: " + ready))
            self.assertTrue(until(lambda: [c for c in sampClient.clients() if c["name"] == "Peer"]),
                            state("the peer is a client"))
            peerInfo = [c for c in sampClient.clients() if c["name"] == "Peer"][0]
            self.assertIn("image.load.fits", peerInfo["accepts"])
            self.assertIn("table.load.votable", peerInfo["accepts"])
            self.assertEqual(len(sampClient.clientsAccepting("coord.pointAt.sky")), 1)

            # a cube (call: the peer is told it was loaded)
            cubePath = os.path.join(self.directory, "cube.fits")
            peerSends("image.load.fits", {"url": sampLib.fileUrl(cubePath), "name": "Peer cube"}, call="cube")
            self.assertTrue(until(lambda: len(slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode")) == 1),
                            state("the cube of the peer is loaded"))
            volume = slicer.util.getNodesByClass("vtkMRMLAstroVolumeNode")[0]
            self.assertEqual(volume.GetName(), "Peer cube")
            self.assertEqual(volume.GetAttribute("SlicerAstro.SAMP.SenderName"), "Peer")
            self.assertTrue(until(lambda: {"response": "cube", "status": "samp.ok"} in peerReceived()),
                            state("the peer is told that the cube is loaded"))

            # a table of sources (sexagesimal positions, one without): placed on the cube
            sources = os.path.join(self.directory, "sources.vot")
            with open(sources, "wb") as table:
                table.write(votable([("name", "char"), ("RAJ2000", "char"), ("DEJ2000", "char")],
                                    [("A", "12 42 49.85", "+02 41 16.1"), ("B", "", ""),
                                     ("C", "12 42 49.80", "+02 41 20.0"),
                                     # on the other side of the sky (no pixel in the projection)
                                     ("D", "00 42 49.80", "-02 41 20.0")]))
            peerSends("table.load.votable", {"url": sampLib.fileUrl(sources), "table-id": "peer-1",
                                             "name": "sources"}, call="table")
            self.assertTrue(until(lambda: {"response": "table", "status": "samp.ok"} in peerReceived()),
                            state("the peer is told that the table is loaded"))
            tables = [node for node in slicer.util.getNodesByClass("vtkMRMLTableNode")
                      if node.GetAttribute("SlicerAstro.SAMP.TableId") == "peer-1"]
            self.assertEqual(len(tables), 1)
            table = tables[0]
            self.assertEqual(table.GetAttribute("SlicerAstro.SAMP.Rows"), "0,2")
            self.assertTrue([entry for entry in sampClient.activity() if "1 not on its sky" in entry["text"]],
                            str(sampClient.activity()))
            points = slicer.mrmlScene.GetNodeByID(table.GetAttribute("SlicerAstro.SoFiASources"))
            self.assertEqual(points.GetNumberOfControlPoints(), 2)
            self.assertEqual(points.GetNthControlPointLabel(1), "C")
            # the source A at its sky position: the reference pixel (4, 5)
            ijk = [0., 0., 0., 1.]
            rasToIJK = vtk.vtkMatrix4x4()
            volume.GetRASToIJKMatrix(rasToIJK)
            position = list(points.GetNthControlPointPositionWorld(0)) + [1.]
            ijk = rasToIJK.MultiplyPoint(position)
            self.assertAlmostEqual(ijk[0], 4., delta=0.3)
            self.assertAlmostEqual(ijk[1], 5., delta=0.3)

            # the peer highlights its row 2: the point of the source C
            peerSends("table.highlight.row", {"table-id": "peer-1", "url": sampLib.fileUrl(sources), "row": "2"})
            self.assertTrue(until(lambda: points.GetNthControlPointSelected(1) and
                                  not points.GetNthControlPointSelected(0)), state("the row highlighted by the peer"))

            # a position: the crosshair goes there
            crosshair = slicer.mrmlScene.GetFirstNodeByClass("vtkMRMLCrosshairNode")
            peerSends("coord.pointAt.sky", {"ra": "190.7077", "dec": "2.6878"})

            def crosshairAtReference():
                ras = list(crosshair.GetCrosshairRAS()) + [1.]
                ijk = rasToIJK.MultiplyPoint(ras)
                return abs(ijk[0] - 4.) < 0.3 and abs(ijk[1] - 5.) < 0.3

            self.assertTrue(until(crosshairAtReference), state("the crosshair at the position of the peer"))

            # SlicerAstro sends the cube: its file (unchanged)
            request = sampClient.sendVolume(volume, "")
            self.assertGreater(request, 0, sampClient.lastError())
            self.assertTrue(until(lambda: [m for m in peerReceived() if m.get("mtype") == "image.load.fits"]),
                            state("the peer receives the cube"))
            message = [m for m in peerReceived() if m.get("mtype") == "image.load.fits"][0]
            # (compared as paths: Qt gives / on Windows, os.path.join \\)
            self.assertEqual(os.path.normcase(os.path.normpath(sampLib.localPath(message["params"]["url"]))),
                             os.path.normcase(os.path.normpath(cubePath)))
            self.assertTrue(until(lambda: sampClient.request(request).get("state") == "done"),
                            state("the cube request is done: " + str(sampClient.request(request))))

            # a point list: its sky positions as a VOTable
            pointList = slicer.mrmlScene.AddNewNodeByClass("vtkMRMLMarkupsFiducialNode", "Marks")
            ijkToRAS = vtk.vtkMatrix4x4()
            volume.GetIJKToRASMatrix(ijkToRAS)
            pointList.AddControlPoint(ijkToRAS.MultiplyPoint([4., 5., 2., 1.])[:3], "centre")
            pointList.AddControlPoint(ijkToRAS.MultiplyPoint([6., 5., 2., 1.])[:3], "east")
            self.assertGreater(sampClient.sendPoints(pointList, peerInfo["id"]), 0, sampClient.lastError())
            # a point selected while its table is being sent: its row is
            # highlighted in the peer once the table is there
            pointList.SetNthControlPointSelected(0, False)
            self.assertTrue(until(lambda: [m for m in peerReceived() if m.get("mtype") == "table.load.votable"]),
                            state("the peer receives the point list"))
            message = [m for m in peerReceived() if m.get("mtype") == "table.load.votable"][0]
            self.assertEqual(message["params"]["table-id"], "slicerastro:" + pointList.GetID())
            sent = sampLib.readTable(sampLib.localPath(message["params"]["url"]), "table.load.votable")
            self.assertEqual(list(sent["label"]), ["centre", "east"])
            # (the cube is FK5 J2000: ICRS within a few milliarcseconds)
            self.assertAlmostEqual(sent["ra"][0], 190.7077, delta=1e-5)
            self.assertAlmostEqual(sent["dec"][0], 2.6878, delta=1e-5)
            self.assertLess(sent["ra"][1], sent["ra"][0])
            self.assertIn("v_rad", sent.colnames)
            self.assertAlmostEqual(sent["v_rad"][0], 11., delta=0.01)

            # (selecting a point in SlicerAstro highlights its row in the peer)
            self.assertTrue(until(lambda: [m for m in peerReceived() if m.get("mtype") == "table.highlight.row"]),
                            state("the peer receives the selected point"))
            message = [m for m in peerReceived() if m.get("mtype") == "table.highlight.row"][0]
            self.assertEqual(message["params"]["row"], "1")
            self.assertEqual(message["params"]["table-id"], "slicerastro:" + pointList.GetID())

            # the selection of the sources of the peer goes back to it (rows of its
            # table; C, highlighted by the peer, is not sent back)
            vtkRows = vtk.vtkIntArray()
            vtkRows.InsertNextValue(0)
            slicer.vtkSlicerAstroVolumeLogic.SetSelectedSources(table, vtkRows)
            self.assertTrue(until(lambda: [m for m in peerReceived() if m.get("mtype") == "table.highlight.row" and
                                           m["params"]["table-id"] == "peer-1"]),
                            state("the peer receives the selected source"))
            message = [m for m in peerReceived() if m.get("mtype") == "table.highlight.row" and
                       m["params"]["table-id"] == "peer-1"][0]
            self.assertEqual(message["params"]["row"], "0")

            # a position for the other applications
            self.assertGreater(sampClient.pointAt(190.7, 2.69), 0)
            self.assertTrue(until(lambda: [m for m in peerReceived() if m.get("mtype") == "coord.pointAt.sky"]),
                            state("the peer receives the position"))

            # the panel follows
            panel = slicer.qSlicerAstroVOSampPanel()
            self.assertIn("Peer", [label.text for label in slicer.util.findChildren(panel, className="QLabel")])
            panel.setNodeToSend(volume.GetID())
            self.assertGreater(panel.send(), 0)
            panel.delete()
        finally:
            # SlicerAstro disconnects: its hub stops (the peer is told), the lock file goes
            sampClient.disconnectFromHub()
            self.assertEqual(sampClient.state(), "disconnected")
            self.assertFalse(os.path.exists(lockFile))
            try:
                peer.stdin.write(json.dumps({"quit": True}) + "\n")
                peer.stdin.flush()
                peer.wait(10)
            except Exception:
                peer.kill()
            peerErrors.close()
        self.assertTrue([m for m in peerReceived() if m.get("mtype") == "samp.hub.event.shutdown"],
                        str(peerReceived()))

    def test_Registry(self):
        """The archives of the IVOA registry in the archives page (in place of
        the editor): the radio ones first, by keywords, one entry per archive
        (its HTTPS address), the archives of the list marked, an archive
        added to the list."""
        self.requirePackages()
        os.environ["SLICERASTRO_VO_REGISTRY_URL"] = self.archive.url + "/registry"
        try:
            browser = self.openBrowser()
            browser.jobManager().restartWorkers()
            browser.showArchives(True)
            page = browser.servicesPage()
            jobs = browser.jobManager()
            page.showRegistry(True)
            self.assertTrue(page.isRegistryShown())
            self.assertTrue(self.wait(jobs, 60))
            queries = [parameters.get("QUERY", "") for path, parameters in self.archive.requests
                       if path == "/registry/sync"]
            self.assertEqual(len(queries), 1)
            self.assertIn("ivo://ivoa.net/std/obscore%", queries[0])
            self.assertIn("ivo_hashlist_has(r.waveband, 'radio')", queries[0])
            results = page.registryResults()
            self.assertEqual([entry["url"] for entry in results],
                             ["https://evn.example/tap", self.archive.url + "/tap"])
            self.assertEqual([entry["known"] for entry in results], [False, True])
            self.assertEqual(list(results[0]["wavebands"]), ["radio"])
            listWidget = slicer.util.findChild(page, "AstroVORegistryList")
            self.assertEqual(listWidget.count, 2)

            # keywords
            page.findInRegistry("EVN VLBI", "")
            self.assertTrue(self.wait(jobs, 60))
            queries = [parameters.get("QUERY", "") for path, parameters in self.archive.requests
                       if path == "/registry/sync"]
            self.assertIn("ivo_hasword(r.res_title, 'EVN')", queries[-1])
            self.assertIn("ivo_hasword(r.res_description, 'VLBI')", queries[-1])
            self.assertNotIn("waveband", queries[-1].split("WHERE")[1])

            # added to the archives (searched), the registry still shown
            database = browser.database()
            count = len(database.services())
            identifier = page.addFromRegistry(0)
            self.assertGreater(identifier, 0)
            self.assertEqual(len(database.services()), count + 1)
            service = database.service(identifier)
            self.assertEqual(service["url"], "https://evn.example/tap")
            self.assertEqual(service["name"], "EVN TAP")
            self.assertEqual(service["title"], "Fixture EVN archive")
            self.assertTrue(service["enabled"])
            self.assertIn("VLBI data of the EVN.", service["note"])
            self.assertTrue(page.registryResults()[0]["known"])
            self.assertTrue(page.isRegistryShown())
            # Close: the editor of the archive added
            page.showRegistry(False)
            self.assertFalse(page.isRegistryShown())
            self.assertEqual(page.currentService(), identifier)
            browser.close()
        finally:
            del os.environ["SLICERASTRO_VO_REGISTRY_URL"]

    def test_Network(self):
        """The archives of SlicerAstro and the services of the sky search on
        the network (only with SLICERASTRO_VO_NETWORK_TESTS=1): as the weekly
        workflow vo-services.yml, in the Python of Slicer."""
        if os.environ.get("SLICERASTRO_VO_NETWORK_TESTS") != "1":
            self.skipTest("network tests: SLICERASTRO_VO_NETWORK_TESTS=1")
        from AstroVOLib import network
        # (the archives of SlicerAstro: a resource of the AstroVO library)
        slicer.modules.astrovo.browser()
        resource = qt.QFile(":/AstroVO/services.json")
        self.assertTrue(resource.open(qt.QIODevice.ReadOnly))
        services = json.loads(qt.QTextStream(resource).readAll())
        resource.close()
        # (the real services: not the local server of setUp)
        hips2fits = os.environ.pop("SLICERASTRO_VO_HIPS2FITS_URL", None)
        try:
            results = network.run(services, includeAll=False, timeout=180)
        finally:
            if hips2fits:
                os.environ["SLICERASTRO_VO_HIPS2FITS_URL"] = hips2fits
        failed = [entry for entry in results if entry["required"] and not entry["ok"]]
        self.assertEqual(failed, [], network.markdown(results))

