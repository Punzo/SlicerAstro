"""Virtual reality: is this computer ready for the headset?

The checks of the "Virtual reality" card of the settings: SlicerVirtualReality
installed, the runtime of the chosen backend (OpenXR or SteamVR) found, and a
connection to the headset. The runtime is looked up as the OpenXR loader and
SteamVR do, without starting them.
"""

import json
import os
import subprocess
import sys
import time

import qt
import slicer

SETTINGS_BACKEND = "SlicerAstro/VR/Backend"
# the same keys as qSlicerAstroSettingsPage
SETTINGS_HAND_GESTURES = "SlicerAstro/VR/HandGestures"
SETTINGS_PASSTHROUGH = "SlicerAstro/VR/Passthrough"
SETTINGS_HINTS = "SlicerAstro/VR/Hints"
SETTINGS_MUSIC = "SlicerAstro/VR/Music"
BACKENDS = ("OpenXR", "SteamVR")
DEFAULT_BACKEND = "OpenXR"


# ----------------------------------------------------------------------------
def backend():
    """The backend chosen in the settings: "OpenXR" (default) or "SteamVR"."""
    value = qt.QSettings().value(SETTINGS_BACKEND, DEFAULT_BACKEND)
    return value if value in BACKENDS else DEFAULT_BACKEND


def setBackend(name):
    if name not in BACKENDS:
        raise ValueError(f"unknown virtual reality backend: {name}")
    qt.QSettings().setValue(SETTINGS_BACKEND, name)


def handGestures():
    """The bare hands drive AstroVR when the controllers are put down
    (default on): see VRHands."""
    return _flag(SETTINGS_HAND_GESTURES, True)


def setHandGestures(enabled):
    qt.QSettings().setValue(SETTINGS_HAND_GESTURES, bool(enabled))


def _flag(key, default):
    value = qt.QSettings().value(key, default)
    return value if isinstance(value, bool) else str(value).lower() in ("true", "1")


def passthrough():
    """The room around the data (the cameras of the headset) in place of the
    Milky Way (default off): see VRSession."""
    return _flag(SETTINGS_PASSTHROUGH, False)


def setPassthrough(enabled):
    qt.QSettings().setValue(SETTINGS_PASSTHROUGH, bool(enabled))


def hints():
    """The hint cards beside the hands in the headset, what each button or
    gesture does (default on, so the first sessions teach the controls):
    see VRHints."""
    return _flag(SETTINGS_HINTS, True)


def setHints(enabled):
    qt.QSettings().setValue(SETTINGS_HINTS, bool(enabled))


def music():
    """Holst's "Venus, the Bringer of Peace" while in the headset
    (default on): see VRMusic."""
    return _flag(SETTINGS_MUSIC, True)


def setMusic(enabled):
    qt.QSettings().setValue(SETTINGS_MUSIC, bool(enabled))


def moduleAvailable():
    """SlicerVirtualReality is loaded (not on macOS)."""
    return hasattr(slicer.modules, "virtualreality")


def logicBackendId(name):
    """The XR backend of SlicerVirtualReality for a backend name."""
    viewNode = slicer.vtkMRMLVirtualRealityViewNode
    return viewNode.OpenVR if name == "SteamVR" else viewNode.OpenXR


