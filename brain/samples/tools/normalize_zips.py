#!/usr/bin/env python3
"""One-shot: repack the raw drum-machine zips into clean <packid>.zip archives.

Normalizes the internal paths: strips the redundant wrapper folder, lowercases the .wav extension,
and replaces spaces and other shell/SFZ-unsafe characters with '_'. Writes <packid>.zip next to the
originals; the originals are removed afterwards (see the caller). Run once.

    python3 -I normalize_zips.py
"""
import os
import re
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
SAMPLES = os.path.dirname(HERE)

# original zip filename -> clean pack id
PACK_IDS = {
    "TR808all.zip": "tr808", "TR909all.zip": "tr909", "tr505.zip": "tr505",
    "tr606kit.zip": "tr606", "tr707.zip": "tr707", "tr727.zip": "tr727",
    "roland-tr626.zip": "tr626", "linndrum.zip": "linndrum", "cr8kkit.zip": "cr8000",
    "Drumtraks.zip": "drumtraks", "sc-tom.zip": "sctom", "Roland R8 MKII.zip": "r8mk2",
    "attack free.zip": "attackfree",
}


def clean(component):
    """Make one path component shell/SFZ-safe."""
    return re.sub(r"[^A-Za-z0-9._-]+", "_", component).strip("_") or "x"


def common_top(names):
    """The single top-level folder shared by every entry, or '' if there is none."""
    tops = {n.split("/", 1)[0] for n in names if "/" in n}
    only = {n for n in names if "/" not in n}
    return next(iter(tops)) if len(tops) == 1 and not only else ""


def norm_path(path, strip):
    rel = path[len(strip) + 1:] if strip and path.startswith(strip + "/") else path
    parts = rel.split("/")
    base, ext = os.path.splitext(parts[-1])
    parts = [clean(p) for p in parts[:-1]] + [clean(base) + ext.lower()]
    return "/".join(parts)


def main():
    for old_name, pack_id in sorted(PACK_IDS.items()):
        src = os.path.join(SAMPLES, old_name)
        if not os.path.exists(src):
            print(f"skip {pack_id}: {old_name} missing")
            continue
        with zipfile.ZipFile(src) as zin:
            wavs = [n for n in zin.namelist() if n.lower().endswith(".wav") and not n.endswith("/")]
            data = [(n, zin.read(n)) for n in wavs]
        strip = common_top([n for n, _ in data])

        dst = os.path.join(SAMPLES, pack_id + ".zip")
        tmp = dst + ".tmp"
        seen = set()
        with zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED) as zout:
            for name, blob in data:
                out = norm_path(name, strip)
                if out in seen:  # keep names unique after cleaning
                    base, ext = os.path.splitext(out)
                    i = 2
                    while f"{base}_{i}{ext}" in seen:
                        i += 1
                    out = f"{base}_{i}{ext}"
                seen.add(out)
                zout.writestr(out, blob)
        os.replace(tmp, dst)
        print(f"{old_name} -> {pack_id}.zip ({len(data)} wavs)")


if __name__ == "__main__":
    main()
