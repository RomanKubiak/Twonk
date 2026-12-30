/// @file main.cpp
/// @brief FCOMP: fourteen compressors in one insert, after Sean Funk's FCompressor (GPL-3.0, so this program is too:
///        README.md). The sound is upstream's engine as it stands; this file is the cell round it: a knob's 0..1 to a
///        model's own values and words, the sidechain, and the pictures.

#include "Model.hpp"

#include "Cell.hpp"
#include "fcdsp/analysis/Analysis.h"
#include "fcdsp/engine/EngineHost.h"
#include "fcdsp/engine/Oversampler.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>

namespace {

using namespace fcomp;

enum Meter : int { mIn, mOut, mReduction, mX, mKey, mAttack, mRelease, mSecond, meterCount };

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "FCOMP");
    cell::setAudio(d, 4, 2, 2, 1);
    cell::setMidi(d, cell::midiKnobs, 0);
    cell::setCategory(d, "compressor");
    cell::addParam(d, "mode", "MODEL", "MODEL", 0, models - 1, 0);
    static constexpr const char* groups[] = {"COMPRESS", "COMPRESS", "COMPRESS", "COMPRESS", "TIME", "TIME", "TIME", "TIME", "TIME", "DETECTOR", "DETECTOR",
                                             "DETECTOR", "DETECTOR", "DETECTOR", "COLOUR", "COLOUR", "OUT", "OUT", "OUT", "LIMITER", "LIMITER", "LIMITER"};
    for (int i = 0; i < own; ++i) {
        const fcdsp::HostParam& p = fcdsp::kHostParams[static_cast<std::size_t>(i)];
        cell::addParam(d, p.id, upper(plainWords(p.name)).c_str(), groups[i], 0, 1, fcdsp::toNorm(p.pid, p.def));
    }
    cell::addOption(d, "sidechain", "SIDECHAIN", "DETECTOR", {"INTERNAL", "EXTERNAL"}, 0, cell::toggle);
    cell::addOption(d, "listen", "LISTEN", "DETECTOR", {}, 0, cell::toggle);
    cell::addOption(d, "delta", "DELTA", "OUT", {}, 0, cell::toggle);
    cell::addOption(d, "quality", "QUALITY", "OUT", {"ECO", "STD", "HQ"}, 1);
    cell::addParam(d, "output", "TRIM", "OUT", -24, 24, 0);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
    cell::addMeter(d, "reduction", cell::latest);   // dB taken away
    cell::addMeter(d, "x", cell::latest);           // where on the curve the detector stands, dB
    cell::addMeter(d, "key", cell::latest);         // the detector's level, dB
    cell::addMeter(d, "attack", cell::latest);      // the times as they are now, ms
    cell::addMeter(d, "release", cell::latest);
    cell::addMeter(d, "second", cell::latest);      // the limiter's part of the reduction, dB
}

class Unit final : public cell::Processor {
public:
    Unit()
    {
        const auto d = std::make_unique<cell::Descriptor>();
        describe(*d);
        for (std::size_t i = 0; i < v.size(); ++i) v[i] = d->params[i].def;
        resolve();
    }

    /// An engine for each quality and lookahead, made here: a change of either while it plays makes nothing.
    void prepare(float sampleRate) override
    {
        rate = sampleRate > 0.0f ? sampleRate : 48000.0f;
        for (int q = 0; q < 3; ++q)
            for (int b = 0; b < 3; ++b) {
                auto& e = engines[static_cast<std::size_t>(q * 3 + b)];
                if (!e) e = std::make_unique<fcdsp::EngineHost>();
                fcdsp::HostConfig c;
                c.fs = static_cast<double>(rate), c.maxBlock = cell::maxFrames;
                c.quality = static_cast<fcdsp::Quality>(q), c.budget = static_cast<fcdsp::LookaheadBudget>(b);
                c.keyChans = 2;
                e->configure(c, block);
                e->setUiAttached(true);
            }
        playing = coming = wanted, last = block;
    }
    void reset() override
    {
        for (auto& e : engines)
            if (e) e->reset();
        playing = coming = wanted, last = block;
    }
    void setParams(const float* values, int count) override
    {
        const auto n = static_cast<std::size_t>(std::min<int>(count, valueCount));
        if (std::equal(values, values + n, v.begin())) return;
        std::copy_n(values, n, v.begin());
        resolve();
    }

