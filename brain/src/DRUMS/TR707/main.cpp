/// @file main.cpp
/// @brief tr707: the Roland TR-707's sound board, as a cell. lemus's model of it (upstream/, AGPL-3.0) plays
///        Roland's own samples (rom/, not in the repository) through the unit's converter, envelopes and
///        output stages: ten channels, each on an output of its own, after its LEVEL fader.
///
/// The unit's processor is left out, for the steps are Twonk's: a note triggers the board directly, on the
/// unit's own note map, on its very sample. The board has one accent voltage for whatever is triggered
/// together, so notes of different velocities on the same instant go one after another, the loudest first,
/// a trigger pulse (1.4 ms) apart - as they would one by one out of the unit's processor.
///
/// A step's own settings (Hit.hpp) count for its hit: PITCH is the clock of that voice's address counter,
/// DECAY and the filter go over its output. The unit has neither; without them it plays as it always did.
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

#include "runtime/Cell.hpp"
#include "Describe.hpp"
#include "runtime/Hit.hpp"
#include "tr707/core/machine.h"

extern "C" const unsigned char tr707_voices[], tr707_crash[], tr707_ride[], tr707_end[];

namespace {

using namespace tr;

static_assert(channels == tr707::kChannelCount && channels <= cell::maxChannelsOut, "every channel has an output");

constexpr double pulseSeconds = 1.4e-3;   ///< The board holds a trigger for 1.3 ms.
constexpr float outputGain = 1.6f;        ///< The bass drum at velocity 100 peaks at -6 dBFS.

class Tr707 final : public cell::Processor {
public:
    Tr707() : unit({}, {tr707_voices, tr707_crash}, {tr707_crash, tr707_ride}, {tr707_ride, tr707_end}) { level.fill(0.75f); }
    void prepare(float sampleRate) override
    {
        rate = sampleRate > 0.0f ? sampleRate : 48000.0;
        unit.prepare(rate);
        reset();
    }
    void reset() override
    {
        unit.powerOn();
        waiting = 0;
        hold = 0;
        gain = wanted;
    }
    void setParams(const float* values, int count) override
    {
        if (count < paramCount) return;
        for (int c = 0; c < channels; ++c) {
            float& now = level[static_cast<std::size_t>(c)];
            const float to = std::clamp(values[pLevel + c], 0.0f, 1.0f);
            if (std::isfinite(to) && to != now) unit.voices().setLevel(c, static_cast<double>(now = to));
        }
        if (std::isfinite(values[pTrim])) wanted = outputGain * std::pow(10.0f, std::clamp(values[pTrim], -24.0f, 12.0f) / 20.0f);
    }
    void process(const cell::Io& io) override
    {
        const int n = static_cast<int>(io.frames);
        unsigned int next = 0;
        for (int at = 0; at < n;) {
            for (; next < io.midiCount && static_cast<int>(io.midi[next].frame) <= at; ++next) take(io.midi[next]);
            if (hold == 0) fire(io, at);
            int to = n;
            if (next < io.midiCount) to = std::min(to, static_cast<int>(io.midi[next].frame));
            if (hold > 0) to = std::min(to, at + hold);
            float* out[tr707::kOutputs] = {};
            for (int c = 0; c < channels; ++c) out[2 + c] = io.out[c] + at;
            unit.render(out, to - at);
            if (hold > 0) hold -= to - at;
            at = to;
        }
        for (; next < io.midiCount; ++next) take(io.midi[next]);
        const float step = (wanted - gain) / static_cast<float>(std::max(n, 1));
        for (int c = 0; c < channels; ++c) {
            float g = gain, peak = 0.0f;
            if (hit::Voice& v = shapes[static_cast<std::size_t>(c)]; v.active())
                for (int i = shapedTo[static_cast<std::size_t>(c)]; i < n; ++i) io.out[c][i] = v.process(io.out[c][i]);
            shapedTo[static_cast<std::size_t>(c)] = 0;
            for (int i = 0; i < n; ++i) {
                g += step;
                io.out[c][i] *= g;
                peak = std::max(peak, std::fabs(io.out[c][i]));
            }
            float& m = meters[static_cast<std::size_t>(c)];
            m = std::max(m, peak);
        }
        gain = wanted;
    }
    void readMeters(float* values, int count) override
    {
        for (int c = 0; c < channels && c < count; ++c) values[c] = meters[static_cast<std::size_t>(c)];
        meters.fill(0.0f);
    }
    void paramText(int index, float value, char* to, std::size_t size) const override
    {
        if (index == pTrim) std::snprintf(to, size, "%+.1f dB", static_cast<double>(value));
        else std::snprintf(to, size, "%.0f", static_cast<double>(value * 10.0f));
    }

private:
    struct Note {
        std::uint8_t note, velocity;
        hit::Shape shape;
    };
    void take(const cell::MidiEvent& e)
    {
        hit::Shape shape;
        if (reader.take(e, shape) && waiting < notes.size()) notes[waiting++] = {e.bytes[1], e.bytes[2], shape};
    }
    /// @brief The loudest of what waits, and all that is as loud: one pulse.
    void fire(const cell::Io& io, int at)
    {
        if (waiting == 0) return;
        int accent = 0;
        for (std::size_t i = 0; i < waiting; ++i) accent = std::max(accent, notes[i].velocity >> 1);
        std::size_t kept = 0;
        for (std::size_t i = 0; i < waiting; ++i) {
            const Note k = notes[i];
            if (k.velocity >> 1 != accent) {
                notes[kept++] = k;
                continue;
            }
            if (const int voice = tr707::Machine::triggerOf(k.note); voice >= 0) {
                unit.board().setCounterRate(voice, k.shape.pitch == 0.0f ? 1.0 : std::exp2(static_cast<double>(k.shape.pitch) / 12.0));
                begin(channelOf[static_cast<std::size_t>(voice)], k.shape, io, at);
            }
            for (const std::uint8_t b : {std::uint8_t{0x90}, k.note, k.velocity}) unit.midiIn(b);
        }
        waiting = kept;
        hold = static_cast<int>(std::ceil(pulseSeconds * rate));
    }

    /// @brief Channel @p c's new hit at frame @p at: what sounded before it is shaped up to there first.
    void begin(int c, const hit::Shape& shape, const cell::Io& io, int at)
    {
        hit::Voice& v = shapes[static_cast<std::size_t>(c)];
        int& from = shapedTo[static_cast<std::size_t>(c)];
        if (v.active())
            for (int i = from; i < at; ++i) io.out[c][i] = v.process(io.out[c][i]);
        from = at;
        v.start(shape, static_cast<float>(rate));
    }

    /// @brief The channel of each trigger line: they are wired in another order than the faders.
    static constexpr std::array<int, channels> channelOf{0, 1, 2, 3, 4, 7, 5, 6, 8, 9};
    tr707::Machine unit;
    hit::Reader reader;
    std::array<hit::Voice, channels> shapes{};
    std::array<int, channels> shapedTo{};   ///< Up to where this block's output is shaped.
    double rate = 48000.0;
    std::array<float, channels> level{}, meters{};
    std::array<Note, 32> notes{};
    std::size_t waiting = 0;
    int hold = 0;   ///< Frames until the next notes may go.
    float gain = outputGain, wanted = outputGain;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Tr707>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
