#!/usr/bin/env python3
"""Build one SFZ per drum machine from the sample zips in samples/.

For each <machine>.zip this extracts the WAVs to packs/<machine>/wav/ and writes a single
packs/<machine>/<machine>.sfz. Each sound (kick, snare, hat, ...) gets its own note from MIDI 36
up, and that sound's variations are spread across the note's velocity range 0-127 linearly - so
the track's note velocity selects the variation. A sidecar packs/<machine>/<machine>.sounds lists
"<note>\t<name>\t<variations>" per sound (read by the app to build the sound picker), and a
catalog is written to packs.toml.

Each SFZ opens with a <twonk> XML block inside // comments (comments so every SFZ player,
including liquidsfz, ignores it): the machine's display and short name, the colour of each aspect
of a track that plays it, and per sound a short name plus the colours that differ. The palettes are
in MACHINE_STYLES below, modelled on each device's case and key colours.

The zips stay the source of truth; packs/ is regenerated and git-ignored.

Multi-sampled packs (LAYERED below) name their accent layers and round robins in the file names,
and one zip may hold several kits. Each kit becomes a machine of its own: one note per sound from
36 as above, the accent layers across velocity (soft to hard) and the round robins of each layer
played in turn (seq_length / seq_position), the open hat choked by the closed hat. Velocity only
picks the layer (amp_veltrack=0): each was recorded at its own level. A pack that is a
library of named variations instead (MS-20) puts them across velocity like any machine.

Real drum kits (KITS below) are built differently. Their samples are too big for the repository,
so they are fetched from their own git repository at a pinned commit into samples/kits/<id>/
(git-ignored). Their mapping is committed as samples/<id>/<id>-map.sfz: velocity layers, round
robins, two mics per drum and the hi-hat choke, on General MIDI notes. The pack is that mapping
under the same <twonk> block, <control> and <global> as a machine, with only the WAVs it
names copied and resampled. The .sounds sidecar lists the kit's pieces, one note each.

    python3 -I build_packs.py            # build every machine
    python3 -I build_packs.py tr808      # build one machine by id
    python3 -I build_packs.py osdk       # build one kit (fetches its samples the first time)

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
    "osdk": ("OPEN DRUM KIT", "KIT", dict(body="#3A2A1E",
                                          keys=("#C2432B", "#D08A3A", "#5E8FB0", "#C9A64A"))),
    # Wave Alchemy's multi-sampled packs (LAYERED below)
    "kpr77": ("KPR-77", "KPR", dict(body="#2A2724",
                                     keys=("#D8452B", "#E39A3B", "#E8D9B0", "#9FB7C8"))),
    "kpr77sat": ("KPR-77 SAT", "KPRS", dict(body="#2A2724",
                                             keys=("#C23A2A", "#D98A2E", "#D9C48E", "#8FA6B8"))),
    "kpr77drv": ("KPR-77 DRIVE", "KPRD", dict(body="#2A2724",
                                               keys=("#B02A22", "#C9702A", "#C9AE72", "#7E95A8"))),
    "drm1": ("DRM1", "DRM", dict(body="#3E5C78",
                                 keys=("#E24B2B", "#F0A030", "#7FB2D6", "#D6E4EE"))),
    "ms20": ("MS-20", "MS20", dict(body="#1E1E1E",
                                   keys=("#E04A2A", "#E8A13A", "#5FA8D3", "#C8C8C0"))),
    # Iain McCurdy's synthesized Korg/Univibe Mini Pops 7 (Freesound pack 35537, CC BY 4.0)
    "minipops": ("MINI POPS 7", "MPOP", dict(body="#4A3426",
                                             keys=("#E2572B", "#E9A23B", "#F0D36A", "#E8DFC8"))),
    "ms20raw": ("MS-20 RAW", "MS2R", dict(body="#1E1E1E",
                                          keys=("#C93E22", "#D88E2E", "#4C93BE", "#B4B4AC"))),
}

# Multi-sampled packs: per zip, the machines it gives, each as (machine id, a regular expression
# over the WAV's path in the zip). The expression names the sound (or takes it from the folder),
# the accent layer and the round robin; a file it does not match is left out (metronomes, docs).
#   layer - the accent: the layers go across velocity in this order, soft to hard
#   rr    - the round robin within a layer (missing: one)
LAYERED = {
    "korg-kpr-77": [
        ("kpr77", r"/tape clean/wa_kpr77_tape1_(?P<sound>[a-z]+)_ac(?P<layer>\d)(?:_r(?P<rr>\d+))?\.wav$"),
        ("kpr77sat", r"/tape saturated/wa_kpr77_tape2_(?P<sound>[a-z]+)_ac(?P<layer>\d)(?:_r(?P<rr>\d+))?\.wav$"),
        ("kpr77drv", r"/driven kit/wa_kpr77_driven_(?P<sound>[a-z]+)_ac(?P<layer>\d)(?:_r(?P<rr>\d+))?\.wav$"),
    ],
    "vermona-drm": [
        ("drm1", r"^wa_drm_drums/(?P<sound>[^/]+)/[^/]*_acc(?P<layer>\d)_r(?P<rr>\d+)\.wav$"),
    ],
    # one file a sound, some numbered (snare 1, 2; bongo 1-3): the numbers go across velocity
    "mini-pops-7": [
        ("minipops", r"korgunivibe-mini-pops-7-(?P<sound>[a-z-]+?)-?(?P<layer>\d?)\.wav$"),
    ],
    # a library: each drum type's named variations go across velocity like a machine's
    "ms20": [
        ("ms20", r"_drums/processed drums/[^/]+/wams20_(?P<sound>[^_]+)_(?P<layer>.+)_[pP]\.wav$"),
        ("ms20raw", r"/unprocessed drums/[^/]+/wams20_(?P<sound>[^_]+)_(?P<layer>.+)_[uU]\.wav$"),
    ],
}
# The vendors' sound names -> the names the app knows
LAYERED_NAMES = {
    "high tom": "hitom", "mid tom": "midtom", "low tom": "lotom", "closed hat": "closedhat",
    "open hat": "openhat", "snare 1": "snare1", "snare 2": "snare2", "cl-hat": "closedhat",
    "op-hat": "openhat", "snare-noise-gated": "snare", "example": "patch",
    "kickdrum": "kick", "rim-shot": "rim", "claves": "clave", "tambourine": "tamb",
}

# Real drum kits: where their samples live, and the kit pieces the app lists, as (note, name).
# Their mapping is samples/<id>/<id>-map.sfz.
KITS = {
    # The Open Source Drum Kit by Real Music Media (public domain), BaardW's mapping (public domain)
    # plus the butt-end snare, snares off and the gong. See tools/osdk_mapping.py.
    "osdk": dict(
        repo="https://github.com/crabacus/the-open-source-drumkit.git",
        commit="c58808b2ff5a6cd77c2f47cf45f1a892ce6a1e2c",
        sounds=[(36, "kick"), (38, "snare"), (37, "sidestick"), (39, "rimshot"), (40, "snarebutt"),
                (33, "snareoff"), (42, "closedhat"), (44, "pedalhat"), (46, "halfclosedhat"),
                (54, "halfopenhat"), (41, "lotom"), (45, "midtom"), (48, "hitom"), (51, "ride"),
                (52, "rideedge"), (53, "ridebell"), (49, "crashedge"), (55, "crash"), (57, "crashbell"),
                (28, "gongmallet"), (29, "gongwood"), (30, "gongmetal"), (31, "gongscrape")]),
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
    "sidestick": "SS", "snarebutt": "SB", "snareoff": "SO", "pedalhat": "PH", "halfclosedhat": "HC",
    "halfopenhat": "HO", "rideedge": "RE", "ridebell": "RB", "crashedge": "CE", "crashbell": "CBL",
    "gongmallet": "GMA", "gongwood": "GWD", "gongmetal": "GMT", "gongscrape": "GSC",
    "hitomflam": "HF", "lotomflam": "LF", "snare1": "S1", "snare2": "S2", "splash": "SP",
    "block": "BK", "patch": "PT", "rimshot": "RS",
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
    """The <twonk> XML block, as // comment lines."""
    display, short, style = MACHINE_STYLES.get(pack_id, (pack_id.upper(), pack_id.upper()[:4], DEFAULT_STYLE))
    keys = tuple(readable(key) for key in style["keys"])
    backdrop = mix("#F3F3F4", style["body"], 0.05)  # the app's page tones, faintly tinted
    off = mix("#E9EAEB", style["body"], 0.08)
    offalt = mix("#DBDCDE", style["body"], 0.08)
    # the accent is drawn on the white UI page, so a very light key falls back to the machine's first
    accent = lambda key: key if luminance(key) < 0.7 else keys[0]
    text = lambda key: "#111111" if luminance(key) > 0.55 else "#FFFFFF"
    out = [f'<twonk version="1" name="{display}" short="{short}">',
           f'  <track backdrop="{backdrop}" off="{off}" offalt="{offalt}" '
           f'on="{keys[0]}" playhead="#111111" mark="{text(keys[0])}" '
           f'header="{keys[0]}" headertext="{text(keys[0])}" accent="{accent(keys[0])}"/>']
    for note, name, _ in sounds:
        key = keys[sound_family(name)]
        out.append(f'  <sound note="{note}" short="{short_name(name)}" on="{key}" mark="{text(key)}" header="{key}" '
                   f'headertext="{text(key)}" accent="{accent(key)}"/>')
    out.append("</twonk>")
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


