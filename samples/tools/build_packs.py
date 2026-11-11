#!/usr/bin/env python3
"""Build one SFZ per drum machine from the sample zips in samples/.

For each <machine>.zip this extracts the WAVs to packs/<machine>/wav/ and writes a single
packs/<machine>/<machine>.sfz. Each sound (kick, snare, hat, ...) gets its own note from MIDI 36
up, and that sound's variations are spread across the note's velocity range 0-127 linearly - so
the track's note velocity selects the variation. A sidecar packs/<machine>/<machine>.sounds lists
"<note>\t<name>\t<variations>" per sound (read by the app to build the sound picker), and a
catalog is written to packs.toml.

Each SFZ opens with a <groovecan> XML block inside // comments (comments so every SFZ player,
including liquidsfz, ignores it): the machine's display and short name, the colour of each aspect
of a track that plays it, and per sound a short name plus the colours that differ. The palettes are
in MACHINE_STYLES below, modelled on each device's case and key colours.

The zips stay the source of truth; packs/ is regenerated and git-ignored.

    python3 -I build_packs.py            # build every machine
    python3 -I build_packs.py tr808      # build one machine by id

The WAVs are resampled to 48 kHz (the rate the core runs at) with sox's very high quality
linear-phase converter and written as 24-bit, so nothing is requantized. An unpitched hit then
plays its samples exactly, without the real-time interpolation that a 44.1 kHz file would need.
Needs sox; without it the files keep their original rate (and the core interpolates them).
"""
import os
import re
import shutil
import subprocess
import sys
import wave
import zipfile

TARGET_RATE = 48000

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


# Per machine: display name, short name (max 4 chars) and palette, after the real device.
#   body - the case colour; it only tints the row, which stays close to the app's own light theme
#   keys - on-step colours per sound family: kick+snare, toms+congas, percussion, hats+cymbals
MACHINE_STYLES = {
    "tr808": ("TR-808", "808", dict(body="#2B2926",
                                    keys=("#D9381E", "#EE8A1C", "#EFC52C", "#E9E0C8"))),
    "tr909": ("TR-909", "909", dict(body="#C9C6BE",
                                    keys=("#E8501F", "#F07F2E", "#3A3A38", "#6B6A66"))),
    "tr707": ("TR-707", "707", dict(body="#D8D6CF",
                                    keys=("#D9672B", "#2F5FA8", "#7A8FA8", "#3C4656"))),
    "tr727": ("TR-727", "727", dict(body="#D5D8D2",
                                    keys=("#1D8A83", "#D9672B", "#2B9FB0", "#3C4A4C"))),
    "tr606": ("TR-606", "606", dict(body="#BFC1BD",
                                    keys=("#D1322A", "#E2672C", "#F0F0EA", "#E6B62E"))),
    "tr505": ("TR-505", "505", dict(body="#DAD6CC",
                                    keys=("#3C6EB4", "#D9502E", "#E3A92B", "#4C5560"))),
    "tr626": ("TR-626", "626", dict(body="#34383F",
                                    keys=("#3FB5B0", "#E5933A", "#E2D04C", "#D8DDE2"))),
    "r8mk2": ("R-8 MKII", "R8", dict(body="#26282B",
                                     keys=("#9BBF5A", "#C8CDD2", "#E0703A", "#76A8C4"))),
    "linndrum": ("LINNDRUM", "LINN", dict(body="#201C18",
                                          keys=("#D2392B", "#E0B15A", "#3E9E6B", "#E8E2D2"))),
    "drumtraks": ("DRUMTRAKS", "DTRK", dict(body="#24262B",
                                            keys=("#4FA3E0", "#E2553D", "#E8C24A", "#D5DAE0"))),
    "cr8000": ("CR-8000", "CR80", dict(body="#3A342E",
                                       keys=("#E9872B", "#E9872B", "#E9872B", "#EFE4CC"))),
    "sctom": ("TOM", "TOM", dict(body="#1F2024",
                                 keys=("#E6A022", "#D0442E", "#4F9BD0", "#DAD8D0"))),
    "attackfree": ("ATTACK", "ATK", dict(body="#1C2733",
                                         keys=("#2F8BE0", "#E0483E", "#8E6BD8", "#D6E2EE"))),
}
DEFAULT_STYLE = dict(body="#EDEEF0", keys=("#FF5C1F", "#FF5C1F", "#FF5C1F", "#FF5C1F"))