    void process(const cell::Io& io) override
    {
        const auto n = static_cast<int>(io.frames);
        for (int c = 0; c < 4; ++c)   // one bad sample would stay in an envelope
            for (int i = 0; i < n; ++i) {
                const float x = io.in[c][i];
                clean[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] = std::isfinite(x) ? std::clamp(x, -16.0f, 16.0f) : 0.0f;
            }
        const float* const in[2] = {clean[0].data(), clean[1].data()};
        const float* const key[2] = {clean[2].data(), clean[3].data()};
        float* const out[2] = {io.out[0], io.out[1]};
        fcdsp::ProcessIo p;
        p.in = in, p.numIn = 2, p.key = key, p.numKey = 2, p.out = out, p.numOut = 2, p.n = n;
        if (wanted == playing) {
            coming = playing;
            engines[playing]->process(p, block);
            last = block;
        } else {   // another quality or lookahead: its engine runs along unheard until its delay is filled, then takes over
            if (coming != wanted) {
                coming = wanted;
                engines[coming]->reset(), engines[coming]->requestSnap();
                lead = engines[coming]->latencySamples() + static_cast<int>(rate * 0.02f);
            }
            engines[playing]->process(p, last);
            float* const fresh[2] = {next[0].data(), next[1].data()};
            p.out = fresh;
            engines[coming]->process(p, block);
            const auto fade = static_cast<float>(static_cast<int>(rate * 0.01f));
            for (int i = 0; i < n; ++i, --lead) {
                const float share = std::clamp(-static_cast<float>(lead) / fade, 0.0f, 1.0f);
                for (int c = 0; c < 2; ++c) out[c][i] += (fresh[c][i] - out[c][i]) * share;
            }
            if (static_cast<float>(-lead) >= fade) playing = wanted, last = block;
        }
        float inNow = 0, outNow = 0;
        for (int i = 0; i < n; ++i) {
            inNow = std::max(inNow, std::max(std::fabs(in[0][i]), std::fabs(in[1][i])));
            outNow = std::max(outNow, std::max(std::fabs(out[0][i]), std::fabs(out[1][i])));
        }
        inLevel = std::max(inLevel, inNow), outLevel = std::max(outLevel, outNow);

        fcdsp::UiFrame f;
        if (engines[playing]->readUiFrame(f)) {
            const int side = f.appliedGrDb[1] > f.appliedGrDb[0] ? 1 : 0;
            most = std::max(most, std::max(f.blockMaxGrDb[0], f.blockMaxGrDb[1]));
            columnMost = std::max(columnMost, std::max(f.blockMaxGrDb[0], f.blockMaxGrDb[1]));
            now[mX] = f.curveXDb[side], now[mKey] = std::max(f.scPeakDb[0], f.scPeakDb[1]);
            now[mAttack] = f.attackNowMs[side], now[mRelease] = f.releaseNowMs[side], now[mSecond] = std::max(f.s2GrDb[0], f.s2GrDb[1]);
        }
        columnIn = std::max(columnIn, inNow), columnOut = std::max(columnOut, outNow);

        // the picture: a column every fiftieth of a second
        since += io.frames;
        if (static_cast<float>(since) >= rate / 50.0f) {
            since = 0;
            heard[0][at] = level(columnIn), heard[1][at] = level(columnOut), heard[2][at] = columnMost;
            columnIn = columnOut = columnMost = 0.0f;
            at = (at + 1) % columns;
            if (traces) {
                float told[3 * columns];
                for (std::size_t r = 0; r < 3; ++r)
                    for (std::size_t k = 0; k < columns; ++k) told[r * columns + k] = heard[r][(at + k) % columns];
                traces[1].write(told, 3 * columns);
            }
        }
        draw(2);
    }
    bool idle() override
    {
        draw(8);
        return drawn < points;
    }

