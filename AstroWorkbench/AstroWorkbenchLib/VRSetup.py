"""Virtual reality: is this computer ready for the headset?

The checks of the "Virtual reality" card of the settings: SlicerVirtualReality
installed, the runtime of the chosen backend (OpenXR or SteamVR) found, and a
connection to the headset. The runtime is looked up as the OpenXR loader and
SteamVR do, without starting them.
"""

import json
import os
import sys

import qt
import slicer

SETTINGS_BACKEND = "SlicerAstro/VR/Backend"
# the same keys as qSlicerAstroSettingsPage
SETTINGS_HAND_GESTURES = "SlicerAstro/VR/HandGestures"
SETTINGS_PASSTHROUGH = "SlicerAstro/VR/Passthrough"
SETTINGS_HINTS = "SlicerAstro/VR/Hints"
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


def hint(name):
    """What to do when the runtime or the headset is missing."""
    if name == "SteamVR":
        return "Install Steam and SteamVR, start SteamVR once, then connect the headset."
    if sys.platform.startswith("linux"):
        return ("Start an OpenXR runtime: WiVRn (Meta Quest and other standalone headsets: start the WiVRn "
                "server, then the WiVRn app in the headset) or Monado (headsets on the cable).")
    return ("Make the software of the headset the active OpenXR runtime (Meta Horizon Link, SteamVR, "
            "Windows Mixed Reality) and connect the headset.")


# ----------------------------------------------------------------------------
def check(name=None):
    """The checks that need no connection: a dict with ok, stage (module,
    runtime, ready), backend, runtime, message, hint."""
    name = name or backend()
    result = {"ok": False, "backend": name, "runtime": "", "message": "", "hint": ""}
    if not moduleAvailable():
        result.update(stage="module", message="Virtual reality is not available: SlicerVirtualReality is "
                      "not installed (it does not exist for macOS).",
                      hint="On Linux and Windows install the SlicerVirtualReality extension.")
        return result
    found = runtime(name)
    result["runtime"] = found["name"]
    result["manifest"] = found["manifest"]
    result["library"] = found["library"]
    if not found["found"]:
        result.update(stage="runtime", message=found["message"], hint=hint(name))
        return result
    result.update(ok=True, stage="ready", message=found["message"])
    return result


class SetupTest(qt.QObject):
    """Connects to the headset with the chosen backend, shows a few frames,
    then disconnects; `finished(result)` with the dict of check() plus the
    connection (stage "connected" or "connection"). A session already in the
    headset is reported as it is, not interrupted."""

    def __init__(self, name=None, seconds=3.0, parent=None):
        qt.QObject.__init__(self, parent)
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
        logic.SetVirtualRealityXRBackend(logicBackendId(self.name))
        logic.SetVirtualRealityConnected(True)
        error = self.connectionError()
        if error is not None:
            self.disconnect()
            self.base.update(ok=False, stage="connection", message=error, hint=hint(self.name))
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
            self.base.update(ok=False, stage="connection", message=error, hint=hint(self.name))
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
