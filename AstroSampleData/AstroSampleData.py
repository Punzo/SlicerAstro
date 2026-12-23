import os

import slicer
from slicer.ScriptedLoadableModule import (
    ScriptedLoadableModule,
    ScriptedLoadableModuleLogic,
    ScriptedLoadableModuleTest,
)

#
# AstroSampleData
#
# Registers the SlicerAstro sample data sets in the core "Sample Data" module
# (category "Astronomy"). Data are hosted as GitHub release assets and
# verified with their SHA256 checksum.
#

SAMPLE_DATA_CATEGORY = "Astronomy"

SAMPLE_DATA_BASE_URL = "https://github.com/Punzo/SlicerAstro/releases/download/SampleData-v2/"

# (sample name, thumbnail, files); files: (file name, node name, file type,
# SHA256 checksum or None if not hosted yet). Provenance and citations: release
# notes of SampleData-v2.
SAMPLE_DATA_SOURCES = (
    ("WEIN069", "WEIN069.png", (
        ("WEIN069.fits", "WEIN069", "AstroVolumeFile",
         "35c256c0d552f317e20edb38598e93ef10d370f05a16ff9603db6771fe523905"),
    )),
    # SoFiA 2 mask (segmentation) and source catalogue (table and source points) of WEIN069
    ("WEIN069_MASK", "WEIN069_mask.png", (
        ("WEIN069_mask.fits", "WEIN069_mask", "SegmentationFile",
         "cc78b23cf848b8e4fa4ab29a46659d2f97535ae7c3b65ef037b9427703ab637e"),
        ("WEIN069_cat.txt", "WEIN069_catalogue", "SoFiACatalogFile",
         "ae5d212108a702a20476b8084da2172133355cd0c97de1d0a58b15d803a25322"),
    )),
    # HALOGAS-DR1 low-resolution (30 arcsec) VLA HI cube of NGC 2403 and DSS2 red image of the field
    ("NGC2403", "NGC2403.png", (
        ("NGC2403.fits", "NGC2403", "AstroVolumeFile",
         "1da73e9bc141cbd1367a331d0ee047a9d4543123d4c8bd7c3922b8f6149991f7"),
    )),
    ("NGC2403_DSS", "NGC2403_DSS.png", (
        ("NGC2403_DSS.fits", "NGC2403_DSS", "AstroVolumeFile",
         "ea47ce0030f767b4d25427539b944e170e1b302d0d9a0d83108653a6c8fab851"),
    )),
    # HALOGAS-DR1 low-resolution WSRT HI cubes, cropped to the emission:
    # edge-on disk with extraplanar gas, regular rotating disk, interacting group with tidal streams
    ("NGC891", "NGC891.png", (
        ("NGC891.fits", "NGC891", "AstroVolumeFile",
         "5e30500172c3c048a612acbc54f7099e0ab6f55b2e2b83fda801dc845bc2c2da"),
    )),
    ("NGC3198", "NGC3198.png", (
        ("NGC3198.fits", "NGC3198", "AstroVolumeFile",
         "306ff41d14eb60262ee6ee262109dc7139bebef449012eb2d7a0f3f055ab197f"),
    )),
    ("NGC4631", "NGC4631.png", (
        ("NGC4631.fits", "NGC4631", "AstroVolumeFile",
         "3a0d9e4ed2be1c85c9f3a485268de68aab852f98501071b614bdaa446c3c308d"),
    )),
    # Antennae galaxies (NGC 4038/4039): HI (VLA, Hibbard et al. 2001), CO(2-1)
    # (ALMA Science Verification), Halpha and [NII] (VLT/MUSE, continuum
    # subtracted) and optical image (CTIO R band)
    ("Antennae_HI", "Antennae_HI.png", (
        ("Antennae_HI.fits", "Antennae_HI", "AstroVolumeFile", "83a4555c33394ea41460716183a102272a9e59be6bc26e2565a612452b95defe"),
    )),
    ("Antennae_CO", "Antennae_CO.png", (
        ("Antennae_CO_North.fits", "Antennae_CO_North", "AstroVolumeFile", "a6235fee40c7af33b25d75c415f4b29387175a688d03b0676cc359e89e29c8e1"),
        ("Antennae_CO_South.fits", "Antennae_CO_South", "AstroVolumeFile", "25078257e0b868550e9a497b88f46099b8ef8b5a710cdd6b36f37a13184b4b3b"),
    )),
    ("Antennae_MUSE", "Antennae_MUSE.png", (
        ("Antennae_MUSE_Center02.fits", "Antennae_MUSE_Center02", "AstroVolumeFile", "131c80ce5a949855168bef0d63f4f19aeaeae06f422ea791c7104c858d26c0f0"),
        ("Antennae_MUSE_Center03.fits", "Antennae_MUSE_Center03", "AstroVolumeFile", "2c195045787fcffe2fd53fbee5c80405223d61f23337ff7146cdb67c3c827ea5"),
    )),
    ("Antennae_R", "Antennae_R.png", (
        ("Antennae_R.fits", "Antennae_R", "AstroVolumeFile", "5fd68ff4c3cef27847afbd6abb2488d57d6129159dde646f78d91c3a37247d6a"),
    )),
)


