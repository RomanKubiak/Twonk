# Drum packs from FL Studio

`brain/samples/tools/import_fl.py` makes sampler packs from the samples an FL Studio installation comes
with (`Data/Patches/Packs`). They belong to Image-Line and its partners: an owner of FL Studio may make
music with them, not pass them on. So the packs are made on the owner's machine and go to the owner's
brain; none of it is in this repository, and a session shared with others names its sounds only.

    python3 -I brain/samples/tools/import_fl.py ".../FL Studio 2026/Data/Patches/Packs" <out> [<cache>]
    rsync -a <out>/ atom@brain:/media/ssd/twonk/drumpacks/

It needs ffmpeg with soxr and about 5 GB of disk for `<out>` and its cache (not a /tmp in memory). The
packs go in the media folder's `drumpacks/`, beside those SAVE AS PACK makes: a deploy leaves that folder
alone. The app reads it when it starts. A copy in `~/.local/share/twonk/twonk/drumpacks/` is used while
the drive is away.

55 packs, 4076 samples, 1.3 GB:

| Category | Packs |
|---|---|
| DRUM KITS | HQ FUNK, JAZZ, METAL and ROCK, GROOVE BIAS, ROCK, THROWER, JAYCE LEWIS, OVERHEAD, FL KIT 01-07 |
| KICKS, SNARES, HATS | CLASSIC (the machines, studio, acoustic) and the ModeAudio families: ATTACK, HOUSE, POWER, ELECTRO, MODERN |
| CLAPS + RIMS | CLAPS, CLAPS MODERN, SNARE CLAPS, RIMS + STICKS |
| CYMBALS + TOMS | CYMBALS CLASSIC and ELECTRO, TOMS, TOMS ELECTRO |
| LATIN + PERCUSSION | CONGAS + BONGOS, LATIN PERCUSSION (both with the brain's own TR-727, TR-808, TR-626, R-8 and LinnDrum ones), WORLD DRUMS, SHAKERS, PERC MIXED, PERC ELECTRO |
| FX + VOICES | ZAPS + NOISES, IMPACTS + DROPS, RISERS, SCENES + HITS, FOLEY (two), VOCALS |

- A library pack holds up to 92 one-shots, each at a peak of -1 dB, filed in groups. A kit tab made of
  one lays out eight tracks, not ninety.
- A kit keeps its own levels: its velocity layers go across velocity, spare takes are round robins, the
  microphones play together, and the closed and pedal hats choke the open one.
- Left out: the melodic instruments, FLEX's own format, the drum loops, stick noises, and the second hat
  and the side microphone of the Jayce Lewis kit.

FL's `.wav` files are mostly Ogg Vorbis in a RIFF wrapper; the tool takes the stream out.

## The pickers

`<twonk category="..." library="1">` and `<sound group="...">` in a pack's SFZ file it in the pickers
(`SamplePacks`). MACHINE lists the packs by category. Choosing one leads to its sounds, which stay open
and are heard as they are tapped; `< MACHINES` goes back.
