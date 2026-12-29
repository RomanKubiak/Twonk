/// @file main.cpp
/// @brief endless: a sustainer for notes that are to stay, as a cell (Endless.hpp): a guitar pedal's compressor, and
///        behind it a sine for each partial of the note, which takes over as the string dies away.
///
/// HOLD keeps what sounds now and takes nothing new, to play over; CLEAR lets everything go. Control changes on the
/// effect's MIDI line turn value i with controller 20 + i (cell::midiKnobs), HOLD with 26.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

#include "runtime/Cell.hpp"
#include "Endless.hpp"

namespace {

enum MeterId { mIn, mOut, mLift, mHeld, meterCount };

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "endless");
    d.instances = 1;
    cell::setCategory(d, "compressor");
    cell::setAudio(d, 2, 2, 1, 1);
    cell::setMidi(d, cell::midiKnobs, 0);
    cell::addParam(d, "sustain", "SUSTAIN", "PEDAL", 0, 1, 0.45f);
    cell::addParam(d, "attack", "ATTACK", "PEDAL", 0, 1, 0.5f);
    cell::addParam(d, "length", "LENGTH", "RING", 0, 1, 0.65f);
    cell::addParam(d, "ring", "RING", "RING", 0, 1, 1.0f);
    cell::addParam(d, "bloom", "BLOOM", "RING", 0, 1, 0.2f);
    cell::addOption(d, "notes", "NEW NOTES", "RING", {"SWAP", "STACK"}, 0, cell::toggle);
    cell::addOption(d, "hold", "HOLD", "RING", {}, 0, cell::toggle);
    cell::addOption(d, "clear", "CLEAR", "RING", {}, 0, cell::button);
    cell::addParam(d, "sense", "SENSE", "RING", 0, 1, 0.5f);
    cell::addParam(d, "damp", "DAMP", "RING", 0, 1, 0.25f);
    cell::addParam(d, "down", "OCT DOWN", "GHOSTS", 0, 1, 0.0f);
    cell::addParam(d, "up", "OCT UP", "GHOSTS", 0, 1, 0.0f);
    cell::addParam(d, "drift", "DRIFT", "GHOSTS", 0, 1, 0.15f);
    cell::addParam(d, "width", "WIDTH", "GHOSTS", 0, 1, 0.4f);
    cell::addParam(d, "heat", "HEAT", "PEDAL", 0, 1, 0.0f);
    cell::addParam(d, "tone", "TONE", "PEDAL", -1, 1, 0.0f);
    cell::addParam(d, "gate", "GATE", "PEDAL", 0, 1, 0.4f);
    cell::addParam(d, "level", "LEVEL", "OUT", -1, 1, 0.0f);
    cell::addParam(d, "mix", "MIX", "OUT", 0, 1, 1.0f);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
    cell::addMeter(d, "lift", cell::level);
    cell::addMeter(d, "held", cell::level);
}

class Unit final : public cell::Processor {
public:
    Unit()
    {
        const auto d = std::make_unique<cell::Descriptor>();
        describe(*d);
        for (int i = 0; i < endless::valueCount; ++i) v[i] = d->params[i].def;
    }
    void prepare(float sampleRate) override
    {
        rate = sampleRate > 0.0f ? sampleRate : 48000.0f;
        engine.prepare(static_cast<double>(rate));
    }
    void reset() override { engine.reset(); }
    void setParams(const float* values, int count) override { std::copy_n(values, std::min<int>(count, endless::valueCount), v); }

    void process(const cell::Io& io) override
    {
        const float* const in[2] = {io.in[0], io.in[1]};
        float* const out[2] = {io.out[0], io.out[1]};
        engine.process(in, out, io.frames, v);
        float i = 0.0f, o = 0.0f;
        engine.peaks(i, o);
        inLevel = std::max(inLevel, i), outLevel = std::max(outLevel, o), cIn = std::max(cIn, i), cOut = std::max(cOut, o);

        // the picture, 25 times a second: the partials (pitch, held, still on the string), and the last seconds' levels
        since += io.frames;
        if (io.traces && static_cast<float>(since) >= rate / 25.0f) {
            since = 0, held = 0.0f;
            float told[1 + 3 * endless::voices];
            int n = 0;
            for (const endless::Partial& p : engine.partials())
                if (p.on && p.seen >= 3) {
                    told[1 + 3 * n] = static_cast<float>(p.hz), told[2 + 3 * n] = p.leaving ? 0.0f : static_cast<float>(p.held), told[3 + 3 * n] = static_cast<float>(p.live);
                    if (!p.leaving) held += static_cast<float>(p.held);
                    ++n;
                }
            told[0] = static_cast<float>(n);
            io.traces[0].write(told, 1 + 3 * n);
            was[at] = cIn, was[columns + at] = cOut, cIn = cOut = 0.0f, at = (at + 1) % columns;
            float line[2 * columns];
            for (int c = 0; c < 2; ++c)
                for (int k = 0; k < columns; ++k) line[c * columns + k] = was[c * columns + (at + k) % columns];
            io.traces[1].write(line, 2 * columns);
        }
    }
    void readMeters(float* m, int count) override
    {
        if (count < meterCount) return;
        m[mIn] = inLevel, m[mOut] = outLevel, m[mLift] = static_cast<float>(engine.lift()), m[mHeld] = held;
        inLevel = outLevel = 0.0f;
    }
    int wordsWith(int i) const override { return i; }
    void paramText(int index, float value, char* out, std::size_t size) const override
    {
        const double x = static_cast<double>(value);
        const auto time = [&](double t) { t < 1.0 ? std::snprintf(out, size, "%.0f ms", t * 1000.0) : std::snprintf(out, size, t < 10.0 ? "%.1f s" : "%.0f s", t); };
        switch (index) {
        case endless::vSustain: std::snprintf(out, size, "+%.0f dB", endless::sustainDb(x)); return;
        case endless::vAttack: time(endless::attackSeconds(x)); return;
        case endless::vLength: endless::forever(x) ? static_cast<void>(std::snprintf(out, size, "ENDLESS")) : time(endless::lengthSeconds(x)); return;
        case endless::vBloom: time(endless::bloomSeconds(x)); return;
        case endless::vSense: std::snprintf(out, size, "%.0f dB", endless::senseDb(x)); return;
        case endless::vGate: value <= 0.005f ? static_cast<void>(std::snprintf(out, size, "OFF")) : static_cast<void>(std::snprintf(out, size, "%.0f dB", endless::gateDb(x))); return;
        case endless::vTone: std::snprintf(out, size, "%+.0f", x * 100.0); return;
        case endless::vLevel: std::snprintf(out, size, "%+.1f dB", endless::levelDb(x)); return;
        case endless::vRing:
        case endless::vDamp:
        case endless::vDown:
        case endless::vUp:
        case endless::vDrift:
        case endless::vWidth:
        case endless::vHeat:
        case endless::vMix: std::snprintf(out, size, "%.0f %%", x * 100.0); return;
        default: return;
        }
    }

private:
    static constexpr int columns = 200;
    endless::Engine engine;
    float v[endless::valueCount] = {};
    float rate = 48000.0f, inLevel = 0, outLevel = 0, held = 0, cIn = 0, cOut = 0, was[2 * columns] = {};
    int at = 0;
    unsigned since = 0;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
