#!/usr/bin/env python3
"""Make drum packs of the machines in Onibaku's "Ultimate Vintage Drum Machines Sample Pack".

    python3 -I import_vintage.py "<...>/Vintage Drum Machines" <out> [<cache>] [--only TITLE,TITLE]

A pack a machine, for the media folder's drumpacks/ (scripture/brain/samples/vintage.md); the samples
are not ours, so nothing of them is in this repository. The collection is 784 folders of 100 000 files
named in every way there is; from them, for each machine of MACHINES below:
  one folder is taken, the one with the most of a kit in it, never two mixed: they are other units,
  recorded at other levels;
  its files are told apart by name (kind()): kick, snare, closed hat...; rhythms, loops and what no rule
  knows are left out;
  a recording that is there twice, whatever its level or format, is taken once;
  of a kind with more than its share (KINDS) those that differ the most are kept;
  silence before a sound and after it goes, and each kind is brought to its place in a kit's balance.
What a tab lays out at first is one or two of each (tab="1" on their <sound>); the others are in the
tracks' pickers. A machine that has not six sounds and a kit's essentials is left out, and one that is a
copy of another. Needs ffmpeg (with soxr) and numpy.
"""
import collections
import json
import os
import re
import subprocess
import sys
from concurrent.futures import ProcessPoolExecutor

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_packs as bp  # noqa: E402  (its colours, its SFZ head)

RATE = 48000
MOST = 64        # sounds of a pack
POOL = 72        # of one kind, looked at
WORKERS = max(1, (os.cpu_count() or 2) - 4)

