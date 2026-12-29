# riot: the RIOT, a drum compressor with teeth

[![Listen: RIOT, Break Smasher](../../manual/sounds/fx-riot.avif)](../../manual/sounds/fx-riot.webm)

After what Audio Damage's [Rough Rider](https://www.kvraudio.com/product/rough-rider-3-by-audio-damage) is liked for:
one big needle, a squeeze that adds dirt and warmth, pumping. Remade for drums; none of its code or looks are used.

| Part | Where |
|---|---|
| The engine | [brain/src/MIXER/RIOT/Riot.hpp](../../../brain/src/MIXER/RIOT/Riot.hpp) |
| The cell: values, words, the picture's data | [brain/src/MIXER/RIOT/main.cpp](../../../brain/src/MIXER/RIOT/main.cpp) |
| The panel: rack strip and full view | [brain/src/MIXER/RIOT/panel.lua](../../../brain/src/MIXER/RIOT/panel.lua) |
| 26 presets | [brain/src/MIXER/RIOT/presets.txt](../../../brain/src/MIXER/RIOT/presets.txt) |
| The test | [brain/test/test_riot.cpp](../../../brain/test/test_riot.cpp) (`make run-test_riot`) |

```
in -> PUNCH, BODY -> squeeze, GATE -> BITE (twice the rate) -> CRUSH -> WEIGHT, TONE -> PUMP -> GAIN -> CLIP -> MIX
key (the sound, or the sidechain) -> KEY LOW -> SENS -> the squeeze and the gate
```

| Value | What it does |
|---|---|
| SENS | the threshold, 0 to -48 dB |
| RATIO | 1:1 to LIMIT; past that NUKE: a loud hit comes out quieter than a soft one, and the room louder than both |
| ATTACK, RELEASE | 0.05 to 60 ms; 15 ms to 1.2 s, or with SYNC a length, 1/64 to 1/2, by which it is all but back |
| KEY LOW | takes the lows out of what it listens to, so the kick stops pushing the rest down |
| SIDECHAIN | EXTERNAL: it listens to the track patched on MIX > ROUTING; silence with none |
| PUNCH, BODY | the hit and the tail, each up or down, before the squeeze |
| GATE | shuts the tail 30 ms after the key falls under it |
| BITE | distortion that grows with the squeeze |
| CRUSH | fewer samples and bits, fewer still the harder it squeezes |
| WEIGHT, AT | a bell of up to 12 dB at 35 to 140 Hz |
| TONE | darker to the left (the warmth), an edge to the right |
| PUMP, EVERY | a duck in time with the clock, while it runs; it needs no sidechain |
| AUTO, GAIN | makes up for the squeeze by itself; ±24 dB by hand |
| CLIP | a soft ceiling just under full scale |

Control changes on the effect's MIDI line turn the values, the first with controller 20
([cells.md](../cells.md), `midiKnobs`).