def resample(path, headroom_db=0):
    """Resample a WAV to TARGET_RATE in place, lowered by @p headroom_db first (for samples that
    peak at full scale, whose filtered peaks would clip). Returns True if it was converted."""
    rate = sample_rate(path)
    if rate is None or rate == TARGET_RATE or not shutil.which("sox"):
        return False
    tmp = path + ".tmp.wav"
    # -v: very high quality; linear phase; 24-bit output so the conversion is not requantized
    gain = ["gain", str(-headroom_db)] if headroom_db else []
    subprocess.run(["sox", "-q", path, "-b", "24", tmp, *gain, "rate", "-v", str(TARGET_RATE)], check=True)
    os.replace(tmp, path)
    return True


MACHINE_HEAD = [
    "<control>",
    "default_path=wav/",
    "set_cc73=0 set_cc75=127 set_cc79=127 set_cc72=13 set_cc74=127 set_cc71=0",
    "<global>",
    "loop_mode=one_shot",
    "ampeg_attack=0 ampeg_attack_oncc73=4 ampeg_decay=0 ampeg_decay_oncc75=4 "
    "ampeg_sustain=0 ampeg_sustain_oncc79=100 ampeg_release=0 ampeg_release_oncc72=4",
]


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
    # the sound is sane before the core sends anything. CC map (must match brain/src/SAMPLER/SampleCc.hpp):
    #   73 attack  75 decay  79 sustain  72 release  74 cutoff  71 resonance
    # The filter itself (fil_type/cutoff/resonance) is injected per track by the core, since the
    # filter type cannot be changed through a CC - OFF means no filter line at all.
    lines = [
        f"// {pack_id} drum machine - one note per sound, variations across velocity",
        "// @STYLE@",
    ] + MACHINE_HEAD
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