# The heading in the picker, then a line for each machine: its title, and the folders it may be in, as
# model() writes them (under the maker's own folder, or another's)
# A folder with a ":" after it: only what is in that part of it.
# Not here, as the brain has them as whole or better: TR-808, TR-909, TR-707, R-8 MKII, LinnDrum,
# Drumtraks, KPR-77, MS-20, Mini Pops 7, DRM1.
MACHINES = """
ROLAND
CR-78=cr78,compurhythm78
CR-80=cr80
CR-1000=compurhythm1000,cr1000
CR-8000=cr8000,compurhythm8000
TR-33=tr33,rhythm33
TR-55=tr55
TR-66=tr66,rhythmarranger
TR-77=tr77,rhythm77
RHYTHM 330=rhythm330
PB-300=pb300rhythmplus,rhythmpluspb300
TR-505=tr505
TR-606=tr606,tr606drumatix
TR-626=tr626
TR-707 MOD=tr707modded
TR-727=tr727:Orig
TR-808 LOFI=tr808lofiset
TR-909 MOD=tr909modded
TR-909 LOFI=tr909lofiset
DDR-30=ddr30,digitaldrumbrainddr30
R-5=r5
R-8=r8,r8drums
R-70=r70
MC-09=mc09
MC-303=mc303,mc303drumkit
MC-505=mc505
MC-909=mc909
D2=d2
SPD-20=spd20
SPD-S=spds
TD-7=td7
MT-32=mt32
SC-88=sc88
CM D-110=d110
BOSS
DR-55=dr55
DR-110=dr110,dr110drrhythm
DR-220=dr220,dr220a,dr220e
DR-5=dr5
DR-202=dr202
DR-550=dr550
DR-550 MKII=dr550mk2,Roland/dr550mkii
DR-660=dr660
DR-70=dr70
DR-770=dr770
DR-880=dr880
JS-5=js5
KORG
MINIPOPS 120=minipops120p
KR MINI=krmini
KR-33=kr33
KR-55=kr55,rhythm55,rhyth55
KR-55B=kr55b
DDM-110=ddm110
DDM-220=ddm220
DDD-1=ddd1
DDD-5=ddd5
DRM-1=drm1
S3=s3
ER-1=er1,electribeer1
EMX-1=emx1,electribeemx1
ESX-1=electribeesx1
WAVEDRUM=wavedrum
YAMAHA
MR-10=mr10
RX-5=rx5
RX-7=rx7
RX-8=rx8
RX-11=rx11
RX-15=rx15
RX-17=rx17
RX-21=rx21
RX-21L=rx21l
RX-120=rx120
RY-8=ry8
RY-10=ry10
RY-30=ry30,ry30kit
RM-50=rm50
RM1X=rm1x
SU700=su700
EMR-1=emr1
PTX8=ptx8
DD-5=dd5
DD-6=dd6
DD-7=dd7
DD-10=dd10
DD-11=dd11
DD-20=dd20
DD-35=dd35
DD-65=dd65
DTXPRESS=dtxpress
ALESIS
HR-16=hr16,hr16a
HR-16B=hr16b
SR-16=sr16
SR-15=sr15
SR-18=sr18
D4=d4
DM5=dm5
LINN + OBERHEIM
LM-1=Linn/lm1,Linn/drumlm1
LM-2=Linn/lm2,Linn/drumlm2,Linn/drum
LINN 9000=Linn/9000,Linn/9000mpc60
DMX=Oberheim/dmx,Oberheim/dmxkit,Oberheim/dmx+ln2+tom
DX=Oberheim/dx
FORAT F9000=Misc Drum Machines/foratf9000
E-MU + SEQUENTIAL
DRUMULATOR=Emu/drumulator
SP-12=Emu/sp12
SP-1200=Emu/sp1200,Emu/sp1200percussion
E-DRUM=Emu/edrum
PROCUSSION=Emu/procussion,Emu/procussion1
STUDIO 440=Sequential/studio440
AKAI
XE8=xe8
XR10=xr10,xr10drums
XR20=xr20
MPC60=mpc60
MPC3000=mpc3000
SIMMONS
SDS-1=sds1
SDS-V=sds5,sdsv,sdsvdrumsynth,sd5,kit
SDS-8=sds8
SDS-9=sds9
SDS-1000=sds1000
SDS-2000=sds2000
SDX=sdx
KAWAI + CASIO
R-50=Kawai/r50
R-50E=Kawai/r50e
R-100=Kawai/r100
ACR-20=Kawai/acr20
XD-5=Kawai/xd5
RZ-1=Casio/rz1
SK-1=Casio/sk1
MA-101=Casio/ma101
SA-10=Casio/sa10
MT-500=Casio/mt500
MT-800=Casio/mt800
HT-700=Casio/ht700
CZ-230S=Casio/cz230s
RAP-1=Casio/rapman
ANALOG + DIGITAL
AIRBASE 99=Jomox/airbase99
XBASE 09=Jomox/xbase09
MFB-301=Fricke/mfb301
MFB-501=Fricke/mfb501
MFB-502=Fricke/mfb502
MFB-512=Fricke/mfb512
MFB-522=Fricke/mfb522
MFB-712=Fricke/mfb712
MIAMI=Misc Drum Machines/acidlabmiami
CONCUSSOR=Misc Drum Machines/analogsolutionsconcussor
MACHINEDRUM=Elektron/machinedrumsps1mkii
NORD MODULAR=Clavia/nordmodular
NORD MICRO=Clavia/micromodular
DRUMSTATION=Novation/drumstation,Novation/drumstationv1
RAVE-O-LUTION=Quasimidi/raveolution309
TECHNOX=Quasimidi/technox
POLIVOKS=Misc Drum Machines/formantaradioplantpolivoks
BIA=Misc Drum Machines/noiseengineeringbasimilusiteritas
WIARD 300=Misc Drum Machines/wiard300seriesmodular
MOOG VOYAGER=Moog/voyager
ORGAN RHYTHMS
RHYTHM ACE=Ace Tone/rhythmace,Ace Tone/acetonerhythmace
RHYTHM ACE FR-6=Ace Tone/acetonerhythmacefr6
RHYTHM ACE FR-7L=Ace Tone/acetonerhythmacefr7l
RHYTHM KING=Ace Tone/acetonerhythmking
RHYTHM MASTER=Ace Tone/acetonerhythmmaster
RHYTHM FEVER=Ace Tone/rhythmfever
MINOMATIC=Conn/minomatic,Conn/minomaticrhythm
BOHM S78=DrBöhm/s78
BOHM SOUNDLAB=DrBöhm/soundlab
BOHM=DrBöhm/bhmats
RITMO 20=Eko/ritmo20
DRM-15=Electro Harmonix/drm15
DRM-16=Electro Harmonix/drm16
DRM-32=Electro Harmonix/drm32
DRUMSTAR 80=Elka/drumstar80
ELKA X1000=Elka/x1000
FARFISA RM16=Farfisa/rhythmmaker16
GULBRANSEN=Gulbransen/gulbransen,Gulbransen/sar1
AUTOVARI 64=Hammond/autovari64
HAMMOND RHYTHM II=Hammond/rhythm2,Hammond/rhythmii
KAY DRM-1=Kay/drm1
KAY R8=Kay/r8
KENT K200=Kent/k200,Kent/rhythmmaster
MAESTRO RHYTHM KING=Maestro/rhythmking
OLSON=Olson/rhythminstrument,Olson/xx100
SIDE PRINCE=Seeburg/rhythmprince
SOLTON=Solton/compurhythm,Solton/disco64
UNIVOX SR-95=Univox/sr95,Univox/sr95samplepack
MICRO RHYTHMER 12=Univox/microrhythmer12,Univox/microrhytmer12
WURLITZER=Wurlitzer/swingingrhythm,Wurlitzer/swinginrhythm
ELECTONE EL-605=Yamaha/el605,Yamaha/el605electonec605p
RHYTHM BOY 480=Misc Drum Machines/crbrhythmboy480
HITMIX=Misc Drum Machines/eminentsolinarhitmix
MELOSONIC 350=Misc Drum Machines/melosonic350
KEYNOTE MR-101=Misc Drum Machines/keynotemr101autorhythm
ELGAM CAROUSEL=Misc Drum Machines/elgamcarousel
HOHNER 80K=Misc Drum Machines/hohnerrhythm80k
AUTO DRUMMER=Misc Drum Machines/soundautodrummer
PANASONIC RD-9844=Misc Drum Machines/panasonicrd9844
LUXOR=Misc Drum Machines/luxorpassat
ANTONELLI 2377=Misc Drum Machines/antonelli2377
MORE MACHINES
SPECDRUM=Cheetah/specdrum
MXR 185=Mxr/185,Mxr/185drumcomputer,Mxr/drumcomputer
DRUM-X=Pearl/drumx
SC-40=Pearl/sc40
DPM-48=Sakata/dpm48
MDP-40=Siel/mdp40,Siel/mpd40,Misc Drum Machines/keytekmdp40
CORE EDS-16=Sonic/coreeds16v2
DR. P1=Sony/drp1
DR. P2=Sony/drp2
SR-88=Sound Master/memoryrhythmsr88,Sound Master/soundmastersr88,Sound Master/sr88memoryrhythm,Sound Master/sound master
RHYTHM 1=Sound Master/rhythm1
STIX ST-305=Sound Master/soundmasterstixst305
RPM-40=Suzuki/rpm40
ROCKSTAR=Tama/rockstar
TS-305=Tama/ts305
TECHSTAR 206=Tama/techstarts206
PCM DP50=Technics/pcmdp50
TECHNICS AX5=Technics/ax5
TECHNICS U90=Technics/u90
VERMONA DRM1 MK2=Vermona/drm1mk2
VERMONA DRM1 MK3=Vermona/drm1mk3
VERMONA DRM2=Vermona/drm2
VERMONA ER9=Vermona/er9
SPACE DRUM=Visco/spacedrum,Visco/visco
MRT-3B=Zoom/mrt3b,Zoom/mrt3
RT-123=Zoom/rt123
RT-234=Zoom/rt234
LEI DR8=Lei/dr8
LEI PSR=Lei/psr
DENON CRB-90=Misc Drum Machines/denoncrb90
MATTEL SYNSONICS=Misc Drum Machines/mattelsynsonicdrumpad,Misc Drum Machines/mattelelectronicssynsonicsdrm
DD-506=Misc Drum Machines/medelidd506
MPS-400=Misc Drum Machines/milleniummps400
MSC DL909=Misc Drum Machines/mscdl909
RSF DD30=Misc Drum Machines/rsfdd30
DRUMFIRE DF500=Misc Drum Machines/drumfiredf500
STYLOPHONE BEATBOX=Misc Drum Machines/stylophonebeatbox
WERSI PRISMA=Misc Drum Machines/wersiprismadx5
XDRUM LM-8953=Misc Drum Machines/xdrumlm8953
REALISTIC MG-670=Moog/realisticconcertmate670,Moog/realisticconcertmate
WATFORD=Misc Drum Machines/watfordelectronicsrhythmgenerator
POTIONS LXR=Sonic/potionslxr
FAIRLIGHT IIX=Fairlight/iix
FAIRLIGHT III=Fairlight/cmiiii,Fairlight/cmiiic
MIRAGE=Ensoniq/mirage
"""
MAKERS = {"ROLAND": "Roland", "BOSS": "Boss", "KORG": "Korg", "YAMAHA": "Yamaha", "ALESIS": "Alesis", "AKAI": "Akai", "SIMMONS": "Simmons"}
# body, and the four keys: kick + snare, toms + congas, percussion, hats + cymbals
COLOURS = {
    "ROLAND": ("#2E2C2A", ("#E0481F", "#EE8A1C", "#D8B02C", "#8A8F96")), "BOSS": ("#24303A", ("#2F8BE0", "#E0702A", "#38A89A", "#7A8794")),
    "KORG": ("#1F2422", ("#1FA07A", "#E0A030", "#5A8FD0", "#7F8C88")), "YAMAHA": ("#2A2433", ("#8E5BD0", "#D05A9A", "#3FA0C8", "#8A8498")),
    "ALESIS": ("#202833", ("#D0383A", "#3F7FD0", "#D8A030", "#7E8896")), "LINN + OBERHEIM": ("#2A221A", ("#C8382A", "#D89A3A", "#3E9E6B", "#8C8478")),
    "E-MU + SEQUENTIAL": ("#26282E", ("#3F8FD8", "#E2553D", "#D8B03A", "#828A94")), "AKAI": ("#2C2A2A", ("#C8302E", "#4A78B8", "#D08A2E", "#86868A")),
    "SIMMONS": ("#1C1C20", ("#D83A6A", "#3FA8D8", "#E0B030", "#808490")), "KAWAI + CASIO": ("#22302C", ("#2E9E8A", "#D8723A", "#6A7FD0", "#80908A")),
    "ANALOG + DIGITAL": ("#1E2630", ("#E06A2A", "#2FA8B8", "#A86AD0", "#78869A")), "ORGAN RHYTHMS": ("#3A2C20", ("#B8502A", "#C8923A", "#6A8F4A", "#8F8270")),
    "MORE MACHINES": ("#26262A", ("#C84A3A", "#4A8FC0", "#C8A03A", "#84848C")),
}
# In the pack's order: (kind, its short name, the most kept, how many a tab starts with, its peak in dB, the longest in s)
KINDS = [
    ("kick", "BD", 10, 2, -1, 3), ("snare", "SD", 10, 2, -2, 3), ("rim", "RS", 3, 1, -5, 2), ("clap", "CP", 4, 1, -3, 3), ("snap", "SN", 1, 0, -6, 2),
    ("closedhat", "CH", 4, 1, -9, 2), ("pedalhat", "PH", 1, 1, -10, 2), ("openhat", "OH", 3, 1, -8, 4), ("tom", "TM", 6, 3, -3, 5),
    ("crash", "CC", 3, 1, -6, 8), ("ride", "RD", 2, 1, -9, 8), ("cymbal", "CY", 2, 1, -7, 8), ("cowbell", "CB", 2, 1, -7, 2), ("conga", "CG", 4, 2, -5, 3),
    ("bongo", "BG", 2, 0, -6, 3), ("timbale", "TI", 2, 0, -5, 3), ("clave", "CL", 1, 1, -7, 2), ("block", "BK", 2, 0, -7, 2), ("maracas", "MA", 1, 1, -10, 2),
    ("shaker", "SH", 2, 0, -9, 3), ("cabasa", "CA", 1, 0, -10, 3), ("tambourine", "TB", 1, 1, -9, 3), ("agogo", "AG", 2, 0, -8, 3), ("guiro", "GU", 2, 0, -9, 3),
    ("triangle", "TR", 1, 0, -10, 5), ("whistle", "WH", 1, 0, -9, 3), ("surdo", "SU", 2, 0, -4, 5), ("perc", "PC", 6, 0, -6, 4),
]
ORDER = {k[0]: i for i, k in enumerate(KINDS)}
PERCS = [(n, r) for n, r in [("quijada", r"qu?i?ja|quij"), ("vibraslap", r"vibr?a? ?s"), ("chime", r"chime|bell ?tree"), ("cuica", r"cuic|quica"), ("gong", r"gong"),
                             ("zap", r"zap|laser"), ("scratch", r"scra?tch"), ("noise", r"nois"), ("hit", r"\bhit"), ("bell", r"bell"), ("click", r"clic")]]