# Description of each sample (Workbench sample list, About window,
# documentation): (short description, details, credit). Full provenance and
# acknowledgements: release notes of SampleData-v2.
SAMPLE_DATA_INFO = {
    "WEIN069": (
        "HI cube · galaxy group with a tidal tail",
        "WEIN069, a companion, a tidal tail and a faint filament between them. Sub-cube of the "
        "Westerbork Synthesis Radio Telescope (WSRT) Zone of Avoidance Perseus-Pisces Filament survey.",
        "Ramatsoku et al. 2016, MNRAS 460, 923"),
    "WEIN069_MASK": (
        "SoFiA 2 mask and source catalogue of WEIN069",
        "Source mask (loaded as a segmentation) and source catalogue (table and labelled points) made "
        "by SoFiA 2.7.1 from the WEIN069 cube.",
        "Westmeier et al. 2021, MNRAS 506, 3962"),
    "NGC2403": (
        "HI cube · spiral galaxy, 30″ beam",
        "NGC 2403 at low resolution (beam 29.7″ × 29.3″, 2.58 km/s channels) from HALOGAS DR1, cropped "
        "to the emission: the faint extraplanar HI. Used by the Modeling (3DBarolo) and Reproject modules.",
        "Fraternali et al. 2002, AJ 123, 3124; Heald et al. 2011, A&A 526, A118"),
    "NGC2403_DSS": (
        "Optical image of the NGC 2403 field",
        "Digitized Sky Survey 2 red image, 24′ × 24′, with standard WCS and plate solution.",
        "DSS2, STScI/AURA"),
    "NGC891": (
        "HI cube · edge-on disk with extraplanar gas",
        "NGC 891 and its companion UGC 1807 (WSRT, beam 35.1″ × 32.2″, 8.24 km/s channels) from HALOGAS "
        "DR1: the HI halo above the disk.",
        "Oosterloo, Fraternali & Sancisi 2007, AJ 134, 1019; Heald et al. 2011"),
    "NGC3198": (
        "HI cube · regularly rotating disk",
        "NGC 3198 (WSRT, beam 35.2″ × 33.5″, 4.12 km/s channels) from HALOGAS DR1: a regular rotating "
        "disk, suited to tilted-ring models (3DBarolo).",
        "Heald et al. 2011, A&A 526, A118"),
    "NGC4631": (
        "HI cube · interacting group with tidal streams",
        "NGC 4631 and NGC 4656 (WSRT, beam 45.0″ × 39.1″, 4.12 km/s channels) from HALOGAS DR1, binned "
        "2 × 2: the tidal streams of the interaction.",
        "Heald et al. 2011, A&A 526, A118"),
    "Antennae_HI": (
        "HI cube · Antennae galaxies (NGC 4038/4039)",
        "VLA HI cube (beam 20.7″ × 15.4″, 5.2 km/s channels): the two tidal tails and a tidal dwarf "
        "galaxy candidate.",
        "Hibbard et al. 2001, AJ 122, 2969"),
    "Antennae_CO": (
        "CO(2-1) cubes · Antennae, north and south",
        "ALMA Science Verification mosaics of NGC 4038 and of NGC 4039 with the overlap region (0.3″ pixels, "
        "20 km/s channels): mosaicking and reprojection.",
        "ALMA ADS/JAO.ALMA#2011.0.00003.SV"),
    "Antennae_MUSE": (
        "Hα and [N II] cubes · Antennae (VLT/MUSE)",
        "Two MUSE pointings, spectral cutouts 6570–6650 Å with the stellar continuum subtracted (line "
        "emission only), 0.2″ pixels.",
        "Weilbacher et al. 2018, A&A 611, A95; ESO programme 095.B-0042(A)"),
    "Antennae_R": (
        "Optical R-band image · Antennae",
        "CTIO 0.9 m R-band image of the Antennae.",
        "Hibbard et al. 2001, AJ 122, 2969"),
}


