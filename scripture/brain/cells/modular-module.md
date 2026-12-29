# Writing a module for the 99€ rack

How to add a module to the modular rack, from an idea to playing it on the brain. It is for people and for AI agents alike:
read "What you need to know", pick a route, follow its example step by step, then test and deploy.
What the rack is and how it is played: [modular.md](modular.md). A plugin outside the rack (an insert effect, a synth) is a
cell of its own: [cells.md](../cells.md), "Writing a cell".

**The quickest way is not here**: a folder on the brain with a Faust program and a Lua panel is a module, without any build.
[modular-folder.md](modular-folder.md). What follows is for a module that is built into the rack.

| Route | You write | Build needed | You get | Example |
|---|---|---|---|---|
| **A. Your own Faust file** | one `.dsp` file | no | another sound inside a module that exists, with its knobs and jacks | [TREMOLO](#route-a-a-faust-file-of-your-own) |
| **B. Native** | a C++ class and a Lua panel | yes | a new module that can do anything: MIDI, transport, files | [SLEW](#route-b-a-native-module-slew) |
| **C. Faust and Lua** | a `.dsp` file and a Lua panel | yes | a new module; its user can later replace the sound as in route A | [FOLD](#route-c-a-faust-module-fold) |

Choose C for sound that is a formula or a filter, B for logic, timing, MIDI or anything that keeps complicated state.
**Lua only draws the panel** and moves the values. It never makes sound: it runs in the brain's app, not in the rack.

![SLEW and FOLD in the rack](modular-module/slew-and-fold.png)

Both examples are complete and were built and tested as they stand here (2026-12-28). They are not in the rack. Each is also
a patch, to try it or to start from it. From the repository's root:

    git apply scripture/brain/cells/modular-module/slew.patch      # or fold.patch; not both, they change the same lines
    git apply -R scripture/brain/cells/modular-module/slew.patch   # takes it out again

If a patch no longer applies because the rack has moved on, do the same steps by hand.

## What you need to know

1. **One program runs the whole rack.** All modules are in the cell `modular`
   ([brain/src/99E/MODULAR/](../../../brain/src/99E/MODULAR)), a process of its own, at 48 kHz. A module is asked for one sample at a time.
2. **Everything is in volts.** Audio is ±5 V, CV 0 to 10 V, pitch 1 V per octave with 0 V = C2, a gate 5 V. Read a gate as
   high above 1 V. Keep outputs within ±12 V. In the mixer 10 V is full scale (0 dBFS).
3. **A module is four lists**: knobs, settings, inputs, outputs. Together they are its `Panel` (C++). A knob is a number that
   can be modulated; a setting is a choice or a number that cannot.
4. **Every value has an id**: `<module>.<value>`, such as `sl1.rise`. The module's id is **exactly two letters**, its kind,
   and **one digit**, which of them it is. The code cuts it there, and the two letters must not be taken.
   Each module also gets `sl1.at` (its place in the rack, 0: not there) and, for each input, `sl1.in.from` (its cable).
5. **A cable is a number**: which module, counted in the list, and which output. Saved projects contain these numbers.
   So **always add at the end** of the lists. Never insert, reorder or remove.
6. **The panel repeats some of it.** `panel.lua` has its own list of modules and jacks, in the same order as the C++. The
   tests compare the modules; the order of the outputs you must check yourself, or cables lead to the wrong jack.
7. **There is a realtime rule.** `sample()`, `begin()`, `midi()`, `end()`, `set()` and `text()` run on the audio's thread:
   no memory allocation, no locks that wait, no files, no printing.

### The files

All paths are under `brain/`.

| File | What is in it | B | C |
|---|---|---|---|
| `src/99E/MODULAR/Rack.hpp` | `Kind`, the kinds there are; `list`, the modules there are; the base class `Module` | edit | edit |
| `src/99E/MODULAR/<Name>.hpp` | a native module and its `Panel` | **new** | |
| `src/99E/MODULAR/faust/<name>.dsp` | a Faust program | | **new** |
| `src/99E/MODULAR/faust/<name>.hpp` | the C++ made from it by `faust/generate.sh`; never edit it | | **made** |
| `src/99E/MODULAR/Faust.hpp` | the Faust modules' panels and programs | | edit |
| `src/99E/MODULAR/Describe.hpp` | `panelOf`: which `Panel` a kind has | edit | edit |
| `src/99E/MODULAR/main.cpp` | makes the modules, and the order they run in | edit | edit |
| `src/99E/MODULAR/panel.lua` | jacks on the page, how the module looks, the ADD list | edit | edit |
| `src/99E/MODULAR/patches.lua` | the factory's patches | if you like | if you like |
| `test/test_modular.cpp` | the tests | edit | edit |

Neither CMakeLists.txt nor the Makefile needs a change: they take in every header here.

## Route A: a Faust file of your own

No build, no repository: the brain compiles the file itself while the rack plays. It needs `faust` and `g++` there
(`sudo apt install faust g++`; both are installed on ours).

The file takes the place of a program that exists: `vco`, `vcf`, `adsr`, `lfo`, `vca`, `mixer`, `bbd`, or one of the models
of FILTERS (`moogladder`, `mooghalfladder`, `diodeladder`, `korg35lpf`, `korg35hpf`, `oberheim`). It must have **as many inputs
and outputs** as that one, in the order of the module's jacks, and its sliders are named after **the ids of the module's
knobs and settings**. All of these are in `faustPanel()` in [Faust.hpp](../../../brain/src/99E/MODULAR/Faust.hpp).

[tremolo.dsp](modular-module/tremolo.dsp), which turns the VCA into a tremolo:

```faust
// A tremolo in the VCA's place. GAIN: how loud. CV's knob: how fast, 2 to 12 Hz.
sr = fconstant(int fSamplingFreq, <math.h>);
gain = hslider("gain", 0, 0, 1, 0.001);
speed = 2 + 10*hslider("amount", 1, 0, 1, 0.001);

process(in, cv, vel) = in*gain*(0.5 + 0.5*sin(6.2831853*phase)) with {
  phase = step ~ _ with { step(p) = wrap(p + speed/sr); wrap(x) = x - (x >= 1); };
};
```

The VCA's inputs are IN, CV and VEL, so `process` takes three, used or not. Put the file on the brain under the name of the
program it replaces:

    ssh atom@192.168.41.184 mkdir -p twonk/faust
    scp scripture/brain/cells/modular-module/tremolo.dsp atom@192.168.41.184:twonk/faust/vca.dsp

Every VCA's foot now says COMPILING..., then FAUST: YOURS. Tap it to compare with the built in one. With a mistake in the file it
shows the line (LINE 5: SYNTAX ERROR), and what was there before plays on. Each time you save the file it is compiled
again. Delete it, and the built in program is back.

## Route B: a native module, SLEW

SLEW's output follows its input, but no faster than RISE and FALL let it: glide for a pitch, soft edges for a gate. It has
two knobs, a setting, two inputs and an output.

**1. The module**: `src/99E/MODULAR/Slew.hpp`, a new file.

```cpp
#pragma once

#include "Dsp.hpp"
#include "Rack.hpp"

/// @file Slew.hpp
/// @brief SLEW: its output follows its input no faster than RISE and FALL let it. Glide for a pitch, soft edges for a gate.
namespace rack {

class Slew final : public Module {
public:
    enum Knob { rise, fall };      // the order in slewPanel(), here and below
    enum Setting { range };
    enum In { iIn, iCv };
    enum Out { oOut };

    void prepare(double r) override { rate = r, clear(); }
    void clear() override { now = 0.0, out = {}; }
    void set(const float* k, const float* s) override
    {
        slow = s[range] > 0.5f;
        up = seconds(k[rise]), down = seconds(k[fall]);   // the costly part here, not in sample()
    }
    void sample(int) override
    {
        const double x = std::clamp(in[iIn], -rail, rail);
        const double time = (x > now ? up : down) * exp2(in[iCv]);   // CV: a volt more, twice the time
        const double step = 10.0 / (time * rate);                    // the time is for 10 V
        now += std::clamp(x - now, -step, step);
        out[oOut] = now;
    }
    bool text(bool knob, int, float v, char* to, std::size_t size) const override
    {
        if (!knob) return false;   // RANGE has its names
        const double t = seconds(v);
        std::snprintf(to, size, t < 1.0 ? "%.0f ms" : "%.2f s", t < 1.0 ? 1000.0 * t : t);
        return true;
    }

private:
    double seconds(float k) const { return (slow ? 0.01 : 0.001) * std::pow(1000.0, static_cast<double>(k)); }
    double rate = 48000.0, up = 0.01, down = 0.01, now = 0.0;
    bool slow = false;
};

inline Panel slewPanel()
{
    return {"sl",
            {{"rise", "RISE", 0, 1, 0.5f}, {"fall", "FALL", 0, 1, 0.5f}},   // knobs: id, label, least, most, default
            {{"range", "RANGE", 0, 1, 0, {"FAST", "SLOW"}}},                // settings: with names it is a choice
            {{"in", "IN"}, {"cv", "CV"}},                                   // inputs
            {{"out", "OUT"}}};                                              // outputs
}

}  // namespace rack
```

What to notice:

- The enums name the positions in the four lists of `slewPanel()`. Keep both in the same order.
- `prepare()` gets the sample rate, before anything plays. `clear()` is called when the module is taken out of the rack.
- `set()` is called whenever any value has moved. Do the slow maths there (`std::pow`), not in `sample()`.
- `in[]` holds this sample's volts, 0 for an input without a cable. `has(iCv)` says whether it has one.
- `out[]` is what goes into the cables. It must always be a finite number.
- `text()` writes a value for the panel. Return false for the default, or put a format such as `"%.1f ms"` last in the `Value`.
- [Dsp.hpp](../../../brain/src/99E/MODULAR/Dsp.hpp) has fast `exp2`, `sine`, `tangent`, filters (`Pole`, `TwoPole`), `Clip` and
  doubling the sample rate.

**2. Its kind and its place**: `src/99E/MODULAR/Rack.hpp`. The kind goes before `kinds`, the module at the end of `list`.

```cpp
enum Kind : int { collide4, ..., spinFv1, slew, kinds };

inline constexpr Place list[] = {
    ...
    {spinFv1, "fv1", "FV-1 1"},       {spinFv1, "fv2", "FV-1 2"},
    {slew, "sl1", "SLEW 1"},          // a second one: {slew, "sl2", "SLEW 2"}
};
```

**3. Its panel's lists**: `src/99E/MODULAR/Describe.hpp`. Include the header, and add to the array in `panelOf`, at the end, in the
order of `Kind`.

```cpp
#include "Slew.hpp"

    static const std::array<Panel, kinds> all{collidePanel(), ..., spinPanel(), slewPanel()};   // in Kind's order
```

**4. Make it, and when it runs**: `src/99E/MODULAR/main.cpp`.

```cpp
            // in RackCell(), with the others
            case slew: put<Slew>(m); break;

        // further down in RackCell(): add it to the order
        constexpr std::array ranks{audioIo, midiCv, decay, lfo, adsr, slew, vco, ..., scope};
```

The cables decide the order. This one counts only in a ring of cables (feedback), where one has to begin: sources first, so SLEW
stands after LFO and ADSR, before the VCO it will bend. A kind that is missing here does not compile.

**5. The page**: `src/99E/MODULAR/panel.lua`, in four places.

```lua
-- a) `local list`: the id at the end, as in Rack.hpp
local list = { "co1", ..., "fv1", "fv2", "sl1" }

-- b) before `local function kindOf(id)`: its width and jacks
kinds.sl = { name = "SLEW", hp = 8, colour = yellow, ins = lineOf(8 * HP, 634, { { "in", "IN", "cv" }, { "cv", "CV", "cv" } }),
  outs = lineOf(8 * HP, 760, { { "out", "OUT", "cv" } }) }

-- c) before the comment "a module written in Faust, which can be another program...": how it looks
function bodies.sl(id, w)   -- id: "sl1"; w: the panel's width; everything in the module's own coordinates, 880 high
  local function k(name) return id .. "." .. name end
  field(k("range"), 8, 62, w - 16, 50, yellow, "RANGE")
  turn(k("rise"), w * 0.28, 230, 38, yellow, "RISE") turn(k("fall"), w * 0.72, 230, 38, yellow, "FALL")
  local up, down = 0.05 + 0.4 * param.get(k("rise")), 0.05 + 0.4 * param.get(k("fall"))
  window(14, 360, w - 28, 160, yellow, function(t)   -- t from 0 to 1; the height from -1 to 1
    if t < 0.5 then return min(1, t / up) * 1.6 - 0.8 end
    return max(0, 1 - (t - 0.5) / down) * 1.6 - 0.8
  end)
end

-- d) with the other `offers` lines: the ADD list
offers[#offers + 1] = { "sl", "FOLLOWS A VOLTAGE NO FASTER THAN YOU LET IT" }
```

In b) `ins` and `outs` have to be in the order of the C++ `Panel`. More about drawing: [The panel](#the-panel-in-lua).

**6. A test**: `test/test_modular.cpp`. Add the function, call it in `main()`, and add `"sl1"` to the list in `storm()`, which
drives every module with random cables and values.

```cpp
void slewIs()
{
    std::puts("SLEW:");
    Rig r({"io1", "sl1"});                                          // these are in the rack, in this order
    r.feed = [](int, long n) { return n < 24000 ? 0.0 : 0.5; };     // strip A, of full scale: 0 V, then 5 V
    r.cable("io1.a", "sl1.in"), r.set("sl1.rise", 1);               // a second for 10 V
    CHECK(r.text("sl1.rise") == "1.00 s" && r.text("sl1.range") == "FAST");
    r.fed = 0, r.probe("sl1.out"), r.run(0.75);                     // hear it on strip 1, DC and all
    near("a quarter of a second after the step, V", r.out[0].back() * 10, 2.5, 0.05);
    r.run(0.5);
    near("... and there", r.out[0].back() * 10, 5, 0.01);
}
```

Then [test](#testing) and [deploy](#deploying-to-the-brain).

## Route C: a Faust module, FOLD

FOLD is a wavefolder: the louder the input, the more often the wave turns back on itself. Only what differs from route B
is explained again.

**1. The program**: `src/99E/MODULAR/faust/fold.dsp`, a new file.

```faust
// FOLD of the 99€ rack. In: IN, CV (10 V: FOLD's whole way). Out: OUT.
declare name "fold";

sr = min(192000.0, max(1.0, fconstant(int fSamplingFreq, <math.h>)));
smooth(x) = step ~ _ with { step(y) = y + (x - y) * (1 - exp(0.0 - 250.0/sr)); };

fold = hslider("fold", 0.3, 0, 1, 0.001);
bias = smooth(hslider("bias", 0, -1, 1, 0.001));

process(in, cv) = 5*(folded(0.2*in*gain + bias) - folded(bias)) with {   // (what BIAS adds while it is silent is taken off)
  gain = smooth(1 + 7*min(1, max(0, fold + 0.1*cv)));
  folded(x) = sin(1.5707963*x);
};
```

The rules for a program:

- `process` has the module's inputs and outputs, in the order of its jacks, in volts.
- A slider's name is the id of a knob or setting: `hslider("fold", ...)` gets `fo1.fold`. Settings are `nentry`: 0, 1, 2...
  The ranges here are ignored, those in the `Panel` count. A name that is no id is never moved, without a warning.
- Smooth what must not click with `smooth`, as above. The sample rate is `sr`.
- The programs here use Faust's own language without libraries. `import("stdfaust.lib")` works too, but g++ then has to
  accept what comes out, on the brain as well.

**2. Its C++**: this makes `fold.hpp`, with the class `Faust_fold`. It makes all the others again too. They should come out
unchanged; if `git diff` shows them, your `faust` is another version, and you can put them back with `git checkout`. (Ours
is 2.79.3, `sudo apt install faust`. Another one: `FAUST=/path/to/faust ./generate.sh`.)

    cd brain/src/99E/MODULAR/faust && ./generate.sh

**3. Its kind and its place**: `src/99E/MODULAR/Rack.hpp`. As in route B, and **the number of Faust programs goes up by one**.
The kind is `foldKind`, as plain `fold` would be easy to mistake for something else.

```cpp
enum Kind : int { collide4, ..., spinFv1, foldKind, kinds };
constexpr int faustCount = 14;   ///< The programs there are in Faust (Faust.hpp).

    {foldKind, "fo1", "FOLD 1"},     // at the end of list
```

**4. Its panel and its program**: `src/99E/MODULAR/Faust.hpp`, four additions.

```cpp
#include "faust/fold.hpp"                       // a) with the other programs

    {foldKind, "fold", "fo"},                   // b) at the end of faustPrograms: kind, the file's name, the two letters

    // c) in faustPanel(), before default:
    case foldKind:
        return {"fo",
                {{"fold", "FOLD", 0, 1, 0.3f}, {"bias", "BIAS", -1, 1, 0, {}, "%+.2f"}},
                {},
                {{"in", "IN"}, {"cv", "CV"}},
                {{"out", "OUT"}}};

    // d) at the end of the list in builtIn()
        []() -> dsp* { return new Faust_fold; },
```

The order of b) and d) has to be the same. The third entry in b) must be the module's two letters: the panel looks for
`faust.fo`. A Faust module has at most 8 knobs and 8 settings. Without a format a knob is shown as a percentage;
other words go into `FaustModule::text`.

**5. Describe.hpp and main.cpp.** In `panelOf` add `faustPanel(foldKind)` at the end. Add `foldKind` to `ranks`,
after `vco`. It needs no `case`: everything without one is made as a Faust module.

**6. The page**: `src/99E/MODULAR/panel.lua`, the same four places. `faust(...)` sets the jacks out and puts Faust's logo at the top
right, which every Faust module has.

```lua
local list = { "co1", ..., "fv1", "fv2", "fo1" }

kinds.fo = faust("FOLD", 8, red, { { "in", "IN", "audio" }, { "cv", "CV", "cv" } }, { { "out", "OUT", "audio" } })

function bodies.fo(id, w)
  local function k(name) return id .. "." .. name end
  turn(k("fold"), w / 2, 170, 50, red, "FOLD") turn(k("bias"), w / 2, 330, 32, violet, "BIAS")
  local gain, bias = 1 + 7 * param.get(k("fold")), param.get(k("bias"))
  window(14, 420, w - 28, 140, red, function(t) return 0.95 * sin(pi / 2 * (gain * sin(2 * pi * t) + bias)) end)
  whose(id, w)   -- the foot: whose program plays
end

offers[#offers + 1] = { "fo", "WAVEFOLDER" }
```

`whose(id, w)` comes last in the body: it is the foot that says COMPILING... and FAUST: YOURS. The bottom 60 units
belong to it.

**7. A test**, as in route B: the function, its call in `main()`, and `"fo1"` in `storm()`.

```cpp
void foldIs()
{
    std::puts("FOLD:");
    Rig r({"io1", "fo1"});
    r.feed = [](int, long n) { return 0.1 * std::sin(2.0 * rack::pi * 200.0 * static_cast<double>(n) / fs); };   // 1 V
    r.cable("io1.a", "fo1.in"), r.set("fo1.fold", 0), r.probe("fo1.out"), r.run(1.0);
    near("not folded: 1 V in, V", tone(r.out[0], 200) * 10, 1.56, 0.03);
    r.set("fo1.fold", 1), r.run(1.0);
    const double third = tone(r.out[0], 600) / tone(r.out[0], 200);
    std::printf("  folded: the third harmonic is %.2f of the first\n", third);
    CHECK(third > 0.2 && peak(r.out[0]) < 0.51);
    CHECK(r.text("faust.fo") == "FAUST");
}
```

From now on a file `~/twonk/faust/fold.dsp` on the brain replaces it, as in route A.

## The panel in Lua

`bodies.xx(id, w)` draws a module, every frame. `id` is the module (`"sl1"`), `w` its width. The coordinates are the module's own:
0, 0 is its top left corner, it is always 880 high, and `hp` × 34.8 wide. The bar with the name and X (0 to 34), the jacks and
the Faust logo are drawn for you.

| Call | Draws |
|---|---|
| `turn(id, x, y, r, colour, "NAME")` | a knob round x, y, its name above and its value below. r is 28 to 50 |
| `field(id, x, y, w, h, colour, "NAME")` | a setting in a box. A tap on the right half is the next one, on the left the one before |
| `window(x, y, w, h, colour, f)` | a curve: `f(t)`, t from 0 to 1, returns -1 to 1 |
| `write(text, x, y, w, dot, colour, align)` | text, its middle at y. `dot` is a letter's pixel: 2 is small, 3 normal, 5 large. align -1 left, 0 centre, 1 right |
| `rect(x, y, w, h, { colour =, fill = true })`, `line(x1, y1, x2, y2, colour, thick)` | shapes; `thick =` instead of `fill` is an outline |
| `tint(colour, 0.5)` | the colour, half transparent |
| `tap(x, y, w, h)` | true in the frame it is tapped there. For a button: `if tap(...) then touched = false ... end` |
| `lineOf(w, y, jacks)` | jacks `{ id, "NAME", kind }` side by side at height y |

| Read or set | |
|---|---|
| `param.get("sl1.rise")`, `param.set(id, v)` | a value |
| `param.text(id)` | what the cell's `text()` wrote |
| `pick(id)` | a setting as a whole number |
| `meter.get("sl1.out")` | the volts at an output, for a lamp that moves |

- The colours are `pink cyan blue violet red orange yellow green white dim`.
- A jack's kind is the colour of its cables: `audio`, `cv`, `gate`, `trigger`, `clock`. It is only a hint.
- `faust()` puts the inputs at height 634 and the outputs at 760. Do the same, and keep the body above 580.
- Make things large enough for a finger: 50 units high at least. Letters are capitals.
- A Lua file has room for 200 local names. Wrap helpers for one module in `do ... end`, as the FV-1's are.
- All there is to draw with: [cells.md](../cells.md), "Panels", and the kit, [neon.lua](../../../brain/src/CELLS/runtime/neon.lua).

## A factory patch

One line in `src/99E/MODULAR/patches.lua`: a name, a hint, and the values that are not at their default. Where the value begins with a
letter it is a cable: input = output. `at` is the place in the row.

```lua
{ "SMOOTH STEPS", "NOTHING NEEDED: SAMPLE AND HOLD, GLIDING", "lf1.at=1 sl1.at=2 vo1.at=3 io1.at=4 lf1.rate=0.7 sl1.in=lf1.sh vo1.voct=sl1.out io1.o1l=vo1.sine" },
```

`test_modular` plays each of them, and wants it to be heard and not too loud. The PATCHES list in `test_cellui.cpp` is tapped at
fixed places: after adding one, look at the comment "thirty patches" there if that test fails.

## Testing

On the desktop, in this order. The compiler needed is g++ with C++20; the app itself is built in a container by podman.

**1. The sound**, half a minute to build and as long to run:

    cd brain/test
    make run-test_modular

It ends with `modular: all passed`, or lists each `FAIL` with its line. It plays the modules without the app. Your test does so
through `Rig`:

| In a test | Does |
|---|---|
| `Rig r({"io1", "sl1"})` | a rack with these modules in it |
| `r.set("sl1.rise", 0.5)`, `r.text("sl1.rise")` | a value, and how it is shown |
| `r.cable("io1.a", "sl1.in")` | a cable; from `""` takes it out |
| `r.feed = [](int strip, long n) { return 0.5; }` | what comes into IN A to D: 1.0 is 10 V, n counts samples |
| `r.pending.push_back(message(0x90, 60, 100)); r.running = true` | a MIDI note; the transport plays |
| `r.probe("sl1.out"); r.run(1.0);` then `r.out[0]` | an output recorded for a second, volts / 10 |
| `r.volt("sl1.out")` | one output's voltage now |
| `tone(line, hz)`, `pitch(line)`, `peak(line)` | how strong a frequency is, the pitch, the most |
| `near("what", is, want, by)`, `CHECK(...)` | the checks |

If `faust` is not installed, the part with files of one's own says NOT TESTED, and the rest still runs.

**2. The panel**, two minutes: it is tapped and dragged everywhere, and must neither fail nor set a value out of its range.

    make test_cellui && TWONK_PANEL=modular ./test_cellui

A mistake in the Lua comes with its line, but in the kit, patches and panel joined together: search for the words instead.

**3. The look**: build the app for the desktop and take a picture of the page. The taps are shares of the page's width and height:
here + MODULE, then an entry of the ADD list; change the second pair to hit yours. The app needs no screen for this.

    cd brain
    ./build.sh host
    SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software TWONK_CELL_TAPS="0.12,0.028 0.7,0.75" \
        build/host/twonk --session-dir /tmp/twonk-try --fresh --view 99E --set e99.here=1 \
        --size 1920x1080 --frames 300 --screenshot /tmp/rack.bmp

It takes about a minute. Look at the picture: do names overlap, is every jack where its name is, is the module in the ADD list?
`TWONK_CELL_TAPS` can go on to turn pages or open menus.

**4. By ear**: `build/host/twonk --view 99E` runs the app on the desktop, or go on to the brain.

## Deploying to the brain

The brain is `atom@192.168.41.184`; the app is in `~/twonk` and runs as the service `twonk`. All commands in `brain/`, on the desktop.

**1. Build for the brain** (arm64):

    ./build.sh release

**2. Keep what is there now**, to be able to go back:

    ssh atom@192.168.41.184 'cp -p twonk/cells/modular twonk/modular.before'

**3. Copy the rack** and the Faust sources, then start the app again. The sound stops for some ten seconds. The project is saved
as it is and comes back.

    rsync -a build/aarch64/cells/modular build/aarch64/cells/faust atom@192.168.41.184:twonk/cells/
    ssh atom@192.168.41.184 sudo systemctl restart twonk

If you have changed anything outside `src/99E/MODULAR/`, and **always when `Abi.hpp` has changed**, copy everything instead. A cell
built for another ABI is not started.

    rsync -a build/aarch64/twonk build/aarch64/fonts build/aarch64/cells atom@192.168.41.184:twonk/

(`./build.sh deploy` copies ROMs and sample packs as well, and deletes what the brain has in `packs/` and `ctrlr6/` and the desktop
has not. For a module you don't need it.)

**4. Check that it runs:**

    ssh atom@192.168.41.184 'systemctl is-active twonk; journalctl -u twonk --since -1min --no-pager | grep -iE "modular|99E|killing"'

You should see `active` and `cell modular e99: ready`. That second line comes only if the project has the rack switched on. `killing it`
means the module took too long or hung.

**5. See what it costs**, with your module in the rack and playing. The last line's `%CPU` is the whole rack's share of one core:

    ssh atom@192.168.41.184 'top -b -n 2 -d 5 -p $(pgrep -x modular) | tail -1'

Look once without your module and once with it. For comparison: a VCO takes about 1 %, the FV-1 up to 9 %.

**6. Play it.** On the 99€ page: + MODULE, your module, cables. Listen for clicks as you turn each knob, and for what happens with
nothing plugged in.

**To go back:**

    ssh atom@192.168.41.184 'mv twonk/modular.before twonk/cells/modular && sudo systemctl restart twonk'

**Last**, commit all of it, the made `faust/<name>.hpp` too, and add your module to [modular.md](modular.md): what it does,
its knobs, what it costs.

## The limits

| What | Limit | Taken (2026-12-28) |
|---|---|---|
| Values in the rack | 1536 | 1096 |
| Outputs and other meters | 640 | 523 |
| Inputs, outputs of one module | 16 each | |
| Names of one setting | 8 | |
| Letters of an id with its module, of a value's text | 23 | |

**A module costs** its knobs + its settings + its inputs + 1 for its place; a new Faust program 1 more. SLEW and FOLD take 6 each.
Every further copy (`sl2`) costs the same again, without the Faust program's.

**When the values run out**, the test says so: `rack::layout().count <= cell::maxParams`. Then, in `brain/src/CELLS/cell/Abi.hpp`:

1. raise `maxParams`, in steps of 64, and add 1 to `abiVersion`;
2. rebuild every test program: `cd brain/test && make clean && make`;
3. deploy everything (step 3 above, the second command). Cells that somebody built for the brain themselves have to be built again.

Only the first 64 values of the rack can be modulated from the brain's MOD page. They are taken, so a new module's knobs are modulated
by cables, inside the rack.

## If it does not work

| What you see | Why |
|---|---|
| `module 37: sl1 in Rack.hpp, ... in panel.lua` in the test | the two lists differ in order or number |
| `a kind the order does not have would never run` | it is missing from `ranks`, main.cpp |
| A cable comes out of the wrong jack | `outs` in panel.lua and in the C++ `Panel` have different orders |
| The whole page is gone, an error under it: `no parameter sl1.xx` | an id in panel.lua that the `Panel` does not have |
| `static assertion failed` at `faustCount` | faustCount, faustPrograms and builtIn() don't have the same number of entries |
| A knob of a Faust module does nothing | the slider's name is not the knob's id |
| `NEEDS 3 IN, 1 OUT` at a module's foot (route A) | `process` has another number of inputs or outputs |
| Knobs crackle | the value jumps: smooth it (`smooth` in Faust, `now += (want - now) * 0.002` in C++) |
| Loud noise or silence after a while | a number that is not finite, or a feedback that grows: clamp it. The outputs of Faust modules are checked for this, those of native ones are not |
| `cell ...: built for abi 20, the core is 21: rebuild it` in the journal | only some of the cells were deployed after a change of the ABI |
| Old projects have wrong cables | something was inserted into `list` or an output list instead of added at the end |

## Modules to learn from

| For | Look at |
|---|---|
| The simplest one | `Mult` in [Utility.hpp](../../../brain/src/99E/MODULAR/Utility.hpp) |
| MIDI in, clock and transport | [MidiCv.hpp](../../../brain/src/99E/MODULAR/MidiCv.hpp) |
| MIDI out, audio from and to the mixer | `CvMidi`, `AudioIo` in [Utility.hpp](../../../brain/src/99E/MODULAR/Utility.hpp) |
| Oscillators and filters without aliasing | [Collide4.hpp](../../../brain/src/99E/MODULAR/Collide4.hpp) |
| Meters besides the outputs | [Decay.hpp](../../../brain/src/99E/MODULAR/Decay.hpp), with `counts` in Rack.hpp, Describe.hpp and `readMeters()` |
| Drawing a waveform from the cell | [Scope.hpp](../../../brain/src/99E/MODULAR/Scope.hpp) |
| Files, and a thread for slow work | [Spin.hpp](../../../brain/src/99E/MODULAR/Spin.hpp), [fv1/Programs.hpp](../../../brain/src/99E/MODULAR/fv1/Programs.hpp) |
| Faust with a delay line and feedback | [bbd.dsp](../../../brain/src/99E/MODULAR/faust/bbd.dsp) |

## The short list

For an agent, or for the second time. Nothing in `list`, `Kind` or any `outs` may be moved.

- [ ] Two free letters, checked against `list` in Rack.hpp; room for the values (the limits above)
- [ ] B: `<Name>.hpp` with the class and its `Panel`. C: `faust/<name>.dsp`, `generate.sh`, and Faust.hpp in four places
- [ ] Rack.hpp: `Kind`, `list`; C: `faustCount`
- [ ] Describe.hpp: `panelOf`; B: the `#include`
- [ ] main.cpp: `ranks`; B: the `case`
- [ ] panel.lua: `list`, `kinds.xx`, `bodies.xx`, `offers`
- [ ] test_modular.cpp: a function, its call, `storm()`
- [ ] `make run-test_modular`; the panel's test; a picture looked at
- [ ] `./build.sh release`, copy, restart, journal, `top`
- [ ] modular.md, commit
