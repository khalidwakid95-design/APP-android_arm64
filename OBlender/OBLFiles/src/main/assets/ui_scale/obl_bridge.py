# Minimal OBL bridge for Android lifecycle + background autosave (SA Groups).
# Installed hidden as <HOME>/.config/oblender/obl_bridge.py and pre-registered
# in sys.modules by the startup scripts, so native creator.cc can import it
# when Java calls OBLNativeActivity.oblDispatch("..."). Runs on render thread.
import bpy
import os
import time

HOME = (os.environ.get("HOME") or "").strip().rstrip("/")
if not HOME:
    HOME = "/storage/emulated/0"
ADIR = HOME + "/.config/oblender/autosave"
AUTOSAVE = ADIR + "/last_scene.blend"
PREV = ADIR + "/last_scene_prev.blend"
TMP = ADIR + "/last_scene_tmp.blend"
LOG = ADIR + "/bridge.log"


def _log(msg):
    try:
        os.makedirs(ADIR, exist_ok=True)
        if os.path.exists(LOG) and os.path.getsize(LOG) > 100000:
            try:
                os.replace(LOG, LOG + ".old")
            except Exception:
                pass
        with open(LOG, "a") as f:
            f.write("[%s] %s\n" % (time.strftime("%Y-%m-%d %H:%M:%S"), msg))
    except Exception:
        pass
    try:
        print("[OblBridge] " + msg)
    except Exception:
        pass


def _fallback_save():
    os.makedirs(ADIR, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=TMP, check_existing=False,
                                copy=True, compress=False)
    if not (os.path.exists(TMP) and os.path.getsize(TMP) > 100):
        raise RuntimeError("save produced no file")
    if os.path.exists(AUTOSAVE):
        try:
            os.replace(AUTOSAVE, PREV)
        except Exception:
            pass
    os.replace(TMP, AUTOSAVE)
    return os.path.getsize(AUTOSAVE)


def _save_now(reason="background"):
    hook = getattr(bpy, "_obl_guard_save_now", None)
    if not callable(hook):
        try:
            hook = bpy.app.driver_namespace.get("obl_guard_save_now")
        except Exception:
            hook = None
    if callable(hook):
        try:
            ok = hook(reason)
            _log("guard save_now(%s) -> %s" % (reason, ok))
            if ok:
                return
        except Exception as e:
            _log("guard hook failed: %r" % (e,))
    try:
        size = _fallback_save()
        _log("fallback save (%s) ok: %d bytes" % (reason, size))
    except Exception as e:
        _log("fallback save (%s) failed: %r" % (reason, e))


def handle(command):
    if not command:
        return
    if command == "autosave_now":
        _save_now("background")
        return
    if command.startswith("python:"):
        code = command[len("python:"):]
        try:
            exec(code, {"bpy": bpy, "__name__": "__obl_bridge__"})
        except Exception as e:
            _log("python command failed: %r" % (e,))
        return
    # Unknown commands are ignored; other UI bridge features are optional.
