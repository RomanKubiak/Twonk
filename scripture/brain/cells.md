# Cells: plugins as processes of their own

A cell is a plugin that runs as its own process next to the core: one effect in one insert
slot, or one of the ACID page's synths (see Instruments, below). Cell effects are in the insert list with the others; each slot that has one gets a cell of
its own, started when the effect is picked and stopped when it is changed or cleared, so no more
cells run than slots use (none before the first is inserted; at most `CellRack::maxCells`, 32).
The core gives a cell audio, parameter values and MIDI through shared memory, and restarts it
when it fails. A cell that crashes, hangs or runs late costs a few dry blocks; it never stalls
the core or takes it down.

The cells: [stardust_lpd](cells/stardust_lpd.md), the STARDUST insert, and
[alienator](cells/alienator.md), the ALIENATOR (a decimator with an LFO on the beat), and
[vacmod](cells/vacmod.md), the VACMOD (the tube ring modulator: LEFT the carrier, RIGHT or its APC
the modulator, the APC played on MIDI), [tube2k2m](cells/tube2k2m.md), the 2K2M (the tube
compressor, its sidechain another track), [spring](cells/spring.md), the SPRING (a spring reverb
tank) and [bbd](cells/bbd.md), the BBD (a bucket-brigade delay),
[drop](cells/drop.md), the DROP (a lo-fi drop-tune pitch shifter),
[grains](cells/grains.md), the GRAINS (a live granulator after Boris),
[tresonator](cells/tresonator.md), the T-RESONATOR (two ladder filters and two delays in one feedback
network, after the Jomox T-Resonator, its panel drawn whole in Lua),
[glitch](cells/glitch.md), the GLITCH (a pattern of thirteen glitch effects on the transport, its panel in
neon pixels), [openrig](cells/openrig.md), the OPENRIG (OpenRig's three distortion pedals on one board;
GPL-3.0, like the geonkick drum cell),
[tuner](cells/tuner.md), the TUNER (for guitar and bass, its panel in GLITCH's pixels),
[resonator](cells/resonator.md), the RESONATOR (Mutable Instruments Rings as Little Fish Audio's Resonator plugin plays it; GPL-3.0),
[comb](cells/comb.md), the COMB (NULL JSFX's comb filter),
[delay](cells/delay.md), the DELAY (a digital delay of up to 40 s with four filtered taps, in time with the clock, every knob turned by a control change),
[riot](cells/riot.md), the RIOT (a drum compressor with a distortion that grows as it squeezes, a transient shaper and a duck on the clock), and [endless](cells/endless.md), the ENDLESS (a sustainer: a pedal's compressor, and sines that hold a note's partials when the string is gone),
[ps101](cells/ps101.md), the PS-101 (the Eventide Instant Phaser, from its manual and schematic, its rack face drawn in Lua),
[choruz](cells/choruz.md), the CHORUZ (a chorus, ensemble and flanger steered by loudness and note over cables pulled on its panel, after GreasyCratez' Choruz; MIT),
[fcomp](cells/fcomp.md), the FCOMP (fourteen compressors, after Sean Funk's FCompressor; GPL-3.0),
[pulteq](cells/pulteq.md), the PULTEQ (a Pultec's equalizer with a tube behind it, after consint's Pult-EQ; GPL-3.0),
[openfilter](cells/openfilter.md), the OPENFILTER (sixteen bands dragged on their curve, each of which can move with the music, after OpenFilter; AGPL-3.0),
[tube2k2drive](cells/tube2k2drive.md), the 2K2DRIVE (a 2K2M pentode overdrive with three vactrols, its circuit solved sample by sample),
[dingdong](cells/dingdong.md), the DING DONG (a passive diode ring between two transformers, checked against ngspice),
[metasonix](cells/metasonix.md), the METASONIX (the TX-1, TX-2, TM-1 and TM-7 tube units as circuits solved sample by sample, checked against ngspice, each front drawn after its photograph),
[comp3630](cells/comp3630.md), the 3630, and [bbe362](cells/bbe362.md), the BBE 362 (the Alesis compressor and the Sonic Maximizer, lemus's circuits, their fronts in GLITCH's pixels; AGPL-3.0),
[lex224](cells/lex224.md), the LEX 224 (Lexicon's 224 and 224XL reverberators, their 28 programs on Cineol-X's engine, a git submodule as it has no licence; built only when the units' ROMs are in the source tree),
[quadraverb](cells/quadraverb.md), the QUADRAVERB (the Alesis QuadraVerb Plus, its own firmware on lemus's model of the unit; AGPL-3.0, and built only when its ROM is in the source tree: [ROMS.md](../../brain/ROMS.md)),
[jd990](cells/jd990.md), the JD-990 (the Roland synthesizer, its own firmware on gearmulator's model of it, and its effects for the slot's sound; GPL-3.0, needs ROMs too),
[korgm1](cells/korgm1.md), the M1 (the Korg synthesizer, its own OS on lemus's model of it, for the POLY page only; AGPL-3.0, needs ROMs too),
[virusc](cells/virusc.md), the VIRUS C (the Access synthesizer, likewise, its DSP by dsp56300's emulator; the heaviest there is: some six keys at once),
[valve](cells/valve.md), the VALVE (Twonk's own synthesizer of vacuum tubes, a circuit that can be built, its tubes and other parts read from files and changed while it plays; for the POLY page only),
[pro600](cells/pro600.md), the PRO-600 (six voices of the ACID page's Pro-One, laid out as a Prophet-600; for the POLY page only),
[dexed](cells/dexed.md), the DEXED (a DX7: Dexed's engine and its 1056 voices, and .syx cartridges from a folder; GPL-3.0, for the POLY page only),
[ppg](cells/ppg.md), the PPG WAVE (the PPG Wave 2.3, its own software on a 6809 and its voice boards modelled; for the POLY page only, needs ROMs too),
[modular](cells/modular.md), the 99€ page's modular rack (COLLIDE 4, BXR, MIDI > CV, MULT, AUDIO I/O, CV > MIDI, and the cables between them),
[tr707](cells/tr707.md), the TR-707 (a drum machine on a tab of the DRUMS page, ten channels out to ten mixer strips; lemus's model of it, AGPL-3.0, needs ROMs too),
[hr16b](cells/hr16b.md), the HR-16:B, and [r100](cells/r100.md), the R-100 (the Alesis and the Kawai, likewise),
[ry30](cells/ry30.md), the RY30 (the Yamaha, likewise; its voices are written down by its own firmware as the cell is built),
[machina](cells/machina.md), MACHINA (Twonk's own drum machine on a tab of the DRUMS page: sixteen tracks of drum models tuned against the Elektron Machinedrum, each through its own effects),
[sher](cells/sher.md), the SHER (a dual filterbank after the Sherman; PolyForm Noncommercial, so not for a
Twonk that is sold), and what were the core's own
inserts until 2026-12-14: [filter](cells/filter.md), the FILTER (the LADDER, JUCE's ladder filter with a
feedback loop, beside the POLIVOKS, rebuilt from its circuit and fitted to ngspice, and va-filter's
SALLEN-KEY and SVF, and the brain's 303s' own filter, Open303's; GPL-3.0), [eq](cells/eq.md), the EQ, [comp](cells/comp.md), the COMP (its sidechain another
track), [drive](cells/drive.md), the DRIVE (the odyssey board's models and the Tone Bender) and
[plate](cells/plate.md), the REVERB (Dattorro's plate). Every insert effect is a cell now but
[EXTERNAL](external.md), which goes out to an effect on the desk; only the
channel strips' EQ and compressor still run inside the core (`fx::Slot::setStrip`): they are the
same sources as the EQ and COMP cells ([Equalizer.hpp](../../brain/src/MIXER/EQ/Equalizer.hpp),
[Compressor.hpp](../../brain/src/MIXER/COMP/Compressor.hpp)), and a process for each of the hundreds of
strips would be too many.

| Part | Where |
|---|---|
| The shared layout and the futex calls, used by both sides | [brain/src/CELLS/cell/Abi.hpp](../../brain/src/CELLS/cell/Abi.hpp) |
| The core's side of one cell: start, watch, restart, the audio pipeline | [brain/src/CELLS/CellHost.hpp](../../brain/src/CELLS/CellHost.hpp), [brain/src/CELLS/CellHost.cpp](../../brain/src/CELLS/CellHost.cpp) |
| The cells of the insert slots: one per slot, its values as the slot's parameters | [brain/src/CELLS/CellRack.hpp](../../brain/src/CELLS/CellRack.hpp), [brain/src/CELLS/CellRack.cpp](../../brain/src/CELLS/CellRack.cpp) |
| The runtime every cell links (`cell::run`), and its panel sections | [brain/src/CELLS/runtime/](../../brain/src/CELLS/runtime/) |
| A cell's panel: its sections read, its JSON and Lua, the made panel | [brain/src/CELLS/CellUi.hpp](../../brain/src/CELLS/CellUi.hpp), [brain/src/CELLS/CellUi.cpp](../../brain/src/CELLS/CellUi.cpp) |
| ... drawn on the mixer page | [brain/src/CELLS/CellPanelView.hpp](../../brain/src/CELLS/CellPanelView.hpp), [brain/src/CELLS/CellPanelView.cpp](../../brain/src/CELLS/CellPanelView.cpp) |
| The cells | `brain/cells/<name>/`, built to `build/aarch64/cells/<name>`, deployed to `~/twonk/cells/<name>` |
| The catalog: every program in the cells folder asked what it is (`--describe`), by category | [brain/src/CELLS/CellCatalog.hpp](../../brain/src/CELLS/CellCatalog.hpp), [brain/src/CELLS/CellCatalog.cpp](../../brain/src/CELLS/CellCatalog.cpp) |
| The cells' raw MIDI devices and device list (RtMidi, ALSA) | [brain/src/CELLS/CellMidi.hpp](../../brain/src/CELLS/CellMidi.hpp), [brain/src/CELLS/CellMidi.cpp](../../brain/src/CELLS/CellMidi.cpp) |
| The tests, against the real stardust_lpd | [brain/test/test_cell.cpp](../../brain/test/test_cell.cpp) (the IPC), [brain/test/test_cellui.cpp](../../brain/test/test_cellui.cpp) (the panels), [brain/test/test_cellrack.cpp](../../brain/test/test_cellrack.cpp) (the slots), [brain/test/test_alienator_cell.cpp](../../brain/test/test_alienator_cell.cpp) (a second cell, its transport), [brain/test/test_vacmod_cell.cpp](../../brain/test/test_vacmod_cell.cpp) (a cell that takes MIDI), [brain/test/test_2k2m_cell.cpp](../../brain/test/test_2k2m_cell.cpp) (a cell that takes a sidechain), [brain/test/test_spring_cell.cpp](../../brain/test/test_spring_cell.cpp) (the SPRING and BBD cells), [brain/test/test_inserts_cell.cpp](../../brain/test/test_inserts_cell.cpp) (the LADDER, EQ, COMP, DRIVE and REVERB cells), [brain/test/test_drop.cpp](../../brain/test/test_drop.cpp) (the DROP), [brain/test/test_grains.cpp](../../brain/test/test_grains.cpp) (the GRAINS), [brain/test/test_tresonator.cpp](../../brain/test/test_tresonator.cpp) (the T-RESONATOR), [brain/test/test_glitch.cpp](../../brain/test/test_glitch.cpp) (the GLITCH), [brain/test/test_openrig.cpp](../../brain/test/test_openrig.cpp) (the OPENRIG), [brain/test/test_sher.cpp](../../brain/test/test_sher.cpp) (the SHER), [brain/test/test_tuner.cpp](../../brain/test/test_tuner.cpp) (the TUNER), [brain/test/test_resonator.cpp](../../brain/test/test_resonator.cpp) (the RESONATOR), [brain/test/test_comb.cpp](../../brain/test/test_comb.cpp) (the COMB), [brain/test/test_ps101.cpp](../../brain/test/test_ps101.cpp) (the PS-101), [brain/test/test_filter.cpp](../../brain/test/test_filter.cpp) (the FILTER), [brain/test/test_metasonix.cpp](../../brain/test/test_metasonix.cpp) (the METASONIX), [brain/test/test_lemus.cpp](../../brain/test/test_lemus.cpp) (the 3630 and the BBE 362), [brain/test/test_quadraverb.cpp](../../brain/test/test_quadraverb.cpp) (the QUADRAVERB, when its ROM is there), [brain/test/test_jd990.cpp](../../brain/test/test_jd990.cpp) (the JD-990, likewise), [brain/test/test_korgm1.cpp](../../brain/test/test_korgm1.cpp) (the M1, likewise), [brain/test/test_tr707.cpp](../../brain/test/test_tr707.cpp) (the TR-707, likewise), [brain/test/test_valve.cpp](../../brain/test/test_valve.cpp) (the VALVE), [brain/test/test_pro600.cpp](../../brain/test/test_pro600.cpp) (the PRO-600), [brain/test/test_dexed.cpp](../../brain/test/test_dexed.cpp) (the DEXED), [brain/test/test_modular.cpp](../../brain/test/test_modular.cpp) (the 99€ rack); `make test_cell test_cellui test_cellrack test_alienator_cell test_vacmod_cell test_2k2m_cell test_spring_cell test_inserts_cell test_drop test_grains test_tresonator test_glitch test_openrig test_sher test_tuner test_resonator test_comb test_ps101 test_filter test_metasonix test_lemus test_valve test_pro600 test_modular` in brain/test |

## A cell per slot

`CellRack` watches every insert slot's type (it is told each slot's `.type` parameter when they
are registered). When a slot's effect becomes a cell effect (CellRack's table: the insert type, its program and
the key in its values' ids, `fx::ladder` -> filter, "ld" (the key the LADDER had, so its sessions' values still land); `fx::eq` -> eq, "eq"; `fx::comp` -> comp, "cp";
`fx::drive` -> drive, "dr"; `fx::reverb` -> plate, "pl"; `fx::stardust` -> stardust_lpd, "sd"; `fx::alienator` -> alienator, "al"; `fx::vacmod` -> vacmod, "vm"; `fx::tube2k2m` -> tube2k2m, "tb";
`fx::spring` -> spring, "sp"; `fx::bbd` -> bbd, "bb"; `fx::drop` -> drop, "dp"; `fx::grains` -> grains, "gr"; `fx::tresonator` -> tresonator, "tr"; `fx::glitch` -> glitch, "gl"; `fx::openrig` -> openrig, "or"; `fx::sher` -> sher, "sh"; `fx::tuner` -> tuner, "tn"; `fx::resonator` -> resonator, "rs"; `fx::comb` -> comb, "cb"; `fx::ps101` -> ps101, "ps"; `fx::metasonix` -> metasonix, "ms"; `fx::comp3630` -> comp3630, "a3"; `fx::bbe362` -> bbe362, "be"; `fx::quadraverb` -> quadraverb, "qv"; `fx::jd990` -> jd990, "jd"; `fx::lex224` -> lex224, "lx"; `fx::delay` -> delay, "dd"; `fx::riot` -> riot, "ri"; `fx::endless` -> endless, "en"; `fx::choruz` -> choruz, "cz"; `fx::fcomp` -> fcomp, "fc"; `fx::pulteq` -> pulteq, "pu"; `fx::openfilter` -> openfilter, "of"; `fx::tube2k2drive` -> tube2k2drive, "kd"; `fx::dingdong` -> dingdong, "di") it:

1. reads the panel sections of the cell's program file (see Panels, below);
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
destroys the host a second later, off the control thread, so no block can still be in it. An insert slot has no values of its own any more: what it has is its cell's.

Moving an insert UP or DOWN (`MixerView::swapInserts`) swaps the two slots' types, so each slot
gets the other's cell; the values go with them, under the other slot's name: two different effects
start fresh cells that find their values in the stash as they bind, the same effect both sides
keeps its cells and the values trade places.

CONFIG
> CELLS lists the running cells (slot, program, pid, restarts, late or missed blocks, the delay) with RESTART, and
under them the catalog (see "What a cell is", below).

### In the loop editor

The LOOP page's editor runs a loop (or a region of it) through an effect, heard live first and
put in by APPLY FX. A cell can be that effect too (`LoopCell`, not the Stardust, whose units are
hardware): it has a cell process of its own, apart from the slots, so the editor's choice never
takes a slot's cell. Its knobs are the cell's own parameters, 0..1 over each value's range (an
option's index), with the cell's texts; they are the editor's, not session values.

- **Heard live:** the loop's block goes to the cell synchronously, waited for until half the
  block's time (a longer looper block is cut into cell-sized pieces); a miss plays dry.
- **APPLY FX:** a fresh cell with the same values, started for it (up to 5 s) and run over the
  region in 256-frame blocks on the control thread, each waited for (up to 2 s). If it cannot
  start, stops or misses a block, the loop is left as it was and the editor says why. A cell's
  tail past the region (a reverb's) is not rendered.
- The old effect's cell is let go on a thread of its own (a host waits for its process to leave).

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
- **Synths that rest.** One whose instrument costs as much silent as sounding stops it after a while of silence. Only a
  key going down ends that ([Asleep.hpp](../../brain/src/CELLS/runtime/Asleep.hpp)): some keyboards send a touch that jitters
  for ever. The last of each controller is kept, and given to the instrument before the next note.
- **Heavy and uneven cells.** A pipelined cell may make its next block in `Processor::after()`, when the last has gone
  out, instead of in `process()`: a block that takes long borrows from the next, for one block more of delay
  ([virusc](cells/virusc.md)).
- **Starting.** `posix_spawn` (vfork-style: no copy of the core's memory), the child at normal
  priority with signals reset; `pidfd_open` gives a descriptor for exactly that process. The
  pidfd turns readable when the cell exits, however it exits, and `pidfd_send_signal` cannot
  hit another process that has taken a recycled pid. The cell's program is
  `cells/<name>` next to the core's binary (`CellHost::defaultPath`).
- **Watching.** A supervisor thread (normal priority) kills the cell when it does not say it is
  ready within 5 s (of its last `cell::alive()`, for one that takes long and says so), when its heartbeat stops for 2 s (it froze), or when an instance has sent no
  block back for 1 s while blocks went out (it is stuck in its processing). It starts it again
  after a pause: 0.5 s, doubling with each quick failure to 10 s, back to 0.5 s once a cell has
  run for 30 s. Every start, exit and kill is in the journal: `journalctl -u twonk | grep "cell "`.
- **Leaving.** The cell leaves when the core sets `stop`, and dies with the core
  (`PR_SET_PDEATHSIG`); it also checks its parent every 100 ms.
- **Where.** `cells/<name>` next to the core's binary, or `$TWONK_CELLS/<name>`.

## Latency: waited for, or a block behind

A cell runs one of two ways, chosen per program in CONFIG > CELLS (NO DELAY / 1 BLOCK DELAY,
kept in the prefs as `cells.pipelined`, the programs run a block behind):

| | Delay | When the cell is slow |
|---|---|---|
| **NO DELAY** (synchronous, the default) | none: the block comes back processed in the same call | past the deadline the block goes out dry, counted as MISSED; the change to dry and back is a glide of 2 ms, not a click. 12 of 400 blocks missed: the insert is a block behind from there on, by itself |
| **1 BLOCK DELAY** (pipelined) | one block, always (5.3 ms at 256 frames, 48 kHz) | the block comes back dry, still one block late (no jump), counted as LATE |

**Waited for.** The core publishes the block and wakes the cell as below, then waits for the
same block's `doneSeq`, asleep on it (`FUTEX_WAIT`, the cell wakes it as it stamps the block; no
spinning first, which cost the audio thread CPU and almost never caught a cell), until a deadline: `CellRack::insertShare` (85%) of the block's time for an insert, `syncShare` (60%) for an instrument,
counted from the block's start (`fx::Timing::startNs`), shared by every cell waited for in that
block. The rest of the block is the core's own. A crashed or frozen cell costs the deadline
once, then dry blocks with no wait while it is down. Its transport is the block's own time (not
a block later). A round trip (wake, process, wake back) took about 150 µs for the ALIENATOR on
the build host; the waits show in the core's CPU figure, as its audio thread cannot finish
sooner. Several cells in one block are waited for one after another (each on its own core, but
in turn).

A group's inserts are the last but the buses' and the master's: whatever the instruments and the tracks' inserts took is gone by then. In a
session with a full 99€ rack and a filter after it (256 frames at 44.1 kHz, 5.8 ms) the group's insert was asked 2.2 ms into the block, at
times 2.6; the 3630 takes 0.95 to 1.1, the QUADRAVERB 1.5. With 60 % (3.5 ms) for all the first missed now and then and the second nearly
always, though no core was busy: that was the crackling. After the inserts the core needs 0.1 ms, so they may take 85 %.

A cell still on the block before is not waited for at all: it hangs, or needs more than a whole block, and the cells after it have the
time. An insert that missed 12 of 400 blocks goes over to 1 BLOCK DELAY (`CellHost::fellBehind`; the journal and CONFIG > CELLS say so) until
its effect is loaded again or its program's button there is pressed.

**A block behind (the pipeline).** A cell's lane holds three blocks (`pipelineDepth`). Each audio block, the core:

1. takes the cell's output for the block before, if its slot is stamped with that block's
   number. If not (the cell is late, down or restarting), it takes that block's own input
   instead, dry;
2. writes this block's input into the next slot, publishes it (`request`) and wakes the cell;
3. returns.

The signal through a pipelined cell is therefore **one block late, always**, processed or dry,
so a late block or a restart costs no jump in time. With 256-frame periods at 48 kHz that is
5.3 ms. A change of mode lets one block through untouched.

The cell's thread takes the newest request. A cell that has fallen behind skips to it rather than
catching up, since the old blocks' time has passed. The core writes a slot again only after the
cell has moved on from it (`busy`). The first block after a new block length goes straight
through once; `restartPipe` does the same and clears the cell's state (`laneReset`).

## Instruments (ABI 10)

Six of the ACID page's synths are cells too: [proone](cells/proone.md), [wasp](cells/wasp.md),
[pif](cells/pif.md), [laika](cells/laika.md), [lama](cells/lama.md), the singing monk, [vcs3](cells/vcs3.md), the one of pins, [mangler](cells/mangler.md), which plays a formula, and [avr](cells/avr.md), which runs programs for an Arduino. They sit in no insert slot: each has its mixer track, its panel on
the ACID page and its MIDI OUT destination, as it had when it ran inside the core.

**They come and go.** An empty project has none of them, and none of the POLY page's: no cell runs. `+ ADD` on the
page brings one, `REMOVE` (tapped twice) takes it away with everything it was set to, its strip's effects too.
There can be four of each ACID synth, and four on the POLY page, whichever they are: the ceiling is `synths::each` in
[Synths.hpp](../../brain/src/CELLS/Synths.hpp), as each has a mixer track, a MIDI destination and a sequencer target of
its own (WASP, WASP 2...). The numbers past the first of each kind come after all the older ones, which old sessions
count on. `<owner>.here` says one is there; a session from before it has those that were switched on. The 303s
and the MC-202 are not cells: they run in the core. The 303s' tab stays; the MC-202 is added and removed as the others are
(`synths::addMc202`, `mc202.1.here`), one at most. A session from when it was always there keeps it if it was on or anything
of it was changed.

| Part | Where |
|---|---|
| The core's stand-ins: `InstrumentCell`, `SynthCell<S>`, `ProOneCell` | [brain/src/CELLS/SynthCell.hpp](../../brain/src/CELLS/SynthCell.hpp), [brain/src/CELLS/SynthCell.cpp](../../brain/src/CELLS/SynthCell.cpp) |
| The cell's side: a synth class run from the panel block | [brain/src/CELLS/runtime/Instrument.hpp](../../brain/src/CELLS/runtime/Instrument.hpp) |
| Which control and state is which, for both | [brain/src/CELLS/cell/Instrument.hpp](../../brain/src/CELLS/cell/Instrument.hpp) |
| The test: each cell against the same synth run in the test, sample for sample | [brain/test/test_synth_cell.cpp](../../brain/test/test_synth_cell.cpp) (`make test_synth_cell`) |

- **A stand-in, not a new interface.** `SynthCell<Wasp>` has the calls the `Wasp` class has
  (`set`, `on`, `noteOn`, `sqStepShown`...), so the parameters (`wasp.1.*`, `wasp.2.*`), the panels, the MIDI
  and the sessions are as they were. The synth's class is unchanged; only the cell runs it. The
  core still links it, for the table of its controls (`spec`).
- **The panel block.** A slot's cell has at most 1536 values (96 until ABI 13, 192 until ABI 14, 512 until ABI 20, 1024 until ABI 21); these synths have 100 to 160 with their
  step sequencers. `cell::Panel` carries 256 controls to the cell and 64 states back (the gate, the
  sequencer's step, the LFO's light, the Pro-One's memory). The core's audio thread writes every
  control before each block, so nothing is queued and a restarted cell has them all with its first
  block. Buttons (the sequencer's RESET, STEP, JUMP) travel as counts, so none is lost.
- **In parallel.** The engine sends the block to every instrument at its start
  (`CellHost::beginBlock`), renders the rest, and takes their sound with the other synths
  (`endBlock`, same deadline as the inserts). They render on other cores meanwhile, where the core used to
  render them one after another on its audio thread.
- **Late or down: silent.** There is no dry signal for a synth. A missed block is silence, counted
  as MISSED in CONFIG > CELLS, which lists them as "ACID wasp" and so on, with the slots' cells.
  1 BLOCK DELAY works for them too.
- **Started when on.** The process starts with the synth's power switch and is stopped 3 s after it
  is off and its release has died away. Keys pressed in the first moments, before it is up, are
  not heard.
- **Notes** go from any thread into a queue in the stand-in; the audio thread, the MIDI ring's one
  writer, moves them into it with each block.
- **The Pro-One's memory.** What the cell records comes back in its states and into the session's
  parameters; the stand-in keeps a copy in the controls, so a cell that crashed starts with it.

The LOOP page's [slicer](cells/slicer.md) (the SLICER, after INTERSECT) is an instrument cell
as well, with its own stand-in (`SlicerCell`). It has a single extra: the sample and its slices
reach it in the memory after `cell::Shared`, not in the panel block.

The POLY page's synths, today the [jd990](cells/jd990.md), the [korgm1](cells/korgm1.md), the [virusc](cells/virusc.md),
the [valve](cells/valve.md), the [pro600](cells/pro600.md), the [dexed](cells/dexed.md) and the [ppg](cells/ppg.md), are not of this kind: they have far more values than the
panel block and a panel of their own, so each is an ordinary slot's cell in a slot past the inserts
(`CellRack::polySlot`), taken in two halves like these. Another one for the page: a cell as for a slot, and its
type at the end of `polyTypes` in [CellRack.cpp](../../brain/src/CELLS/CellRack.cpp); one that is no insert as well stands
in `polySynths` there, with a type past the inserts' and the drum machines'.

**Under each of them** the page has KEYS (the pitch and mod wheels, the arpeggiator's strip, a keyboard that takes every
finger) or SEQUENCER, four notes at once over up to 64 steps: [sequencers.md](sequencers.md#the-poly-pages-sequencer).
Neither is the synth's: they play its MIDI destination, so another synth for the page has both.

A new one: a class with the calls `InstrumentProcessor` uses, a `cells/<name>/main.cpp` like the
Wasp's, a `twonk_cell` line, a kind in `synths::Kind` (its numbers after the others'), a `bank` of `SynthCell`s in the
engine, its parameters (`addSynth` in App) and its panel on the ACID page.

## Parameters, texts, meters, MIDI

- **How many.** Up to 1536 (`cell::maxParams`, ABI 21; 1024 in ABI 20, 512 from ABI 14, 192 in ABI 13, 96 before). The core can modulate the first 64 only
  (`cell::modParams`: a block carries one 64-bit mask), and only those are offered as targets, so what
  makes no sense to modulate goes last.
- **Parameters.** The core writes a value, marks it in `paramSet`, then stores the generation;
  the cell reloads all values when the generation has moved, before its next block, or at once:
  the core wakes the cell's thread after a change (from the control thread), so the texts follow
  the knobs with the transport stopped too. A value the core never set is the descriptor's
  default. The last value wins and nothing queues, so a knob
  turned fast cannot overflow anything. Values are floats: a real parameter within [min, max],
  an option as its index.
- **Following a program (ABI 13).** For a cell with programs of its own (the QUADRAVERB's 90, in its
  firmware) a value made with `cell::addFollowing` rests at -1: "as the loaded program has it". The cell
  says where it stands (`Processor::stands`, `Instance::stands`, the panel's `param.at`), modulation starts
  from there, and `Processor::changed` has the texts written again once a program has loaded. So a session
  or a preset holds the program and only what was changed in it.
- **Work without blocks.** A silent track rests, and its cell gets no blocks. `Processor::idle` is called
  meanwhile (again at once while it returns true, else every 100 ms), for what must not wait for sound:
  a program to load. The meters are kept up after each call, so they fall to rest, and say what they
  have to say, without sound too.
- **Binding by id.** The cell describes itself in `Descriptor`: its parameters (id, label,
  group, kind, widget, range, default, option names), meters, instances and channels. The core binds
  its own parameters to the cell's by id ("bass.freq"), never by position, and binds again and
  sends every value each time a cell becomes ready (`CellHost::generation`).
- **Texts.** The cell writes each parameter's text as it shows it ("104 Hz", "2.50:1") under a
  sequence count (up to 23 letters since ABI 14, 15 before; `Processor::paramText`; one it leaves is an option's name, or the value with
  two decimals); the core reads the text between two reads of the count. The panel shows these;
  while the cell is down it falls back to its own (option names, percentages, numbers).
- **Meters.** The cell keeps each meter's reading since the core last took it: a level is the
  highest (it rests at 0), a gain the lowest (it rests at 1). The core reads them and bumps
  `meterTake`; the cell starts again from rest.
- **MIDI.** A ring each way (256 events, one writer and one reader). The core's
  messages reach the cell's next block in order; the cell's go back the same way. Which kinds
  a cell takes and sends it says in its descriptor (below). An insert cell that takes notes is
  on a line of its own, a MIDI destination ([routing.md](routing.md)): what comes on it goes to that cell
  (`CellRack::midiLine`, on the hub's thread, the rings' one writer), at the start of its next block, marked
  `MidiEvent::addressed()`: a cell that picks a channel takes it on any.

## Note sequencers (ABI 12)

The NOTES page's 1601s, Schaltwerks, HIVEs and Dark Times are cells that make notes, not sound, any
number of each: see [sequencers.md](sequencers.md). ABI 12 gives a cell memory of its own shape after
`cell::Shared` (`extraBytes`, `Io::extra`), where they keep the sequencer and what it plays.

## The sidechain (ABI 9)

A cell may take four channels in (`cell::setAudio(d, 4, 2, 2, 1)`): 0-1 the slot's pair, 2-3
a **sidechain**. For such a cell `CellRack` registers one more value of the slot's own when the
cell is first ready, `<slot>.<key>.sc.track` ("SC TRACK": OFF, then every mixer track by
`ChannelMixer::trackName`), kept in the session and retired with the cell like its values. It is
patched on MIX > ROUTING ([routing.md](routing.md)); the insert's strip only says which track it is. Each block
the hook reads the named track's signal (`fx::sidechainOf`: the mixer's tap of it before its
fader, this block's, or the last one's if that track has not run yet) and passes it as
`CellBlockOptions::sidechain`; `CellHost` copies it, mono, into `Block::in[2]` and `in[3]`, or
silence for OFF and for a cell that takes two channels. The 2K2M and the COMP take one.

## What a cell is: capabilities and the scan

Besides its parameters and meters, a cell's descriptor says (ABI 7, `cell::Descriptor`):

| Field | Set with | Means |
|---|---|---|
| `category` | `cell::setCategory(d, "distortion")` | Where it is listed: any word ("distortion", "modulation", "reverb", "delay", "flanger", "fft", "vocoder", "mastering"...), lower case by custom |
| `channelsIn`, `channelsOut`, `pairsIn`, `pairsOut` | `cell::setAudio(d, in, out, pairsIn, pairsOut)` | The audio it takes and makes, and how many of those channels are stereo pairs (channels 0+1, 2+3...) |
| `midiIn`, `midiOut` | `cell::setMidi(d, in, out)` | The MIDI kinds it takes and sends through its rings, as bits: `cell::midiNote`, `midiPolyPressure`, `midiControl`, `midiProgram`, `midiChannelPressure`, `midiPitchBend`, `midiClock`, `midiSysex`, or `midiAll` |
| `midiIn` with `cell::midiKnobs` | `cell::setMidi(d, cell::midiKnobs, 0)` | An insert whose values are turned by control changes on its own MIDI line (FX 1 to FX 16): controller 20 the first value, 21 the second, up to 95, each over its whole range. The core sets its own value, so the knob on the screen moves, the session keeps it, and the cell sees nothing but the new value. No event reaches its ring. |
| `rawMidiIn`, `rawMidiOut` | `cell::requestRawMidi(d, in, out)` | Raw MIDI devices it wants as byte streams, up to 4 each way (see Raw MIDI devices, below) |
| `controls` | `cell::describeInstrument<S>` | An instrument's controls in the panel block (ABI 10); the core refuses a program with another number than its own |
| `wantsDevices` | `cell::wantDevices(d)` | It wants the list of MIDI devices, in and out |

A cell that names no category is listed under one made from the rest (`cell::deducedCategory`,
the first that fits):

| Deduced | When |
|---|---|
| audio effect | audio in and out |
| audio synth | audio out, no audio in; takes notes or a raw MIDI input |
| audio generator | audio out, no audio in, nothing to play it |
| audio analyser | audio in, none out |
| midi controller | no audio; raw MIDI devices |
| midi effect | no audio; MIDI in and out |
| midi generator | no audio; MIDI out only |
| midi sink | no audio; MIDI in only |
| utility | none of the above |

**The scan.** `<cell> --describe` prints the descriptor as one JSON object on stdout and exits,
without the shared memory, the threads or the realtime setup (MIDI kinds as their bits):

```json
{"abi":7,"name":"stardust_lpd","category":"mastering","deduced":"audio effect","instances":1,
 "audio":{"in":2,"out":2,"pairsIn":1,"pairsOut":1},
 "midi":{"in":0,"out":0,"rawIn":0,"rawOut":0,"devices":false},
 "params":[{"id":"bass.phase","label":"PHASE ROT","group":"BASS ENHANCER","min":0,"max":3,"default":2,
            "options":["OFF", ...]}, ...],
 "meters":["in.l", ...]}
```

The core's `CellCatalog` runs every executable in the cells folder that way (`posix_spawn`,
stdin from /dev/null, 2 s each before it is killed), reads the JSON, skips a program whose `abi`
differs from the core's, and groups the rest by category (the named one, else the deduced one).
It scans on the first frame and again on RESCAN in CONFIG > CELLS, which lists each category
with its cells: audio in/out and pairs, MIDI kinds in and out, raw devices, parameters and
meters. `--describe` is part of `cell::run`, so every cell answers it.

## Transport

Every block carries `Io::transport` (`cell::Transport`):

| Field | |
|---|---|
| `beat` | quarter notes since the transport's start, at the block's first frame |
| `beatsPerFrame` | the pace: tempo / 60 / sample rate |
| `tempo` | BPM |
| `frame` | the core's frame count at the block's first frame |
| `beatsPerBar`, `beatUnit` | the time signature; 4/4 until the core keeps another |
| `flags` | `cell::transportRunning` while it plays; `cell::transportMoved` when `beat` jumped since the block before (located, looped, started) |

It is the time at which the block is **heard**: pipelined, the cell is one block late, so the
core gives it the beat and frame of the block after the one it is sending; waited for, the
block's own. A cell that steps
with the beat lands on it. With the transport stopped the beat still counts on at the tempo, so
a free LFO keeps running; `transportMoved` is the cue to reset phases. Panels get the same
beat as `core.beat()` and `core.running()`.

## Modulation

The MOD page's routes reach a cell's values like any effect's: its targets list the inserts
with a cell in them, and their values by id ("MB THRESH", "LFO DEPTH"; `CellRack::modNames`).
A route keeps the cell's index of the value (`mod.route.<n>.param`, 0..63), so a cell should
keep its parameters' order across versions (add new ones at the end).

Each block the slot takes each route's mean over the block (as the channel strips' EQ and compressor do in the core) and
sends it with the block (`Block::modMask`, `Block::mod`, in units of the value's range: depth
x source; `fx::Slot::setMod` up to `fx::cellParams`). The cell adds it to the value as set,
clamped to the range (an option: its count - 1, rounded), and hands the moved values to
`Processor::setParams` for that block; the next block without it goes back to the set values. A cell that has to know how far each value was moved is told the set ones just before (`Processor::setBase`).
The texts stay the set values. So a cell gets one value per block (5.3 ms at 256 frames),
in step with the audio; audio-rate modulation (a whole buffer per value) is not there. A cell
that needs a value smooth can glide it from block to block itself, as the BBD does its TIME
([cells/bbd.md](cells/bbd.md)).

## Raw MIDI devices

A cell that asks for raw ports (`requestRawMidi`) gets `Io::rawIn` and `Io::rawOut`: per port a
4 KB byte ring (`cell::ByteRing`, one writer and one reader) and the name of the device it wants.

- **Choosing.** The cell writes part of a device's name into `want` and bumps `wantSeq`
  (`cell::wantDevice(port, "prophet")`; "" closes it). The core's `CellMidi`, on its next poll,
  opens the first device whose name holds that text, in any case, writes its full name to `device`,
  sets `open` and stores `openSeq`. The core's own ports and Midi Through are never offered.
- **In.** Every byte the device sends goes into the ring as it comes (sysex, clock and active
  sensing too). The cell reads them in its block: `port.ring.read(buf, n)`.
- **Out.** The cell writes bytes (`port.ring.write(...)`, running status allowed) and calls
  `cell::ringBell(port)`. A pump thread in the core drains the rings every millisecond, cuts the
  bytes into whole messages (realtime bytes on their own, even inside a sysex; a status byte
  cuts an unfinished sysex; stray bytes dropped) and sends them.
- **The list.** A cell that called `wantDevices` gets `Io::devices`, rewritten when the devices
  change (looked at every 2 s), under a sequence count. `cell::copyDevices(*io.devices, mine)`
  takes a consistent copy, or returns false while the core is writing (try again later).

The devices are closed when the cell stops or its slot's effect changes.

## Built for arm64 and PREEMPT_RT

- **No read-modify-write anywhere in the shared memory.** The Pi 4's Cortex-A72 is ARMv8.0,
  without LSE atomics: every `fetch_add` or compare-exchange would be an LDXR/STXR retry loop.
  Every word has exactly one writer, which stores; its reader loads. With acquire and release
  those are single LDAR and STLR instructions, relaxed ones plain LDR and STR, and nothing is
  `seq_cst`, so there are no DMB barriers. Checked in the built binaries (ABI 7, before the
  synchronous mode added its wait): `CellHost::process` is 5 LDAR, 1 STLR and the futex wake, the slot's lookup one LDAR more; the cell's loop 10 LDAR and 5 STLR; no LDXR/STXR, no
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

(A module for the 99€ rack is not a cell of its own: [cells/modular-module.md](cells/modular-module.md).)

```cpp
#include "Cell.hpp"

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "mycell");
    d.instances = 1;
    cell::setCategory(d, "distortion");
    cell::setAudio(d, 2, 2, 1, 1);   // a stereo pair in and out
    cell::addParam(d, "drive", "DRIVE", "DRIVE", 0.0f, 1.0f, 0.5f);                  // a knob
    cell::addParam(d, "mix", "MIX", "DRIVE", 0.0f, 1.0f, 1.0f, cell::slider);
    cell::addOption(d, "mode", "MODE", "DRIVE", {"SOFT", "HARD", "FOLD"}, 0);          // a list
    cell::addOption(d, "range", "RANGE", "DRIVE", {"LO", "HI"}, 0, cell::toggle);
    cell::addOption(d, "kill", "KILL", "DRIVE", {}, 0, cell::button);                  // OFF, ON
    cell::addMeter(d, "out", cell::level);       // the most since the last look; cell::latest (ABI 16): as it stands, with its sign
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
`twonk_cell(<name> SOURCES ... [UI panel.json] [LUA panel.lua [RACK | LUA_LIB kit.lua] [LUA_DATA data.lua]] [PRESETS presets.txt])` in brain/CMakeLists.txt (it goes
to `build/.../cells/`), add an insert type for it (fx::Type), and add a line to CellRack's
table: the type, the program, the key for its values' ids.

## Panels

A cell's panel is drawn by the core, in the slot's rectangle on the mixer page, from what the
cell's program file carries in two ELF sections of its own:

| Section | What | From |
|---|---|---|
| `.twonk.ui` | A panel in the ctrlr6 JSON format ([ctrlr6.md](ctrlr6.md)), read by libctrlr's `loadPanel` | `twonk_cell(... UI panel.json)` |
| `.twonk.lua` | Lua: the panel's mechanics, and drawing. `LUA_DATA`: a second file put in front of it in the same chunk, for tables that are generated (the SHER's presets). `LUA_LIB`: one before both, drawing shared by panels: [neon.lua](../../brain/src/CELLS/runtime/neon.lua), GLITCH's look as functions (dials, faders, choices, curves, five by five letters; `envelope`, a time and level envelope dragged by its corners with others behind it; `screen`, `strip`, `button`). `RACK`: neon.lua and after it [rack.lua](../../brain/src/CELLS/runtime/rack.lua), for a panel with a rack strip (below) | `twonk_cell(... LUA panel.lua [LUA_LIB kit.lua] [LUA_DATA data.lua])`. For a screenshot of a page behind taps, `TWONK_CELL_TAPS="0.2,0.3 0.5,0.7"` taps the canvas there, in shares of it |
| `.twonk.presets` | The effect's presets, for the effect list (below) | `twonk_cell(... PRESETS presets.txt)` |

They are put in by the assembler (`.incbin` in [Sections.S](../../brain/src/CELLS/runtime/Sections.S),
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

## The effect list and presets

An insert's effect shows as `- NAME +` in its slot: - and + step through the effects, and the
name opens the effect list over the mixer page, in three columns: the categories
(`InsertPresets::categoryOf`: FILTER, DYNAMICS, DRIVE, MODULATION, SPACE, RESONATORS, LO-FI,
GLITCH, UTILITY), the category's effects (in UTILITY, EXTERNAL and the effects on the desk,
[external.md](external.md)), and the chosen effect's presets. A tap on a preset puts the effect
in the slot with it and closes the list; the slot then shows the preset's name under the
effect's. DEFAULT is the effect as its cell describes it. EMPTY takes the effect out, as does
the EMPTY button at the foot of every insert's strip in the effects view.

A cell's own presets are in its `.twonk.presets` section, read from the program file the first
time the list shows them, without starting it ([InsertPresets](../../brain/src/MIXER/InsertPresets.hpp)):

```
# a note
preset Karplus Pluck A2
freq 110
feedback 0.97
```

Each `preset NAME` is followed by its values, by the cell's own ids; one it does not name is its
default. A cell's own preset named Default or Init is not listed: DEFAULT is it. Every insert
carries some, in its `presets.txt` (SHER's is made with its Lua table by tools/sher_presets.py). A new insert should
too: `make run-test_insert_sounds` plays each one, and fails for a value the cell doesn't have, for silence, and for
one that comes out more than 12 dB louder than what went in.

### The selector

Each insert has its presets on its ear, the strip at the left, in the rack view and the full view alike
(`MixerView::drawPresetSelector`):

- **The window** has the preset's name: with a `*` once a value has been changed, DEFAULT for the cell's defaults,
  YOUR OWN for values that come from no preset. A tap opens the effect list at the presets, where SAVE is.
- **`<` and `>`** put the one before or after it in, round over DEFAULT.
- **In the full view** the rest of the ear is the list of them.

A session keeps the values, not the name. After loading one, the name is found again by the values.

SAVE THIS SLOT'S SETTINGS AS A PRESET (when the slot has the effect) names the slot's values
that are not their defaults on the keys, and keeps them in `insert-presets.conf` beside the
preferences, under an `effect <program>` line; they are listed after the cell's, A to Z, with a
* and a DEL button. A preset for a running cell sets its values at once; for one that is to start,
they wait in `Parameters::stash` until it registers them (the slot's earlier waiting values are
dropped first, `Parameters::unstash`).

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
| `combo` | a combo box: the option's name and an arrow; a tap drops every option down under it (above, near the screen's foot), a tap picks one (ABI 9) | an option with a few choices |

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
| `onRack(w, h)` | each frame while the slot shows the effect's rack strip |

and calls:

| Call | Does |
|---|---|
| `param.get(id)`, `param.set(id, v)`, `param.text(id)` | a value (real: in its range; option: its index), set it as a knob would, the cell's text |
| `param.at(id)` | where a value stands: as set, or for one that follows the cell's program and is let go (its minimum), what the program has |
| `param.list()`, `param.info(id)` | the ids; {label, group, kind, widget, min, max, default, follows, options, and controller: the control change that turns it, in a cell that says `midiKnobs`} |
| `meter.get(id)` | the latest reading |
| `trace.get(n, t)` | (ABI 18) waveform `n` (1 to 6, 4 before ABI 22) of the cell's, up to 512 numbers it writes with `io.traces[n - 1].write(points, count)`; nil before the first. Each call moves the trace's `asked` (ABI 22): a cell to which a picture is work makes it only while that moves. `t`, optional, is the table it gave last time, filled again and returned |
| `ui.show(id, on)`, `ui.dim(id, on)`, `ui.label(id, text)` | a control (by parameter id), panel (by title) or element (by id) hidden, greyed, renamed |
| `ui.get(var)`, `ui.set(var, v)`, `ui.page(name or n)` | the panel's vars, its page |
| `core.get(id)`, `core.set(id, v)` | any parameter of the core read; only the slot's own (`<slot>.*`: its cell values) set |
| `core.choices(id)` | what a parameter of the core's can be now, for a list to pick from: {{value, name}, ...}; the strips there are, the MIDI destinations |
| `core.tempo()`, `core.slot()`, `core.log(text)` | the BPM, "track.2.fx1", a line in the journal |
| `core.play(note, velocity)` | a drum machine's cell, or a POLY synth's, plays that note at once (a pad tapped); on any other cell nothing |
| `core.keys({note, ...}, velocity)` | for a keyboard, every frame: the notes held now. New ones are played, those left out end, and all end when the panel is not drawn any more |
| `core.under()` | whether the page shows a keyboard or a sequencer of its own under the panel (the POLY page): a panel with keys at its foot leaves them out, and is scaled to the rest |
| `core.beat()`, `core.running()` | the transport's beat (quarter notes) and whether it plays, for animating in time |
| `mine.list()`, `mine.version()` | the user's presets of this program, {name, values = {id = v}}, A to Z; a number that changes when they do |
| `mine.save(name, {id = v})`, `mine.remove(name)` | keep one, over one of that name (false: it could not be); delete one. Kept in `insert-presets.conf` for any cell, insert or synth; the kit's `typing` (neon.lua) is the keys for the name |
| `draw.rect(x, y, w, h, o)`, `draw.line(x1, y1, x2, y2, o)`, `draw.circle(x, y, r, o)` | shapes; `o` = {colour, fill, thick, round, glow}. `glow` (not a circle's): soft light round it, that many pixels out |
| `draw.path({x1, y1, x2, y2, ...}, o)` | a line through all the points, one thing of the list; `o` = {colour, thick, glow, x, y, scale, base, shade}: `x`, `y` and `scale` move and size a list that never changes, which is much quicker than a new one a frame; with `base`, a height, what lies between it and the line is filled with `shade` |
| `draw.text(text, x, y, o)` | `o` = {w, h, size, colour, align = "left" / "center" / "right"} |
| `draw.pixels(rows, x, y, size, o)` | a bitmap, each of its pixels `size` wide: rows with a newline between, a space an empty pixel, anything else a lit one; `o` = {colour, glow}. One thing of the list, however big |
| `draw.widget(id, x, y, w, h, o)` | a parameter's control there, `o` = {widget, label, dark}; it works as on any panel. `dark`: light print and a black knob, for a panel that is dark in either theme |
| `draw.knob(id, x, y, r, o)` | a parameter's bare knob, centred there, without label or value: for a face that prints its own; `o` = {band, colour, cap}: the scale band round it, the pointer, the cap |
| `draw.meter(id, x, y, w, h, o)` | a meter, `o` = {label, dark} (no label given: its id; "" for none) |
| `draw.button(label, x, y, w, h, o)` | a button, `o` = {lit}; returns true on the frame it is tapped |
| `draw.keep(key, fn)` | what `fn` draws, without calling it again while the key and the canvas's size are the same: for what stands still, with everything it depends on in the key. It saves the Lua's time, which was half of a rack strip's cost on the brain (400 keys a panel, then all are forgotten) |
| `draw.image(folder, file, x, y, dot)` | a PNG out of one of the panel's folders, each dot `dot` large; in `draw.keep`, as every run of dots is a rectangle |
| `folder.stamp(f)`, `folder.table(f)`, `folder.text(f, file)` | for a panel in parts that the user writes (the 99€ rack's [modules](cells/modular-folder.md)): a number that changes with folder `f`'s panel.lua, the table the cell has written about it, a file of it |
| `folder.run(f, file, globals)`, `folder.guard(fn, ...)` | run a script of the folder, seeing only `globals`; call a function of it, 300,000 steps at most. Both give its value, or nil and what is wrong |
| `draw.pointer()` | x, y, down, pressed over the canvas, or nil; a drag that began on it is followed wherever it goes. While the first finger is elsewhere (on the keys below, say), the next one that went down on the canvas is told of here until it lifts |
| `draw.fingers()` | {x1, y1, x2, y2, ...}: where every other finger is that went down on the canvas and holds. The kit's `keyboard` (neon.lua) plays with all of them |
| `draw.typed()` | the letters typed on a computer's keyboard since the last frame, `"\b"` for backspace, `"\n"` for ENTER, `"\27"` for ESC. Ask for it only while a text field of the panel is open: the keys are notes and play/stop otherwise. The kit's `typing` does |
| `draw.touches()` | {id, x, y, pressed, ...}: every finger that holds, `draw.pointer`'s first; `id` stays a finger's own until it lifts, `pressed` is true on its first frame. The kit's `tap`, `held`, `pad` and `keyboard` go by it, so a panel made with them can be played with several fingers at once; one that reads only `draw.pointer` has one. A panel with drags of its own gives each a `grab` and asks `held(id)` (OPENFILTER's curve), or sets `hands.one = true`: one finger for all but the keys (the 99€ rack) |

Colours are "#rrggbb", "#rrggbbaa", the theme's "ink", "dim", "accent", "panel", "well" (a
meter's empty track: use it, not a fixed grey or white, so a canvas reads on any theme), or "red",
"green", "amber", "blue". Drawing goes into a list (at most 16384 things a canvas a frame) that
the core draws with its own widgets, so the Lua never touches ImGui. Its changes to values go
through the parameters like any knob's, so they are learnt, saved and automated alike; a
parameter's `onParam` comes at the next frame, never inside the call that changed it.

A panel can be Lua only, its taps and drags read with `draw.pointer`: every insert effect's is.
An example with both a JSON and a Lua is the panel STARDUST had until 2026-12-23, kept for the tests
([stardust.json](../../brain/test/panels/stardust.json), [stardust.lua](../../brain/test/panels/stardust.lua)):
its JSON lays out the sections, its Lua greys a compressor's controls and draws the gain reduction.

### The rack strips

An effect whose Lua has `onRack` shows two ways in its slot: a strip like the front of a 3U rack unit, the
same size for every effect, so that three fit the page, and a full view with all its values (`onDraw`). FULL
and RACK at the foot of the slot's left part change between them; a slot starts on its strip, and moving an
insert UP or DOWN takes its view along. The look is ART's effects of the nineties (SGX 2000, DR-X) - black
brushed metal, torn camouflage, slanted names cut in stripes, lit displays - with GLITCH's tears. It is
black in both themes. Every insert effect has both. GLITCH's, RESONATOR's, TUNER's, 3630's, METASONIX's, 2K2M's
and QUADRAVERB's full views are their own drawings; the others' are laid out with the kit.

To give an effect one, build it with `twonk_cell(... RACK LUA panel.lua)` and draw with
[rack.lua](../../brain/src/CELLS/runtime/rack.lua):

| Function | Does |
|---|---|
| `front(w, h, colour, style, inside, a, b)` | a strip, 1734 by 250 units: the plate (`style`: "pins", "foot", "slash" or "none"), what `inside` draws, the levels of meters `a` and `b` ("in", "out"; `b` false: none) |
| `full(w, h, view)` | a full view, 1734 by 762, from a table: name, colours, a picture, and the values in rows of groups |
| `logo`, `camo`, `tag`, `pill`, `bracket` | the name, the camouflage, a caption, a caption in a pill, a group's heading |
| `lcd`, `segments`, `stairs`, `levels`, `frameOf` | a display of dotted characters, one of seven segments, lamps in steps, the level meters, a dark screen for a curve |
| `columns(x, w, each, at, colour, foot)` | a curve too dense for a line, a pixel column at a time |
| `kn`, `row`, `keys`, `flip`, `picks` | a knob, several, a choice as buttons, one button, a choice between two arrows |

`test_cellui` draws both views of each of them at several sizes, taps and drags all over them, and checks
that every value is in the full view. `TWONK_FULL=track.0.fx1` opens a slot on its full view, for a
screenshot. On the brain three strips
take about 10 ms a frame to draw; rack.lua draws all that stands still through `draw.keep`.

### Other ways, not built

- **Draw lists over shared memory**: the cell runs a headless ImGui and writes vertices into a
  second memfd; touches go back in a ring.
- **dmabuf**: the cell renders with GLES offscreen and exports a dmabuf the core imports as a
  texture, zero copy - anything goes, at the cost of a GPU context per cell.
