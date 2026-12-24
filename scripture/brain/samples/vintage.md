# Drum packs from a collection of vintage machines

`brain/samples/tools/import_vintage.py` makes a sampler pack of each machine in Onibaku's "Ultimate Vintage
Drum Machines Sample Pack": 784 folders, 100 500 WAV files, 13 GB, named in every way there is. The samples
are not ours to pass on: the packs go to the owner's brain, and only the tool is in this repository.

    python3 -I brain/samples/tools/import_vintage.py ".../Vintage Drum Machines" <out> [<cache>] [--only TITLE,TITLE]
    rsync -a <out>/ atom@brain:/media/ssd/twonk/drumpacks/

It needs ffmpeg with soxr and numpy. The first run listens to about 20 000 files, a few minutes; what it
heard is kept in `<cache>`. The app reads the packs when it starts.

232 packs, 6630 samples, 638 MB, under headings of their own in the pickers:

| Category | Machines |
|---|---|
| ROLAND | CR-78, CR-80, CR-1000, CR-8000, TR-33, TR-55, TR-66, TR-77, RHYTHM 330, PB-300, TR-505, TR-606, TR-626, TR-707 MOD, TR-727, TR-808 LOFI, TR-909 MOD, TR-909 LOFI, DDR-30, R-5, R-8, R-70, MC-09, MC-303, MC-505, MC-909, D2, SPD-20, SPD-S, TD-7, MT-32, SC-88, CM D-110 |
| BOSS | DR-55, DR-110, DR-220, DR-5, DR-202, DR-550, DR-550 MKII, DR-660, DR-70, DR-770, DR-880, JS-5 |
| KORG | MINIPOPS 120, KR MINI, KR-33, KR-55, KR-55B, DDM-110, DDM-220, DDD-1, DDD-5, DRM-1, S3, ER-1, EMX-1, ESX-1, WAVEDRUM |
| YAMAHA | MR-10, RX-5, RX-7, RX-8, RX-11, RX-15, RX-17, RX-21, RX-21L, RX-120, RY-8, RY-10, RY-30, RM-50, RM1X, SU700, EMR-1, PTX8, DD-5, DD-7, DD-10, DD-11, DD-20, DD-35, DD-65, DTXPRESS |
| ALESIS | HR-16, HR-16B, SR-16, SR-15, SR-18, D4, DM5 |
| LINN + OBERHEIM | LM-1, LM-2, LINN 9000, DMX, DX, FORAT F9000 |
| E-MU + SEQUENTIAL | DRUMULATOR, SP-12, SP-1200, E-DRUM, PROCUSSION, STUDIO 440 |
| AKAI | XE8, XR10, XR20, MPC60, MPC3000 |
| SIMMONS | SDS-1, SDS-V, SDS-8, SDS-9, SDS-1000, SDS-2000, SDX |
| KAWAI + CASIO | R-50, R-50E, R-100, ACR-20, XD-5, RZ-1, SK-1, MA-101, SA-10, MT-500, MT-800, HT-700, CZ-230S, RAP-1 |
| ANALOG + DIGITAL | AIRBASE 99, XBASE 09, MFB-301, MFB-501, MFB-502, MFB-512, MFB-522, MFB-712, MIAMI, CONCUSSOR, MACHINEDRUM, NORD MODULAR, NORD MICRO, DRUMSTATION, RAVE-O-LUTION, TECHNOX, POLIVOKS, WIARD 300, MOOG VOYAGER |
| ORGAN RHYTHMS | RHYTHM ACE, RHYTHM ACE FR-7L, RHYTHM KING, RHYTHM MASTER, RHYTHM FEVER, MINOMATIC, BOHM S78, BOHM SOUNDLAB, BOHM, RITMO 20, DRM-15, DRM-16, DRM-32, DRUMSTAR 80, FARFISA RM16, GULBRANSEN, AUTOVARI 64, HAMMOND RHYTHM II, KAY DRM-1, KAY R8, KENT K200, MAESTRO RHYTHM KING, OLSON, SIDE PRINCE, SOLTON, UNIVOX SR-95, WURLITZER, ELECTONE EL-605, RHYTHM BOY 480, HITMIX, MELOSONIC 350, KEYNOTE MR-101, ELGAM CAROUSEL, HOHNER 80K, AUTO DRUMMER, PANASONIC RD-9844, LUXOR, ANTONELLI 2377 |
| MORE MACHINES | SPECDRUM, MXR 185, DRUM-X, SC-40, DPM-48, MDP-40, CORE EDS-16, DR. P1, DR. P2, SR-88, RHYTHM 1, STIX ST-305, RPM-40, ROCKSTAR, TS-305, TECHSTAR 206, PCM DP50, TECHNICS AX5, TECHNICS U90, VERMONA DRM1 MK2, VERMONA DRM1 MK3, VERMONA DRM2, VERMONA ER9, SPACE DRUM, MRT-3B, RT-123, RT-234, LEI DR8, LEI PSR, DENON CRB-90, MATTEL SYNSONICS, DD-506, MPS-400, MSC DL909, RSF DD30, DRUMFIRE DF500, STYLOPHONE BEATBOX, WERSI PRISMA, XDRUM LM-8953, REALISTIC MG-670, WATFORD, POTIONS LXR, FAIRLIGHT IIX, MIRAGE |

How a pack is made:

- One folder a machine, the one with the most of a kit in it. Folders are not mixed: they are other units,
  recorded at other levels.
- A file's name says what it is; where the sound contradicts it (a closed hat that is all bass) it is left
  out. So are rhythms, loops, reversed ones and two drums at once.
- The same recording at another level or in another format is taken once. Of what is left, each kind of
  sound has a share, up to 64 a pack: the most typical one first, then those that differ the most.
- Silence around a sound goes, and each kind has its peak: kick -1 dB, snare -2, closed hat -9...
- Toms, congas and bells are in the order of their pitch: lo, mid, hi.
- A kit tab starts with one or two of each kind (`<sound tab="1">`), about 6 to 21 tracks; the others are in
  each track's picker.

Left out:

- What the brain has as whole or better: TR-808, TR-909, TR-707, R-8 MKII, LinnDrum, Drumtraks, KPR-77, MS-20,
  Mini Pops 7, DRM1. The CR-8000, TR-505, TR-606, TR-626 and TR-727 are here too, with more or better named
  sounds than the packs under DRUM MACHINES, which stay for the sessions that use them.
- Yamaha RY-20 and the E-mu Orbit, Planet Earth, Proteus 2000, PX-7, MoPhatt and Xtreme Lead "-1" folders:
  their files are empty in the copy this was made from.
- Folders without a kit in them, and synths with a few drum sounds.
