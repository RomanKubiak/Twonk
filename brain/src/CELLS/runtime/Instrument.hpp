#pragma once

#include "Cell.hpp"
#include "cell/Instrument.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

/// @file src/CELLS/runtime/Instrument.hpp
/// @brief A synth (ProOne, Wasp, Pif, Laika, Lama, Vcs3, Mangler, Avr) as a cell: its controls from the panel block, its
///        notes from the MIDI ring, what its screen shows back into the panel block.

namespace cell {

/// @brief Runs a synth @p S. What only some synths have (a bend, an LFO light, a memory) goes
///        through the hooks, which the synth's own main.cpp overrides.
template <class S> class InstrumentProcessor : public Processor {
public:
    void prepare(float sampleRate) override { synth.prepare(static_cast<unsigned int>(std::lround(sampleRate))); }
    void reset() override { synth.allNotesOff(); }
    void setParams(const float*, int) override {}

    /// @brief One block: the controls, the buttons and the notes in, the sound and the states out. Notes start with the block.
    void process(const Io& io) override
    {
        static_assert(static_cast<int>(S::controlCount) <= static_cast<int>(ctlOn), "the synth's controls end before the common ones");
        const auto control = [&io](int i) { return io.controls[i].load(std::memory_order_relaxed); };
        const auto state = [&io](int i, float v) { io.states[i].store(v, std::memory_order_relaxed); };
        for (int c = 0; c < S::controlCount; ++c) synth.set(c, control(c));
        synth.on.store(control(ctlOn) >= 0.5f, std::memory_order_relaxed);
        synth.sqMonitor(control(ctlMonitor) >= 0.5f);
        fromCore(io, first);
        // the buttons: counted, so none is lost between blocks; what was pressed before this cell
        // started is not pressed again
        const float r = control(ctlResets), a = control(ctlAdvances), j = control(ctlJumps);
        if (!first) {
            if (r != resets) synth.sqReset();
            for (int n = std::clamp(static_cast<int>(a - advances), 0, 16); n > 0; --n) synth.sqAdvance();
            if (j != jumps) synth.sqJump(static_cast<int>(control(ctlJumpTo)));
        }
        resets = r, advances = a, jumps = j;
        first = false;

        for (unsigned int i = 0; i < io.midiCount; ++i) {
            const std::uint8_t* m = io.midi[i].bytes;
            if ((m[0] & 0xF0) == 0x90 && m[2] > 0) synth.noteOn(m[1], m[2]);
            else if ((m[0] & 0xE0) == 0x80) synth.noteOff(m[1]);
            else if ((m[0] & 0xF0) == 0xB0 && (m[1] == 120 || m[1] == 123)) synth.allNotesOff();
        }
        synth.setTransport(io.transport.beat, io.transport.beatsPerFrame, (io.transport.flags & transportRunning) != 0);
        const bool sounding = synth.render(io.out[0], io.out[1], io.frames);
        if (!sounding) {
            std::fill_n(io.out[0], io.frames, 0.0f);
            std::fill_n(io.out[1], io.frames, 0.0f);
        }
        state(stSounding, sounding ? 1.0f : 0.0f);
        state(stGate, synth.gateShown() ? 1.0f : 0.0f);
        state(stSeqStep, static_cast<float>(synth.sqStepShown()));
        state(stSeqHalted, synth.sqHaltedShown() ? 1.0f : 0.0f);
        toCore(io);
    }

protected:
    /// @brief Before the notes: the synth's own from the controls (@p start: the first block).
    virtual void fromCore(const Io& /*io*/, bool /*start*/) {}
    /// @brief After the sound: the synth's own states.
    virtual void toCore(const Io& /*io*/) {}
    S synth;   ///< The synth.

private:
    bool first = true;
    float resets = 0.0f, advances = 0.0f, jumps = 0.0f;
};

/// @brief The description of synth @p S called @p name: no values of its own (the panel block
///        carries them), stereo out, notes in.
template <class S> void describeInstrument(Descriptor& d, const char* name)
{
    std::snprintf(d.name, sizeof d.name, "%s", name);
    d.instances = 1;
    setCategory(d, "synth");
    setAudio(d, 0, 2, 0, 1);
    setMidi(d, midiNote | midiControl, 0);
    d.controls = static_cast<std::uint32_t>(S::controlCount);
}

}  // namespace cell