PITCHED = ("tom", "conga", "bongo", "timbale", "agogo", "block", "cowbell", "surdo")
CLEAR = ("kick", "snare", "rim", "clap", "closedhat", "pedalhat", "openhat", "tom", "crash", "ride", "cymbal", "cowbell")

# ---- what a file is, from its name --------------------------------------------------------------

# in order: the first that fits. On a name split into words: lower case, camel case and digits apart
RULES=[
 ("loop",r"\b(loops?|beats?|bpm|pattern|bossa ?nova|rhumba|rumba|samba|swing|waltz|march|tango|cha ?cha|slow rock|rock \d|break|groove|fill|song|demo|chord|pad|bass ?line|string|piano|organ|lead|brass|guitar|melod\w*|seq)\b"),
 ("rim",r"\b(rims?|rim ?shots?|rs|side ?sticks?|x ?stick|cross ?sticks?|stick|sd stick)\b"),
 ("clap",r"\b(claps?|hand ?claps?|hcp|cp|clp|clps?)\b"),
 ("snap",r"\b(snaps?|finger ?snaps?|fingers?)\b"),
 ("cowbell",r"\b(cow ?bells?|cow|cb|cowb)\b"),
 ("agogo",r"\bagogos?\b"),
 ("pedalhat",r"\b((hh|hi ?hat|hat|hh ?)\s*(p|ped|pedal|foot|half|mid)|(pedal|foot|half|mid)\s*(hh|hi ?hat|hat)|phh|hhp)\b"),
 ("openhat",r"\b((open|op|opn|o|long)\s*(hh|hi ?hats?|hats?|high ?hats?)|(hh|hi ?hats?|hats?|high ?hats?|hhat)\s*(\d+\s*)?(o|op|opn|open|opened|long)|ohh?|hho|hhop?|hhod\w*|oh)\b"),
 ("closedhat",r"\b((closed?|cl|cls|c|short|tight|shut)\s*(hh|hi ?hats?|hats?|high ?hats?)|(hh|hi ?hats?|hats?|high ?hats?|hhat)\s*(\d+\s*)?(c|cl|cls|clsd|closed?|short)|chh?|hhc|hhcl?|hhcd\w*|ch|hh|hi ?hats?|hats?|high ?hats?|hhat)\b"),
 ("crash",r"\b(crash\w*|crsh|crs|cr|cc|china|chinese|splash|cs ?h ?d\w*)\b"),
 ("ride",r"\b(rides?|rd|rc|ride ?bell|cup)\b"),
 ("cymbal",r"\b(cymbals?|cymb?|cy|sizzle|gong)\b"),
 ("tom",r"\b(toms?|tom[lmhf]|lt|mt|ht|ft|[lmh]td\w*|[lmh]tad\w*|floor|[hlm]i?t\d*|e ?tom|tomtom|syn ?tom)\b"),
 ("kick",r"\b(kicks?|kik|kck|bass ?drums?|bd\w?|bassd|b ?drum|bt|kd|bdrum)\b"),
 ("snare",r"\b(snares?|snr|snre|sd\w?|sn|snaredrums?|s ?drum|snrs?|ssd|brush\w*|st)\b"),
 ("conga",r"\b(congas?|congo|cng|cga|[hlm]c|tumba|quinto|cuica|quica|slap)\b"),
 ("bongo",r"\b(bongos?|bng|bon)\b"),
 ("timbale",r"\b(timbal\w*|timb)\b"),
 ("clave",r"\b(claves?|clv|cl|clav)\b"),
 ("maracas",r"\b(marac\w*|mara|mar|ma)\b"),
 ("perc",r"\b(quijad\w*|qjada|quij\w*|quid|vibra ?slap|star ?chimes?|chimes?)\b"),
 ("shaker",r"\b(shak\w*|shk|shkr)\b"),
 ("cabasa",r"\b(cab[ae]s\w*|cab|caba)\b"),
 ("tambourine",r"\b(tamb\w*|tam|tmb|jingle|sleigh ?bells?)\b"),
 ("guiro",r"\b(guiros?|scrap\w*)\b"),
 ("triangle",r"\b(triang\w*|tri)\b"),
 ("block",r"\b((wood|temple) ?blocks?|blocks?|wood|wb|castanet\w*|cast)\b"),
 ("whistle",r"\bwhistles?\b"),
 ("surdo",r"\b(surdo|pandeiro|tabla|taiko|timpani|djembe|log)\b"),
 ("tom",r"\bdrum (hi|lo|mid|low|high)\b"),
]
RULES=[(n,re.compile(r)) for n,r in RULES]
def words(name):
    n=re.sub(r"\.wav$","",name,flags=re.I)
    n=re.sub(r"([a-z])([A-Z])",r"\1 \2",n); n=re.sub(r"([A-Za-z])(\d)",r"\1 \2",n); n=re.sub(r"(\d)([A-Za-z])",r"\1 \2",n)
    n=re.sub(r"[^A-Za-z0-9]+"," ",n).lower()
    return re.sub(r"\s+"," ",n).strip()

