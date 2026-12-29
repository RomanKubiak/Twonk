#pragma once

#include "Cell.hpp"
#include "cell/Drum.hpp"
#include "cell/Instrument.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>

/// @file src/CELLS/runtime/Drum.hpp
/// @brief A drum model (ATTACK, BLAST, GEONKICK, WEIRDDRUMS) as a cell: one voice of a DRUMSYNTH
///        track, its sound in the panel block, its hits from the MIDI ring (cell/Drum.hpp).
///
/// Not @ref InstrumentProcessor, for one reason: timing. That one renders a whole block and plays
/// every note at its start, which is right for a keyboard synth and wrong for drums - the core has
/// always struck a drum on its exact frame, and rounding a hit to the block would put up to a
/// block's worth of jitter (2.7 ms at 128 frames) on every one. So the block is cut at each hit's
/// frame, and at the frame its gate runs out, and each piece rendered up to it.
///
/// A drum model @p S has:
///   - @c controlCount, and @c set(c, value) for each, every block (the core's values: options as
///     their index, curved ones in Hz, seconds or semitones, the rest as they are);
///   - @c prepare(rate); @c block(tempo, hits) once a block, before anything of it sounds, @c hits
///     whether one is struck in it;
///   - @c hit(const cell::DrumHit&), and @c release() when that hit's gate has run out - unless it
///     says @c gateWithHit, as ATTACK and BLAST do: they take the gate with the hit, and their block
///     is then cut at the hits alone, as the core cut it (where a model's own control rate lines up
///     with its calls, another cut would move it);
///   - @c silence(), everything stopped at once;
///   - @c render(left, right, frames), which writes its piece and says whether it made any sound
///     (a piece that did not is cleared here).

namespace cell {

/// @brief One voice of drum model @p S as the runtime's Processor; what @p S must have is above.
template <class S> class DrumProcessor : public Processor {
public:
    void prepare(float sampleRate) override
    {
        rate = std::max(1.0f, sampleRate);
        synth.prepare(static_cast<unsigned int>(std::lround(sampleRate)));
    }
    void reset() override
    {
        synth.silence();
        releaseIn = -1;
    }
    void setParams(const float*, int) override {}

    /// @brief Renders the block piece by piece, each hit struck on its frame.
    void process(const Io& io) override
    {
        static_assert(static_cast<int>(S::controlCount) <= static_cast<int>(ctlOn), "the model's controls end before the common ones");
        for (int c = 0; c < S::controlCount; ++c) synth.set(c, io.controls[c].load(std::memory_order_relaxed));
        bool hits = false;
        for (unsigned int i = 0; i < io.midiCount && !hits; ++i) hits = (io.midi[i].bytes[0] & 0xF0) == 0x90 && io.midi[i].bytes[2] > 0;
        synth.block(io.transport.tempo > 0.0 ? io.transport.tempo : io.transport.beatsPerFrame * 60.0 * rate, hits);

        unsigned int at = 0;
        bool sounding = false;
        const auto piece = [&](unsigned int to) {
            if (synth.render(io.out[0] + at, io.out[1] + at, to - at)) {
                sounding = true;
            } else {
                std::fill(io.out[0] + at, io.out[0] + to, 0.0f);
                std::fill(io.out[1] + at, io.out[1] + to, 0.0f);
            }
        };
        // up to @p to, releasing on the way when a gate runs out there
        const auto renderTo = [&](unsigned int to) {
            while (at < to) {
                unsigned int end = to;
                if (releaseIn >= 0 && static_cast<std::int64_t>(to - at) > releaseIn) end = at + static_cast<unsigned int>(releaseIn);
                if (end > at) piece(end);
                if (releaseIn >= 0) {
                    releaseIn -= static_cast<std::int64_t>(end - at);
                    if (releaseIn <= 0) {
                        synth.release();
                        releaseIn = -1;
                    }
                }
                at = end;
            }
        };

        // the events come in frame order
        for (unsigned int i = 0; i < io.midiCount; ++i) {
            const MidiEvent& e = io.midi[i];
            renderTo(std::min(e.frame, io.frames));
            DrumHit hit;
            if (reader.take(e, hit)) {
                synth.hit(hit);
                releaseIn = S::gateWithHit ? -1 : static_cast<std::int64_t>(hit.gate);
                if (releaseIn == 0) {
                    synth.release();
                    releaseIn = -1;
                }
                gate = true;
            } else if ((e.bytes[0] & 0xF0) == 0x80 || ((e.bytes[0] & 0xF0) == 0x90 && e.bytes[2] == 0)) {
                synth.release();   // a plain MIDI note's end
                releaseIn = -1;
            } else if ((e.bytes[0] & 0xF0) == 0xB0 && (e.bytes[1] == 120 || e.bytes[1] == 123)) {
                synth.silence();
                releaseIn = -1;
            }
        }
        renderTo(io.frames);
        if (!sounding) gate = false;

        io.states[stSounding].store(sounding ? 1.0f : 0.0f, std::memory_order_relaxed);
        io.states[stGate].store(gate && (S::gateWithHit || releaseIn >= 0) ? 1.0f : 0.0f, std::memory_order_relaxed);
    }

protected:
    S synth;   ///< The model.

private:
    DrumHitReader reader;
    float rate = 48000.0f;
    std::int64_t releaseIn = -1;   ///< frames until the last hit's gate runs out, -1: none pending
    bool gate = false;
};

/// @brief The description of drum model @p S called @p name: no values of its own (the panel block
///        carries them), stereo out, notes in.
template <class S> void describeDrum(Descriptor& d, const char* name)
{
    std::snprintf(d.name, sizeof d.name, "%s", name);
    d.instances = 1;
    setCategory(d, "drum");
    setAudio(d, 0, 2, 0, 1);
    setMidi(d, midiNote | midiControl, 0);
    d.controls = static_cast<std::uint32_t>(S::controlCount);
}

/// @brief A cell's whole main.cpp for drum model @p S.
#define TWONK_DRUM_CELL(S, name)                                                                     \
    namespace {                                                                                      \
    class Drum final : public cell::DrumProcessor<S> {};                                             \
    void describe(cell::Descriptor& d) { cell::describeDrum<S>(d, name); }                           \
    std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Drum>(); }                  \
    }                                                                                                \
    int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }

}  // namespace cell
