# osdk: The Open Source Drum Kit

A real acoustic kit for the core's sampler tracks. It's the machine **OPEN DRUM KIT** (short
name KIT).

- **Samples:** Real Music Media's Open Source Drum Kit, 96 kHz / 24-bit stereo, public domain.
  They come from [crabacus/the-open-source-drumkit](https://github.com/crabacus/the-open-source-drumkit)
  at a pinned commit. `tools/build_packs.py` fetches them into `samples/kits/osdk/`, which is
  git-ignored because the kit is 657 MB.
- **Mapping:** `osdk-map.sfz`. It's BaardW's complete-kit mapping from the
  [KVR thread](https://www.kvraudio.com/forum/viewtopic.php?t=277132) (2010, public domain), moved
  to the GitHub file names. All 754 distinct samples there are byte-identical to the
  linuxaudio.org archive his mapping was written for. On top of his kit:
  - the butt-end snare (his own one-hand mapping);
  - snares off;
  - the gong.

  `tools/osdk_mapping.py` wrote the file and lists every change.

Build and deploy:

```
python3 -I samples/tools/build_packs.py osdk     # -> samples/packs/osdk (296 MB: 681 samples at 48 kHz)
brain/build.sh deploy atom@twonk             # copies brain/samples/packs/ with the app
```

## Notes (General MIDI where there is one)

| Note | Piece | Layers | Note | Piece | Layers |
|---|---|---|---|---|---|
| 35, 36 | kick | 21 | 42 | hi-hat closed | 19 |
| 37 | side stick | 3 (round robin) | 44 | hi-hat pedal | 18 |
| 38 | snare, top + bottom mic | 37 | 46 | hi-hat half closed | 37 |
| 39 | rim shot | 16 | 54 | hi-hat half open | 35 |
| 40 | snare butt end | 11 | 49 | crash edge | 6 |
| 33 | snares off | 27 | 55 | crash | 25 |
| 41, 43 | low tom, top + under mic | 37 | 56 | crash edge | 6 |
| 45, 47 | mid tom | 35 | 57 | crash bell | 14 |
| 48, 50 | high tom | 36 | 51 / 52 / 53 | ride / edge / bell | 17 / 5 / 5 |
| 28-31 | gong: mallet, wood stick, metal stick, scrape | 5 / 19 / 8 / 4 | | | |

The second note of a pair (35, 43, 47, 50) plays the same drum, so a keyboard player can
alternate hands. The app's sound list shows each piece once.

How the kit plays:
- **Velocity:** a step's velocity picks the layer. The kit gets quiet at low velocities, as
  Baard tuned it: about −55 dB at 20 against −8 dB at 127 on the snare.
- **Hi-hat choke:** half-closed and half-open are cut off by any hi-hat. This works only
  inside one SFZ instance, as in any other SFZ player. Each sampler track runs its own instance,
  so a closed-hat track doesn't cut off an open-hat track.