MORE=[
 ("closedhat",r"(\w(clhh|(?<!c)chh|hhc|hhcl|clhat|closedhat|hatcl|cht|ch)|hh ?clos\w*|hh ?cl\w*|clo?s?e?d? ?h ?\d*|cl hh?|tight h|hat ?c\w*)$"),
 ("openhat",r"(\w(ophh|ohh|hho|hhop|ophat|openhat|oh|hhopen)|hh ?o\w*|open h ?\d*|op h|hat ?o\w*)$"),
 ("pedalhat",r"(pdl ?hh|ped h|pedl? h|hh ?ped\w*)"),
 ("rim",r"(\w(stk|stik|stick|rim)|\brm ?\d*|rimsh\w*|sidest\w*|amb ?stk)$"),
 ("cowbell",r"\b(cow\w*|\w*cowbel\w*|owbell|cwbell)\b"),
 ("clap",r"\b(cla|clapp?\w*|hclap)\b"),
 ("crash",r"(\w(crsh|crash)|\bspla ?c?|\bc)$"),
 ("ride",r"\brid\b"),
 ("cymbal",r"\b(cymba|cym\w*)\b|\wcym$"),
 ("tom",r"(\btm|\w(tom|toms|tm|tomm)|\bt|lot|hit|\bf ?tom|\bto)$|\b[123] ?to\b|\btoms?\b"),
 ("kick",r"(\w(kik|kick|bd|kk)|\bk|\bki|\bbass( d)?|\bfoot)$"),
 ("snare",r"(\w(snr|snare|sn|sd|snrl|snrlite)|\bs|\bsd\w*)$"),
 ("conga",r"\b(cong\w+|cng\w+|con|hcng|lcng|[hl]icon|locon\w*|cg)\b"),
 ("bongo",r"\b(bong\w*|bng\w*|bgo?|[hlm]bog)\b"),
 ("timbale",r"\b(timb?\w*|\w*timbal\w*)\b"),
 ("whistle",r"\b(wh?istl?\w*|whstl)\b"),
 ("guiro",r"\b(\w*guir\w*)\b"),
 ("block",r"\b(\w*bloc?k|woodb\w*|wod)\b"),
 ("agogo",r"\b(\w*ago\w*)\b"),
 ("triangle",r"\b(tria\w*)\b"),
 ("shaker",r"\b(sha)\b"),
 ("maracas",r"\bmarca\b"),
 ("surdo",r"\b(\w*srd|tabl\w*|cuic\w*|\w*cuic)\b"),
 ("perc",r"\b(vibr?a?s\w*|vibs|percs?|percussion|perc\w+|per|\w*per \d+|pc|misc drum)\b"),
]
MORE=[(n,re.compile(r)) for n,r in MORE]
GLUED=(("cowbell","cowbell"),("rim","rimshot"),("clap","clap"),("openhat","openhat"),("openhat","hatopen"),("closedhat","closedhat"),("closedhat","hihat"),("crash","crash"),("cymbal","cymbal"),("tom","tomlo"),("tom","tomhi"),("tom","tommid"),("kick","kick"),("kick","bassdrum"),("snare","snare"),("conga","conga"),("bongo","bongo"),("tambourine","tamb"),("shaker","shaker"),("maracas","marac"),("agogo","agogo"))
def kind(path,model=''):
    """path: the folder's own, below the machine's."""
    parts=path.split('/'); w=words(re.sub(r"^.*(Sample Pack|MaxV)[_ -]+","",parts[-1]))
    w=re.sub(r"\bmax v\b","",w)
    w=re.sub(r" ?ch \d+$","",w) if re.search(r"Kawai R-?100\b",model) else w   # its channel
    if "+" in parts[-1] and re.search(r"kick|snare|ride|stick",parts[-1],re.I): return "loop"   # two at once
    for m in re.findall(r"([a-z]+)[^a-z0-9]*(\d+)",model.lower()):
        w=re.sub(r"\b"+" ?".join(m[0])+" ?"+" ?".join(m[1])+r"( [a-z] )?","",w)
    w=re.sub(r"\s+"," ",w).strip()
    m=re.match(r"(ki|sn|cc|cr|cl|ho|hc|tm|cp|rs|rd) ?rx\b",w)
    if m: return dict(ki='kick',sn='snare',cc='crash',cr='crash',cl='clap',cp='clap',ho='openhat',hc='closedhat',tm='tom',rs='rim',rd='ride')[m[1]]
    if re.search(r"\b(rev|reverse|loops?\d*)\b",w): return "loop"
    if re.search(r"bd ?(hh|sn|rim|perc)|bdsn|bdrim|bdperc",w): return "loop"
    for n,r in RULES:
        if r.search(w): return n
    j=w.replace(' ','')
    for n,k in GLUED:
        if k in j: return n
    bare=re.sub(r"( \d+)+$","",w)
    for n,r in MORE:
        if r.search(bare) or n=="perc" and r.search(w): return n
    for p in reversed(parts[:-1]):
        q=words(re.sub(r"Sample Pack.*","",p)); q=re.sub(r"\b(drum|kit|set|dry)\b","",q)
        for n,r in RULES[1:]:
            if r.search(q): return n
        if re.search(r"\b(bass ?drums?|ac ?bd|e ?bd)\b",q): return "kick"
        if re.search(r"\b(ac ?sn|e ?sn)\b",q): return "snare"
        if re.search(r"\bperc",q): return "perc"
    return None


