#!/usr/bin/env python3
"""Patch hardcoded paths inside the prebuilt libblender.so.

The prebuilt native library still writes Blender logs and fallbacks to the
shared-storage root / legacy app folder. Since v0.0.8 Blender's HOME is the
shared-storage root itself, so those files must not litter it:

  log.log                              -> .log
  error.log                            -> .err.log
  %s/blender_crash.log                 -> %s/.config/obl/crash
  /storage/emulated/0/com.epai.oblender/  -> /data/user/0/com.epai.oblender/cache/
  /storage/emulated/0/com.epai.oblender   -> /data/user/0/com.epai.oblender/cache
  /sdcard/com.epai.oblender/blender_crash.log -> /data/user/0/com.epai.oblender/files/crash

Each pattern must occur exactly once; the replacement is NUL padded so no
string offsets (and therefore ARM64 PC-relative references) change.
"""
import sys

PATCHES = [
    (b"log.log\x00", b".log\x00"),
    (b"error.log\x00", b".err.log\x00"),
    (b"%s/blender_crash.log\x00", b"%s/.config/obl/crash\x00"),
    (b"/storage/emulated/0/com.epai.oblender/\x00", b"/data/user/0/com.epai.oblender/cache/\x00"),
    (b"/storage/emulated/0/com.epai.oblender\x00", b"/data/user/0/com.epai.oblender/cache\x00"),
    (b"/sdcard/com.epai.oblender/blender_crash.log\x00", b"/data/user/0/com.epai.oblender/files/crash\x00"),
]


def main():
    if len(sys.argv) != 2:
        print("usage: patch_libblender.py <libblender.so>", file=sys.stderr)
        return 2
    path = sys.argv[1]
    with open(path, "rb") as f:
        data = bytearray(f.read())

    for old, new in PATCHES:
        if len(new) > len(old):
            raise SystemExit(f"replacement longer than pattern: {old!r} -> {new!r}")
        count = bytes(data).count(old)
        if count != 1:
            raise SystemExit(f"expected exactly 1 occurrence of {old!r}, found {count}")
        off = bytes(data).find(old)
        padded = new + b"\x00" * (len(old) - len(new))
        data[off:off + len(old)] = padded
        print(f"patched {old!r} at 0x{off:x} -> {new!r}")

    with open(path, "wb") as f:
        f.write(data)
    # Verify no original literal remains.
    blob = bytes(data)
    for old, _ in PATCHES:
        if old in blob:
            raise SystemExit(f"old pattern still present after patch: {old!r}")
    print(f"OK: {path} ({len(data)} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