# ----------------------------------------------------------------------------
def _readJson(path):
    try:
        with open(path, encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return None


def openXRManifestCandidates():
    """The active runtime manifests, in the order of the OpenXR loader:
    (path, where it comes from)."""
    candidates = []
    environment = os.environ.get("XR_RUNTIME_JSON")
    if environment:
        candidates.append((environment, "XR_RUNTIME_JSON"))
    if sys.platform.startswith("win"):
        try:
            import winreg
            with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\Khronos\OpenXR\1") as key:
                path, _ = winreg.QueryValueEx(key, "ActiveRuntime")
                candidates.append((path, "registry"))
        except OSError:
            pass
        return candidates
    configHome = os.environ.get("XDG_CONFIG_HOME") or os.path.join(os.path.expanduser("~"), ".config")
    candidates.append((os.path.join(configHome, "openxr", "1", "active_runtime.json"), "user"))
    configDirs = os.environ.get("XDG_CONFIG_DIRS") or "/etc/xdg"
    for directory in configDirs.split(os.pathsep):
        if directory:
            candidates.append((os.path.join(directory, "openxr", "1", "active_runtime.json"), "system"))
    candidates.append(("/etc/openxr/1/active_runtime.json", "system"))
    return candidates


def openXRRuntime():
    """The active OpenXR runtime: a dict with found, name, manifest, library,
    message."""
    for path, source in openXRManifestCandidates():
        if not os.path.exists(path):
            continue
        manifest = _readJson(path)
        runtime = manifest.get("runtime", {}) if isinstance(manifest, dict) else {}
        library = runtime.get("library_path", "")
        if library and not os.path.isabs(library):
            library = os.path.normpath(os.path.join(os.path.dirname(os.path.realpath(path)), library))
        name = runtime.get("name") or os.path.splitext(os.path.basename(library))[0] or "OpenXR runtime"
        if not library or not os.path.exists(library):
            return {"found": False, "name": name, "manifest": path, "library": library,
                    "message": f"The OpenXR runtime {name} is set ({path}) but its library is missing."}
        return {"found": True, "name": name, "manifest": path, "library": library,
                "message": f"OpenXR runtime: {name}."}
    return {"found": False, "name": "", "manifest": "", "library": "",
            "message": "No OpenXR runtime is active."}


def steamVRPathsFile():
    if sys.platform.startswith("win"):
        base = os.environ.get("LOCALAPPDATA", "")
        return os.path.join(base, "openvr", "openvrpaths.vrpath") if base else ""
    configHome = os.environ.get("XDG_CONFIG_HOME") or os.path.join(os.path.expanduser("~"), ".config")
    return os.path.join(configHome, "openvr", "openvrpaths.vrpath")


def steamVRRuntime():
    """SteamVR installed (the runtime paths of OpenVR)."""
    path = steamVRPathsFile()
    paths = _readJson(path) if path and os.path.exists(path) else None
    runtimes = [p for p in (paths or {}).get("runtime", []) if os.path.isdir(p)]
    if runtimes:
        return {"found": True, "name": "SteamVR", "manifest": path, "library": runtimes[0],
                "message": "SteamVR is installed."}
    return {"found": False, "name": "SteamVR", "manifest": path, "library": "",
            "message": "SteamVR is not installed (or was never started)."}


def runtime(name=None):
    name = name or backend()
    return steamVRRuntime() if name == "SteamVR" else openXRRuntime()


def system():
    """linux, windows or macos: the instructions differ."""
    if sys.platform.startswith("win"):
        return "windows"
    if sys.platform == "darwin":
        return "macos"
    return "linux"


def runtimeKind(found):
    """The OpenXR runtime by its name or its manifest (a dict of runtime() or
    of check()): meta, steamvr, wivrn, monado, virtualdesktop, or "" (another
    one, or none)."""
    found = found or {}
    name = found.get("name") or found.get("runtime") or ""
    text = f"{name} {found.get('manifest') or ''}".lower()
    for kind, words in (("meta", ("oculus", "meta horizon", "meta quest")), ("steamvr", ("steamvr", "steamxr")),
                        ("wivrn", ("wivrn",)), ("monado", ("monado",)),
                        ("virtualdesktop", ("virtualdesktop", "virtual desktop", "vdxr"))):
        if any(word in text for word in words):
            return kind
    return ""


# what to do, by platform
_STEAMVR = ("Install Steam and SteamVR, start SteamVR once with the headset connected, then try again (or choose "
            "the backend OpenXR in Settings > Virtual reality).")
_RUNTIME = {
    "linux": ("Start an OpenXR runtime: WiVRn for Meta Quest and other standalone headsets (start the WiVRn "
              "server on the computer, then connect from the WiVRn app in the headset) or Monado for headsets "
              "on the cable (start monado-service)."),
    "windows": ("Make the software of the headset the active OpenXR runtime: Meta Horizon Link for Meta Quest "
                "(in the app, Settings > General > OpenXR Runtime: Set Meta Horizon Link as active) or SteamVR "
                "(SteamVR settings, OpenXR: set SteamVR as the OpenXR runtime). Then connect the headset."),
}
_CONNECTION = {
    "linux": {
        "wivrn": ("Put on the headset (it must be awake) and connect it to WiVRn: start the WiVRn server on the "
                  "computer, then the WiVRn app in the headset; over the USB cable, adb devices must list the "
                  "headset. The app and the server must have the same version."),
        "monado": ("Connect the headset on the cable, put it on (it must be awake), and check that "
                   "monado-service is running and finds it."),
        "steamvr": "Start SteamVR, check that it sees the headset, put the headset on, then try again.",
        "": ("Put on the headset (it must be awake) and connect it to the OpenXR runtime (WiVRn: the WiVRn "
             "app in the headset connected to the server; Monado: monado-service running)."),
    },
    "windows": {
        "meta": ("Put on the headset (it must be awake) and start Quest Link in it (Settings > System > Quest "
                 "Link), over the USB cable or Air Link; the Meta Horizon Link app must be running and see the "
                 "headset."),
        "steamvr": "Start SteamVR, check that it sees the headset, put the headset on, then try again.",
        "virtualdesktop": ("Start the Virtual Desktop Streamer on the computer and connect to it from Virtual "
                           "Desktop in the headset."),
        "": ("Put on the headset (it must be awake) and connect it with the software of the headset (Meta "
             "Horizon Link: start Quest Link in the headset; SteamVR: SteamVR must see the headset)."),
    },
}
_MAC = ("Use SlicerAstro on Linux or Windows: there is no virtual reality on macOS (neither OpenXR nor SteamVR "
        "runs these headsets there, and SlicerVirtualReality does not exist for it).")


def hint(name, stage="runtime", found=None):
    """What to do when virtual reality cannot start, for this platform: the
    stage of the checks (module, runtime, connection), the backend (name) and
    the runtime found (a dict of runtime() or of check())."""
    platform = system()
    if platform == "macos":
        return _MAC
    if stage == "module":
        return ("Install the SlicerVirtualReality extension (Extensions Manager), then restart. In the "
                "SlicerAstro application it is included: reinstall the application.")
    found = found if found is not None else runtime(name)
    if name == "SteamVR":
        if stage == "runtime" or not found.get("found", True):
            return _STEAMVR
        return _CONNECTION[platform]["steamvr"]
    if stage == "runtime":
        if found.get("manifest") and found.get("name"):
            return (f"The active OpenXR runtime ({found['name']}) points to a library that is missing: reinstall "
                    f"it, or make another runtime active. {_RUNTIME[platform]}")
        return _RUNTIME[platform]
    choices = _CONNECTION[platform]
    return choices.get(runtimeKind(found), choices[""])


# ----------------------------------------------------------------------------
def check(name=None):
    """The checks that need no connection: a dict with ok, stage (module,
    runtime, ready), backend, runtime, message, hint."""
    name = name or backend()
    result = {"ok": False, "backend": name, "runtime": "", "message": "", "hint": ""}
    if not moduleAvailable():
        message = ("Virtual reality is not available on macOS." if system() == "macos" else
                   "Virtual reality is not available: SlicerVirtualReality is not installed.")
        result.update(stage="module", message=message, hint=hint(name, "module"))
        return result
    found = runtime(name)
    result["runtime"] = found["name"]
    result["manifest"] = found["manifest"]
    result["library"] = found["library"]
    if not found["found"]:
        result.update(stage="runtime", message=found["message"], hint=hint(name, "runtime", found))
        return result
    result.update(ok=True, stage="ready", message=found["message"])
    return result


# the OpenXR runtime asked for the headset in a process of its own: a runtime
# can block the application in the connection with no end (WiVRn while no
# headset is connected to its server: it takes the connection, never
# answers). Seconds before it is called unanswered.
OPENXR_PROBE_SECONDS = 5.0
_XR_RESULTS = {
    -2: "XR_ERROR_RUNTIME_FAILURE", -4: "XR_ERROR_API_VERSION_UNSUPPORTED", -6: "XR_ERROR_INITIALIZATION_FAILED",
    -10: "XR_ERROR_LIMIT_REACHED", -34: "XR_ERROR_FORM_FACTOR_UNSUPPORTED", -35: "XR_ERROR_FORM_FACTOR_UNAVAILABLE",
    -51: "XR_ERROR_RUNTIME_UNAVAILABLE",
}
# the probe: xrCreateInstance, xrGetSystem (a head-mounted display),
# xrDestroyInstance with the loader given; prints OK, or the call and its result
_PROBE_CODE = r"""
import ctypes, sys
class AppInfo(ctypes.Structure):
    _fields_ = [("applicationName", ctypes.c_char * 128), ("applicationVersion", ctypes.c_uint32),
                ("engineName", ctypes.c_char * 128), ("engineVersion", ctypes.c_uint32),
                ("apiVersion", ctypes.c_uint64)]
class CreateInfo(ctypes.Structure):
    _fields_ = [("type", ctypes.c_int32), ("next", ctypes.c_void_p), ("createFlags", ctypes.c_uint64),
                ("applicationInfo", AppInfo), ("enabledApiLayerCount", ctypes.c_uint32),
                ("enabledApiLayerNames", ctypes.c_void_p), ("enabledExtensionCount", ctypes.c_uint32),
                ("enabledExtensionNames", ctypes.c_void_p)]
class SystemGetInfo(ctypes.Structure):
    _fields_ = [("type", ctypes.c_int32), ("next", ctypes.c_void_p), ("formFactor", ctypes.c_int32)]
loader = ctypes.CDLL(sys.argv[1])
info = CreateInfo(type=3)
info.applicationInfo.applicationName = b"SlicerAstro probe"
info.applicationInfo.engineName = b"SlicerAstro"
info.applicationInfo.apiVersion = 1 << 48
instance = ctypes.c_uint64(0)
result = loader.xrCreateInstance(ctypes.byref(info), ctypes.byref(instance))
if result < 0:
    print("xrCreateInstance", result, flush=True)
    sys.exit(0)
systemId = ctypes.c_uint64(0)
result = loader.xrGetSystem(instance, ctypes.byref(SystemGetInfo(type=4, formFactor=1)), ctypes.byref(systemId))
loader.xrDestroyInstance(instance)
print("OK" if result >= 0 else f"xrGetSystem {result}", flush=True)
"""


def openXRLoaderPath():
    """The OpenXR loader of this application (loaded with
    SlicerVirtualReality), or "" (not found)."""
    if sys.platform.startswith("linux"):
        try:
            with open("/proc/self/maps") as maps:
                for line in maps:
                    fields = line.split()
                    if len(fields) >= 6 and "openxr_loader" in os.path.basename(fields[-1]):
                        return fields[-1]
        except OSError:
            pass
    elif sys.platform == "win32":
        import ctypes
        kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel32.GetModuleHandleW.restype = ctypes.c_void_p
        kernel32.GetModuleHandleW.argtypes = [ctypes.c_wchar_p]
        kernel32.GetModuleFileNameW.argtypes = [ctypes.c_void_p, ctypes.c_wchar_p, ctypes.c_uint32]
        handle = kernel32.GetModuleHandleW("openxr_loader.dll")
        if handle:
            buffer = ctypes.create_unicode_buffer(32768)
            if kernel32.GetModuleFileNameW(handle, buffer, len(buffer)):
                return buffer.value
    return ""


def _probeInterpreter():
    """The Python interpreter itself for the probe: PythonSlicer is a
    launcher that starts it as a child (killed, the launcher would leave it
    running). The application's environment (PYTHONHOME) serves it."""
    folder = os.path.dirname(sys.executable)
    for name in ("python-real", "python3", "python"):
        for candidate in (name, name + ".exe"):
            path = os.path.join(folder, candidate)
            if os.path.isfile(path):
                return path
    return sys.executable


def _killProbe(process):
    """Kills the probe and whatever it started; does not wait on its
    pipes (a child still holding them would block)."""
    try:
        if sys.platform == "win32":
            subprocess.run(["taskkill", "/F", "/T", "/PID", str(process.pid)], capture_output=True,
                           creationflags=0x08000000, timeout=5)
        else:
            import signal
            os.killpg(process.pid, signal.SIGKILL)
    except (OSError, subprocess.SubprocessError):
        pass
    try:
        process.kill()
        process.wait(timeout=2)
    except (OSError, subprocess.SubprocessError):
        pass
    for stream in (process.stdout, process.stderr):
        if stream is not None:
            stream.close()


def probeOpenXR(seconds=OPENXR_PROBE_SECONDS, waiting=None):
    """Asks the active OpenXR runtime for the headset in a process of its
    own, killed after `seconds`: the application is never blocked by a
    runtime that does not answer. waiting(): called while it waits (e.g.
    events processed), False cancels. A dict: ok, stage (answered,
    no-answer, error, cancelled, skipped), message."""
    loader = openXRLoaderPath()
    if not loader:
        return {"ok": True, "stage": "skipped", "message": "The OpenXR loader was not found: no probe."}
    interpreter = _probeInterpreter()
    options = {"stdout": subprocess.PIPE, "stderr": subprocess.PIPE, "text": True,
               "cwd": os.path.dirname(interpreter)}
    if sys.platform == "win32":
        options["creationflags"] = 0x08000000 | 0x00000200  # CREATE_NO_WINDOW, CREATE_NEW_PROCESS_GROUP
    else:
        options["start_new_session"] = True
    process = subprocess.Popen([interpreter, "-S", "-s", "-c", _PROBE_CODE, loader], **options)
    deadline = time.monotonic() + seconds
    while process.poll() is None:
        cancelled = waiting is not None and waiting() is False
        # the time is up at the deadline (>=): the clock of Windows advances by
        # steps of about 16 ms, with ">" the probe got one more wait (0.05 s)
        # after its time and its answer was taken (seconds=0: an answer, not
        # "no-answer")
        if cancelled or time.monotonic() >= deadline:
            _killProbe(process)
            if cancelled:
                return {"ok": False, "stage": "cancelled", "message": "Cancelled."}
            return {"ok": False, "stage": "no-answer",
                    "message": f"The OpenXR runtime did not answer in {seconds:g} s (is the headset connected "
                               "to it?)."}
        time.sleep(0.05)
    out, err = process.communicate()
    lines = out.strip().splitlines()
    answer = lines[-1] if lines else ""
    if answer == "OK":
        return {"ok": True, "stage": "answered", "message": "The OpenXR runtime sees the headset."}
    if answer:
        call, _, code = answer.partition(" ")
        name = _XR_RESULTS.get(int(code), code) if code.lstrip("-").isdigit() else code
        if name == "XR_ERROR_FORM_FACTOR_UNAVAILABLE":
            message = "The OpenXR runtime answered, but no headset is connected to it."
        else:
            message = f"The OpenXR runtime refused the connection ({call}: {name})."
    else:
        message = f"The probe of the OpenXR runtime failed (exit code {process.returncode})."
    lastError = err.strip().splitlines()[-1] if err.strip() else ""
    return {"ok": False, "stage": "error", "message": message, "error": lastError}


class SetupTest:
    """Connects to the headset with the chosen backend, shows a few frames,
    then disconnects; `finished(result)` with the dict of check() plus the
    connection (stage "connected" or "connection"). A session already in the
    headset is reported as it is, not interrupted. A plain Python object (see
    VRSession: no Python subclass of QObject)."""

    def __init__(self, name=None, seconds=3.0):
        self.name = name or backend()
        self.seconds = seconds
        self.callbacks = []
        self.result = None

    def start(self, callback=None):
        if callback is not None:
            self.callbacks.append(callback)
        result = check(self.name)
        if not result["ok"]:
            self.finish(result)
            return
        logic = slicer.modules.virtualreality.logic()
        if logic.GetVirtualRealityConnected():
            result.update(stage="connected", message=f"{result['message']} The headset is connected now "
                          "(virtual reality in use).")
            self.finish(result)
            return
        self.logic = logic
        self.base = result
        self.found = runtime(self.name)
        if self.name == "OpenXR":
            probe = probeOpenXR(waiting=lambda: slicer.app.processEvents(qt.QEventLoop.ExcludeUserInputEvents))
            if not probe["ok"]:
                self.base.update(ok=False, stage="connection", message=probe["message"],
                                 hint=hint(self.name, "connection", self.found))
                self.finish(self.base)
                return
        logic.SetVirtualRealityXRBackend(logicBackendId(self.name))
        logic.SetVirtualRealityConnected(True)
        error = self.connectionError()
        if error is not None:
            self.disconnect()
            self.base.update(ok=False, stage="connection", message=error,
                             hint=hint(self.name, "connection", self.found))
            self.finish(self.base)
            return
        logic.SetVirtualRealityActive(True)
        qt.QTimer.singleShot(int(self.seconds * 1000), self.conclude)

    def connectionError(self):
        if not self.logic.GetVirtualRealityConnected():
            node = self.logic.GetVirtualRealityViewNode()
            text = node.GetError() if node is not None and node.HasError() else ""
            return f"No connection to the headset{': ' + text if text else '.'}"
        node = self.logic.GetVirtualRealityViewNode()
        if node is not None and node.HasError():
            return f"No connection to the headset: {node.GetError()}"
        return None

    def conclude(self):
        error = self.connectionError()
        self.disconnect()
        if error is not None:
            self.base.update(ok=False, stage="connection", message=error,
                             hint=hint(self.name, "connection", self.found))
        else:
            self.base.update(stage="connected", message=f"{self.base['message']} The headset answered: "
                             "the 3D view was shown in it for a moment.")
        self.finish(self.base)

    def disconnect(self):
        self.logic.SetVirtualRealityActive(False)
        self.logic.SetVirtualRealityConnected(False)

    def finish(self, result):
        self.result = result
        for callback in self.callbacks:
            callback(result)


def startTest(page=None, name=None):
    """Runs the test for the settings page: the result goes to
    page.showVirtualRealityTestResult(ok, message, hint). Returns the test."""
    test = SetupTest(name)
    if page is not None:
        test.callbacks.append(lambda r: page.showVirtualRealityTestResult(bool(r["ok"]), r["message"], r["hint"]))
    # kept alive until it finishes (the QTimer of the connection)
    _running.append(test)
    test.callbacks.append(lambda r: _running.remove(test) if test in _running else None)
    test.start()
    return test


_running = []
