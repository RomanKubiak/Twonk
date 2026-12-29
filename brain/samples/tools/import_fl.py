#!/usr/bin/env python3
"""Make drum packs for the sampler tracks from the sample folders of an FL Studio installation.

    python3 -I import_fl.py <FL Studio>/Data/Patches/Packs <out> [<cache>]

The samples belong to Image-Line and its partners: a licence to use FL Studio lets its owner make
music with them, not pass them on. So nothing of theirs is in this repository. The packs go into
the media folder's drumpacks/ on the owner's own machine (scripture/brain/samples/flstudio.md).

Each pack is what build_packs.py makes: <id>/<id>.sfz with its <twonk> block, <id>/<id>.sounds and
wav/, at 48 kHz and 24 bits. Three kinds (PACKS, KITS, SMALL_KITS below):
  library  one-shots of a kind (KICKS CLASSIC, CONGAS...): one sound a note from 36, each brought
           to a peak of -1 dB so they compare, filed in the groups the picker shows. One of more
           than 92 goes on in a second pack. The same recording is only in one once.
  kit      a multi-sampled drum kit: its velocity layers across velocity, softest first (by
           measured loudness), what is left in a layer as its round robins, its microphones
           together; the closed and the pedal hat choke the open one. The levels stay the kit's own.
  small    the old FL kits of one sample a drum.
FL's .wav files are mostly Ogg Vorbis in a RIFF wrapper, which neither ffmpeg nor sox opens: the
stream in them is taken out first. Needs ffmpeg (with soxr).
"""
import array
import hashlib
import json
import math
import os
import re
import shutil
import struct
import subprocess
import sys
from concurrent.futures import ProcessPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_packs as bp  # noqa: E402  (its colours, its SFZ head)

FIRST, LAST = 36, 127
ROOM = LAST - FIRST + 1
WORKERS = max(1, (os.cpu_count() or 2) - 2)

MA = r"^Drums \(ModeAudio\)/"
OLD = r"^Legacy/Drums/(Dance|HipHop|Vintage|RealDrumkits|FPC/[^/]+)/"
BRAIN = "@"   # one of the brain's own packs, from samples/packs: "@tr727/727_HI_BONGO.wav"