# Real kits are recorded up to full scale; resampling them overshoots by a fraction of a dB.
KIT_HEADROOM_DB = 1


def fetch_kit(kit_id):
    """The kit's samples at its pinned commit, in samples/kits/<id>/ (fetched once)."""
    kit = KITS[kit_id]
    src = os.path.join(SAMPLES, "kits", kit_id)
    git = lambda *a: subprocess.run(["git", "-C", src, *a], check=True, capture_output=True, text=True).stdout.strip()
    if os.path.isdir(os.path.join(src, ".git")) and git("rev-parse", "HEAD") == kit["commit"]:
        return src
    os.makedirs(src, exist_ok=True)
    if not os.path.isdir(os.path.join(src, ".git")):
        git("init", "-q")
        git("remote", "add", "origin", kit["repo"])
    print(f"{kit_id}: fetching {kit['repo']} at {kit['commit'][:7]}")
    for attempt in range(3):   # big, and GitHub is not always reachable from here
        try:
            git("fetch", "-q", "--depth", "1", "origin", kit["commit"])
            break
        except subprocess.CalledProcessError:
            if attempt == 2:
                raise
    git("checkout", "-q", "--force", kit["commit"])
    return src


def build_kit(kit_id):
    """A real kit's pack: its committed mapping, with the WAVs it names resampled into wav/."""
    src = fetch_kit(kit_id)
    with open(os.path.join(SAMPLES, kit_id, kit_id + "-map.sfz")) as f:
        body = f.read().rstrip("\n").split("\n")
    out = os.path.join(PACKS_DIR, kit_id)
    if os.path.isdir(out):
        shutil.rmtree(out)
    wav_dir = os.path.join(out, "wav")
    used = sorted({m.group(1) for line in body for m in re.finditer(r"sample=(\S+\.wav)", line)})
    for rel in used:
        target = os.path.join(wav_dir, rel)
        os.makedirs(os.path.dirname(target), exist_ok=True)
        shutil.copyfile(os.path.join(src, rel), target)
        resample(target, KIT_HEADROOM_DB)   # the same for every sample, so the layers keep their levels

    # the velocity zones of each note: what the app counts as the sound's variations
    zones, key = {}, None
    for line in body:
        if line.startswith("<group>"):
            m = re.search(r"\bkey=(\d+)", line)
            key = int(m.group(1)) if m else None
        elif line.startswith("<region>") and key is not None:
            lo, hi = re.search(r"lovel=(\d+)", line), re.search(r"hivel=(\d+)", line)
            zones.setdefault(key, set()).add((int(lo.group(1)) if lo else 0, int(hi.group(1)) if hi else 127))
    sounds = []
    for note, name in sorted(KITS[kit_id]["sounds"]):
        if note not in zones:
            raise SystemExit(f"{kit_id}: no regions on note {note} ({name})")
        sounds.append((note, name, len(zones[note])))

    # same <control> and <global> as a machine (AppDrums.cpp's track CCs), then the kit's own groups
    lines = [f"// {kit_id} drum kit - every piece on its General MIDI note, velocity layers and round robins",
             "// @STYLE@"] + MACHINE_HEAD + body
    at = lines.index("// @STYLE@")
    lines[at:at + 1] = style_block(kit_id, sounds)
    with open(os.path.join(out, kit_id + ".sfz"), "w") as f:
        f.write("\n".join(lines) + "\n")
    with open(os.path.join(out, kit_id + ".sounds"), "w") as f:
        for note, name, n in sounds:
            f.write(f"{note}\t{name}\t{n}\n")
    print(f"{kit_id}: {len(used)} samples")
    return sounds


