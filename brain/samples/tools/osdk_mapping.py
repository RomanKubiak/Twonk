#!/usr/bin/env python3
"""Write brain/samples/osdk/osdk-map.sfz: the groups and regions of the Open Source Drum Kit, for
build_packs.py to make the "osdk" pack from.

Run once. Its output is committed, so building the pack needs only the samples, not this script.
It is kept to show where every line comes from.

Sources:
- The samples: https://github.com/crabacus/the-open-source-drumkit (Real Music Media, public
  domain). build_packs.py fetches them at the commit pinned there.
- The mapping: BaardW's "TheOpenSourceDrumKit-Complete-V1.sfz" (2010, public domain, from the KVR
  thread https://www.kvraudio.com/forum/viewtopic.php?t=277132). It ships with the same samples
  under their original names in
  http://download.linuxaudio.org/musical-instrument-libraries/sfz/the_open_source_drumkit.tar.7z.
  The GitHub repository renamed the files. Every one of its 754 distinct samples is byte-identical
  to one in that archive, so each sample= is translated by its MD5.

What changes against Baard's kit:
- Paths: the GitHub names, with forward slashes.
- Note names become numbers (C4 = 60, so Baard's B1 is GM's 35).
- Typos: "hirand= 1" loses its space, as liquidsfz fails to parse the file at it.
- "ampeg attack=..." is dropped. The space made it a no-op in every player, so the kit sounds as
  Baard heard it.
- Note 40: Baard's second snare (the same samples as 38, for two-handed playing on a keyboard)
  becomes his one-hand butt-end snare (2-OSDk-Snare-ButtEnd-1Hnd.sfz), top and bottom mics.
- Added, as Baard left them out:
  - snares off on 33 (top and bottom mics, the pairs by number);
  - the gong on 28-31 (mallet, wood stick, metal stick, metal scrape).
  Their samples are spread over velocity in order of their measured level (sox: RMS of the first
  150 ms).

    python3 -I osdk_mapping.py BAARD_DIR KIT_DIR
      BAARD_DIR  the_open_source_drumkit/ unpacked from the linuxaudio.org archive
      KIT_DIR    a checkout of the GitHub repository
"""
import hashlib
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(os.path.dirname(HERE), "osdk", "osdk-map.sfz")


def md5s(root):
    """md5 -> path relative to root (forward slashes), for every WAV under it."""
    out = {}
    for dirpath, _, files in os.walk(root):
        for f in sorted(files):
            if f.lower().endswith(".wav"):
                p = os.path.join(dirpath, f)
                with open(p, "rb") as fh:
                    out.setdefault(hashlib.md5(fh.read()).hexdigest(), os.path.relpath(p, root).replace(os.sep, "/"))
    return out


def groups(text):
    """An SFZ's text as (header, [region lines]) per <group>, with comments kept on the header."""
    out, lead = [], []
    for block in re.split(r"(?=<group>)", text):
        lines = block.strip().split("\n")
        tail = []   # the comments after a group's last region introduce the next group
        while lines and (lines[-1].lstrip().startswith("//") or not lines[-1].strip()):
            tail.insert(0, lines.pop())
        block = "\n".join(lines)
        if block.startswith("<group>"):
            head, *regions = re.split(r"(?=<region>)", block)
            out.append(["\n".join(lead + [head.strip()]).strip(), [r.strip() for r in regions]])
        lead = [t for t in tail if t.strip()]
    return out


def key_of(header):
    m = re.search(r"\bkey=(\S+)", header)
    if not m:
        return None
    k = m.group(1)
    if k.isdigit():
        return int(k)
    names = {"C": 0, "C#": 1, "D": 2, "D#": 3, "E": 4, "F": 5, "F#": 6, "G": 7, "G#": 8, "A": 9, "A#": 10, "B": 11}
    m = re.fullmatch(r"([A-G]#?)(-?\d)", k)
    return names[m.group(1)] + 12 * (int(m.group(2)) + 1)


def level(path):
    """RMS level in dB of the first 150 ms."""
    out = subprocess.run(["sox", path, "-n", "trim", "0", "0.15", "stats"], capture_output=True, text=True).stderr
    m = re.search(r"RMS lev dB\s+(-?[\d.]+|-inf)", out)
    return float(m.group(1)) if m and m.group(1) != "-inf" else -200.0


