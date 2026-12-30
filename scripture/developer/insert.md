# An insert effect, a synth, a drum machine

All three are cells: programs of their own that the brain starts. Each has a folder in the unit it belongs to, its name in
capitals: `MIXER/TREM`, `POLY/VALVE`, `DRUMS/TR707`. The example is TREM, a tremolo in time with the transport: the sound, a strip for the rack, a full
view, presets, a test.

![TREM's full view](examples/trem.png)
![and its strip in the rack](examples/trem-rack.png)

    git apply scripture/developer/examples/trem.patch        # try it
    git apply -R scripture/developer/examples/trem.patch     # and take it out

## 1. The sound: `brain/src/MIXER/TREM/main.cpp`

```cpp
/// @file main.cpp
/// @brief trem: a tremolo in time with the transport. The developer guide's example of an insert (scripture/developer/insert.md).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>

#include "runtime/Cell.hpp"

namespace {

enum ParamId { pRate, pDepth, pShape, pWidth, paramCount };
enum MeterId { mIn, mOut, meterCount };

constexpr std::array<double, 5> beats{4.0, 2.0, 1.0, 0.5, 0.25};   ///< RATE's names, in quarter notes

/// @brief What the core is told: the values, their boxes on the panel, the audio, the meters.
void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "trem");
    d.instances = 1;
    cell::setCategory(d, "modulation");
    cell::setAudio(d, 2, 2, 1, 1);
    cell::addOption(d, "rate", "RATE", "TIME", {"1/1", "1/2", "1/4", "1/8", "1/16"}, 3);
    cell::addParam(d, "depth", "DEPTH", "SHAPE", 0.0f, 1.0f, 0.7f);
    cell::addParam(d, "shape", "SHAPE", "SHAPE", 0.0f, 1.0f, 0.0f);
    cell::addParam(d, "width", "WIDTH", "SHAPE", 0.0f, 1.0f, 0.0f);
    cell::addMeter(d, "in", cell::level);   // the two every panel shows
    cell::addMeter(d, "out", cell::level);
}

/// @brief The effect. Only prepare() may allocate; the rest runs on the realtime thread.
class Tremolo final : public cell::Processor {
public:
    void prepare(float sampleRate) override
    {
        glide = 1.0f - std::exp(-1.0f / (0.002f * sampleRate));   // 2 ms: a square edge that does not click
        reset();
    }
    void reset() override { now = {1.0f, 1.0f}, peak = {}; }
    void setParams(const float* values, int count) override { std::copy(values, values + std::min<int>(count, paramCount), v.begin()); }

    void process(const cell::Io& io) override
    {
        const double cycle = beats[static_cast<std::size_t>(std::clamp(std::lround(v[pRate]), 0l, 4l))];
        for (unsigned i = 0; i < io.frames; ++i) {
            const double phase = (io.transport.beat + io.transport.beatsPerFrame * i) / cycle;
            for (std::size_t c = 0; c < 2; ++c) {
                const float to = gainAt(phase + (c == 1 ? 0.5 * static_cast<double>(v[pWidth]) : 0.0));
                now[c] += glide * (to - now[c]);
                const float in = io.in[c][i];
                io.out[c][i] = in * now[c];
                peak[mIn] = std::max(peak[mIn], std::fabs(in)), peak[mOut] = std::max(peak[mOut], std::fabs(io.out[c][i]));
            }
        }
    }
    void readMeters(float* m, int count) override
    {
        if (count < meterCount) return;
        std::copy(peak.begin(), peak.end(), m);   // the loudest since it was last asked
        peak = {};
    }
    void paramText(int index, float value, char* out, std::size_t size) const override
    {
        if (index == pRate) return;   // an option: its name is in out already
        std::snprintf(out, size, "%.0f%%", static_cast<double>(value) * 100.0);
    }

private:
    /// @brief The gain at @p phase, in cycles: loudest on the beat; SHAPE goes from a sine to a square.
    float gainAt(double phase) const
    {
        const double wave = std::cos(6.283185307179586 * phase), drive = 1.0 + 30.0 * static_cast<double>(v[pShape]);
        const double up = 0.5 + 0.5 * std::tanh(wave * drive) / std::tanh(drive);
        return static_cast<float>(1.0 - static_cast<double>(v[pDepth]) * (1.0 - up));
    }

    std::array<float, paramCount> v{3.0f, 0.7f, 0.0f, 0.0f};
    std::array<float, 2> now{1.0f, 1.0f};
    std::array<float, meterCount> peak{};
    float glide = 0.01f;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Tremolo>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
```

- **`describe` is all the brain ever knows**: ids, names, ranges, the boxes on the panel. A value's id is in sessions: keep it.
  Add new values at the end, as modulation routes count them.
- **`process` is realtime**: no `new`, no lock, no file, no `printf`. Get memory in `prepare`.
- **Time comes from `io.transport`**: the beat of the block's first sample and the beats per sample. Never count samples to
  keep time; the tempo changes.
- **Smooth what jumps.** A gain that steps clicks.
- **Survive anything**: a NaN in, silence, any knob anywhere.

For DSP of more than a page: a class in its own `.hpp`, as [DropShifter.hpp](../../brain/src/MIXER/DROP/DropShifter.hpp) is for the DROP,
so that a test can run it without a cell. A sidechain, MIDI and a tail that follows a program: [cells.md](../brain/cells.md).

## 2. The panel: `panel.lua`

```lua
-- TREM's panel, on the rack kit (src/CELLS/runtime/rack.lua): its strip (onRack) and its full view (onDraw).

-- the gain over two cycles, and where the transport is in them
local cycles = { [0] = 4, 2, 1, 0.5, 0.25 }
local function tanh(x) return 1 - 2 / (math.exp(2 * x) + 1) end
local function wave(x, y, w, h)
  frameOf(x, y, w, h, green)
  local depth, drive = param.get("depth"), 1 + 30 * param.get("shape")
  local function gain(p) return 1 - depth * (0.5 - 0.5 * tanh(cos(2 * math.pi * p) * drive) / tanh(drive)) end
  columns(x + 4, w - 8, w > 800 and 4 or 3, function(t) return y + h * (0.95 - 0.88 * gain(t * 2)) end, green, y + h - 4)
  local p = core.beat() / cycles[at("rate")] % 2 / 2
  rect(x + 4 + p * (w - 8), y + 4, 3, h - 8, { colour = white, fill = true, glow = 6 })
end

function onRack(w, h)
  front(w, h, green, "foot", function()
    camo(211, 0, 0, 400, 250, violet, 1, 0.44)
    logo("TREM", 24, 34, 290, 88, "split", green)
    tag("LOUD AND SOFT, IN TIME", 26, 138, 290, 15, white)
    wave(372, 34, 560, 180)
    row({ "rate", "depth", "shape", "width" }, 1040, 126, 150, 42, { yellow, green, green, cyan })
  end)
end

local view = { name = "TREM", line = "LOUD AND SOFT, IN TIME", seed = 211, style = "split", c = green, cam = violet, lcd = "green", picture = wave,
  chain = function() return param.text("rate") end,
  groups = { { { "TIME", yellow, { { "rate" } } }, { "SHAPE", green, { { "depth" }, { "shape" }, { "width" } } } } } }
function onDraw(w, h) full(w, h, view) end
```

Every insert has two views: `onRack`, a strip as a rack unit's front, and `onDraw`, the whole. Both are drawn with the kits
[rack.lua](../../brain/src/CELLS/runtime/rack.lua) and [neon.lua](../../brain/src/CELLS/runtime/neon.lua): `row`, `kn`, `keys`, `lcd`,
`logo`, `camo`. In the full view you name the groups and the kit lays them out. Lua draws and moves values; it never makes
sound. `luac5.4 -p panel.lua` finds a typing mistake at once. Other mistakes show when it draws: the app falls back to plain knobs and writes the error in red under them,
with its line. The kit's head shows the meters `in` and `out`, so the cell must have them.

What costs time and stands still goes into `draw.keep(key, function)`: it is run again only when the key changes.

A group's place can be drawn by yourself: `{ "id", u = 1.2, draw = function(x, y, w) … end }` in the list, `u` being its width in knobs
([FCOMP's panel](../../brain/src/MIXER/FCOMP/panel.lua) makes its steps and switches so). A curve the sound code knows best is written by it, into
`traces` of its Processor, and read in Lua with `trace.get(k, list)`; [PULTEQ](../../brain/src/MIXER/PULTEQ/main.cpp) does that.

## 3. Presets: `presets.txt`

```
# TREM's own presets. "preset NAME", then "id value"; a value not named is its default.
preset Slow Amp
rate 2
depth 0.5
preset Chopper
rate 4
depth 1
shape 1
preset Side To Side
rate 3
depth 0.9
width 1
```

## 4. Into the brain

| File | What |
|---|---|
| [Effects.hpp](../../brain/src/MIXER/Effects.hpp) | `trem` in `enum Type`, before `typeCount`: at the end, since sessions keep the number |
| [Effects.cpp](../../brain/src/MIXER/Effects.cpp) | `t[trem].name = "TREM";` |
| [CellRack.cpp](../../brain/src/CELLS/CellRack.cpp) | `{fx::trem, "trem", "tm"}` in `programs`: the program, and the two letters in its values' ids (`track.0.fx1.tm.depth`) |
| [InsertPresets.cpp](../../brain/src/MIXER/InsertPresets.cpp) | its category in the picker, in `categoryOf` |
| [CMakeLists.txt](../../brain/CMakeLists.txt) | `twonk_cell(trem SOURCES src/MIXER/TREM/main.cpp RACK LUA src/MIXER/TREM/panel.lua PRESETS src/MIXER/TREM/presets.txt)` |

## 5. The test

`brain/test/test_trem.cpp` plays the real program as the brain does, through [CellRig.hpp](../../brain/test/CellRig.hpp):

```cpp
// The TREM insert through CellHost: loud on the beat, quiet between, DEPTH 0 leaves the sound alone.
#include "CellRig.hpp"

using namespace rig;

int main()
{
    Rig r("trem");
    const auto played = [&](double depth) {   // 1 s of a constant, a cycle every beat: at 120 BPM 0.5 s
        r.fresh();
        r.set("rate", 2), r.set("depth", depth);
        Sound s(1.0);
        std::fill(s.l.begin(), s.l.end(), 0.5f), std::fill(s.r.begin(), s.r.end(), 0.5f);
        r.run(s);
        return s;
    };
    const Sound full = played(1.0), none = played(0.0);
    const double loud = level(full.l, 0.49, 0.51), quiet = level(full.l, 0.74, 0.76);
    std::printf("on the beat %.3f, between %.3f\n", loud, quiet);
    CHECK(loud > 0.48 && quiet < 0.03);
    CHECK(std::fabs(level(none.l, 0.3, 0.9) - 0.5) < 0.001);
    std::printf("%s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
```

It goes into `TESTS` of the [Makefile](../../brain/test/Makefile), with two rules like RIOT's: `trem_test`, the cell, and `test_trem`. Test
against numbers you know beforehand: a level, a frequency, a time.

    cd brain/test && make run-test_trem
    TWONK_FULL=track.0.fx1 brain/build.sh screenshot --view MIX --effects 0 --set track.0.fx1.type=35 --frames 200

Then a page in `scripture/brain/cells/`, a line in the manual's [inserts.md](../manual/inserts.md), a line in
[shots.txt](../tools/shots.txt).

## A synth for the POLY page

The same, with notes: `cell::setAudio(d, 0, 2, 0, 1)`, `cell::setMidi(d, cell::midiNote | cell::midiPitchBend, 0)`, and in `process` the
events in `io.midi`, each with the sample it is due at. [pro600](../../brain/src/POLY/PRO600/main.cpp) is the shortest to read,
[valve](../../brain/src/POLY/VALVE/main.cpp) the one with the most. It is registered in `polySynths` of
[CellRack.cpp](../../brain/src/CELLS/CellRack.cpp). The page gives it its keyboard, arpeggiator, sequencer and mixer strip.

![The PRO-600 over the page's keyboard](../manual/images/poly-pro600.png)

## A drum machine

A row in [DrumMachines.hpp](../../brain/src/DRUMS/DrumMachines.hpp): its sounds, with the note of each, and its outputs, each of which
gets a mixer strip. The cell takes a note for each step. [machina](../../brain/src/DRUMS/MACHINA/main.cpp) is Twonk's own,
[tr707](../../brain/src/DRUMS/TR707/main.cpp) plays ROMs.

![MACHINA on its tab](../manual/images/machina.png)

## When it needs a ROM

ROMs are never in git. The cell is built only if the file is there (`twonk_rom` in CMakeLists.txt checks its SHA-1), and
[ROMS.md](../../brain/ROMS.md) says which file goes where.