def sampleThumbnailPath(sampleName):
    """Thumbnail file of a sample (None if unknown)."""
    for name, thumbnail, _ in SAMPLE_DATA_SOURCES:
        if name == sampleName:
            return os.path.join(os.path.dirname(__file__), "Resources", "Icons", thumbnail)
    return None


def samplesJSON():
    """The samples as JSON (for the Welcome module): a list of
    {"name", "title", "description", "thumbnail"}."""
    import json
    samples = []
    for name, thumbnail, _ in SAMPLE_DATA_SOURCES:
        info = SAMPLE_DATA_INFO.get(name, ("", "", ""))
        samples.append({"name": name, "title": info[0], "description": info[1],
                        "thumbnail": sampleThumbnailPath(name)})
    return json.dumps(samples)


def loadSample(sampleName, progress=None):
    """Download (once, then cached) and load a sample; a data cube or image
    becomes the active volume. Returns the loaded node (or None).
    progress: see AstroSampleDataLogic.downloadSample."""
    node = AstroSampleDataLogic().downloadSample(sampleName, progress)
    if node is not None and node.IsA("vtkMRMLAstroVolumeNode"):
        slicer.app.applicationLogic().GetSelectionNode().SetActiveVolumeID(node.GetID())
    return node


def loadSampleInBackground(sampleName, progress=None, done=None):
    """Download a sample without blocking the application (see
    BackgroundSampleLoad), then load it; a data cube or image becomes the
    active volume. The files are downloaded and their checksums verified in
    the event loop: the application stays responsive, also with a slow
    connection.
    progress(fraction, stage): as loadSample, called on the main thread, with
    fractions that never decrease. done(node): called on the main thread with
    the loaded node (None if the sample could not be downloaded or loaded).
    Returns False (and calls nothing) if the sample is unknown."""
    import SampleData

    registerSampleData()
    source = SampleData.SampleDataLogic().sourceForSampleName(sampleName)
    if source is None:
        return False
    BackgroundSampleLoad(sampleName, source, progress, done).start()
    return True