def spread(files, kit):
    """[(file, lovel, hivel)] for files spread over velocity 1-127, quietest first."""
    files = sorted(files, key=lambda f: level(os.path.join(kit, f)))
    n = len(files)
    return [(f, 1 + (k * 127) // n, (k + 1) * 127 // n) for k, f in enumerate(files)]


def numbered(kit, folder, stem):
    """The files folder/stem<N>.wav, by N."""
    rx = re.compile(re.escape(stem) + r"(\d+)\.wav$")
    found = [(int(m.group(1)), f) for f in os.listdir(os.path.join(kit, folder)) if (m := rx.match(f))]
    return [folder + "/" + f for _, f in sorted(found)]


def main(baard, kit):
    to_kit = {}
    theirs = md5s(kit)
    for h, rel in md5s(baard).items():
        if h in theirs:
            to_kit[rel] = theirs[h]
    for dirpath, _, files in os.walk(baard):   # duplicates in the archive: every name, not just one per md5
        for f in files:
            if f.lower().endswith(".wav"):
                p = os.path.join(dirpath, f)
                with open(p, "rb") as fh:
                    h = hashlib.md5(fh.read()).hexdigest()
                if h in theirs:
                    to_kit[os.path.relpath(p, baard).replace(os.sep, "/")] = theirs[h]

    def read(name):
        with open(os.path.join(baard, name), encoding="latin-1") as f:
            return f.read().replace("\r\n", "\n").replace("\r", "\n")

    def translate(line):
        def sample(m):
            rel = m.group(1).strip().replace("\\", "/")
            if rel not in to_kit:
                raise SystemExit(f"no GitHub file for {rel}")
            return "sample=" + to_kit[rel]
        line = re.sub(r"sample=([^\n]+?\.wav)", sample, line, flags=re.I)
        line = re.sub(r"\s*ampeg attack=\S+", "", line)
        line = re.sub(r"(\w)=[ \t]+(?=\S)", r"\1=", line)   # "hirand= 1": liquidsfz stops at it
        line = re.sub(r"\bkey=([A-G]#?-?\d)\b", lambda m: f"key={key_of('key=' + m.group(1))}", line)   # C4 = 60
        return re.sub(r"[ \t]+$", "", line, flags=re.M)

    complete = groups(read("TheOpenSourceDrumKit-Complete-V1.sfz"))
    buttend = [g for g in groups(read("2-OSDk-Snare-ButtEnd-1Hnd.sfz")) if key_of(g[0]) == 38]
    if len(buttend) != 2:
        raise SystemExit(f"expected the butt end's top and bottom groups on 38, found {len(buttend)}")

    out = ["// The Open Source Drum Kit by Real Music Media, mapped by BaardW (v1.0, Feb 2010), both public domain.",
           "// Generated by brain/samples/tools/osdk_mapping.py - see there for every change against Baard's kit.",
           "// Paths are relative to the kit (https://github.com/crabacus/the-open-source-drumkit).", ""]
    kept = 0
    for head, regions in complete:
        if key_of(head) == 40:   # Baard's second snare: replaced by the butt end below
            continue
        out.append(translate(head))
        out += [translate(r) for r in regions]
        out.append("")
        kept += 1
    out.append("// SNARE BUTT END (Baard's 2-OSDk-Snare-ButtEnd-1Hnd.sfz, top and bottom mic), on 40")
    for head, regions in buttend:
        notes = [line for line in head.split("\n") if line.lstrip().startswith("//")]
        group = " ".join(line.strip() for line in head.split("\n") if not line.lstrip().startswith("//"))
        out += notes + [translate(re.sub(r"\bkey=38\b", "key=40", group))]
        out += [translate(r) for r in regions]
        out.append("")

    # snares off: top and bottom mic of the same hit share their number; ordered by the top mic
    tops = numbered(kit, "snare", "snare-top-off")
    bottoms = {int(re.search(r"(\d+)\.wav$", b).group(1)): b for b in numbered(kit, "snare", "snare-bottom-off")}
    zones = spread(tops, kit)
    out.append("// SNARES OFF (added: the level-ordered hits, top mic and its bottom mic), on 33")
    out.append("<group> key=33 loop_mode=one_shot volume=0 pan=0")
    out += [f"<region> sample={f} lovel={lo} hivel={hi}" for f, lo, hi in zones]
    out.append("")
    out.append("<group> key=33 loop_mode=one_shot volume=-8 pan=0")
    for f, lo, hi in zones:
        n = int(re.search(r"(\d+)\.wav$", f).group(1))
        if n in bottoms:
            out.append(f"<region> sample={bottoms[n]} lovel={lo} hivel={hi}")
    out.append("")

    out.append("// GONG (added: each way of playing it, its hits ordered by level), on 28-31")
    for note, stem, name in ((28, "mallet-hit", "mallet"), (29, "wood-stick-hit", "wood stick"),
                             (30, "metal-stick", "metal stick"), (31, "metal-stick-scrape", "metal stick scrape")):
        out.append(f"// gong, {name}")
        out.append(f"<group> key={note} loop_mode=one_shot volume=-6 pan=0")
        out += [f"<region> sample={f} lovel={lo} hivel={hi}" for f, lo, hi in spread(numbered(kit, "gong", stem), kit)]
        out.append("")

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", newline="\n") as f:
        f.write("\n".join(out))
    regions = sum(1 for line in out if line.startswith("<region>"))
    print(f"{OUT}: {kept} of Baard's groups, butt end, snares off, gong - {regions} regions")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    main(sys.argv[1], sys.argv[2])