# The libraries, in the order they choose: a file goes to the first that takes it.
#   (id, name, short, category, body colour, key colour, [(group in the picker, pattern)...])
PACKS = [
    ("fl-congas", "CONGAS & BONGOS", "CNGA", "LATIN & PERCUSSION", "#5A2E12", "#E07B28", [
        ("CONGAS", r"conga|/VT_[HML]C\.wav|^@(tr727/.*CONGA|linndrum/cong|r8mk2/.*cng|tr626/.*conga|tr808/.*(HC|LC|MC)[^/]*/)"),
        ("BONGOS", r"bongo|^@(tr727/.*BONGO|r8mk2/.*bng)"),
        ("TIMBALES", r"timbale|^@(tr727/.*TIMBA|tr505/.*timbale)"),
        ("ROTOTOMS", r"Collider Slack Roto"),
    ]),
    ("fl-latin", "LATIN PERCUSSION", "LATN", "LATIN & PERCUSSION", "#7A3416", "#D94F2B", [
        ("COWBELL & AGOGO", r"cow ?b|/VT_CB\.wav|^@(tr727|tr626|r8mk2)/.*agogo"),
        ("CLAVES & WOOD", r"clav|/VT_CL\.wav|wood ?(block|hit)|RD_Wood|^@r8mk2/.*(clave|wblock|castan)"),
        ("GUIRO & SCRAPE", r"guiro|/RD Gui|FPC Scraper|^@r8mk2/.*(guiro|cui)"),
        ("MARACAS & CABASA", r"cabasa|/VT_MA\.wav|CaribShake|^@(tr727|r8mk2)/.*(cabasa|maraca|quijada)"),
        ("TAMBOURINE", r"tamb|Zilbel"),
        ("TRIANGLE & BELLS", r"triangle(?! SFX)|TriMute|vibra ?slap|Glass Bell|Wind ?Chimes|Sleigh|^@r8mk2/.*vibslap"),
        ("WHISTLES", r"GM Whistle|^@tr727/.*WHIST"),
    ]),
    ("fl-world", "WORLD DRUMS", "WRLD", "LATIN & PERCUSSION", "#3E3420", "#B8862E", [
        ("DOM", r"Drum Kit 08/.*dom"), ("TAK", r"Drum Kit 08/.*tak"), ("SAK", r"Drum Kit 08/.*sak"),
        ("BELL, SHAKE, FX", r"Drum Kit 08/"), ("MALLETS & TRIBAL", r"^Legacy/Instruments/Percs/"),
    ]),
    ("fl-shakers", "SHAKERS", "SHKR", "LATIN & PERCUSSION", "#5B4A2A", "#D7A840", [
        ("CLASSIC", r"^(Drums|Legacy)/.*(shaker|egg)"), ("ATTACK", MA + "Shakers/Attack"), ("HOUSE", MA + "Shakers/HouseGen"),
        ("POWER & VOLT", MA + "Shakers/(Power|Volt)"), ("MODERN", MA + "Shakers/"),
    ]),
    ("fl-perc-electro", "PERC ELECTRO", "PRCE", "LATIN & PERCUSSION", "#1F3A44", "#2B9FB0", [
        ("COLLIDER", MA + "Percussion/Collider"), ("FRACTURE", MA + "Percussion/Fracture"),
        ("HITS", r"^Drums/Percussion/FPC (Metal|Ice|Wack)"),
    ]),
    ("fl-perc", "PERC MIXED", "PERC", "LATIN & PERCUSSION", "#2D3A2A", "#4F9E6B", [
        ("GROOVE", r"^Drums/Percussion/Grv Perc"), ("ATTACK", MA + "Percussion/Attack"),
        ("PLANETARY", MA + "Percussion/.*Planetary"), ("HYPER & POWER", MA + "Percussion/(Hyper|Power|Volt)"),
        ("MODERN", MA + "Percussion/"),
    ]),
    ("fl-snareclaps", "SNARE CLAPS", "SNCP", "CLAPS & RIMS", "#3A2B45", "#A05AC8", [
        ("GROOVE", r"Snareclap"), ("POWER & VOLT", MA + r"Claps/.*ClapSnare"), ("MODERN", MA + r"Snares/.*SnareClap"),
    ]),
    ("fl-claps", "CLAPS", "CLAP", "CLAPS & RIMS", "#40243A", "#D0458E", [
        ("CLASSIC", r"^(Drums/Percussion|Legacy/Drums/(Dance|HipHop|Vintage|RealDrumkits))/.*(clap|snaph)"),
        ("ATTACK", MA + "Claps/Attack"), ("HOUSE", MA + "Claps/HouseGen"),
    ]),
    ("fl-claps-modern", "CLAPS MODERN", "CLPM", "CLAPS & RIMS", "#40243A", "#C85AA8", [
        ("POWER", MA + "Claps/Power"), ("HYPER", MA + "Claps/Hyper"), ("VOLT", MA + "Claps/Volt"), ("MODERN", MA + "Claps/"),
    ]),
    ("fl-rims", "RIMS & STICKS", "RIMS", "CLAPS & RIMS", "#2C3440", "#5F86B8", [
        ("CLASSIC", r"^(Drums/Snares|Legacy/Drums/(Vintage|FPC/[^/]+))/.*(rim|SdSt)"),
        ("FRACTURE", MA + "Rims/Fracture"), ("HOUSE", MA + "Rims/HouseGen"), ("POWER & VOLT", MA + "Rims/(Power|Volt)"), ("MODERN", MA + "Rims/"),
    ]),
    ("fl-kicks-classic", "KICKS CLASSIC", "KCLS", "KICKS", "#3A1A14", "#D9381E", [
        ("MACHINES", r"^Drums/Kicks/(\d+ |Linn|Ekit|Chromo|Minimal Zz|RD |Yam|ProM|WhoDat|SC )"),
        ("GROOVE", r"^Drums/Kicks/Grv"), ("STUDIO", r"^Drums/Kicks/(?!Minimal|Monster)"),
        ("OLD MACHINES", r"^Legacy/Drums/(Dance|Vintage)/.*(kick|_BD)"), ("HIP HOP", r"^Legacy/Drums/HipHop/.*kick"),
        ("ACOUSTIC", OLD + r".*kick"),
    ]),
    ("fl-kicks-minimal", "KICKS MINIMAL", "KMIN", "KICKS", "#2A1C1A", "#E2672C", [
        ("MINIMAL", r"^Drums/Kicks/Minimal"), ("MONSTER", r"^Drums/Kicks/Monster"),
    ]),
    ("fl-kicks-attack", "KICKS ATTACK", "KATK", "KICKS", "#1C2733", "#2F8BE0", [
        ("ATTACK", MA + "Kicks/Attack"), ("FRACTURE", MA + "Kicks/Fracture"),
    ]),
    ("fl-kicks-house", "KICKS HOUSE", "KHSE", "KICKS", "#1D3330", "#1D9A83", [
        ("HOUSE", MA + "Kicks/HouseGen Kick"), ("HOUSE TOPS", MA + "Kicks/HouseGen"), ("DOWNSTREAM", MA + "Kicks/Downstream"),
    ]),
    ("fl-kicks-power", "KICKS POWER", "KPWR", "KICKS", "#33140F", "#E0483E", [
        ("CRUNCH", MA + "Kicks/Power Crun"), ("POWER", MA + "Kicks/Power"),
    ]),
    ("fl-kicks-electro", "KICKS ELECTRO", "KELE", "KICKS", "#1F3A44", "#2B9FB0", [
        ("COLLIDER", MA + "Kicks/Collider"), ("HYPER", MA + "Kicks/Hyper"), ("VOLT", MA + "Kicks/(Volt|Undercover)"),
    ]),
    ("fl-kicks-modern", "KICKS MODERN", "KMOD", "KICKS", "#2B2440", "#8E6BD8", [
        ("MODERN", MA + "Kicks/"),
    ]),
    ("fl-snares-classic", "SNARES CLASSIC", "SCLS", "SNARES", "#3A2A14", "#E89A2E", [
        ("MACHINES", r"^Drums/Snares/(\d+ |Linn|Ekit|Chromo|RD |Yam|ProM|WhoDat|SC )"), ("STUDIO", r"^Drums/Snares/"),
        ("OLD MACHINES", r"^Legacy/Drums/(Dance|Vintage)/.*(snare|_SD)"), ("HIP HOP", r"^Legacy/Drums/HipHop/.*snare"),
        ("ACOUSTIC", OLD + r".*(snare|snr)"),
    ]),
    ("fl-snares-attack", "SNARES ATTACK", "SATK", "SNARES", "#1C2733", "#3FA0E8", [
        ("ATTACK", MA + "Snares/Attack"), ("FRACTURE", MA + "Snares/Fracture"),
    ]),
    ("fl-snares-house", "SNARES HOUSE", "SHSE", "SNARES", "#1D3330", "#2BAE94", [
        ("HOUSE", MA + "Snares/HouseGen"), ("DOWNSTREAM", MA + "Snares/Downstream"), ("COLLIDER", MA + "Snares/Collider"),
    ]),
    ("fl-snares-power", "SNARES POWER", "SPWR", "SNARES", "#33140F", "#E8622E", [
        ("POWER", MA + "Snares/Power S"), ("CRUNCH", MA + "Snares/Power"), ("HYPER", MA + "Snares/Hyper"), ("VOLT", MA + "Snares/Volt"),
    ]),
    ("fl-snares-modern", "SNARES MODERN", "SMOD", "SNARES", "#2B2440", "#A07CE0", [("MODERN", MA + "Snares/")]),
    ("fl-hats-classic", "HATS CLASSIC", "HCLS", "HATS", "#33301C", "#C9A62E", [
        ("CLOSED", r"^Drums/Hats/(?!Grv).* (CH|Hat)\b"), ("OPEN", r"^Drums/Hats/(?!Grv)"), ("GROOVE", r"^Drums/Hats/Grv"),
    ]),
    ("fl-hats-old", "HATS OLD & ACOUSTIC", "HOLD", "HATS", "#33301C", "#B98A2A", [
        ("OLD MACHINES", r"^Legacy/Drums/(Dance|Vintage)/.*hat"), ("HIP HOP", r"^Legacy/Drums/HipHop/.*hat"), ("ACOUSTIC", OLD + r".*(hat|HH)"),
    ]),
    ("fl-hats-attack", "HATS ATTACK", "HATK", "HATS", "#1C2733", "#4FB0D8", [
        ("CLOSED", MA + "Hi Hats/Attack Hat"), ("OPEN", MA + "Hi Hats/Attack"), ("FRACTURE", MA + "Hi Hats/Fracture"),
    ]),
    ("fl-hats-house", "HATS HOUSE", "HHSE", "HATS", "#1D3330", "#3DB59A", [
        ("HOUSE CLOSED", MA + "Hi Hats/HouseGen C"), ("HOUSE OPEN", MA + "Hi Hats/HouseGen"),
        ("DOWNSTREAM CLOSED", MA + "Hi Hats/Downstream C"), ("DOWNSTREAM OPEN", MA + "Hi Hats/Downstream"),
    ]),
    ("fl-hats-electro", "HATS ELECTRO", "HELE", "HATS", "#1F3A44", "#37A8BC", [
        ("COLLIDER CLOSED", MA + "Hi Hats/Collider .*CHat"), ("COLLIDER OPEN", MA + "Hi Hats/Collider"),
        ("HYPER CLOSED", MA + "Hi Hats/Hyper \\S+ Hat"), ("HYPER OPEN", MA + "Hi Hats/Hyper"),
    ]),
    ("fl-hats-power", "HATS POWER", "HPWR", "HATS", "#33140F", "#E07A3A", [
        ("POWER CLOSED", MA + "Hi Hats/Power .*(CH|CHat)"), ("POWER OPEN", MA + "Hi Hats/Power .*(OH|OHat)"), ("POWER", MA + "Hi Hats/Power"),
        ("VOLT", MA + "Hi Hats/Volt"),
    ]),
    ("fl-hats-modern", "HATS MODERN", "HMOD", "HATS", "#2B2440", "#9A84E0", [
        ("OPEN", MA + "Hi Hats/.*OHat"), ("CLOSED", MA + "Hi Hats/"),
    ]),
    ("fl-cymbals", "CYMBALS CLASSIC", "CYMB", "CYMBALS & TOMS", "#33343A", "#8C98A8", [
        ("CRASH & SPLASH", r"^(Drums/Cymbals|Legacy/Drums/(Dance|Vintage|RealDrumkits|FPC/[^/]+))/.*(crash|splash|cymbal|_CY)"),
        ("RIDE", r"^(Drums/Cymbals|Legacy/Drums/(Dance|Vintage|RealDrumkits|FPC/[^/]+))/.*ride"),
    ]),
    ("fl-cymbals-electro", "CYMBALS ELECTRO", "CYME", "CYMBALS & TOMS", "#26333E", "#5FA0C8", [
        ("HOUSE", MA + "Cymbals/HouseGen"), ("VOLT", MA + "Cymbals/Volt"), ("MODERN", MA + "Cymbals/"),
    ]),
    ("fl-toms", "TOMS", "TOMS", "CYMBALS & TOMS", "#1F2024", "#D0742E", [
        ("CLASSIC", r"^Drums/Toms/"), ("OLD & ACOUSTIC", OLD + r".*tom"), ("HOUSE", MA + "Toms/HouseGen"),
    ]),
    ("fl-toms-electro", "TOMS ELECTRO", "TOME", "CYMBALS & TOMS", "#1F2024", "#4F9BD0", [
        ("POWER", MA + "Toms/Power"), ("HYPER", MA + "Toms/Hyper"), ("COLLIDER", MA + "Toms/Collider"), ("MODERN", MA + "Toms/"),
    ]),
    ("fl-fx-zaps", "FX ZAPS & NOISES", "ZAPS", "FX & VOICES", "#14301C", "#2FA84F", [
        ("LASER & SWEEP", r"^Drums/SFX/.*(lazer|sweep|zap|swsh|slide|wind|whistle)"), ("INDUSTRIAL", r"^Drums/SFX/(Industrial|Importer|Nuked|Blang)"),
        ("RADIO & TOYS", r"^Drums/SFX/(Alma|Toy|VidG)"), ("OTHER", r"^Drums/SFX/"),
    ]),
    ("fl-fx-impacts", "FX IMPACTS & DROPS", "IMPT", "FX & VOICES", "#1A2A33", "#2C8C9E", [
        ("DROPS", r"^SFX/.*(drop|sub|deep|bass)"), ("IMPACTS", r"^SFX/SFX"), ("TEXTURES", r"^SFX/"),
        ("RETRO FUTURE", MA + ".*RetroFuture"), ("HYPER", MA + "SFX/"),
    ]),
    ("fl-fx-risers", "FX RISERS", "RISE", "FX & VOICES", "#2A2440", "#7A6BE0", [("RISERS", r"^Risers/")]),
    ("fl-fx-scenes", "FX SCENES & HITS", "SCNE", "FX & VOICES", "#33262A", "#C05A6A", [
        ("SCENES", r"^Legacy/FX/"), ("ORCHESTRA HITS", r"^Legacy/Instruments/Hits/"), ("LASERS, OLD KITS", r"Legacy/Drums/Kits/.*(Scrat|Pling)"),
    ]),
    ("fl-foley", "FOLEY METAL & GLASS", "FOLM", "FX & VOICES", "#2E3338", "#7C95A8", [
        ("GLASS & BOTTLES", MA + r"Foley/.*(bottle|glass|ice |spyglass|jewel)"), ("COINS & KEYS", MA + r"Foley/.*(coin|key|lock)"),
        ("METAL", MA + r"Foley/.*(metal|tongs|tool|scissors|shears|screw|coffee|lighter|staple|lid)"),
    ]),
    ("fl-foley-soft", "FOLEY WOOD & THUDS", "FOLW", "FX & VOICES", "#3A2E20", "#A8794A", [
        ("WOOD", MA + r"Foley/.*(wood|stick)"), ("THUDS & KICKS", MA + r"Foley/.*(thud|thump|kick)"), ("OTHER", MA + "Foley/"),
    ]),
    ("fl-vocals", "VOCALS", "VOCL", "FX & VOICES", "#40202E", "#E0507A", [
        ("LAURIE WEBB", r"^Vocals/Laurie"), ("HOUSE", r"^Vocals/"), ("SPOKEN", r"^Legacy/Vocals/"),
    ]),
]