    void readMeters(float* m, int count) override
    {
        if (count < meterCount) return;
        std::copy(now.begin(), now.end(), m);
        m[mIn] = inLevel, m[mOut] = outLevel, m[mReduction] = most;
        inLevel = outLevel = most = 0.0f;
    }
    void paramText(int index, float value, char* out, std::size_t size) const override
    {
        if (index == vModel) std::snprintf(out, size, "%s", std::string(entryOf(static_cast<int>(std::lround(value))).desc->name).c_str());
        else if (index == vOutput) std::snprintf(out, size, "%+.1f DB", static_cast<double>(value));
        else if (index >= vFirst && index < vFirst + own) std::snprintf(out, size, "%s", wordsOf(model(), raw, index - vFirst, value).c_str());
    }

private:
    static constexpr std::size_t columns = 160;
    static constexpr int points = 121;             ///< The curve's, half a dB apart ...
    static constexpr float from = -54.0f;          ///< ... from here.
    static float level(float x) { return std::max(-90.0f, 20.0f * std::log10(x + 1e-9f)); }
    int model() const { return std::clamp(static_cast<int>(std::lround(v[vModel])), 0, models - 1); }

    /// The values into what the engines take; the lookahead only as long as the model and its knob ask, as it delays.
    void resolve()
    {
        raw = rawOf(model(), v.data() + vFirst);
        fcdsp::Resolution r;
        fcdsp::resolve(entryOf(model()), raw, r);
        const float look = r.eng.lookMs;
        const int budget = look <= 0.0f ? 0 : look <= 5.0f ? 1 : 2;
        fcdsp::RawParams set = raw;
        set.budget = static_cast<fcdsp::LookaheadBudget>(budget);
        fcdsp::resolve(entryOf(model()), set, r);
        block.slot = static_cast<std::uint8_t>(model());
        block.eng = r.eng;
        block.extKey = v[vSidechain] >= 0.5f, block.listen = v[vListen] >= 0.5f, block.delta = v[vDelta] >= 0.5f;
        block.outputDb = std::clamp(v[vOutput], -24.0f, 24.0f);
        wanted = static_cast<std::size_t>(std::clamp(static_cast<int>(std::lround(v[vQuality])), 0, 2) * 3 + budget);
        drawn = 0;
    }
    /// The curve, @p some of its points at a time as each is solved: what comes out for what goes in, then its threshold.
    void draw(int some)
    {
        if (!traces || drawn >= points) return;
        for (; some > 0 && drawn < points; --some) {
            std::array<float, 4> x{}, g{};
            for (int k = 0; k < 4; ++k) x[static_cast<std::size_t>(k)] = from + 0.5f * static_cast<float>(std::min(drawn + k, points - 1));
            fcdsp::analysis::staticGain(entryOf(block.slot), block.eng, x, g);
            for (int k = 0; k < 4 && drawn < points; ++k, ++drawn)
                curve[static_cast<std::size_t>(drawn)] = x[static_cast<std::size_t>(k)] + fcdsp::analysis::netGainDb(g[static_cast<std::size_t>(k)], block.eng.makeupDb, block.eng.mix) + block.outputDb;
        }
        if (drawn < points) return;
        curve[points] = fcdsp::analysis::inputThresholdDb(block.eng);
        traces[0].write(curve.data(), points + 1);
    }

    std::array<std::unique_ptr<fcdsp::EngineHost>, 9> engines;   ///< [quality * 3 + lookahead]
    std::size_t wanted = 3, playing = 3, coming = 3;   ///< What is set, what is heard, what is on its way in ...
    int lead = 0;                                 ///< ... and the samples until it is.
    std::array<float, valueCount> v{};
    fcdsp::RawParams raw;
    fcdsp::BlockParams block, last;   ///< What is set; what the engine heard was given last.
    std::array<std::array<float, cell::maxFrames>, 4> clean{};
    std::array<std::array<float, cell::maxFrames>, 2> next{};
    float rate = 48000.0f, inLevel = 0, outLevel = 0, most = 0, columnIn = 0, columnOut = 0, columnMost = 0;
    std::array<float, meterCount> now{};
    std::array<std::array<float, columns>, 3> heard{};
    std::size_t at = 0;
    unsigned since = 0;
    std::array<float, points + 1> curve{};
    int drawn = 0;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
