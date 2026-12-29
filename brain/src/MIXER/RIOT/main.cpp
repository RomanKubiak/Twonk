/// @file main.cpp
/// @brief riot: a drum compressor that bites (Riot.hpp), as a cell. After what Audio Damage's Rough Rider is liked for
///        - one big needle, a squeeze that adds dirt and warmth and pumps - and remade for drums. No code of theirs.
///
/// SIDECHAIN EXTERNAL: it listens to the slot's sidechain (inputs 2-3) instead; silence while no track is named.
/// Control changes on the effect's MIDI line turn value i with controller 20 + i (cell::midiKnobs).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

#include "runtime/Cell.hpp"
#include "Riot.hpp"

namespace {

enum MeterId { mIn, mOut, mGain, meterCount };

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "riot");
    d.instances = 1;
    cell::setCategory(d, "compressor");
    cell::setAudio(d, 4, 2, 2, 1);   // the slot's pair, and the sidechain's
    cell::setMidi(d, cell::midiKnobs, 0);
    cell::addParam(d, "sens", "SENS", "SQUEEZE", 0, 1, 0.45f);
    cell::addParam(d, "ratio", "RATIO", "SQUEEZE", 0, 1, 0.6f);
    cell::addParam(d, "attack", "ATTACK", "SQUEEZE", 0, 1, 0.55f);
    cell::addParam(d, "release", "RELEASE", "SQUEEZE", 0, 1, 0.5f);
    cell::addOption(d, "intime", "RELEASE IS", "SQUEEZE", {"FREE", "SYNC"}, 0, cell::toggle);
    cell::addParam(d, "keylow", "KEY LOW", "SQUEEZE", 0, 1, 0.0f);
    cell::addOption(d, "sidechain", "SIDECHAIN", "SQUEEZE", {"INTERNAL", "EXTERNAL"}, 0, cell::toggle);
    cell::addParam(d, "punch", "PUNCH", "HIT", -1, 1, 0.2f);
    cell::addParam(d, "body", "BODY", "HIT", -1, 1, 0.0f);
    cell::addParam(d, "gate", "GATE", "HIT", 0, 1, 0.0f);
    cell::addParam(d, "bite", "BITE", "DIRT", 0, 1, 0.35f);
    cell::addParam(d, "crush", "CRUSH", "DIRT", 0, 1, 0.0f);
    cell::addParam(d, "weight", "WEIGHT", "TONE", 0, 1, 0.0f);
    cell::addParam(d, "freq", "AT", "TONE", 0, 1, 0.4f);
    cell::addParam(d, "tone", "TONE", "TONE", -1, 1, -0.1f);
    cell::addParam(d, "pump", "PUMP", "PUMP", 0, 1, 0.0f);
    cell::addOption(d, "pumprate", "EVERY", "PUMP", {"1/2", "1/4", "1/8D", "1/8", "1/8T", "1/16"}, 1, cell::combo);
    cell::addOption(d, "auto", "AUTO", "OUT", {}, 1, cell::toggle);
    cell::addParam(d, "makeup", "GAIN", "OUT", -1, 1, 0.0f);
    cell::addOption(d, "clip", "CLIP", "OUT", {}, 1, cell::toggle);
    cell::addParam(d, "mix", "MIX", "OUT", 0, 1, 1.0f);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
    cell::addMeter(d, "reduction", cell::gain);
}

class Unit final : public cell::Processor {
public:
    Unit()
    {
        const auto d = std::make_unique<cell::Descriptor>();
        describe(*d);
        for (int i = 0; i < riot::valueCount; ++i) v[i] = d->params[i].def;
    }
    void prepare(float sampleRate) override
    {
        rate = sampleRate > 0.0f ? sampleRate : 48000.0f;
        engine.prepare(static_cast<double>(rate));
    }
    void reset() override { engine.reset(); }
    void setParams(const float* values, int count) override { std::copy_n(values, std::min<int>(count, riot::valueCount), v); }