class BackgroundSampleLoad:
    """A sample downloaded into the cache of Sample Data with the Qt network
    access manager (the transfers run in the event loop: the application
    stays responsive), each file written and its SHA256 computed as its data
    arrive, or verified in steps if it is in the cache; then loaded by Sample
    Data on the main thread from the verified files.

    Python threads are not used: the main thread of Slicer holds the Python
    lock while the event loop waits, so a Python thread would hardly run."""

    # the running loads (kept alive until done)
    running = set()
    MAXIMUM_ATTEMPTS = 3
    # without data for this time, a transfer is aborted (and retried)
    TRANSFER_TIMEOUT_MS = 60000
    # cached files verified by steps of this size (a few ms each)
    VERIFY_STEP_BYTES = 4 * 1024 * 1024

    def __init__(self, sampleName, source, progress=None, done=None):
        import SampleData
        from slicer.util import extractAlgoAndDigest

        self.sampleName = sampleName
        self.source = source
        self.progress = progress
        self.done = done
        directory = slicer.mrmlScene.GetCacheManager().GetRemoteCacheDirectory()
        os.makedirs(directory, exist_ok=True)
        # (url, path, (algorithm, digest))
        self.files = [(SampleData.SampleDataLogic.rewriteUrl(uri), os.path.join(directory, fileName),
                       extractAlgoAndDigest(checksum))
                      for uri, fileName, checksum in zip(source.uris, source.fileNames, source.checksums)]
        self.index = 0
        self.attempt = 0
        self.verified = set()
        self.reported = None
        self.manager = None
        self.reply = None
        self.output = None
        self.hash = None

    def start(self):
        BackgroundSampleLoad.running.add(self)
        self.report(0.0, "download")
        self.nextFile()

    # progress

    def fraction(self, fileFraction=0.0):
        return (self.index + fileFraction) / max(1, len(self.files))

    def report(self, fraction, stage):
        """progress(fraction, stage), with fractions that never decrease,
        when the percent or the stage changes."""
        if self.reported is not None:
            fraction = max(fraction, self.reported[0])
        if self.reported is not None and (int(fraction * 100), stage) == (int(self.reported[0] * 100),
                                                                            self.reported[1]):
            return
        self.reported = (fraction, stage)
        if self.progress is not None:
            try:
                self.progress(fraction, stage)
            except Exception:
                # e.g. the widget showing the progress was deleted
                import logging
                logging.debug("AstroSampleData: progress of %s not reported", self.sampleName, exc_info=True)

    # files

    def nextFile(self):
        import qt

        if self.index >= len(self.files):
            self.load()
            return
        _, path, _ = self.files[self.index]
        self.attempt = 0
        if os.path.isfile(path) and os.stat(path).st_size > 0:
            self.verifyCached(path)
        else:
            self.download()

    def newHash(self):
        import hashlib

        algorithm = self.files[self.index][2][0]
        return hashlib.new(algorithm.lower()) if algorithm else None

    def verifyCached(self, path):
        """The checksum of a file of the cache, by steps in the event loop;
        downloaded again if it differs."""
        import qt

        self.report(self.fraction(), "load")
        self.hash = self.newHash()
        if self.hash is None:
            self.fileDone(path)
            return
        try:
            stream = open(path, "rb")
        except OSError:
            self.download()
            return

        def step():
            try:
                data = stream.read(self.VERIFY_STEP_BYTES)
            except OSError:
                data = None
            if data:
                self.hash.update(data)
                qt.QTimer.singleShot(0, step)
                return
            stream.close()
            if data is not None and self.hash.hexdigest() == self.files[self.index][2][1].lower():
                self.fileDone(path)
            else:
                import logging
                logging.warning("AstroSampleData: %s is in the cache with another checksum: downloaded again",
                                os.path.basename(path))
                self.download()

        qt.QTimer.singleShot(0, step)

    def proxy(self, url):
        """The proxy of the URL: the one urllib uses (environment variables,
        system settings), as the downloads of Sample Data."""
        import qt
        import urllib.parse
        import urllib.request

        parsed = urllib.parse.urlparse(url)
        address = urllib.request.getproxies().get(parsed.scheme)
        if not address or urllib.request.proxy_bypass(parsed.hostname or ""):
            return qt.QNetworkProxy(qt.QNetworkProxy.NoProxy)
        proxy = urllib.parse.urlparse(address if "://" in address else "http://" + address)
        return qt.QNetworkProxy(qt.QNetworkProxy.HttpProxy, proxy.hostname or "", proxy.port or 8080,
                                urllib.parse.unquote(proxy.username or ""),
                                urllib.parse.unquote(proxy.password or ""))

    def download(self):
        """The file downloaded to a temporary file (renamed when complete and
        verified: an interrupted download leaves no partial file in the
        cache)."""
        import qt

        url, path, _ = self.files[self.index]
        self.report(self.fraction(), "download")
        if self.manager is None:
            self.manager = qt.QNetworkAccessManager()
        self.manager.setProxy(self.proxy(url))
        request = qt.QNetworkRequest(qt.QUrl(url))
        request.setAttribute(qt.QNetworkRequest.RedirectPolicyAttribute, qt.QNetworkRequest.NoLessSafeRedirectPolicy)
        request.setTransferTimeout(self.TRANSFER_TIMEOUT_MS)
        self.hash = self.newHash()
        self.writeError = None
        try:
            self.output = open(path + ".part", "wb")
        except OSError as error:
            self.reply = None
            self.attempt = self.MAXIMUM_ATTEMPTS
            import logging
            logging.warning("AstroSampleData: %s cannot be written in the cache: %s", os.path.basename(path), error)
            self.finish(None)
            return
        self.reply = self.manager.get(request)
        self.reply.connect("readyRead()", self.onReadyRead)
        self.reply.connect("downloadProgress(qint64,qint64)", self.onDownloadProgress)
        self.reply.connect("finished()", self.onFinished)

    def onReadyRead(self):
        data = self.reply.readAll().data()
        if data and self.writeError is None:
            try:
                self.output.write(data)
            except OSError as error:
                # e.g. no space left: the transfer stopped
                self.writeError = str(error)
                self.reply.abort()
                return
            if self.hash is not None:
                self.hash.update(data)

    def onDownloadProgress(self, received, total):
        if total > 0:
            self.report(self.fraction(min(1.0, received / total)), "download")

    def onFinished(self):
        import logging
        import qt

        self.onReadyRead()
        self.output.close()
        reply, self.reply = self.reply, None
        url, path, (_, digest) = self.files[self.index]
        partial = path + ".part"
        status = reply.attribute(qt.QNetworkRequest.HttpStatusCodeAttribute)
        if self.writeError is not None:
            problem = self.writeError
        elif reply.error() != qt.QNetworkReply.NoError:
            problem = reply.errorString()
        elif status is not None and int(status) != 200:
            problem = f"HTTP status {status}"
        elif self.hash is not None and self.hash.hexdigest() != digest.lower():
            problem = "checksum verification failed"
        else:
            problem = None
        reply.deleteLater()
        if problem is None:
            os.replace(partial, path)
            self.fileDone(path)
            return
        if os.path.exists(partial):
            os.remove(partial)
        self.attempt += 1
        logging.warning("AstroSampleData: download of %s failed: %s (attempt %d of %d)",
                        url, problem, self.attempt, self.MAXIMUM_ATTEMPTS)
        if self.attempt < self.MAXIMUM_ATTEMPTS:
            self.download()
        else:
            self.finish(None)

    def fileDone(self, path):
        self.verified.add(os.path.basename(path))
        self.index += 1
        self.report(self.fraction(), "download" if self.reported and self.reported[1] == "download" else "load")
        self.nextFile()

    # loading

    def load(self):
        """The verified files of the cache loaded by Sample Data (no download,
        no second checksum verification); a data cube or image becomes the
        active volume."""
        import logging

        node = None
        try:
            nodes = progressLogic(self.report, verified=self.verified).downloadFromSource(self.source)
            node = nodes[0] if nodes and not isinstance(nodes[0], str) else None
            if node is not None and node.IsA("vtkMRMLAstroVolumeNode"):
                slicer.app.applicationLogic().GetSelectionNode().SetActiveVolumeID(node.GetID())
        except Exception:
            logging.error("AstroSampleData: %s could not be loaded", self.sampleName, exc_info=True)
            node = None
        self.finish(node)

    def finish(self, node):
        import logging

        if node is None:
            logging.error("AstroSampleData: %s could not be downloaded or loaded", self.sampleName)
        if self.manager is not None:
            self.manager.deleteLater()
            self.manager = None
        BackgroundSampleLoad.running.discard(self)
        if self.done is not None:
            try:
                self.done(node)
            except Exception:
                logging.debug("AstroSampleData: end of %s not reported", self.sampleName, exc_info=True)