# The abbreviations in the names of the brain's own samples
BRAIN_WORDS = [(r"^hc(\d+)", r"hi conga \1"), (r"^mc(\d+)", r"mid conga \1"), (r"^lc(\d+)", r"lo conga \1"), (r"^cng", "conga"), (r"^bng", "bongo"),
               (r"\bho conga", "open hi conga"), (r"\bhm conga", "mute hi conga"), (r"^congahh", "conga higher"), (r"^congah", "conga hi"),
               (r"^congalll", "conga lowest"), (r"^congall", "conga lower"), (r"^congal", "conga lo"), (r"timba$", "timbale"), (r"^mut cui", "cuica mute"),
               (r"^opn cui", "cuica open"), (r"castane$", "castanets"), (r"vibslap", "vibraslap"), (r"wblock", "woodblock"), (r"whistl$", "whistle"),
               (r"^l\.", "long "), (r"^s\.", "short ")]

# The multi-sampled kits: folder, and per drum (sound, [microphone patterns, each with its level
# in dB]). Every microphone of a hit plays; they were recorded together.
HQ = [("kick", ["Kick 1"]), ("kick2", ["Kick 2"]), ("snare", ["Snare Hit"]), ("rimshot", ["Snare Rim"]), ("sidestick", ["Snare Side"]),
      ("closedhat", ["HH Closed"]), ("pedalhat", ["HH Pedal"]), ("halfopenhat", ["HH Half"]), ("openhat", ["HH Open"]),
      ("lotom", ["Tom 4"]), ("floortom", ["Tom 3"]), ("midtom", ["Tom 2"]), ("hitom", ["Tom 1"]), ("ride", ["Ride HQ"]), ("crash", ["Crash"]), ("splash", ["Splash"])]
