#pragma once

/// @file BoardPlayer.hpp
/// @brief A drum machine's sound board that makes a frame of samples at a rate of its own, as a cell's sound:
///        hits on their sample, the board's steps through its resampler, and rest while nothing sounds.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "Cell.hpp"
#include "Hit.hpp"

namespace board {

/// @brief @p Unit is the board, @p Resampler brings its steps to the core's rate: down only, unless it has a pull()
///        that gives the frames due without another step. A Unit has:
///   outputs, steps              its outputs, and how many steps of them a frame has
///   rate()                      steps a second
///   hit(note, velocity, shape)  a hit, @return whether the note is one of its
///   frame(float[steps][outputs]) the next frame
///   busy(), settled(), rest()   a voice plays; its circuits have come to rest; put them there
template <class Unit, class Resampler>
class Player {
public:
    Unit unit;   ///< The board; the cell sets its knobs here.

    /// @brief For the core's rate @p sampleRate, in Hz. Clears the state.
    void prepare(double sampleRate)
    {
        host = sampleRate > 0.0 ? sampleRate : 48000.0;
        resampler.prepare(unit.rate(), host, Unit::outputs);
        want.fill(true);
        reset();
    }
    /// @brief Silence at once and at rest until the next hit; the gain jumps to where it was going.
    void reset()
    {
        unit.rest();
        resampler.reset();
        read = Unit::steps;
        asleep = true;
        quiet = 0;
        gain = wanted;
    }
    /// @brief The gain over it all: gone to over a block.
    void setGain(float to) { wanted = to; }

    /// @brief @p out: the channel of each output. @p onHit(note, velocity) is told every hit it plays.
    template <class OnHit>
    void process(const cell::Io& io, OnHit onHit)
    {
        const int n = static_cast<int>(io.frames);
        const float slope = (wanted - gain) / static_cast<float>(std::max(n, 1));
        unsigned int next = 0;
        for (int i = 0; i < n; ++i) {
            for (; next < io.midiCount && static_cast<int>(io.midi[next].frame) <= i; ++next) take(io.midi[next], onHit);
            gain += slope;
            if (asleep) {
                for (int o = 0; o < Unit::outputs; ++o) io.out[o][i] = 0.0f;
                continue;
            }
            bool due = false;
            if constexpr (requires { resampler.pull(frame.data(), want.data()); }) due = resampler.pull(frame.data(), want.data());
            while (!due) {
                if (read >= Unit::steps) {
                    unit.frame(made);
                    read = 0;
                }
                due = resampler.push(made[read++], frame.data(), want.data());
            }
            for (int o = 0; o < Unit::outputs; ++o) io.out[o][i] = frame[static_cast<std::size_t>(o)] * gain;
        }
        for (; next < io.midiCount; ++next) take(io.midi[next], onHit);
        gain = wanted;
        // at rest for a tenth of a second: silent to the bit, and next to nothing to do
        quiet = asleep || unit.busy() ? 0 : quiet + n;
        if (!asleep && quiet > static_cast<int>(host / 10.0) && unit.settled()) {
            asleep = true;
            unit.rest();
            resampler.reset();
            read = Unit::steps;
        }
    }

private:
    template <class OnHit>
    void take(const cell::MidiEvent& e, OnHit& onHit)
    {
        hit::Shape shape;
        if (!reader.take(e, shape) || !unit.hit(e.bytes[1], e.bytes[2], shape)) return;
        asleep = false;
        quiet = 0;
        onHit(e.bytes[1], e.bytes[2]);
    }

    Resampler resampler;
    hit::Reader reader;
    double host = 48000.0;
    float made[Unit::steps][Unit::outputs] = {};
    std::array<float, Unit::outputs> frame{};
    std::array<bool, Unit::outputs> want{};
    int read = Unit::steps;   ///< Steps of @ref made taken.
    bool asleep = true;
    int quiet = 0;
    float gain = 1.0f, wanted = 1.0f;
};

}  // namespace board
