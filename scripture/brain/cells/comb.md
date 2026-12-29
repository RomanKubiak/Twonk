# comb: the COMB insert

[![Listen: COMB, Tuned E3 Drone](../../manual/sounds/fx-comb.avif)](../../manual/sounds/fx-comb.webm)

NULL JSFX's Comb Filter (Christos Koulaxizis, MIT) in any insert slot (see [cells.md](../cells.md)): a
copy of the sound one period of FREQ late, added once or fed back, so it peaks at FREQ and its harmonics.

| Part | Where |
|---|---|
| The cell: the values as the plugin rebuilds them, MIX, NOTE | [brain/src/MIXER/COMB/main.cpp](../../../brain/src/MIXER/COMB/main.cpp) |
| The engine, unchanged | [brain/src/MIXER/COMB/upstream/CombFilterDSP.hpp](../../../brain/src/MIXER/COMB/upstream/CombFilterDSP.hpp) ([VERSION.txt](../../../brain/src/MIXER/COMB/upstream/VERSION.txt)) |
| The panel | [brain/src/MIXER/COMB/panel.lua](../../../brain/src/MIXER/COMB/panel.lua) |
| Its presets: upstream's eleven | [brain/src/MIXER/COMB/presets.txt](../../../brain/src/MIXER/COMB/presets.txt) |
| Tests | [test_comb.cpp](../../../brain/test/test_comb.cpp): every preset through the cell, bit for bit as the engine alone; the panel in [test_cellui.cpp](../../../brain/test/test_cellui.cpp) |

| Value | Does |
|---|---|
| FREQ | 20 Hz to 20 kHz: the delay is one period of it |
| FEEDBACK | 0 to 0.99: how sharp the peaks are |
| MODE | FWD adds one delayed copy (soft notches); BACK feeds it back (ringing, pitched) |
| GAIN | -12 to +12 dB, after the level compensation, which keeps the loudest peak where the sound was |
| MIX | added here; 100% is the plugin |
| NOTE | added here: FREQ on the nearest semitone (A4 440 Hz), so BACK plays in tune |

Values come in on the JSFX's slider grid (1 Hz, 0.01, 0.1 dB), as the plugin rebuilds them from the
host's floats. Meters: `in`, `out`. A NaN that comes in clears the delay line, so it costs a block.

## The panel

A rack strip and a full view ([the rack strips](../cells.md#the-rack-strips)) with all six values each. Both draw the response as the
plugin does (with the compensation and GAIN, -16 to +16 dB), a dashed line at FREQ and the note it is nearest
to. FREQ turns on a log scale.