def model(maker, folder):
    """A folder's machine, as MACHINES has it: no maker, no spaces, lower case."""
    f = re.sub(r"^(Sequential Circuits|Sequential|Electro[- ]Harmonix|Sound Master|Ace Tone|Roland|Korg|Yamaha|Alesis|Linn|Oberhe?i?e?m|Boss|Casio|Akai|Emu|E-?mu|Kawai|Simmons|Univox|"
               r"Vermona|Visco|Zoom|" + re.escape(maker) + r")[ _-]*", "", folder, flags=re.I)
    return re.sub(r"[^a-z0-9+]", "", f.lower()) or maker.lower()


def score(files):
    """Better: a kit's essentials, then more of its drums, more kinds, more files known by name."""
    named = {k: v for k, v in files.items() if k not in (None, "loop")}
    n = sum(map(len, named.values()))
    basics = sum(bool(named.get(k)) for k in ("kick", "snare")) + any(named.get(k) for k in ("closedhat", "openhat", "cymbal", "crash"))
    return basics * 3 + min(3, len(named) / 4) + sum(bool(named.get(k)) for k in CLEAR) * .5 + len(named) * .25 + min(n, 60) / 20 + n / max(1, sum(map(len, files.values())))


def wanted():
    category = None
    for line in MACHINES.strip().split("\n"):
        if "=" not in line:
            category = line
            continue
        title, places = line.split("=")
        yield category, title, [p if "/" in p else MAKERS[category] + "/" + p for p in places.split(",")]