class AstroSampleData(ScriptedLoadableModule):
    def __init__(self, parent):
        ScriptedLoadableModule.__init__(self, parent)
        self.parent.title = "Astro Sample Data"
        self.parent.categories = ["Astronomy.Utilities"]
        self.parent.dependencies = ["SampleData"]
        self.parent.contributors = ["Davide Punzo (Kapteyn Astronomical Institute)"]
        self.parent.helpText = """
This module registers the SlicerAstro sample data sets (radio HI data cubes
and optical images) in the <b>Sample Data</b> module, category "Astronomy".
"""
        self.parent.acknowledgementText = """
This module was developed by Davide Punzo. <br>
This work was supported by ERC grant nr. 291531 and the Slicer Community.
"""
        # Not shown in the module selector: data are accessed from Sample Data
        self.parent.hidden = True

        slicer.app.connect("startupCompleted()", registerSampleData)


def loadSoFiASample(source):
    """Download and load a SoFiA sample (mask and catalogue), then show the
    catalogue in the AstroSoFiACatalog module."""
    import SampleData

    nodes = SampleData.SampleDataLogic().downloadFromSource(source)
    tables = [node for node in slicer.util.getNodesByClass("vtkMRMLTableNode")
              if node.GetAttribute("SlicerAstro.SoFiASources")]
    if tables and hasattr(slicer.modules, "astrosofiacatalog"):
        slicer.util.selectModule("AstroSoFiACatalog")
        widget = slicer.modules.astrosofiacatalog.widgetRepresentation().self()
        widget.showCatalogue(tables[-1])
    return nodes