    void process(const cell::Io& io) override
    {
        riot::Clock clock;
        clock.beat = io.transport.beat, clock.beatsPerFrame = io.transport.beatsPerFrame, clock.running = (io.transport.flags & cell::transportRunning) != 0;
        const float* const in[2] = {io.in[0], io.in[1]};
        const float* const key[2] = {io.in[2], io.in[3]};
        float* const out[2] = {io.out[0], io.out[1]};
        engine.process(in, v[riot::vSidechain] >= 0.5f ? key : nullptr, out, io.frames, v, clock);
        float i = 0.0f, o = 0.0f, g = 0.0f;
        engine.peaks(i, o, g);
        inLevel = std::max(inLevel, i), outLevel = std::max(outLevel, o), gone = std::max(gone, g);

        // the picture: the last seconds a column at a time, in, out and what was taken away
        cIn = std::max(cIn, i), cOut = std::max(cOut, o), cGone = std::max(cGone, g);
        since += io.frames;
        if (static_cast<float>(since) >= rate / 50.0f) {
            since = 0;
            wave[at] = cIn, wave[columns + at] = cOut, less[at] = cGone;
            cIn = cOut = cGone = 0.0f;
            at = (at + 1) % columns;
            if (io.traces) {
                float told[columns * 2];
                for (int c = 0; c < 2; ++c)
                    for (int k = 0; k < columns; ++k) told[c * columns + k] = wave[c * columns + (at + k) % columns];
                io.traces[0].write(told, columns * 2);
                for (int k = 0; k < columns; ++k) told[k] = less[(at + k) % columns];
                io.traces[1].write(told, columns);
            }
        }
    }
    void readMeters(float* m, int count) override
    {
        if (count < meterCount) return;
        m[mIn] = inLevel, m[mOut] = outLevel, m[mGain] = std::pow(10.0f, -gone / 20.0f);
        inLevel = outLevel = gone = 0.0f;
    }
    int wordsWith(int i) const override { return i == riot::vInTime || i == riot::vRelease ? 0 : i + 1; }
    void paramText(int index, float value, char* out, std::size_t size) const override
    {
        const double x = static_cast<double>(value);
        const auto time = [&](double s) { std::snprintf(out, size, s < 0.01 ? "%.2f ms" : "%.0f ms", s * 1000.0); };
        switch (index) {
        case riot::vSens: std::snprintf(out, size, "%.0f dB", riot::threshold(x)); return;
        case riot::vRatio: {
            const double s = riot::slope(x);
            if (s > 1.02) std::snprintf(out, size, "NUKE %.0f", (x - 0.9) * 100.0);
            else if (s > 0.985) std::snprintf(out, size, "LIMIT");
            else std::snprintf(out, size, "%.1f:1", 1.0 / (1.0 - s));
            return;
        }
        case riot::vAttack: time(riot::attackSeconds(x)); return;
        case riot::vRelease: v[riot::vInTime] >= 0.5f ? static_cast<void>(std::snprintf(out, size, "%s", riot::releaseLength(x).name)) : time(riot::releaseSeconds(x)); return;
        case riot::vKeyLow: value <= 0.005f ? static_cast<void>(std::snprintf(out, size, "OFF")) : static_cast<void>(std::snprintf(out, size, "%.0f Hz", riot::keyHz(x))); return;
        case riot::vGate: value <= 0.005f ? static_cast<void>(std::snprintf(out, size, "OFF")) : static_cast<void>(std::snprintf(out, size, "%.0f dB", riot::gateDb(x))); return;
        case riot::vPunch:
        case riot::vBody:
        case riot::vTone: std::snprintf(out, size, "%+.0f", x * 100.0); return;
        case riot::vFreq: std::snprintf(out, size, "%.0f Hz", riot::bellHz(x)); return;
        case riot::vWeight: std::snprintf(out, size, "+%.1f dB", x * 12.0); return;
        case riot::vMakeup: std::snprintf(out, size, "%+.1f dB", riot::makeupDb(x)); return;
        case riot::vBite:
        case riot::vCrush:
        case riot::vPump:
        case riot::vMix: std::snprintf(out, size, "%.0f %%", x * 100.0); return;
        default: return;
        }
    }

private:
    static constexpr int columns = 200;
    riot::Engine engine;
    float v[riot::valueCount] = {};
    float rate = 48000.0f, inLevel = 0, outLevel = 0, gone = 0, cIn = 0, cOut = 0, cGone = 0;
    float wave[columns * 2] = {}, less[columns] = {};
    int at = 0;
    unsigned since = 0;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