# ---- what a file sounds like --------------------------------------------------------------------

def load(path):
    """At 48 kHz, (frames, channels); one channel when both are the same."""
    run = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-map", "0:a:0", "-t", "12", "-af", "aresample=48000:resampler=soxr:precision=28",
                          "-ac", "2", "-f", "f32le", "-"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, stdin=subprocess.DEVNULL)
    x = np.frombuffer(run.stdout, dtype="<f4").reshape(-1, 2)
    if len(x) and np.max(np.abs(x[:, 0] - x[:, 1])) <= 1e-4 * max(1e-9, np.max(np.abs(x))):
        x = x[:, :1]
    return x


EDGES = [0, 60, 120, 250, 500, 1000, 2000, 4000, 8000, 24001]


def features(x):
    """(its spectrum over time in dB, 9 bands by 5 moments; its main frequency)."""
    m = x.mean(axis=1)
    out, size = [], 2048
    for at in (0, 1024, 3072, 7168, 15360):
        part = m[at:at + size]
        part = np.pad(part, (0, size - len(part))) * np.hanning(size)
        p = np.abs(np.fft.rfft(part)) ** 2
        f = np.fft.rfftfreq(size, 1 / RATE)
        out += [p[(f >= a) & (f < b)].sum() for a, b in zip(EDGES, EDGES[1:])]
    e = np.array(out)
    db = np.maximum(10 * np.log10(e / max(e.max(), 1e-20) + 1e-12), -50)
    body = m[256:256 + 16384]
    p = np.abs(np.fft.rfft(body * np.hanning(len(body)), 65536)) if len(body) > 64 else np.zeros(32769)
    return db, float(np.argmax(p[54:]) + 54) * RATE / 65536


def look(path):
    """{start, end (frames), peak, feature, pitch}, or None: nothing in it, or not to be read."""
    try:
        x = load(path)
        a = np.max(np.abs(x), axis=1) if len(x) else np.zeros(0)
        peak = float(a.max()) if len(a) else 0.0
        if peak < 0.002:
            return None
        loud = np.nonzero(a > peak * 0.01)[0]
        start = max(0, int(loud[0]) - 24)
        end = min(len(x), int(np.nonzero(a > peak * 0.0006)[0][-1]) + 480)
        f, pitch = features(x[start:end])
        return dict(start=start, end=end, peak=peak, f=[round(float(v), 1) for v in f], pitch=round(pitch, 1))
    except Exception:   # noqa: BLE001 - counted, and left out
        return None


def fits(k, m):
    """Whether it sounds like what its name says: a "closed hat" that is all bass is something else."""
    e = 10 ** (np.array(m["f"][:9]) / 10)
    e /= e.sum()
    low, high = e[:3].sum(), e[6:].sum()
    long = (m["end"] - m["start"]) / RATE
    wrong = {"kick": low < .15 and high > .5, "snare": low > .97, "clap": low > .8, "rim": low > .9, "closedhat": low + e[3] > .6 or long > 1.2,
             "openhat": low + e[3] > .6, "tom": high > .7, "conga": high > .7, "crash": low > .8 or long < .25, "ride": low > .8 or long < .15, "cowbell": low > .7}
    return not wrong.get(k, False)