def build_layered(zip_path, zip_id):
    """A multi-sampled zip's machines (LAYERED): each sound on a note from 36, its accent layers
    across velocity and each layer's round robins in turn. Returns [(machine id, sounds)]."""
    built = []
    with zipfile.ZipFile(zip_path) as zf:
        names = [n for n in zf.namelist() if n.lower().endswith(".wav") and not n.endswith("/")]
        for machine, pattern in LAYERED[zip_id]:
            # sound -> layer key -> [(round robin, zip name)]
            found = {}
            for name in names:
                m = re.search(pattern, name)
                if not m:
                    continue
                sound = m.group("sound").lower()
                sound = LAYERED_NAMES.get(sound, sound).replace(" ", "")
                rr = int(m.group("rr")) if "rr" in m.groupdict() and m.group("rr") else 1
                found.setdefault(sound, {}).setdefault(m.group("layer").lower(), []).append((rr, name))
            if not found:
                raise SystemExit(f"{zip_id}: nothing matched for {machine}")
            out = os.path.join(PACKS_DIR, machine)
            if os.path.isdir(out):
                shutil.rmtree(out)
            lines = [f"// {machine} - from {os.path.basename(zip_path)}: one note per sound, accent layers "
                     "across velocity, round robins in turn", "// @STYLE@"] + MACHINE_HEAD
            sounds = []
            for note, sound in enumerate(sorted(found), start=36):
                layers = sorted(found[sound], key=lambda k: (int(k) if k.isdigit() else 0, k))
                n = len(layers)
                # the open hat is cut by the closed hat, as on the machines
                choke = " group=2 off_by=1" if sound == "openhat" else " group=1" if sound == "closedhat" else ""
                lines.append(f"// sound {sound}: note {note}, {n} layer(s)")
                # the layers are the machine's accents (or the library's variations) as recorded: the
                # velocity picks one and the recording sets its level, not the velocity a second time
                lines.append(f"<group> key={note} pitch_keycenter={note} amp_veltrack=0{choke}")
                samples = 0
                for k, layer in enumerate(layers):
                    lovel = (k * 128) // n
                    hivel = 127 if k == n - 1 else ((k + 1) * 128) // n - 1
                    rounds = sorted(found[sound][layer])
                    for position, (_, name) in enumerate(rounds, start=1):
                        rel = f"{sound}/{os.path.basename(name)}"
                        target = os.path.join(out, "wav", rel)
                        os.makedirs(os.path.dirname(target), exist_ok=True)
                        with zf.open(name) as src, open(target, "wb") as dst:
                            dst.write(src.read())
                        resample(target, KIT_HEADROOM_DB)   # the same for all, so the layers keep their levels
                        seq = f" seq_length={len(rounds)} seq_position={position}" if len(rounds) > 1 else ""
                        lines.append(f"<region> sample={rel} lovel={lovel} hivel={hivel}{seq}")
                        samples += 1
                sounds.append((note, sound, n))
            at = lines.index("// @STYLE@")
            lines[at:at + 1] = style_block(machine, sounds)
            with open(os.path.join(out, machine + ".sfz"), "w") as f:
                f.write("\n".join(lines) + "\n")
            # a pack under a licence that asks for credit: its readme goes along with it
            for name in zf.namelist():
                if os.path.basename(name).lower() in ("_readme_and_license.txt", "license.txt", "readme.txt"):
                    with zf.open(name) as src, open(os.path.join(out, os.path.basename(name)), "wb") as dst:
                        dst.write(src.read())
            with open(os.path.join(out, machine + ".sounds"), "w") as f:
                for note, name, n in sounds:
                    f.write(f"{note}\t{name}\t{n}\n")
            print(f"{machine}: {len(sounds)} sounds, {sum(1 for l in lines if l.startswith('<region>'))} samples")
            built.append((machine, sounds))
    return built


