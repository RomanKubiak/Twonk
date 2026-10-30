#!/usr/bin/env python3
"""Build SFZ instrument packs from the drum-machine sample zips in samples/.

For each <pack>.zip this extracts the WAVs to packs/<pack>/wav/ and writes one SFZ per drum voice
to packs/<pack>/instruments/<pack>_<voice>.sfz. Every sample variation is placed on its own key
(from MIDI 36 up) so a track selects the variation by note. A catalog is written to packs.toml.

The zips stay the source of truth; packs/ is regenerated and git-ignored.

    python3 -I build_packs.py            # build every pack
    python3 -I build_packs.py tr808      # build one pack by id

liquidsfz (and libsndfile) load the WAVs at playback, so the samples are kept at their original
rate/bit depth - no audio processing here.
"""
import os
import re
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
SAMPLES = os.path.dirname(HERE)
PACKS_DIR = os.path.join(SAMPLES, "packs")

# Instrument code (folder name or filename prefix) -> readable label. Only a display hint; the SFZ
# filename uses the raw code so it is always unique and collision-free. Unknown codes keep the code.
VOICE_NAMES = {
    "BD": "kick", "BT": "kick", "SD": "snare", "ST": "snare", "RS": "rim", "RM": "rim",
    "CP": "clap", "CL": "clave", "MA": "maracas", "CB": "cowbell", "CY": "cymbal",
    "CR": "crash", "RD": "ride", "OH": "openhat", "CH": "closedhat", "HH": "hat",
    "HAT": "hat", "LT": "lotom", "MT": "midtom", "HT": "hitom", "TOM": "tom",
    "LC": "loconga", "MC": "midconga", "HC": "hiconga", "SH": "shaker", "TB": "tamb",
}

# How to derive the instrument code from each pack's filenames:
#   folder  - the per-voice subfolder (e.g. TR808WAV/BD/..)      [default when foldered]
#   word    - instrument is a word: after the last '_' (DT_Clap) or after leading digits (606CHAT),
#             else the leading letters (BT0A0D0 -> BT)            [default when flat]
#   prefix2 - the first two letters are a fixed instrument code, the rest are parameters (TR-909)
PACK_STRATEGY = {"tr909": "prefix2"}


def voice_name(code):
    return VOICE_NAMES.get(code.upper(), code.lower())


def common_top(names):
    """The single top-level folder shared by every entry, or '' if there is none."""
    tops = {n.split("/", 1)[0] for n in names if "/" in n}
    only = {n for n in names if "/" not in n}
    return next(iter(tops)) if len(tops) == 1 and not only else ""


def voice_of(rel, strategy):
    """Instrument code for a WAV under the pack's naming strategy (see PACK_STRATEGY)."""
    if strategy == "folder":
        return os.path.basename(os.path.dirname(rel)) or "misc"
    stem = os.path.splitext(os.path.basename(rel))[0]
    if strategy == "prefix2":
        match = re.match(r"[A-Za-z]+", stem)
        return (match.group(0) if match else "misc")[:2]
    # "word": the instrument is a whole word
    if "_" in stem:
        head, tail = stem.rsplit("_", 1)
        if not tail.isdigit():
            return tail  # DT_Clap -> Clap
        stem = head      # bass_drum_505 -> fall through to the leading word of "bass_drum"
    match = re.match(r"[A-Za-z]+", re.sub(r"^[^A-Za-z]+", "", stem))  # drop a leading digit/kit prefix
    return match.group(0) if match else "misc"


def build_pack(zip_path, pack_id):
    out = os.path.join(PACKS_DIR, pack_id)
    wav_dir = os.path.join(out, "wav")
    inst_dir = os.path.join(out, "instruments")
    os.makedirs(wav_dir, exist_ok=True)
    os.makedirs(inst_dir, exist_ok=True)

    with zipfile.ZipFile(zip_path) as zf:
        wavs = [n for n in zf.namelist() if n.lower().endswith(".wav") and not n.endswith("/")]
        strip = common_top(wavs)
        rels = [n[len(strip) + 1:] if strip and n.startswith(strip + "/") else n for n in wavs]
        # default: group by folder when the pack is foldered, else treat the instrument as a word
        foldered = any("/" in rel for rel in rels)
        strategy = PACK_STRATEGY.get(pack_id, "folder" if foldered else "word")

        groups = {}  # instrument code -> list of wav paths relative to wav/
        for name, rel in zip(wavs, rels):
            target = os.path.join(wav_dir, rel)
            os.makedirs(os.path.dirname(target), exist_ok=True)
            with zf.open(name) as src, open(target, "wb") as dst:
                dst.write(src.read())
            groups.setdefault(voice_of(rel, strategy), []).append(rel)

    instruments = []
    for code in sorted(groups):
        files = sorted(groups[code])
        inst_id = code.lower()  # the raw code keeps the filename unique (no name collisions)
        sfz_name = f"{pack_id}_{inst_id}.sfz"
        lines = [
            f"// {pack_id} {voice_name(code)} ({code}) - {len(files)} variation(s), one per key from 36",
            "<control>",
            "default_path=../wav/",
            "<global>",
            "ampeg_attack=0.001 ampeg_release=0.02 loop_mode=one_shot",
        ]
        for i, rel in enumerate(files):
            key = 36 + i
            lines.append(f"<region> sample={rel} key={key} pitch_keycenter={key}")
        with open(os.path.join(inst_dir, sfz_name), "w") as f:
            f.write("\n".join(lines) + "\n")
        instruments.append({"id": inst_id, "name": voice_name(code),
                            "sfz": f"instruments/{sfz_name}", "count": len(files)})

    return instruments


def main(argv):
    wanted = set(argv[1:])
    os.makedirs(PACKS_DIR, exist_ok=True)
    catalog = []
    zips = sorted(f for f in os.listdir(SAMPLES) if f.endswith(".zip"))
    for zip_name in zips:
        pack_id = os.path.splitext(zip_name)[0]
        if wanted and pack_id not in wanted:
            continue
        zip_path = os.path.join(SAMPLES, zip_name)
        instruments = build_pack(zip_path, pack_id)
        total = sum(inst["count"] for inst in instruments)
        print(f"{pack_id}: {len(instruments)} instruments, {total} samples")
        catalog.append((pack_id, zip_name, instruments))

    with open(os.path.join(PACKS_DIR, "packs.toml"), "w") as f:
        f.write("# Generated by tools/build_packs.py - catalog of SFZ instrument packs.\n")
        for pack_id, zip_name, instruments in catalog:
            f.write(f"\n[{pack_id}]\n")
            f.write(f'source = "{zip_name}"\n')
            ids = ", ".join(f'"{inst["id"]}"' for inst in instruments)
            f.write(f"instruments = [{ids}]\n")
            for inst in instruments:
                f.write(f'\n[{pack_id}.{inst["id"]}]\n')
                f.write(f'name = "{inst["name"]}"\n')
                f.write(f'sfz = "{inst["sfz"]}"\n')
                f.write(f'variations = {inst["count"]}\n')
    print(f"catalog -> {os.path.join(PACKS_DIR, 'packs.toml')}")


if __name__ == "__main__":
    main(sys.argv)