def render(job):
    path, target, start, end, gain = job
    x = load(path)[start:end] * gain
    n = min(240, len(x))
    x = x.copy()
    x[-n:] *= np.linspace(1, 0, n)[:, None]
    if start:
        k = min(12, len(x))
        x[:k] *= np.linspace(0, 1, k)[:, None]
    run = subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "f32le", "-ar", str(RATE), "-ac", str(x.shape[1]), "-i", "-", "-c:a", "pcm_s24le", target],
                         input=x.astype("<f4").tobytes(), stderr=subprocess.PIPE)
    return run.stderr.decode(errors="replace") if run.returncode else ""


# ---- which are kept -----------------------------------------------------------------------------

def apart(a, b):
    """How far two sounds are from each other: 0 the same recording."""
    return float(np.sqrt(np.mean((a["v"] - b["v"]) ** 2))) + 6 * abs(np.log2(a["long"] / b["long"]))


def choose(sounds, most):
    """The one most like the others first, then each the farthest from those there; no recording twice."""
    unique = []
    for s in sounds:
        if all(apart(s, u) > 1.0 for u in unique):
            unique.append(s)
    if not unique:
        return [], 0
    middle = min(unique, key=lambda s: sum(apart(s, u) for u in unique))
    kept = [middle]
    while len(kept) < min(most, len(unique)):
        kept.append(max((u for u in unique if not any(u is k for k in kept)), key=lambda u: min(apart(u, k) for k in kept)))
    return kept, len(unique)