KITS = [
    ("fl-kit-funk", "HQ FUNK KIT", "FUNK", "HQ Funk Kit", "#3A2A1E", "#C2432B", HQ),
    ("fl-kit-jazz", "HQ JAZZ KIT", "JAZZ", "HQ Jazz Kit", "#2A2E3A", "#5E8FB0", HQ),
    ("fl-kit-metal", "HQ METAL KIT", "METL", "HQ Metal Kit", "#202226", "#8A97A5", HQ),
    ("fl-kit-hqrock", "HQ ROCK KIT", "HQRK", "HQ Rock Kit", "#33201A", "#D0602E", HQ),
    ("fl-kit-groovebias", "GROOVE BIAS KIT", "GBIA", "Groove Bias", "#24303A", "#4FA3C0", [
        ("kick", ["kick 1 "]), ("snare", ["snare 3 "]), ("snare2", ["snare 4 "]), ("snare3", ["snare 5 "]), ("rimshot", ["snare 1 rim"]),
        ("closedhat", ["hihat 3 "]), ("pedalhat", ["pedal hh"]),
        ("lotom", ["floor tom"]), ("midtom", ["med tom"]), ("hitom", ["high tom"]),
        ("ride", ["ride 1 "]), ("ride2", ["ride 2 "]), ("crash", ["crash 1 "]), ("crash2", ["crash 2 "])]),
    ("fl-kit-rock", "ROCK KIT", "ROCK", "Rock", "#2E1C1C", "#B8382E", [
        ("kick", ["kick \\d", "kick_oh"]), ("snare", ["snare \\d", "snare_oh"]), ("snare2", ["snare2 ", "snare2_oh"]),
        ("closedhat", ["hatclosed"]), ("pedalhat", ["hatpedal"]), ("openhat", ["hatopen"]),
        ("floortom", ["tom4_oh"]), ("lotom", ["tom3_oh"]), ("midtom", ["tom2_oh"]), ("hitom", ["tom1_oh"]),
        ("ride", ["ride \\d"]), ("ridebell", ["ridebell"]), ("crash", ["crash1"]), ("splash", ["splash"])]),
    ("fl-kit-thrower", "THROWER KIT", "THRW", "Thrower", "#262A22", "#8FA83A", [
        ("kick", ["dead kick"]), ("snare", ["tuned snare"]), ("snare10", ["tone 10in"]), ("rimshot", ["rimshot"]),
        ("closedhat", ["hat closed"]), ("pedalhat", ["pedal hat"]), ("slightopenhat", ["slightly open"]), ("halfopenhat", ["mid open"]), ("openhat", ["fully open"]),
        ("tom8", ["8 inch tom"]), ("tom10", ["10 inch tom"]), ("tom12", ["12 inch tom"]), ("tom13", ["13 ?inch tom ?\\d$"]), ("tom13b", ["13inch tom2"]),
        ("tom14", ["14 inch tom"]), ("tom16", ["16 inch tom"]), ("roto6", ["6 inch roto"]), ("roto8", ["8 inch roto"]), ("roto10", ["10 inch roto"]),
        ("ride", ["ride "]), ("ridebell", ["ridebell"]), ("crash14", ["14 inch crash"]), ("crash16", ["16 inch crash"]), ("crash18", ["18 in crash"]),
        ("china", ["big china"]), ("splash8", ["8insplash"]), ("splash10", ["10insplash"]), ("splash12", ["12insplash"]),
        ("cowbell", ["cowbell"]), ("tamb", ["tambo"]), ("trash", ["trashformer"]), ("zilbel", ["zilbel"])]),
    ("fl-kit-jayce", "JAYCE LEWIS KIT", "JAYC", "Jayce Lewis", "#1E2228", "#D8A22E", [
        ("kick", ["Kick Direct 1", "Kick Overhead 1:-3", "Kick Room 1:-6"]), ("kick2", ["Kick Direct 2", "Kick Overhead 2:-3", "Kick Room 2:-6"]),
        ("snare", ["Snare Top Rim", "Snare Bottom Rim:-6", "Snare Overhead Rim:-3", "Snare Room Rim:-6"]),
        ("snarebaggy", ["Snare Top Baggy", "Snare Bottom Baggy:-6", "Snare Overhead Baggy:-3", "Snare Room Baggy:-6"]),
        ("closedhat", ["Hat 184 Closed", "Hat Overhead Closed:-3"]), ("pedalhat", ["Hat 184 Pedal", "Hat Overhead Pedal:-3"]),
        ("sizzlehat", ["Hat 184 Sizzle", "Hat Overhead Sizzle:-3"]), ("openhat", ["Hat 184 Open", "Hat Overhead Open:-3"]),
        ("lotom", ["Tom Direct Floor", "Toms Overhead Floor:-3", "Toms Room Floor:-6"]), ("midtom", ["Tom Direct Low", "Toms Overhead Low:-3", "Toms Room Low:-6"]),
        ("hitom", ["Tom Direct High", "Toms Overhead High:-3", "Toms Room High:-6"]),
        ("ride", ["Overhead Ride \\d"]), ("ridebell", ["Ride Bell"]), ("crash", ["Overhead Crash"]), ("splash", ["Overhead Splash"])]),
    ("fl-kit-overhead", "OVERHEAD KIT", "OVHD", "../../Legacy/Drums/Kits/Drum Kit 03", "#2A2A24", "#A89A5A", [
        ("kick", ["OverH_Kick"]), ("snare", ["Snare B L"]), ("snareR", ["Snare B R"]), ("flam", ["FlamA"]), ("sidestick", ["OverH_Stick"]),
        ("closedhat", ["OverH_Close"]), ("pedalhat", ["OverH_Ped"]), ("openhat", ["OverH_Open"]),
        ("floortom", ["OverLowerTom"]), ("lotom", ["OverLowTom"]), ("hitom", ["OverHiTom"]),
        ("ride", ["Ride2"]), ("ridebell", ["Ridebell2"]), ("crash", ["OverH_Crash"])]),
]
SMALL_KITS = [("01", "#C2432B"), ("02", "#5E8FB0"), ("04", "#D08A3A"), ("05", "#4F9E6B"), ("06", "#8E6BD8"), ("07", "#D9672B")]
SMALL_NAMES = [(r"kick", "kick"), (r"snare \d+b", "snare2"), (r"snare", "snare"), (r"rim", "rim"), (r"clap_001", "clap2"), (r"clap", "clap"),
               (r"hatcl", "closedhat"), (r"hatpd", "pedalhat"), (r"hatop", "openhat"), (r"tomf", "floortom"), (r"toml", "lotom"), (r"tomm", "midtom"),
               (r"tomn", "hitom"), (r"ecym \d+b", "cymbal2"), (r"ecym", "cymbal"), (r"crash \d+c", "crash3"), (r"crash \d+b", "crash2"), (r"crash", "crash"),
               (r"ride \d+b", "ride2"), (r"ride", "ride"), (r"cowbell", "cowbell"), (r"tamb", "tamb"), (r"triangle", "triangle"), (r"shake", "shaker"),
               (r"elecsnd \d+b", "zap2"), (r"elecsnd", "zap"), (r"scrat", "scratch"), (r"pling", "pling")]


