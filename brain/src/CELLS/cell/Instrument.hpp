#pragma once

#include "cell/Abi.hpp"

/// @file cell/Instrument.hpp
/// @brief Where an instrument cell's controls and states sit in the panel block (cell::Panel), the core's side
///        (SynthCell) and the cell's (src/CELLS/runtime/Instrument.hpp) both go by this.

namespace cell {

/// @brief The controls every instrument has, after the synth's own (which are 0 .. its
///        controlCount - 1, in its own order).
enum InstrumentControl : int {
    ctlOn = 192,      ///< POWER: 0 or 1; off, it plays its release out
    ctlBend,          ///< the pitch wheel, -1 .. 1
    ctlResets,        ///< the sequencer's RESET: how many times it was pressed
    ctlAdvances,      ///< ... its STEP
    ctlJumps,         ///< ... its JUMP switches
    ctlJumpTo,        ///< the step the last JUMP went to
    ctlMemorySets,    ///< how many times the core replaced the memory (a session loaded)
    ctlLength1,       ///< the Pro-One's memory: SEQ 1's length, SEQ 2's, the notes
    ctlLength2,
    ctlMemory,
    ctlMonitor = ctlMemory + 40,   ///< the step sequencer is being recorded: a key held plays the voice
    ctlCount
};
static_assert(ctlCount <= maxControls, "the instruments' controls fit the panel block");

/// @brief What an instrument says back after each block.
enum InstrumentState : int {
    stSounding,       ///< it made sound (or may: it is on)
    stGate, stNote, stStep, stLfo,
    stSeqStep, stSeqHalted,
    stMemoryVersion,  ///< bumped for each note recorded; then the memory, as ctlLength1 on
    stLength1, stLength2, stMemory,
    stCount = stMemory + 40
};
static_assert(stCount <= maxStates, "the instruments' states fit the panel block");

}  // namespace cell
