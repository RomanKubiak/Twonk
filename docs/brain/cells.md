# Cells: plugins as processes of their own

A cell is a plugin that runs as its own process next to the core: one effect in one insert
slot. Cell effects are in the insert list with the others; each slot that has one gets a cell of
its own, started when the effect is picked and stopped when it is changed or cleared, so no more
cells run than slots use (none before the first is inserted; at most `CellRack::maxCells`, 16).
The core gives a cell audio, parameter values and MIDI through shared memory, and restarts it
when it fails. A cell that crashes, hangs or runs late costs a few dry blocks; it never stalls
the core or takes it down.

The first cell is [stardust_lpd](cells/stardust_lpd.md), the STARDUST insert.

| Part | Where |
|---|---|
| The shared layout and the futex calls, used by both sides | [brain/include/cell/Abi.hpp](../../brain/include/cell/Abi.hpp) |
| The core's side of one cell: start, watch, restart, the audio pipeline | [brain/include/CellHost.hpp](../../brain/include/CellHost.hpp), [brain/src/CellHost.cpp](../../brain/src/CellHost.cpp) |
| The cells of the insert slots: one per slot, its values as the slot's parameters | [brain/include/CellRack.hpp](../../brain/include/CellRack.hpp), [brain/src/CellRack.cpp](../../brain/src/CellRack.cpp) |
| The runtime every cell links (`cell::run`), and its panel sections | [brain/cells/runtime/](../../brain/cells/runtime/) |
| A cell's panel: its sections read, its JSON and Lua, the made panel | [brain/include/CellUi.hpp](../../brain/include/CellUi.hpp), [brain/src/CellUi.cpp](../../brain/src/CellUi.cpp) |
| ... drawn on the mixer page | [brain/include/CellPanelView.hpp](../../brain/include/CellPanelView.hpp), [brain/src/CellPanelView.cpp](../../brain/src/CellPanelView.cpp) |
| The cells | `brain/cells/<name>/`, built to `build/aarch64/cells/<name>`, deployed to `~/twonk/cells/<name>` |
| The tests, against the real stardust_lpd | [brain/test/test_cell.cpp](../../brain/test/test_cell.cpp) (the IPC), [brain/test/test_cellui.cpp](../../brain/test/test_cellui.cpp) (the panels), [brain/test/test_cellrack.cpp](../../brain/test/test_cellrack.cpp) (the slots); `make test_cell test_cellui test_cellrack` in brain/test |

## A cell per slot

`CellRack` watches every insert slot's type (it is told each slot's `.type` parameter when they
are registered). When a slot's effect becomes a cell effect (CellRack's table: the insert type, its program and
the key in its values' ids, `fx::stardust` -> stardust_lpd, "sd") it:

1. reads the panel sections of the cell's program file (see [Panels](#panels));
2. starts the cell (a `CellHost`) and puts it where the audio thread finds it: an array of
   atomic pointers by the mixer's slot index (`fx::Slot::setIndex`), one acquire load a block;
3. when the cell is first ready, registers the slot's cell values from what the cell describes,
   `<slot>.<key>.<id>` ("track.2.fx1.sd.bass.freq"), with the cell's defaults or with the values a
   session load left waiting (`Parameters::stash`: a session's values for parameters that are
   not there yet), and makes the slot's panel. A restarted cell is bound again by id; a newer
   program with parameters the old one lacked has them registered too, and gets a new panel.