# samples loaded with a custom function (Sample Data module buttons)
CUSTOM_DOWNLOADERS = {"WEIN069_MASK": loadSoFiASample}


def registerSampleData():
    """Add the SlicerAstro data sets to the Sample Data module."""
    import SampleData

    iconsPath = os.path.join(os.path.dirname(__file__), "Resources", "Icons")
    SampleData.SampleDataLogic.registerCustomSampleDataCategory(SAMPLE_DATA_CATEGORY, "Astronomy")
    for sampleName, thumbnail, files in SAMPLE_DATA_SOURCES:
        if any(checksum is None for _, _, _, checksum in files):
            # not hosted yet
            continue
        SampleData.SampleDataLogic.registerCustomSampleDataSource(
            category=SAMPLE_DATA_CATEGORY,
            sampleName=sampleName,
            uris=[SAMPLE_DATA_BASE_URL + fileName for fileName, _, _, _ in files],
            fileNames=[fileName for fileName, _, _, _ in files],
            nodeNames=[nodeName for _, nodeName, _, _ in files],
            checksums=[f"SHA256:{checksum}" for _, _, _, checksum in files],
            thumbnailFileName=os.path.join(iconsPath, thumbnail),
            customDownloader=CUSTOM_DOWNLOADERS.get(sampleName),
            loadFileTypes=[fileType for _, _, fileType, _ in files],
            # center: as the data cubes, so that masks and cubes overlap
            loadFileProperties={"center": True},
        )


def progressLogic(progress, verified=()):
    """A Sample Data logic that reports the progress of a sample with
    progress(fraction, stage): fraction from 0 to 1 over all the files of the
    sample, stage "download" or "load" (a file is in the cache and is being
    verified or loaded). Reported when the percent or the stage changes.
    verified: names of files of the cache already verified (by
    BackgroundSampleLoad): used as they are."""
    import SampleData

    class ProgressLogic(SampleData.SampleDataLogic):
        def __init__(self):
            super().__init__()
            self.fileNames = []
            self.fileIndex = 0
            self.reported = None

        def report(self, fraction, stage):
            fraction = min(max(fraction, 0.0), 1.0)
            key = (int(fraction * 100), stage)
            if key != self.reported:
                self.reported = key
                progress(fraction, stage)

        def downloadFromSource(self, source, *args, **kwargs):
            self.fileNames = list(source.fileNames)
            return super().downloadFromSource(source, *args, **kwargs)

        def downloadFile(self, uri, destFolderPath, name, checksum=None, forceDownload=False):
            # by name: downloadFile calls itself again if the cached file is corrupted
            self.fileIndex = self.fileNames.index(name) if name in self.fileNames else 0
            filePath = os.path.join(destFolderPath, name)
            cached = not forceDownload and os.path.exists(filePath) and os.stat(filePath).st_size > 0
            self.report(self.fileIndex / max(1, len(self.fileNames)), "load" if cached else "download")
            if cached and name in verified:
                return filePath
            return super().downloadFile(uri, destFolderPath, name, checksum, forceDownload)

        def reportHook(self, blocksSoFar, blockSize, totalSize):
            super().reportHook(blocksSoFar, blockSize, totalSize)
            fileFraction = min(1.0, blocksSoFar * blockSize / totalSize) if totalSize > 0 else 0.0
            self.report((self.fileIndex + fileFraction) / max(1, len(self.fileNames)), "download")

        def loadNode(self, *args, **kwargs):
            # each file is loaded after its download
            self.report((self.fileIndex + 1) / max(1, len(self.fileNames)), "load")
            return super().loadNode(*args, **kwargs)

    return ProgressLogic()