# Sound name -> short name shown on the track. Unknown names use their first 4 letters.
SHORT_NAMES = {
    "kick": "BD", "bass": "BD", "bassdrum": "BD", "snare": "SD", "snar": "SD", "clap": "CP",
    "handclap": "CP", "hand": "CP", "ha": "CP", "closedhat": "CH", "closehat": "CH", "chh": "CH",
    "chat": "CH", "closed": "CH", "hhc": "CH", "hat": "HH", "openhat": "OH", "ohh": "OH",
    "ohat": "OH", "open": "OH", "op": "OH", "hho": "OH", "mhat": "MH", "rim": "RS", "rimshot": "RS",
    "rimsht": "RS", "cowbell": "CB", "cowb": "CB", "cow": "CB", "cowbel": "CB", "cymbal": "CY",
    "cymb": "CY", "crash": "CC", "cs": "CC", "ride": "RD", "ri": "RD", "clave": "CL", "claves": "CL",
    "maracas": "MA", "lotom": "LT", "ltom": "LT", "lowtom": "LT", "low": "LT", "midtom": "MT",
    "medtom": "MT", "mid": "MT", "hitom": "HT", "htom": "HT", "hi": "HT", "tom": "TM", "tom01": "T1",
    "tom02": "T2", "loconga": "LC", "midconga": "MC", "hiconga": "HC", "conga": "CG", "tamb": "TB",
    "tamborine": "TB", "tambrn": "TB", "cabasa": "CA", "shaker": "SH", "timbale": "TI", "agogo": "AG",
    "bongo": "BG",
}


def short_name(name):
    return SHORT_NAMES.get(name.lower()) or re.sub(r"[^A-Za-z0-9]", "", name).upper()[:4]


def sound_family(name):
    """Index into a machine's keys: 0 kick+snare, 1 toms+congas, 2 percussion, 3 hats+cymbals."""
    n = name.lower()
    if re.match(r"(kick|bass|bd|k\d*$|snar|sd|sst|s\d*$)", n):
        return 0
    if re.search(r"tom|cong|cng|bong|bng|timba|taiko|timpan|logdrum", n) or n in ("low", "mid", "hi") or re.match(r"t\d+$", n):
        return 1
    if re.search(r"hat|cym|crash|ride|gong", n) or n in ("chh", "ohh", "hh", "hhc", "hho", "closed", "open", "op", "ri", "cs") or re.match(r"h\d+$", n):
        return 3
    return 2


def luminance(color):
    r, g, b = (int(color[i:i + 2], 16) / 255 for i in (1, 3, 5))
    return 0.2126 * r + 0.7152 * g + 0.0722 * b


def mix(a, b, t):
    """The colour between #a (t = 0) and #b (t = 1)."""
    channels = (round(int(a[i:i + 2], 16) * (1 - t) + int(b[i:i + 2], 16) * t) for i in (1, 3, 5))
    return "#" + "".join(f"{c:02X}" for c in channels)


def readable(key):
    """A key colour that stands out on the light row: pale, unsaturated keys become a deeper tint."""
    r, g, b = (int(key[i:i + 2], 16) for i in (1, 3, 5))
    if luminance(key) < 0.68 or max(r, g, b) - min(r, g, b) > 90:
        return key
    grey = (r + g + b) / 3
    deep = [max(0, min(255, round(grey * 0.68 + (c - grey) * 2.4))) for c in (r, g, b)]
    return "#" + "".join(f"{c:02X}" for c in deep)


def style_block(pack_id, sounds):
    """The <groovecan> XML block, as // comment lines."""
    display, short, style = MACHINE_STYLES.get(pack_id, (pack_id.upper(), pack_id.upper()[:4], DEFAULT_STYLE))
    keys = tuple(readable(key) for key in style["keys"])
    backdrop = mix("#F3F3F4", style["body"], 0.05)  # the app's page tones, faintly tinted
    off = mix("#E9EAEB", style["body"], 0.08)
    offalt = mix("#DBDCDE", style["body"], 0.08)
    # the accent is drawn on the white UI page, so a very light key falls back to the machine's first
    accent = lambda key: key if luminance(key) < 0.7 else keys[0]
    text = lambda key: "#111111" if luminance(key) > 0.55 else "#FFFFFF"
    out = [f'<groovecan version="1" name="{display}" short="{short}">',
           f'  <track backdrop="{backdrop}" off="{off}" offalt="{offalt}" '
           f'on="{keys[0]}" playhead="#111111" mark="{text(keys[0])}" '
           f'header="{keys[0]}" headertext="{text(keys[0])}" accent="{accent(keys[0])}"/>']
    for note, name, _ in sounds:
        key = keys[sound_family(name)]
        out.append(f'  <sound note="{note}" short="{short_name(name)}" on="{key}" mark="{text(key)}" header="{key}" '
                   f'headertext="{text(key)}" accent="{accent(key)}"/>')
    out.append("</groovecan>")
    return ["// " + line for line in out]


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


def sample_rate(path):
    """The WAV's sample rate, or None if it cannot be read."""
    try:
        with wave.open(path, "rb") as w:
            return w.getframerate()
    except (wave.Error, EOFError):
        if shutil.which("soxi"):
            out = subprocess.run(["soxi", "-r", path], capture_output=True, text=True)
            if out.returncode == 0 and out.stdout.strip().isdigit():
                return int(out.stdout.strip())
        return None