def main(argv):
    wanted = set(argv[1:])
    os.makedirs(PACKS_DIR, exist_ok=True)
    catalog = []
    zips = sorted(f for f in os.listdir(SAMPLES) if f.endswith(".zip"))
    for zip_name in zips:
        pack_id = os.path.splitext(zip_name)[0]
        if pack_id in LAYERED:
            if wanted and pack_id not in wanted and not wanted & {m for m, _ in LAYERED[pack_id]}:
                continue
            for machine, sounds in build_layered(os.path.join(SAMPLES, zip_name), pack_id):
                catalog.append((machine, zip_name, sounds))
            continue
        if wanted and pack_id not in wanted:
            continue
        sounds = build_pack(os.path.join(SAMPLES, zip_name), pack_id)
        total = sum(n for _, _, n in sounds)
        print(f"{pack_id}: {len(sounds)} sounds, {total} samples")
        catalog.append((pack_id, zip_name, sounds))
    for kit_id in sorted(KITS):
        if wanted and kit_id not in wanted:
            continue
        sounds = build_kit(kit_id)
        catalog.append((kit_id, KITS[kit_id]["repo"] + "@" + KITS[kit_id]["commit"][:7], sounds))

    # building only some: the catalog keeps the others' entries
    toml = os.path.join(PACKS_DIR, "packs.toml")
    kept = []
    if wanted and os.path.exists(toml):
        rebuilt = {pack_id for pack_id, _, _ in catalog}
        with open(toml) as f:
            for block in re.split(r"\n(?=\[)", f.read()):
                m = re.match(r"\[([^\]]+)\]", block)
                if m and m.group(1) not in rebuilt:
                    kept.append(block.rstrip("\n"))
    with open(toml, "w") as f:
        f.write("# Generated by tools/build_packs.py - catalog of drum-machine SFZ packs.\n")
        for block in kept:
            f.write("\n" + block + "\n")
        for pack_id, zip_name, sounds in catalog:
            names = ", ".join(f'"{name}"' for _, name, _ in sounds)
            f.write(f"\n[{pack_id}]\n")
            f.write(f'source = "{zip_name}"\n')
            f.write(f'sfz = "{pack_id}/{pack_id}.sfz"\n')
            f.write(f"sounds = [{names}]\n")
    print(f"catalog -> {os.path.join(PACKS_DIR, 'packs.toml')}")


if __name__ == "__main__":
    main(sys.argv)
