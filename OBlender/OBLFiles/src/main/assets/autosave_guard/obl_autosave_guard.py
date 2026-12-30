# OBL Autosave Guard (Blender 3.6 / Android)
# Auto-runs on every Blender launch when installed in <scripts>/startup/obl_autosave_guard.py
# - Periodically saves a backup copy of the scene to <HOME>/.config/oblender/autosave/
# - On a fresh restart (pristine default cube scene) reopens the last backup automatically
# - Saves immediately when Android backgrounds the app (Android -> obl_bridge -> save hook)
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
LOG = ADIR + "/guard.log"
TICK = 3.0
MIN_GAP = 6.0
DEFAULT_NAMES = {"Cube", "Camera", "Light"}

_state = {"dirty": False, "last_save": 0.0, "recover": True, "tries": 0,
          "busy": False, "started": False}
GUARD_VERSION = "5"


def _register_bridge():
    """Register hidden obl_bridge so creator.cc's `import obl_bridge` works
    even though no obl_bridge.py exists in the shared-storage root."""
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


def _already_active():
    try:
        if getattr(bpy, "_obl_autosave_guard_active", False):
            return True
        setattr(bpy, "_obl_autosave_guard_active", True)
        return False
    except Exception:
        return False


def _log(msg):
    try:
        os.makedirs(ADIR, exist_ok=True)
        p = LOG
        if os.path.exists(p) and os.path.getsize(p) > 300000:
            try:
                os.replace(p, p + ".old")
            except Exception:
                pass
        with open(p, "a") as f:
            f.write("[%s] %s\n" % (time.strftime("%Y-%m-%d %H:%M:%S"), msg))
    except Exception:
        pass
    try:
        print("[AutosaveGuard] " + msg)
    except Exception:
        pass


def _mark_dirty(*_args):
    if not _state["busy"]:
        _state["dirty"] = True


try:
    _mark_dirty = bpy.app.handlers.persistent(_mark_dirty)
except Exception:
    pass


def _names():
    try:
        return [o.name for o in bpy.data.objects][:10]
    except Exception:
        return []


def _pristine_default():
    try:
        if bpy.data.filepath:
            return False
        names = {o.name for o in bpy.data.objects}
        return len(names) <= 3 and names.issubset(DEFAULT_NAMES)
    except Exception:
        return False


def _do_save(reason="auto"):
    if _state["busy"]:
        return False
    _state["busy"] = True
    ok = False
    try:
        os.makedirs(ADIR, exist_ok=True)
        try:
            bpy.ops.wm.save_as_mainfile(filepath=TMP, check_existing=False,
                                        copy=True, compress=False)
        except Exception as e:
            _log("save op failed (%s): %r" % (reason, e))
            return False
        if not (os.path.exists(TMP) and os.path.getsize(TMP) > 100):
            _log("save produced no file (%s)" % reason)
            return False
        try:
            if os.path.exists(AUTOSAVE):
                os.replace(AUTOSAVE, PREV)
        except Exception:
            pass
        os.replace(TMP, AUTOSAVE)
        _state["last_save"] = time.time()
        _state["dirty"] = False
        ok = True
        _log("saved (%s): %d objects, %d bytes" %
             (reason, len(bpy.data.objects), os.path.getsize(AUTOSAVE)))
    except Exception as e:
        _log("save failed (%s): %r" % (reason, e))
    finally:
        _state["busy"] = False
        try:
            if os.path.exists(TMP):
                os.remove(TMP)
        except Exception:
            pass
    return ok


def _save_now(reason="background"):
    """Called from Android lifecycle (onPause) through obl_bridge."""
    try:
        if _state["busy"]:
            _log("save_now skipped (%s): busy" % reason)
            return False
        return _do_save(reason)
    except Exception as e:
        _log("save_now failed (%s): %r" % (reason, e))
        return False


def _publish_hook():
    try:
        setattr(bpy, "_obl_guard_save_now", _save_now)
    except Exception:
        pass
    try:
        bpy.app.driver_namespace["obl_guard_save_now"] = _save_now
    except Exception:
        pass


def _try_recover():
    _state["tries"] += 1
    try:
        if bpy.context.window is None:
            return False
        if not os.path.exists(AUTOSAVE):
            _state["recover"] = False
            _log("fresh start (no autosave yet) | objects=%s filepath=%r" %
                 (_names(), bpy.data.filepath))
            return True
        if not _pristine_default():
            _state["recover"] = False
            _log("no auto-restore: scene already has work | objects=%s filepath=%r" %
                 (_names(), bpy.data.filepath))
            return True
        _state["busy"] = True
        try:
            _log("auto-restoring autosave ...")
            bpy.ops.wm.open_mainfile(filepath=AUTOSAVE, load_ui=True, use_scripts=False)
        finally:
            _state["busy"] = False
        _publish_hook()
        _state["dirty"] = False
        _state["last_save"] = time.time()
        _state["recover"] = False
        _log("auto-restore OK: %d objects" % len(bpy.data.objects))
        return True
    except Exception as e:
        _log("auto-restore attempt %d error: %r" % (_state["tries"], e))
        if _state["tries"] >= 5:
            _state["recover"] = False
            return True
        return False


def _tick():
    try:
        if _state["recover"]:
            if not _try_recover():
                return 3.0
        if _state["busy"] or not _state["dirty"]:
            return TICK
        scr = getattr(bpy.context, "screen", None)
        if scr is not None and getattr(scr, "is_animation_playing", False):
            return TICK
        try:
            if bpy.app.is_job_running("RENDER"):
                return TICK
        except Exception:
            pass
        if time.time() - _state["last_save"] >= MIN_GAP:
            _do_save("timer")
    except Exception as e:
        _log("tick error: %r" % (e,))
    return TICK


def _start():
    if _state["started"]:
        return
    _state["started"] = True
    if _already_active():
        _log("another guard already active; skipping duplicate (%s)" % __file__)
        return
    _publish_hook()
    try:
        os.makedirs(ADIR, exist_ok=True)
    except Exception:
        pass
    for hname in ("depsgraph_update_post", "undo_post", "redo_post"):
        try:
            hl = getattr(bpy.app.handlers, hname)
            if _mark_dirty not in hl:
                hl.append(_mark_dirty)
        except Exception:
            pass
    try:
        if not bpy.app.timers.is_registered(_tick):
            bpy.app.timers.register(_tick, first_interval=2.0, persistent=True)
    except Exception as e:
        _log("timer register failed: %r" % (e,))
    try:
        _log("guard v%s started (%s) | objects=%s filepath=%r autosave_exists=%s" %
             (GUARD_VERSION, __file__, _names(), bpy.data.filepath, os.path.exists(AUTOSAVE)))
    except Exception:
        _log("guard v%s started (%s) | autosave_exists=%s" %
             (GUARD_VERSION, __file__, os.path.exists(AUTOSAVE)))
    try:
        _log("paths: scripts=%r config=%r" %
             (bpy.utils.user_resource('SCRIPTS'), bpy.utils.user_resource('CONFIG')))
    except Exception:
        pass


def register():
    _start()


def unregister():
    try:
        if bpy.app.timers.is_registered(_tick):
            bpy.app.timers.unregister(_tick)
    except Exception:
        pass


try:
    _start()
except Exception as _e:
    _log("start failed: %r" % (_e,))
