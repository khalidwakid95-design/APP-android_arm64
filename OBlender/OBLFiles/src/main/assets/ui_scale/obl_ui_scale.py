# OBL UI / Android usability normalizer (SA Groups / Blender 3.6 Android)
# Runs on every Blender launch from <scripts>/startup/obl_ui_scale.py
# - Respects the user's saved interface scale (default 1.20 on fresh install)
# - Opens render result and file browser in the main area (Maximized Area)
#   instead of separate fullscreen windows that cannot be closed on Android
# - Hides Blender's internal startup splash so restarts go straight to the scene
import bpy
import os
import time

UI_SCALE = 1.20
HOME = (os.environ.get("HOME") or "").strip().rstrip("/")
if not HOME:
    HOME = "/storage/emulated/0"
LOG = HOME + "/.config/oblender/logs/ui_scale.log"

_state = {"tries": 0}


def _register_bridge():
    """Register the hidden obl_bridge module before native dispatch imports it."""
    try:
        import importlib.util
        import sys
        if "obl_bridge" in sys.modules:
            return
        path = HOME + "/.config/oblender/obl_bridge.py"
        if not os.path.exists(path):
            return
        spec = importlib.util.spec_from_file_location("obl_bridge", path)
        if spec is None or spec.loader is None:
            return
        mod = importlib.util.module_from_spec(spec)
        sys.modules["obl_bridge"] = mod
        try:
            spec.loader.exec_module(mod)
        except Exception:
            sys.modules.pop("obl_bridge", None)
    except Exception:
        pass


_register_bridge()


def _log(msg):
    try:
        os.makedirs(os.path.dirname(LOG), exist_ok=True)
        if os.path.exists(LOG) and os.path.getsize(LOG) > 50000:
            try:
                os.replace(LOG, LOG + ".old")
            except Exception:
                pass
        with open(LOG, "a") as f:
            f.write("[%s] %s\n" % (time.strftime("%Y-%m-%d %H:%M:%S"), msg))
    except Exception:
        pass


def _apply():
    _state["tries"] += 1
    try:
        prefs = getattr(bpy.context, "preferences", None)
        if prefs is None:
            raise RuntimeError("preferences not available yet")
        view = prefs.view
        # ui_scale is intentionally NOT touched here: the default 1.20 is seeded
        # once by InstallOBLFiles, then the user's saved value from
        # Preferences > Interface > Resolution Scale is respected.
        try:
            if bool(getattr(view, "show_splash", False)):
                view.show_splash = False
                _log("show_splash -> False")
        except Exception as e:
            _log("show_splash failed: %r" % (e,))
        for attr in ("render_display_type", "filebrowser_display_type"):
            try:
                val = getattr(view, attr, "SCREEN")
                if val != "SCREEN":
                    setattr(view, attr, "SCREEN")
                    _log("%s %r -> 'SCREEN'" % (attr, val))
            except Exception as e:
                _log("%s failed: %r" % (attr, e))
        return None
    except Exception as e:
        if _state["tries"] == 1 or _state["tries"] == 20:
            _log("apply attempt %d failed: %r" % (_state["tries"], e))
        if _state["tries"] >= 60:
            return None
        return 0.25


def _register():
    try:
        if getattr(bpy, "_obl_ui_scale_active", False):
            return
        setattr(bpy, "_obl_ui_scale_active", True)
        if not bpy.app.timers.is_registered(_apply):
            bpy.app.timers.register(_apply, first_interval=0.05, persistent=True)
    except Exception as e:
        _log("register failed: %r" % (e,))


try:
    _register()
except Exception:
    pass