# ---- decoding and measuring ---------------------------------------------------------------------

def ogg_inside(path):
    """The Ogg Vorbis stream of one of FL's .wav files, or None when it is an ordinary file."""
    data = open(path, "rb").read()
    if data[:4] != b"RIFF":
        return None
    at, tag, extra = 12, 0, b""
    while at + 8 <= len(data):
        kind, size = data[at:at + 4], struct.unpack("<I", data[at + 4:at + 8])[0]
        if kind == b"fmt ":
            tag, extra = struct.unpack("<H", data[at + 8:at + 10])[0], data[at + 26:at + 8 + size]
        elif kind == b"data":
            if not 0x674F <= tag <= 0x6771:
                return None
            body = data[at + 8:at + 8 + size]
            if body[:4] == b"OggS" and body[5] & 2:
                return body
            head = extra.find(b"OggS")   # the stream's first pages are kept in the format chunk
            return (extra[head:] if head >= 0 else b"") + body
        at += 8 + size + (size & 1)
    return None


def measure(path):
    data = open(path, "rb").read()
    at, fmt, samples = 12, None, array.array("f")
    while at + 8 <= len(data):
        kind, size = data[at:at + 4], struct.unpack("<I", data[at + 4:at + 8])[0]
        if kind == b"fmt ":
            fmt = struct.unpack("<HHIIHH", data[at + 8:at + 24])
        elif kind == b"data":
            body = data[at + 8:at + 8 + size]
            samples.frombytes(body[:len(body) // 4 * 4])
            break
        at += 8 + size + (size & 1)
    if not samples or not fmt:
        raise ValueError("no sound in it")
    channels, rate = fmt[1], fmt[2]
    peak = max(max(samples), -min(samples))
    window, first, loudest = max(1, rate // 50), samples[:rate * channels:channels], 0.0
    for i in range(0, len(first), window):
        part = first[i:i + window]
        loudest = max(loudest, sum(x * x for x in part) / len(part))
    if peak < 1e-4:
        raise ValueError("silent")
    # where it has died away (70 dB under its peak), and whether its two channels are one
    quiet, last = peak * 10 ** (-70 / 20), len(samples)
    while last > 0 and max(map(abs, samples[max(0, last - 2048):last])) < quiet:
        last -= 2048
    same = channels == 2 and max(map(abs, map(lambda a, b: a - b, samples[::2], samples[1::2])), default=0.0) < peak * 1e-3
    return {"peak": 20 * math.log10(peak), "rms": 10 * math.log10(max(loudest, 1e-12)), "len": min(len(samples), max(0, last) + 2048) / channels / rate, "mono": same,
            "hash": hashlib.sha1(samples.tobytes()).hexdigest()}


def ffmpeg(pairs, options):
    """One run for many files: starting the program costs more than a short sample does."""
    command = ["ffmpeg", "-v", "error", "-nostdin", "-y", "-threads", "1"]
    for source, _, _ in pairs:
        command += ["-i", source]
    for k, (_, target, chain) in enumerate(pairs):
        os.makedirs(os.path.dirname(target), exist_ok=True)
        command += ["-map", f"{k}:a:0", "-map_metadata", "-1"] + (["-af", chain] if chain else []) + options + [target]
    return subprocess.run(command, capture_output=True, text=True)


def decode(job):
    """(cache, [(name, path)...]) -> {name: its measures, or "error"}."""
    cache, files = job
    pairs = []
    for name, path in files:
        ogg = ogg_inside(path)
        if ogg is not None:
            path = os.path.join(cache, "ogg", name + ".ogg")
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "wb") as out:
                out.write(ogg)
        pairs.append((path, os.path.join(cache, "f32", name + ".wav"), None))
    run = ffmpeg(pairs, ["-c:a", "pcm_f32le"])
    if run.returncode and len(files) > 1:   # one of them does not open: each on its own
        out = {}
        for one in files:
            out.update(decode((cache, [one])))
        return out
    out = {}
    for (name, _), (_, target, _) in zip(files, pairs):
        try:
            out[name] = measure(target)
        except Exception as problem:   # noqa: BLE001 - reported, and the file left out
            out[name] = {"error": (run.stderr.strip().split("\n")[-1] or str(problem))[-120:]}
    return out


def render_chain(m, gain):
    """The ffmpeg filters of a sample: its silent tail off (faded over 5 ms), one channel when both are the same, its level, 48 kHz."""
    chain = [f"atrim=end={m['len']:.5f}", f"afade=t=out:st={max(0.0, m['len'] - 0.005):.5f}:d=0.005"]
    if m["mono"]:
        chain.append("pan=mono|c0=c0")
    return ",".join(chain + [f"volume={gain:.2f}dB:precision=float", "aresample=48000:resampler=soxr:precision=28"])


def render(pairs):
    run = ffmpeg(pairs, ["-c:a", "pcm_s24le"])
    return run.stderr if run.returncode else ""


# ---- writing ------------------------------------------------------------------------------------

def slug(text):
    return re.sub(r"[^a-z0-9]+", "-", text.lower()).strip("-")


def short_of(name, taken):
    """At most four characters for the track: its name's, with its number when it has one."""
    words = re.findall(r"[A-Za-z]+|\d+", name)
    number = words.pop() if len(words) > 1 and words[-1].isdigit() else ""
    number = number.lstrip("0") or number[-1:]
    text = "".join(words).upper()
    text = text[:4 - min(len(number), 3)] + number[-3:]
    n = 2
    base = text
    while text in taken and n < 100:
        text = base[:4 - len(str(n))] + str(n)
        n += 1
    taken.add(text)
    return text


def style(pack_id, display, short, body, key, category, sounds, library):
    bp.MACHINE_STYLES[pack_id] = (display.replace("&", "+"), short, dict(body=body, keys=(key, bp.mix(key, "#F0B030", 0.35), bp.mix(key, "#30A0C0", 0.35), bp.mix(key, "#808890", 0.45))))
    # a library's groups take the pack's four key colours in turn, a kit's drums theirs by kind
    places, hues = list(dict.fromkeys(s[4] for s in sounds)), ("kick", "tom", "clap", "ride")
    lines = bp.style_block(pack_id, [(note, name if not library else hues[places.index(group) % 4], n) for note, name, n, _, group in sounds])
    lines[0] = lines[0].replace("<twonk ", f'<twonk category="{category}" ' + ('library="1" ' if library else ""))
    info = {note: (code, group) for note, _, _, code, group in sounds}
    out = []
    for line in lines:
        m = re.search(r'<sound note="(\d+)" short="[^"]*"', line)
        if m:
            code, group = info[int(m[1])]
            line = line.replace(m[0], f'<sound note="{m[1]}" short="{code}"' + (f' group="{group}"' if group else ""))
        out.append(line)
    return out


def write_pack(out, pack_id, head, regions, sounds):
    folder = os.path.join(out, pack_id)
    with open(os.path.join(folder, pack_id + ".sfz"), "w") as f:
        f.write("\n".join([f"// {pack_id} - made by import_fl.py from an FL Studio installation; not for passing on"] + head + bp.MACHINE_HEAD + regions) + "\n")
    with open(os.path.join(folder, pack_id + ".sounds"), "w") as f:
        for note, name, variations, _, _ in sounds:
            f.write(f"{note}\t{name}\t{variations}\n")


STRIP = r"\b(kicks?|snares?|claps?|c?hats?|rims?|toms?|shakers?|sfx|fx|perc|voc|cymbals?|foley)\b"


def sound_name(file, category_words):
    """What the picker calls a one-shot: its file's name without what its pack says already."""
    name = os.path.splitext(os.path.basename(file))[0]
    name = re.sub(r"^(FLS|FPC|DNC|HIP|RD|VT|VOC|PERC|HIT|FX|SFX)_", lambda m: {"FPC": "FPC ", "DNC": "DNC ", "HIP": "HIP ", "RD": "RD ", "VT": "VT "}.get(m[1], ""), name)
    name = re.sub(r"[_\s]+", " ", name).strip()
    if category_words:
        less = re.sub(r"\s+", " ", re.sub(STRIP, "", name, flags=re.I)).strip(" -")
        less = re.sub(r"^MA ", "", less)
        if less and not less.isdigit() and not re.fullmatch(r"(RD|VT|DNC|HIP|FPC|CB)( \d+)?", less):
            name = less
    name = name.lower()
    vintage = {"bd": "kick", "sd": "snare", "cb": "cowbell", "cl": "clave", "ma": "maracas", "cy": "cymbal", "hc": "hi conga", "mc": "mid conga", "lc": "lo conga"}
    name = re.sub(r"^vt (\w+)", lambda m: "vintage " + vintage.get(m[1], m[1]), name)
    return name[:40]


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    source, out = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    cache = os.path.abspath(sys.argv[3]) if len(sys.argv) > 3 else out.rstrip("/") + ".cache"
    if not os.path.isdir(os.path.join(source, "Drums")):
        sys.exit(f"{source} is not FL Studio's Packs folder: no Drums in it")
    os.makedirs(out, exist_ok=True)

    paths = {}
    for root, base in ((source, ""), (bp.PACKS_DIR, BRAIN)):
        for folder, _, files in os.walk(root):
            rel = os.path.relpath(folder, root).replace(os.sep, "/")
            if base and rel.split("/")[0] not in ("tr727", "tr808", "tr505", "tr626", "linndrum", "r8mk2"):
                continue
            if not base and re.match(r"(Instruments|FLEX|Loops|Shapes|Legacy/(Loops|Instruments/(?!Percs|Hits)))", rel):
                continue
            for f in files:
                if f.lower().endswith((".wav", ".wv", ".flac")):
                    paths[base + (re.sub(r"/wav(/|$)", "/", rel).rstrip("/") + "/" if base else rel + "/") + f] = os.path.join(folder, f)

    # who takes what
    pool, chosen, taken = sorted(paths, key=lambda p: [p.startswith(BRAIN)] + [int(t) if t.isdigit() else t for t in re.split(r"(\d+)", p.lower())]), {}, set()
    for pack in PACKS:
        rows = []
        for group, pattern in pack[6]:
            own = "^@" in pattern
            for f in pool:
                if f in taken or f.startswith("Drums/Kits/") or (f.startswith("Legacy/Drums/Kits/") and "Kit 08" not in f):
                    continue
                if f.startswith(BRAIN) and not own:
                    continue
                if f.startswith(BRAIN) and not re.search(pattern[pattern.index("^@"):], f, re.I):
                    continue
                if re.search(pattern, f, re.I):
                    rows.append((group, f))
                    taken.add(f)
        chosen[pack[0]] = rows
    kits = {}
    for kit in KITS:
        folder = os.path.normpath("Drums/Kits/" + kit[3]).replace(os.sep, "/") + "/"
        files = [f for f in pool if f.startswith(folder)]
        drums = []
        for sound, mics in kit[6]:
            per_mic = []
            for mic in mics:
                pattern, _, gain = mic.partition(":")
                hits = [f for f in files if re.search(("^" if "^" not in pattern and re.match(r"[a-z\d]", pattern) else "") + pattern, os.path.splitext(f[len(folder):])[0], re.I)]
                if hits:
                    per_mic.append((float(gain or 0), hits))
                    taken.update(hits)
            if per_mic:
                drums.append((sound, per_mic))
            else:
                print(f"  {kit[0]}: nothing for {sound}")
        kits[kit[0]] = drums
    small = {}
    for number, _ in SMALL_KITS:
        rows = {}
        for f in pool:
            if not f.startswith(f"Legacy/Drums/Kits/Drum Kit {number}/"):
                continue
            name = next((n for p, n in SMALL_NAMES if re.search(p, os.path.basename(f), re.I)), None)
            if name and name not in rows:
                rows[name] = f
                taken.add(f)
        small[number] = [(name, rows[name]) for _, name in SMALL_NAMES if name in rows]
    left = [f for f in pool if f not in taken and not f.startswith(BRAIN)]

    # decode and measure once; the measures are kept, so a second run only does what is new
    record = os.path.join(cache, "measures.json")
    known = json.load(open(record)) if os.path.exists(record) else {}
    todo = [(f, paths[f]) for f in sorted(taken) if f not in known]
    with ProcessPoolExecutor(WORKERS) as workers:
        for part in workers.map(decode, [(cache, todo[i:i + 16]) for i in range(0, len(todo), 16)]):
            known.update(part)
        os.makedirs(cache, exist_ok=True)
        json.dump(known, open(record, "w"))
        bad = [f for f in sorted(taken) if "error" in known[f]]
        for f in bad:
            print(f"  left out: {f}: {known[f]['error']}")
        good = lambda f: "error" not in known[f]
        decoded = lambda f: os.path.join(cache, "f32", f + ".wav")
        jobs, count = [], 0

        for pack_id, display, short, category, body, key, _ in PACKS:
            seen, rows = set(), []
            for group, f in chosen[pack_id]:
                if good(f) and known[f]["hash"] not in seen:
                    seen.add(known[f]["hash"])
                    rows.append((group, f))
            parts = [rows[i:i + ROOM] for i in range(0, len(rows), ROOM)]
            for p, part in enumerate(parts):
                pid = pack_id + (f"-{p + 1}" if p else "")
                title = display + (f" {p + 1}" if p else "")
                names, codes, sounds, regions = set(), set(), [], []
                groups = len({g for g, _ in part}) > 1
                for i, (group, f) in enumerate(part):
                    name = sound_name(f, category not in ("LATIN & PERCUSSION", "FX & VOICES") or "vocals" in pack_id or "shakers" in pack_id)
                    if f.startswith(BRAIN):
                        machine = f[1:].split("/")[0]
                        name = re.sub(r"^(\d+|r8)[ _-]*", "", name)
                        for code, word in BRAIN_WORDS:
                            name = re.sub(code, word, name)
                        name = {"linndrum": "linn", "r8mk2": "r8"}.get(machine, machine[2:]) + " " + name.replace(" 505", "")
                    base, n = name, 2
                    while name in names:
                        name, n = f"{base} ({n})", n + 1
                    names.add(name)
                    note = FIRST + i
                    wav = f"{note:03d}-{slug(name)}.wav"
                    sounds.append((note, name, 1, short_of(name, codes), group.replace("&", "+") if groups else ""))
                    regions.append(f"<region> sample={wav} key={note} pitch_keycenter={note} lovel=0 hivel=127")
                    gain = min(24.0, -1.0 - known[f]["peak"])
                    jobs.append((decoded(f), os.path.join(out, pid, "wav", wav), render_chain(known[f], gain)))
                os.makedirs(os.path.join(out, pid, "wav"), exist_ok=True)
                write_pack(out, pid, style(pid, title, short, body, key, category.replace("&", "+"), sounds, True), regions, sounds)
                count += 1
                print(f"{pid:22} {title:22} {len(sounds):3} sounds")

        def kit_pack(pid, title, short, body, key, drums):
            """drums: (sound, [(gain, files)...]); the levels stay as they are, but for one gain for all."""
            loudest = max(known[f]["peak"] + g for _, mics in drums for g, hits in mics for f in hits if good(f))
            level = min(0.0, -1.0 - loudest)
            sounds, regions = [], []
            for i, (sound, mics) in enumerate(drums):
                note = FIRST + i
                layers_shown = 1
                for m, (gain, hits) in enumerate(mics):
                    hits = sorted((f for f in hits if good(f)), key=lambda f: known[f]["rms"])
                    if not hits:
                        continue
                    if m == 0:
                        main_hits = len(hits)
                    elif len(hits) == main_hits:   # the same takes as the first microphone's, in its order
                        hits = [f for f in sorted(hits, key=lambda f: [int(x) for x in re.findall(r"\d+", os.path.basename(f))])]
                        first = [f for f in mics[0][1] if good(f)]
                        by_number = sorted(first, key=lambda f: [int(x) for x in re.findall(r"\d+", os.path.basename(f))])
                        order = sorted(range(len(first)), key=lambda k: known[by_number[k]]["rms"])
                        hits = [hits[k] for k in order]
                    layers = min(8, len(hits))
                    span = known[hits[-1]]["rms"] - known[hits[0]]["rms"] if m == 0 else span
                    layers_shown = max(layers_shown, layers)
                    for layer in range(layers):
                        takes = hits[layer * len(hits) // layers:(layer + 1) * len(hits) // layers]
                        lo, hi = layer * 128 // layers, (layer + 1) * 128 // layers - 1
                        for t, f in enumerate(takes):
                            wav = f"{note:03d}-{slug(sound)}-{m + 1}-{layer + 1}-{t + 1}.wav"
                            region = f"<region> sample={wav} key={note} pitch_keycenter={note} lovel={lo} hivel={hi} "
                            region += "amp_veltrack=0" if span >= 8 else "amp_veltrack=60"   # layers of one level need the velocity's help
                            if len(takes) > 1:
                                region += f" seq_length={len(takes)} seq_position={t + 1}"
                            if "openhat" in sound or sound == "sizzlehat":
                                region += " group=2 off_by=1 off_mode=normal"
                            elif sound in ("closedhat", "pedalhat"):
                                region += " group=1"
                            regions.append(region)
                            jobs.append((decoded(f), os.path.join(out, pid, "wav", wav), render_chain(known[f], level + gain)))
                sounds.append((note, sound, layers_shown, bp.short_name(sound), ""))
            os.makedirs(os.path.join(out, pid, "wav"), exist_ok=True)
            write_pack(out, pid, style(pid, title, short, body, key, "DRUM KITS", sounds, False), regions, sounds)
            print(f"{pid:22} {title:22} {len(sounds):3} drums, {len(regions)} samples")

        for pid, title, short, _, body, key, _ in KITS:
            if kits[pid]:
                kit_pack(pid, title, short, body, key, kits[pid])
                count += 1
        for number, key in SMALL_KITS:
            if small[number]:
                kit_pack(f"fl-kit-{number}", f"FL KIT {number}", f"KT{number}", "#2A2C30", key, [(n, [(0.0, [f])]) for n, f in small[number]])
                count += 1
        problems = [p for p in workers.map(render, [jobs[i:i + 16] for i in range(0, len(jobs), 16)]) if p]
    missing = [t for _, t, _ in jobs if not os.path.exists(t)]
    # what an earlier run made under another name
    made = {t for _, t, _ in jobs}
    for folder in {os.path.dirname(t) for t in made}:
        for f in os.listdir(folder):
            if re.fullmatch(r"\d{3}-[a-z0-9-]*\.wav", f) and os.path.join(folder, f) not in made:
                os.remove(os.path.join(folder, f))
    print(f"{count} packs, {len(jobs)} samples, {len(left)} of FL's left, {len(bad)} not read, {len(missing)} not written")
    if left:
        print("  left: " + ", ".join(left[:60]))
    if problems or missing:
        sys.exit("\n".join(problems[:5] + missing[:5]))


if __name__ == "__main__":
    main()