The core keeps no list of a cell's parameters: what the cell says is what the slot has
(`ParamRole::cellParam`, index slot x `cell::maxParams` + the slot's own).

When the slot's effect changes or is cleared, it takes the pointer away, retires the values and
destroys the host a second later, off the control thread, so no block can still be in it. CONFIG
> AUDIO lists the running cells (slot, program, pid, restarts, late blocks) with RESTART.

## How it runs

```
 core (twonk)                                          cell (stardust_lpd)
 ─────────────                                         ───────────────────
 supervisor thread ── posix_spawn(fd 3 = memfd) ─────▶ cell::run: mmap fd 3, mlockall,
   pidfd_open(pid)                                       write the descriptor, ready = pid
   poll(pidfd): exited?  ◀──────── exit / crash ──────  main thread: heartbeat every 100 ms
   heartbeat stopped 2 s? ──── pidfd_send_signal ────▶  leaves when stop is set or the core dies
   no block back for 1 s? ─── (SIGKILL) ──────────────▶  (PR_SET_PDEATHSIG)
   restart: 0.5 s, doubling to 10 s
                                                         one SCHED_FIFO thread per instance:
 audio thread, each block, per instance:                   futex_wait(request)
   take the block before's output (or that block dry)      process the newest block
   write this block into the next slot                     stamp doneSeq
   request = n; futex_wake ──────────────────────────▶
   return (never waits)
```

- **The memory.** The core makes one memfd per cell (`memfd_create`), maps it and hands it to
  the cell as fd 3. It outlives the process: a restarted cell finds the parameter values where
  the last one left them. Its layout is `cell::Shared` (Abi.hpp): a header, the cell's
  descriptor, and per instance the parameters, value texts, meters, two MIDI rings and the lane.
- **Starting.** `posix_spawn` (vfork-style: no copy of the core's memory), the child at normal
  priority with signals reset; `pidfd_open` gives a descriptor for exactly that process. The
  pidfd turns readable when the cell exits, however it exits, and `pidfd_send_signal` cannot
  hit another process that has taken a recycled pid. The cell's program is
  `cells/<name>` next to the core's binary (`CellHost::defaultPath`).
- **Watching.** A supervisor thread (normal priority) kills the cell when it does not say it is
  ready within 5 s, when its heartbeat stops for 2 s (it froze), or when an instance has sent no
  block back for 1 s while blocks went out (it is stuck in its processing). It starts it again
  after a pause: 0.5 s, doubling with each quick failure to 10 s, back to 0.5 s once a cell has
  run for 30 s. Every start, exit and kill is in the journal: `journalctl -u twonk | grep "cell "`.
- **Leaving.** The cell leaves when the core sets `stop`, and dies with the core
  (`PR_SET_PDEATHSIG`); it also checks its parent every 100 ms.
- **Where.** `cells/<name>` next to the core's binary, or `$TWONK_CELLS/<name>`.

## The pipeline: the core never waits

A cell's lane holds three blocks (`pipelineDepth`). Each audio block, the core:

1. takes the cell's output for the block before, if its slot is stamped with that block's
   number. If not (the cell is late, down or restarting), it takes that block's own input
   instead, dry;
2. writes this block's input into the next slot, publishes it (`request`) and wakes the cell;
3. returns.

The signal through a cell is therefore **one block late, always**, processed or dry, so a late
block or a restart costs no jump in time. With 256-frame periods at 48 kHz that is 5.3 ms.

The cell's thread takes the newest request. A cell that has fallen behind skips to it rather than
catching up, since the old blocks' time has passed. The core writes a slot again only after the
cell has moved on from it (`busy`). The first block after a new block length goes straight
through once; `restartPipe` does the same and clears the cell's state (`laneReset`).

## Parameters, texts, meters, MIDI

- **Parameters.** The core writes a value, marks it in `paramSet`, then stores the generation;
  the cell reloads all values when the generation has moved, before its next block, or at once:
  the core wakes the cell's thread after a change (from the control thread), so the texts follow
  the knobs with the transport stopped too. A value the core never set is the descriptor's
  default. The last value wins and nothing queues, so a knob
  turned fast cannot overflow anything. Values are floats: a real parameter within [min, max],
  an option as its index.
- **Binding by id.** The cell describes itself in `Descriptor`: its parameters (id, label,
  group, kind, widget, range, default, option names), meters, instances and channels. The core binds
  its own parameters to the cell's by id ("bass.freq"), never by position, and binds again and
  sends every value each time a cell becomes ready (`CellHost::generation`).
- **Texts.** The cell writes each parameter's text as it shows it ("104 Hz", "2.50:1") under a
  sequence count; the core reads the text between two reads of the count. The panel shows these;
  while the cell is down it falls back to its own (option names, percentages, numbers).
- **Meters.** The cell keeps each meter's reading since the core last took it: a level is the
  highest (it rests at 0), a gain the lowest (it rests at 1). The core reads them and bumps
  `meterTake`; the cell starts again from rest.
- **MIDI.** A ring each way (256 events, one writer and one reader). The core's
  messages reach the cell's next block in order; the cell's go back the same way.

## Built for arm64 and PREEMPT_RT

- **No read-modify-write anywhere in the shared memory.** The Pi 4's Cortex-A72 is ARMv8.0,
  without LSE atomics: every `fetch_add` or compare-exchange would be an LDXR/STXR retry loop.
  Every word has exactly one writer, which stores; its reader loads. With acquire and release
  those are single LDAR and STLR instructions, relaxed ones plain LDR and STR, and nothing is
  `seq_cst`, so there are no DMB barriers. Checked in the built binaries: `CellHost::process`
  is 5 LDAR, 1 STLR and the futex wake, the slot's lookup one LDAR more; the cell's loop 10 LDAR and 5 STLR; no LDXR/STXR, no
  DMB, no calls to the outline-atomics helpers.
- **No false sharing.** What the core writes and what the cell writes sit on separate 64-byte
  cache lines (the line size of the A72, and of the A76/A55 of an RK3588): the request and done
  counters, each ring's head and tail, the parameters and the texts. Two cores never bounce a
  line between them.
- **The core only wakes.** Its audio thread's whole cost is two copies of the block and one
  `FUTEX_WAKE` syscall. Only the cell sleeps (shared futexes, no `FUTEX_PRIVATE_FLAG`).
- **Priorities.** The cell's processing thread runs at SCHED_FIFO 78: under the audio callback
  (80), above the input callback (75). Its main thread is an ordinary one. The cell inherits the
  service's `LimitRTPRIO` and `LimitMEMLOCK`.
- **Memory.** The cell locks all its memory (`mlockall`), maps the shared block with
  `MAP_POPULATE`, starts its threads with 256 KB stacks (with mlockall the 8 MB default would
  all be locked), and touches their stacks first. The core locks the block too.
- **CPU tuning.** The aarch64 build targets `-mcpu=cortex-a72` (the `TWONK_CPU` cache variable;
  an RK3588 would take `cortex-a76.cortex-a55`).

## Writing a cell

```cpp
#include "Cell.hpp"

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "mycell");
    d.instances = 1;
    d.channelsIn = d.channelsOut = 2;
    cell::addParam(d, "drive", "DRIVE", "DRIVE", 0.0f, 1.0f, 0.5f);                  // a knob
    cell::addParam(d, "mix", "MIX", "DRIVE", 0.0f, 1.0f, 1.0f, cell::slider);
    cell::addOption(d, "mode", "MODE", "DRIVE", {"SOFT", "HARD", "FOLD"}, 0);          // a list
    cell::addOption(d, "range", "RANGE", "DRIVE", {"LO", "HI"}, 0, cell::toggle);
    cell::addOption(d, "kill", "KILL", "DRIVE", {}, 0, cell::button);                  // OFF, ON
    cell::addMeter(d, "out", cell::level);
}

class My final : public cell::Processor {
    void prepare(float sampleRate) override { /* clear the state */ }
    void reset() override { /* clear the state */ }
    void setParams(const float* v, int count) override { /* v[0] drive, v[1] mode */ }
    void process(const cell::Io& io) override { /* io.in[c][i] -> io.out[c][i], io.frames */ }
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<My>(); }
int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
```

`process` runs on a realtime thread: no allocating, locking or blocking there. Build it with
`twonk_cell(<name> SOURCES ... [UI panel.json] [LUA panel.lua])` in brain/CMakeLists.txt (it goes
to `build/.../cells/`), add an insert type for it (fx::Type), and add a line to CellRack's
table: the type, the program, the key for its values' ids.

## Panels

A cell's panel is drawn by the core, in the slot's rectangle on the mixer page, from what the
cell's program file carries in two ELF sections of its own:

| Section | What | From |
|---|---|---|
| `.twonk.ui` | A panel in the ctrlr6 JSON format ([ctrlr6.md](ctrlr6.md)), read by libctrlr's `loadPanel` | `twonk_cell(... UI panel.json)` |
| `.twonk.lua` | Lua: the panel's mechanics, and drawing | `twonk_cell(... LUA panel.lua)` |

They are put in by the assembler (`.incbin` in [Sections.S](../../brain/cells/runtime/Sections.S),
not loaded: the cell never maps them) and read by the core from the file before the cell
starts (`cellui::readSections`), so nothing crosses the IPC for them and the panel is what the
binary was built with. `objdump -s -j .twonk.ui <cell>` shows one.

Which panel a cell gets:

| JSON | Lua | The panel |
|---|---|---|
| yes | yes | The JSON's pages; the Lua's hooks change them and draw their canvases |
| yes | no | The JSON's pages |
| no | yes, with `onDraw` | The Lua draws all of it (`onDraw(w, h, "")`) |
| no | yes, without `onDraw` | The made panel, with the Lua's hooks |
| no | no | The made panel |

**The made panel** is a box per parameter group, in the order the cell gave them, each
parameter drawn as its widget type says (`cell::Widget`, in `ParamInfo::widget`), then a box of
the meters:

| Widget | Drawn as | For |
|---|---|---|
| `knob` | a rotary knob, the label above and the cell's text below | a real value (the default) |
| `slider` | a fader across, label above, text below | a real value |
| `list` | the "- name +" list, the whole list on a tap | an option (the default) |
| `radio` | a row of buttons, one per option, one lit | an option |
| `button` | momentary: its last option (ON) while held, the first when let go | an option |
| `toggle` | a switch: each tap moves to the next of its n positions | an option |

An option asked for as a knob or slider is drawn as a list, and a button or switch given no
names gets OFF and ON. A level meter fills from the bottom (-60..0 dB, red above 0), a gain
meter falls from the top (0..24 dB of reduction).

**The JSON** is a ctrlr6 file without its MIDI: "format": "ctrlr6", "ui" with "pages" and
optionally "vars", "device" ("name") and "looks"; no "midi" (the parameters are the cell's,
named by id) and no "hooks" or element scripts (the Lua has them). Both page kinds work:

- a plain page: "panels" of "groups" of "controls" ({"param", "widget", "label"}); a control
  without "widget" is drawn as its parameter's type says. The panels are laid out in one to
  three rows, whichever makes the knobs biggest. Two controls a cell panel adds:
  `{"widget": "meter", "meter": "<id>", "label"}` (no "label": the meter's id; "" for none) and
  `{"widget": "canvas", "id": "<name>"}`.
- a front panel ("layout": "absolute", "design": [w, h], scaled to fit): section, knob, slider,
  choice, switch, key (a "var" + "value", a "param" it steps, "action": "page:<name>", and
  `onTap(id)`), led, text, title, line, list, and the `meter` ("meter") and `canvas` ("id")
  elements; "when" shows one only while a var holds a value.

Several pages get a tab each above the panel.

**The Lua** runs in the core, on the UI thread, in a sandbox (base, math, string, table and
utf8 only: no files, no processes, no `load`), a few million instructions a call at most. A hook
that fails or runs too long is not called again; the first error shows under the panel (and in
the journal, "cell panel ..."). The chunk runs once when the panel is made and defines any of
these:

| Hook | When |
|---|---|
| `onLoad()` | once, after the chunk |
| `onParam(id, value)` | a parameter changed (by anyone: a knob, a session, a modulation); once for every one at the start |
| `onVar(name, value)` | a var changed |
| `onTick()` | every frame |
| `onTap(id)` | a key with an id was tapped |
| `lit(id)` | whether key `id` is lit (nil: as its var or parameter says) |
| `onDraw(w, h, canvas)` | each frame for each canvas shown ("" for a panel the Lua draws whole), w x h pixels |

and calls:

| Call | Does |
|---|---|
| `param.get(id)`, `param.set(id, v)`, `param.text(id)` | a value (real: in its range; option: its index), set it as a knob would, the cell's text |
| `param.list()`, `param.info(id)` | the ids; {label, group, kind, widget, min, max, default, options} |
| `meter.get(id)` | the latest reading |
| `ui.show(id, on)`, `ui.dim(id, on)`, `ui.label(id, text)` | a control (by parameter id), panel (by title) or element (by id) hidden, greyed, renamed |
| `ui.get(var)`, `ui.set(var, v)`, `ui.page(name or n)` | the panel's vars, its page |
| `core.get(id)`, `core.set(id, v)` | any parameter of the core read; only the slot's own (`<slot>.*`: its cell values) set |
| `core.tempo()`, `core.slot()`, `core.log(text)` | the BPM, "track.2.fx1", a line in the journal |
| `draw.rect(x, y, w, h, o)`, `draw.line(x1, y1, x2, y2, o)`, `draw.circle(x, y, r, o)` | shapes; `o` = {colour, fill, thick, round} |
| `draw.text(text, x, y, o)` | `o` = {w, h, size, colour, align = "left" / "center" / "right"} |
| `draw.widget(id, x, y, w, h, o)` | a parameter's control there, `o` = {widget, label}; it works as on any panel |
| `draw.meter(id, x, y, w, h, o)` | a meter, `o` = {label} (none given: its id; "" for none) |
| `draw.button(label, x, y, w, h, o)` | a button, `o` = {lit}; returns true on the frame it is tapped |
| `draw.pointer()` | x, y, down, pressed over the canvas, or nil |

Colours are "#rrggbb", "#rrggbbaa", the theme's "ink", "dim", "accent", "panel", "well" (a
meter's empty track: use it, not a fixed grey or white, so a canvas reads on any theme), or "red",
"green", "amber", "blue". Drawing goes into a list (at most 4096 things a canvas a frame) that
the core draws with its own widgets, so the Lua never touches ImGui. Its changes to values go
through the parameters like any knob's, so they are learnt, saved and automated alike; a
parameter's `onParam` comes at the next frame, never inside the call that changed it.

[stardust_lpd](cells/stardust_lpd.md)'s panel is an example of both: its JSON lays out the five
sections and a LEVELS box, its Lua greys a compressor's controls while its THRESH is at the top
(where it does nothing) and draws the gain reduction of the eight bands and the wideband.

### Other ways, not built

- **Draw lists over shared memory**: the cell runs a headless ImGui and writes vertices into a
  second memfd; touches go back in a ring.
- **dmabuf**: the cell renders with GLES offscreen and exports a dmabuf the core imports as a
  texture, zero copy - anything goes, at the cost of a GPU context per cell.