def named(kind, code, kept, start):
    """[(name, short name, laid out in a tab, sound)...]: the drums that have a pitch from low to high."""
    if kind in PITCHED and len(kept) > 1:
        kept = sorted(kept, key=lambda s: s["pitch"])
        n = len(kept)
        thirds = ["lo", "hi"] if n == 2 else [("lo", "mid", "hi")[i * 3 // n] for i in range(n)]
        laid = {round(i * (n - 1) / max(1, min(start, n) - 1)) for i in range(min(start, n))} if start > 1 else {n // 2} if start else set()
        count, out = collections.Counter(), []
        for i, (third, s) in enumerate(zip(thirds, kept)):
            count[third] += 1
            number = count[third]
            first = code[0]
            if kind == "tom" or kind == "conga":
                short = third[0].upper() + first
            else:
                short = code + third[0].upper()
            out.append((third + kind + (f" {number}" if number > 1 else ""), short + (str(number) if number > 1 else ""), i in laid, s))
        return out
    if kind == "perc":   # what the file says it is, when that is a word
        count, out = collections.Counter(), []
        for i, s in enumerate(kept):
            word = next((name for name, r in PERCS if re.search(r, words(s["path"].split("/")[-1]))), "perc")
            count[word] += 1
            number = f" {count[word]}" if count[word] > 1 else ""
            out.append((word + number, (code if word == "perc" else word[:3].upper()) + number.strip(), i < start, s))
        return out
    return [(kind + (f" {i + 1}" if i else ""), code + (str(i + 1) if i else ""), i < start, s) for i, s in enumerate(kept)]


def slug(text):
    return re.sub(r"[^a-z0-9]+", "-", text.lower()).strip("-")


def write(out, pack_id, title, category, folder, sounds):
    """sounds: (note, name, short name, laid out, wav)."""
    body, keys = COLOURS[category]
    short = re.sub(r"[^A-Z0-9]", "", title.split()[-1] if re.search(r"\d", title.split()[-1]) else title)
    number = re.search(r"\d{3,4}", title)   # TR-727 is a 727
    short = number[0] if number else short
    bp.MACHINE_STYLES[pack_id] = (title, short[:4], dict(body=body, keys=keys))
    lines = bp.style_block(pack_id, [(note, name, 1) for note, name, _, _, _ in sounds])
    lines[0] = lines[0].replace("<twonk ", f'<twonk category="{category}" ')
    info = {note: (code, laid) for note, _, code, laid, _ in sounds}
    styled = []
    for line in lines:
        m = re.search(r'<sound note="(\d+)" short="[^"]*"', line)
        if m:
            code, laid = info[int(m[1])]
            line = line.replace(m[0], f'<sound note="{m[1]}" short="{code}"' + (' tab="1"' if laid else ""))
        styled.append(line)
    regions = [f"<region> sample={wav} key={note} pitch_keycenter={note} lovel=0 hivel=127" for note, _, _, _, wav in sounds]
    with open(os.path.join(out, pack_id, pack_id + ".sfz"), "w") as f:
        f.write("\n".join([f"// {pack_id} - made by import_vintage.py from \"{folder}\" of Onibaku's sample pack; not for passing on"] + styled + bp.MACHINE_HEAD + regions) + "\n")
    with open(os.path.join(out, pack_id, pack_id + ".sounds"), "w") as f:
        for note, name, _, _, _ in sounds:
            f.write(f"{note}\t{name}\t1\n")


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    only = set(sys.argv[sys.argv.index("--only") + 1].split(",")) if "--only" in sys.argv else None
    if only:
        args.remove(sys.argv[sys.argv.index("--only") + 1])
    if len(args) < 2:
        sys.exit(__doc__)
    source, out = os.path.abspath(args[0]), os.path.abspath(args[1])
    cache = os.path.abspath(args[2]) if len(args) > 2 else out.rstrip("/") + ".cache"
    os.makedirs(out, exist_ok=True)
    os.makedirs(cache, exist_ok=True)

    # every file's path, once: the collection may be on a slow share
    listing = os.path.join(cache, "files.json")
    if os.path.exists(listing):
        files = json.load(open(listing))
    else:
        files = [os.path.relpath(os.path.join(d, f), source) for d, _, names in os.walk(source) for f in names if f.lower().endswith(".wav")]
        json.dump(files, open(listing, "w"))
    folders = collections.defaultdict(lambda: collections.defaultdict(list))
    for path in sorted(files):
        parts = path.split("/")
        if len(parts) > 2:
            folders[parts[0] + "/" + model(parts[0], parts[1])][parts[1]].append(path)

    picked, missing = [], []
    for category, title, places in wanted():
        if only and title not in only:
            continue
        best = None
        for place in places:
            place, _, part = place.partition(":")
            for folder, paths in folders.get(place, {}).items():
                paths = [p for p in paths if not part or p.split("/")[2] == part]
                kinds = collections.defaultdict(list)
                for p in paths:
                    kinds[kind("/".join(p.split("/")[2:]), folder)].append(p)
                if best is None or score(kinds) > best[0]:
                    best = (score(kinds), place.split("/")[0] + "/" + folder, kinds)
        if best is None:
            missing.append(title)
            continue
        pool = {}
        for k in ORDER:
            paths = best[2].get(k, [])
            step = max(1.0, len(paths) / POOL)
            pool[k] = [paths[int(i * step)] for i in range(min(len(paths), POOL))]
        picked.append((category, title, best[1], pool))

    record = os.path.join(cache, "looks.json")
    known = json.load(open(record)) if os.path.exists(record) else {}
    todo = sorted({p for _, _, _, pool in picked for paths in pool.values() for p in paths} - set(known))
    with ProcessPoolExecutor(WORKERS) as workers:
        for i in range(0, len(todo), 2000):
            part = todo[i:i + 2000]
            known.update(zip(part, workers.map(look, [os.path.join(source, p) for p in part], chunksize=16)))
            json.dump(known, open(record, "w"))
        jobs, report, taken = [], [], []
        for category, title, folder, pool in picked:
            sounds, unique = [], 0
            for k, code, most, start, peak, longest in KINDS:
                good = []
                for p in pool[k]:
                    m = known[p]
                    if m and (m["end"] - m["start"]) / RATE <= longest:
                        good.append(dict(m, path=p, v=np.array(m["f"]), long=max(480, m["end"] - m["start"]), kind=k))
                good = [m for m in good if fits(k, m)] or good   # a machine whose own hats are odd keeps them
                kept, n = choose(good, most)
                unique += n
                sounds += [(name, code2, laid, s, peak) for name, code2, laid, s in named(k, code, kept, start)]
            kinds = {s[3]["kind"] for s in sounds}
            metal = kinds & {"closedhat", "openhat", "cymbal", "crash", "ride"}
            full = {"kick", "snare"} <= kinds and (metal or "tom" in kinds)
            if len(sounds) < 6 or not (full or len(kinds - {"perc"}) >= 6):
                report.append(f"  left out: {title} ({folder}): {len(sounds)} sounds, {', '.join(sorted(kinds))}")
                continue
            # another's copy: most of its sounds are there already
            copy = None
            for other, theirs in taken:
                same = sum(any(o["kind"] == s[3]["kind"] and apart(o, s[3]) <= 1.0 for o in theirs) for s in sounds)
                if same > 0.6 * len(sounds):
                    copy = other
                    break
            if copy:
                report.append(f"  left out: {title} ({folder}): the sounds of {copy}")
                continue
            taken.append((title, [s[3] for s in sounds]))
            while len(sounds) > MOST:   # the last of those a tab does not start with
                sounds.pop(max(i for i, s in enumerate(sounds) if not s[2]))
            if len(sounds) <= 16 or not full:   # few enough, or percussion: from the first
                sounds = [(name, code, laid or i < 16, s, peak) for i, (name, code, laid, s, peak) in enumerate(sounds)]
            pack_id = "vdm-" + slug(title.replace("+", " plus "))
            os.makedirs(os.path.join(out, pack_id, "wav"), exist_ok=True)
            rows = []
            for i, (name, code, laid, s, peak) in enumerate(sounds):
                wav = f"{36 + i:03d}-{slug(name)}.wav"
                rows.append((36 + i, name, code, laid, wav))
                jobs.append((os.path.join(source, s["path"]), os.path.join(out, pack_id, "wav", wav), s["start"], s["end"], 10 ** (peak / 20) / s["peak"]))
            write(out, pack_id, title, category, folder, rows)
            print(f"{category[:8]:8} {title:20} {len(rows):3} sounds, {sum(r[3] for r in rows):2} in a tab, of {unique:4} different in {folder}")
        problems = [p for p in workers.map(render, jobs, chunksize=8) if p]
    print("\n".join(report))
    if missing:
        print("  no folder: " + ", ".join(missing))
    print(f"{len(taken)} packs, {len(jobs)} samples, {sum(known[p] is None for p in {p for _, _, _, pool in picked for paths in pool.values() for p in paths})} files empty or not read")
    if problems:
        sys.exit("\n".join(problems[:5]))


if __name__ == "__main__":
    main()