def resample(path):
    """Resample a WAV to TARGET_RATE in place. Returns True if it was converted."""
    rate = sample_rate(path)
    if rate is None or rate == TARGET_RATE or not shutil.which("sox"):
        return False
    tmp = path + ".tmp.wav"
    # -v: very high quality; linear phase; 24-bit output so the conversion is not requantized
    subprocess.run(["sox", "-q", path, "-b", "24", tmp, "rate", "-v", str(TARGET_RATE)], check=True)
    os.replace(tmp, path)
    return True


def build_pack(zip_path, pack_id):
    out = os.path.join(PACKS_DIR, pack_id)
    wav_dir = os.path.join(out, "wav")
    os.makedirs(wav_dir, exist_ok=True)

    with zipfile.ZipFile(zip_path) as zf:
        wavs = [n for n in zf.namelist() if n.lower().endswith(".wav") and not n.endswith("/")]
        strip = common_top(wavs)
        rels = [n[len(strip) + 1:] if strip and n.startswith(strip + "/") else n for n in wavs]
        # default: group by folder when the pack is foldered, else treat the instrument as a word
        foldered = any("/" in rel for rel in rels)
        strategy = PACK_STRATEGY.get(pack_id, "folder" if foldered else "word")

        groups = {}  # sound code -> list of wav paths relative to wav/
        for name, rel in zip(wavs, rels):
            target = os.path.join(wav_dir, rel)
            os.makedirs(os.path.dirname(target), exist_ok=True)
            with zf.open(name) as src, open(target, "wb") as dst:
                dst.write(src.read())
            resample(target)
            groups.setdefault(voice_of(rel, strategy), []).append(rel)

    # One SFZ for the whole machine: each sound on its own note from 36, variations spread across
    # that note's velocity so the track's note velocity picks the variation.
    # The amp envelope is CC-controllable live (the core sends these CCs from the track's ADSR
    # sliders): base value + a _oncc depth, with set_cc defaults matching the sliders' defaults so
    # the sound is sane before the core sends anything. CC map (must match App.cpp):
    #   73 attack  75 decay  79 sustain  72 release  74 cutoff  71 resonance
    # The filter itself (fil_type/cutoff/resonance) is injected per track by the core, since the
    # filter type cannot be changed through a CC - OFF means no filter line at all.
    lines = [
        f"// {pack_id} drum machine - one note per sound, variations across velocity",
        "// @STYLE@",
        "<control>",
        "default_path=wav/",
        "set_cc73=0 set_cc75=127 set_cc79=127 set_cc72=13 set_cc74=127 set_cc71=0",
        "<global>",
        "loop_mode=one_shot",
        "ampeg_attack=0 ampeg_attack_oncc73=4 ampeg_decay=0 ampeg_decay_oncc75=4 "
        "ampeg_sustain=0 ampeg_sustain_oncc79=100 ampeg_release=0 ampeg_release_oncc72=4",
    ]
    sounds = []  # (note, name, variation count)
    note = 36
    for code in sorted(groups):
        files = sorted(groups[code])
        n = len(files)
        name = voice_name(code)
        lines.append(f"// sound {name} ({code}): note {note}, {n} variation(s) across velocity")
        for k, rel in enumerate(files):
            lovel = (k * 128) // n
            hivel = 127 if k == n - 1 else ((k + 1) * 128) // n - 1
            lines.append(f"<region> sample={rel} key={note} pitch_keycenter={note} "
                         f"lovel={lovel} hivel={hivel}")
        sounds.append((note, name, n))
        note += 1

    at = lines.index("// @STYLE@")
    lines[at:at + 1] = style_block(pack_id, sounds)
    with open(os.path.join(out, pack_id + ".sfz"), "w") as f:
        f.write("\n".join(lines) + "\n")
    with open(os.path.join(out, pack_id + ".sounds"), "w") as f:
        for note, name, n in sounds:
            f.write(f"{note}\t{name}\t{n}\n")
    return sounds


def main(argv):
    wanted = set(argv[1:])
    os.makedirs(PACKS_DIR, exist_ok=True)
    catalog = []
    zips = sorted(f for f in os.listdir(SAMPLES) if f.endswith(".zip"))
    for zip_name in zips:
        pack_id = os.path.splitext(zip_name)[0]
        if wanted and pack_id not in wanted:
            continue
        sounds = build_pack(os.path.join(SAMPLES, zip_name), pack_id)
        total = sum(n for _, _, n in sounds)
        print(f"{pack_id}: {len(sounds)} sounds, {total} samples")
        catalog.append((pack_id, zip_name, sounds))

    with open(os.path.join(PACKS_DIR, "packs.toml"), "w") as f:
        f.write("# Generated by tools/build_packs.py - catalog of drum-machine SFZ packs.\n")
        for pack_id, zip_name, sounds in catalog:
            names = ", ".join(f'"{name}"' for _, name, _ in sounds)
            f.write(f"\n[{pack_id}]\n")
            f.write(f'source = "{zip_name}"\n')
            f.write(f'sfz = "{pack_id}/{pack_id}.sfz"\n')
            f.write(f"sounds = [{names}]\n")
    print(f"catalog -> {os.path.join(PACKS_DIR, 'packs.toml')}")


if __name__ == "__main__":
    main(sys.argv)