class AstroSampleDataLogic(ScriptedLoadableModuleLogic):
    """Convenience functions kept for scripts written for older SlicerAstro versions."""

    def downloadSample(self, sampleName, progress=None):
        """Download (once, then cached) and load a sample; returns its first
        node. progress(fraction, stage): optional, see progressLogic."""
        import SampleData
        # Sources are registered at startupCompleted, which may not have been
        # emitted yet (e.g. when running tests): registration is idempotent.
        registerSampleData()
        if progress is None:
            return SampleData.downloadSample(sampleName)
        return progressLogic(progress).downloadSample(sampleName)

    def downloadWEIN069(self):
        return self.downloadSample("WEIN069")


class AstroSampleDataTest(ScriptedLoadableModuleTest):
    def setUp(self):
        slicer.mrmlScene.Clear()

    def runTest(self):
        self.setUp()
        self.test_SourcesRegistered()
        self.setUp()
        self.test_WEIN069Mask()
        self.setUp()
        self.test_Progress()
        self.setUp()
        self.test_BackgroundLoad()

    def test_SourcesRegistered(self):
        self.delayDisplay("Checking the registration of the Astronomy sample data")
        registerSampleData()
        sources = slicer.modules.sampleDataSources.get(SAMPLE_DATA_CATEGORY, [])
        names = [source.sampleName for source in sources]
        self.assertIn("WEIN069", names)
        # Registering twice must not duplicate the sources
        registerSampleData()
        sources = slicer.modules.sampleDataSources.get(SAMPLE_DATA_CATEGORY, [])
        self.assertEqual(len([s for s in sources if s.sampleName == "WEIN069"]), 1)
        self.assertIn("WEIN069_MASK", names)
        for name in ("NGC2403", "NGC2403_DSS", "NGC891", "NGC3198", "NGC4631",
                     "Antennae_HI", "Antennae_CO", "Antennae_MUSE", "Antennae_R"):
            self.assertIn(name, names)
        self.delayDisplay("Test passed")

    def test_WEIN069Mask(self):
        """The SoFiA mask of WEIN069 is a segmentation, with the sources of the catalogue."""
        registerSampleData()
        import SampleData

        SampleData.downloadSample("WEIN069_MASK")
        maskNode = slicer.util.getFirstNodeByClassByName("vtkMRMLSegmentationNode", "WEIN069_mask")
        self.assertIsNotNone(maskNode)
        segmentation = maskNode.GetSegmentation()
        self.assertEqual(segmentation.GetNumberOfSegments(), 3)
        self.assertEqual(segmentation.GetSegment("Source_1").GetName(), "SoFiA J050439.39+431804.7")
        points = [node for node in slicer.util.getNodesByClass("vtkMRMLMarkupsFiducialNode")
                  if node.GetAttribute("SlicerAstro.SoFiACatalog")]
        self.assertEqual(len(points), 1)
        self.assertEqual(points[0].GetNumberOfControlPoints(), 3)
        self.delayDisplay("Test passed")

    def test_Progress(self):
        """loadSample reports its progress: fractions that grow over the files
        of the sample, each file downloaded (or found in the cache) then loaded."""
        for sampleName, fileCount in (("WEIN069", 1), ("Antennae_CO", 2)):
            reports = []
            node = loadSample(sampleName, progress=lambda fraction, stage: reports.append((fraction, stage)))
            self.assertIsNotNone(node)
            fractions = [fraction for fraction, _ in reports]
            self.assertEqual(fractions, sorted(fractions), sampleName)
            self.assertTrue(all(stage in ("download", "load") for _, stage in reports), reports)
            # a load report at the end of each file
            loads = [fraction for fraction, stage in reports if stage == "load" and fraction > 0]
            for index in range(1, fileCount + 1):
                self.assertIn(index / fileCount, loads, sampleName)
            self.assertEqual(reports[-1], (1.0, "load"))
        self.delayDisplay("Test passed")

    def waitForBackgroundLoad(self, sampleName, timeout=180.0):
        """loadSampleInBackground of a sample, until its end: (node, progress
        reports, seconds to start, events processed meanwhile)."""
        import time
        import qt

        ticks = []
        # (fires at each pass of the event loop: a file of the cache is loaded
        # in less than 20 ms on a fast computer)
        timer = qt.QTimer()
        timer.setInterval(0)
        timer.connect("timeout()", lambda: ticks.append(time.monotonic()))
        timer.start()
        reports, result = [], []
        start = time.monotonic()
        started = loadSampleInBackground(sampleName, progress=lambda fraction, stage: reports.append((fraction, stage)),
                                         done=lambda node: result.append(node))
        startTime = time.monotonic() - start
        self.assertTrue(started)
        while not result and time.monotonic() - start < timeout:
            slicer.app.processEvents()
            time.sleep(0.005)
        timer.stop()
        self.assertEqual(len(result), 1, f"{sampleName}: not finished in {timeout} s")
        return result[0], reports, startTime, ticks

    def test_BackgroundLoad(self):
        """loadSampleInBackground: returns at once, the files downloaded (or
        verified in the cache) in the event loop, then loaded; a file of the
        cache with another checksum downloaded again; a sample that cannot be
        downloaded reported as not loaded."""
        import SampleData

        self.assertFalse(loadSampleInBackground("NoSuchSample"))
        registerSampleData()
        directory = slicer.mrmlScene.GetCacheManager().GetRemoteCacheDirectory()
        path = os.path.join(directory, "WEIN069.fits")
        for cached in (False, True, "corrupted"):
            self.delayDisplay(f"Background load of WEIN069 (cache: {cached})")
            slicer.mrmlScene.Clear()
            if not cached and os.path.exists(path):
                os.remove(path)
            if cached == "corrupted":
                with open(path, "r+b") as stream:
                    stream.seek(2880 * 2)
                    stream.write(b"corrupted")
            node, reports, startTime, ticks = self.waitForBackgroundLoad("WEIN069")
            self.assertIsNotNone(node, cached)
            self.assertEqual(node.GetName(), "WEIN069")
            self.assertEqual(slicer.app.applicationLogic().GetSelectionNode().GetActiveVolumeID(), node.GetID())
            # not blocking: started at once, the events processed meanwhile
            self.assertLess(startTime, 1.0)
            self.assertGreater(len(ticks), 0)
            fractions = [fraction for fraction, _ in reports]
            self.assertEqual(fractions, sorted(fractions), reports)
            self.assertEqual(reports[-1], (1.0, "load"))
            # the cache holds the verified file, no partial one
            self.assertTrue(os.path.isfile(path))
            self.assertFalse(os.path.exists(path + ".part"))
            from slicer.util import computeChecksum
            expected = {name: checksum for sample, _, files in SAMPLE_DATA_SOURCES if sample == "WEIN069"
                        for name, _, _, checksum in files}["WEIN069.fits"]
            self.assertEqual(computeChecksum("SHA256", path), expected)

        # a sample that cannot be downloaded (nothing listens on the port)
        self.delayDisplay("Background load of an unreachable sample")
        SampleData.SampleDataLogic.registerCustomSampleDataSource(
            category=SAMPLE_DATA_CATEGORY, sampleName="AstroSampleDataUnreachable",
            uris=["http://127.0.0.1:9/AstroSampleDataUnreachable.fits"],
            fileNames=["AstroSampleDataUnreachable.fits"], nodeNames=["AstroSampleDataUnreachable"],
            checksums=["SHA256:" + "0" * 64], loadFileTypes=["AstroVolumeFile"])
        try:
            node, reports, _, _ = self.waitForBackgroundLoad("AstroSampleDataUnreachable", timeout=60.0)
            self.assertIsNone(node)
            self.assertFalse(os.path.exists(os.path.join(directory, "AstroSampleDataUnreachable.fits.part")))
        finally:
            sources = slicer.modules.sampleDataSources.get(SAMPLE_DATA_CATEGORY, [])
            sources[:] = [source for source in sources if source.sampleName != "AstroSampleDataUnreachable"]
        self.assertEqual(BackgroundSampleLoad.running, set())
        self.delayDisplay("Test passed")
