// The slots and the units behind the old inserts: a channel strip's EQ and compressor run in the
// core (an insert slot never does: without a cell its signal passes), the compressor's sidechain
// key, and the plate (the REVERB cell's tank) ringing and dying away rather than running off.

#include "MIXER/Effects.hpp"
#include "MIXER/PLATE/Plate.hpp"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-58s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

constexpr float rate = 48000.0f;

/// Feed @p tank an impulse and @p seconds of silence; return the output energy per 100 ms.
static std::vector<double> impulse(plate::Plate& tank, const float* values, float seconds, bool& finite, float& peak)
{
    const unsigned int block = 128;
    std::vector<float> l(block), r(block);
    std::vector<double> energy;
    double acc = 0.0;
    unsigned int frames = 0;
    finite = true;
    peak = 0.0f;
    for (unsigned int done = 0; done < static_cast<unsigned int>(seconds * rate); done += block) {
        std::fill(l.begin(), l.end(), 0.0f);
        std::fill(r.begin(), r.end(), 0.0f);
        if (done == 0) l[0] = r[0] = 1.0f;
        tank.process(l.data(), r.data(), block, values);
        for (unsigned int i = 0; i < block; ++i) {
            finite = finite && std::isfinite(l[i]) && std::isfinite(r[i]);
            peak = std::max(peak, std::max(std::fabs(l[i]), std::fabs(r[i])));
            acc += static_cast<double>(l[i]) * l[i] + static_cast<double>(r[i]) * r[i];
            if (++frames == static_cast<unsigned int>(rate / 10)) { energy.push_back(acc); acc = 0.0; frames = 0; }
        }
    }
    return energy;
}

/// The level, in dB, of a 0.5 tone at @p hz after @p slot (a second, the last half counted).
static double toneDb(fx::Slot& slot, float hz)
{
    std::vector<float> l(128), r(128);
    double sum = 0.0;
    for (unsigned int b = 0; b < 375; ++b) {
        for (unsigned int i = 0; i < 128; ++i)
            l[i] = r[i] = 0.5f * std::sin(6.2831853f * hz * static_cast<float>(b * 128 + i) / rate);
        slot.process(l.data(), r.data(), 128);
        if (b >= 188) for (float v : l) sum += static_cast<double>(v) * v;
    }
    return 10.0 * std::log10(sum / (187.0 * 128.0) / 0.125);
}

int main()
{
    // --- the types
    {
        bool all = true;
        for (int t = fx::none + 1; t < fx::typeCount; ++t) all = all && fx::isCell(t) == (t != fx::external);
        ck("every insert type is a cell, NONE none", all && !fx::isCell(fx::none));
        ck("the strip's EQ and COMP keep their six values here", fx::typeInfo(fx::eq).paramCount == 6 && fx::typeInfo(fx::comp).paramCount == 6
                                                                       && fx::typeInfo(fx::ladder).paramCount == 0);
        char text[16];
        fx::valueText(fx::eq, fx::eqHighCut, 1.0f, text, sizeof text);
        const bool off = std::string(text) == "OFF";
        fx::valueText(fx::comp, fx::compRatio, 1.0f, text, sizeof text);
        ck("their values read as before (HIGH CUT OFF, RATIO INF)", off && std::string(text) == "INF");
    }

    // --- an insert slot: the cell's, so without one (no hook) the signal passes
    {
        fx::Slot slot;
        slot.setSampleRate(rate);
        slot.setType(fx::eq);
        for (int p = 0; p < fx::paramsPerSlot; ++p) slot.setParam(p, 0.0f);   // were it run here, LOW -15 dB
        ck("an insert slot with no cell passes its signal", std::fabs(toneDb(slot, 100.0f)) < 0.01);
    }

    // --- a strip's stages, in the core
    {
        fx::Slot slot;
        slot.setStrip(true);
        slot.setSampleRate(rate);
        slot.setType(fx::eq);
        for (int p = 0; p < fx::paramsPerSlot; ++p) slot.setParam(p, fx::eqDefaults[p]);
        const double flat = toneDb(slot, 1000.0f);
        slot.setParam(fx::eqHighCut, 0.2f);   // 1.8 kHz
        const double cut = toneDb(slot, 5000.0f);
        std::printf("strip EQ: flat %.2f dB at 1 kHz, 5 kHz under a 1.8 kHz HIGH CUT %.1f dB\n", flat, cut);
        ck("a strip's EQ is flat at its defaults", std::fabs(flat) < 0.05);
        ck("and its HIGH CUT cuts", cut < -12.0);
    }
    {
        fx::Slot slot;
        slot.setStrip(true);
        slot.setSampleRate(rate);
        slot.setType(fx::comp);
        for (int p = 0; p < fx::paramsPerSlot; ++p) slot.setParam(p, fx::compDefaults[p]);
        slot.setParam(fx::compThreshold, 0.5f);   // -30 dB
        slot.setParam(fx::compRatio, 1.0f);       // infinity
        const double out = toneDb(slot, 200.0f);
        std::printf("strip COMP: a tone peaking at -6 dB, threshold -30 dB at INF: %.1f dB from where it was, reduction %.1f dB\n", out,
                    static_cast<double>(slot.reduction()));
        ck("a strip's compressor holds a loud tone near its threshold", out < -20.0 && slot.reduction() > 15.0f);
    }

    // --- the compressor's key: it hears that instead of the signal
    {
        fx::Compressor comp;
        comp.setSampleRate(rate);
        float v[fx::compValueCount];
        for (int i = 0; i < fx::compValueCount; ++i) v[i] = fx::compDefaults[i];
        v[fx::compThreshold] = 0.5f;
        std::vector<float> l(128), r(128), loud(128, 0.9f), quiet(128, 0.0f);
        float withLoud = 0.0f, withQuiet = 0.0f;
        for (int b = 0; b < 100; ++b) {
            std::fill(l.begin(), l.end(), 0.01f), std::fill(r.begin(), r.end(), 0.01f);
            withLoud = comp.process(l.data(), r.data(), 128, v, loud.data());
        }
        comp.reset();
        for (int b = 0; b < 100; ++b) {
            std::fill(l.begin(), l.end(), 0.01f), std::fill(r.begin(), r.end(), 0.01f);
            withQuiet = comp.process(l.data(), r.data(), 128, v, quiet.data());
        }
        std::printf("compressor key: a quiet signal reduced %.1f dB by a loud key, %.1f dB by a silent one\n", static_cast<double>(withLoud),
                    static_cast<double>(withQuiet));
        ck("a loud key compresses a quiet signal, a silent one does not", withLoud > 10.0f && withQuiet < 0.01f);
    }

    // --- the plate ------------------------------------------------------------------
    const auto values = [](float decay, float mix) {
        std::vector<float> v = {0.6f, 0.4f, 0.1f, 0.8f, 0.3f, 0.3f};
        v[plate::pDecay] = decay;
        v[plate::pMix] = mix;
        return v;
    };
    {
        plate::Plate tank;
        tank.prepare(rate);
        const std::vector<float> v = values(1.0f, 1.0f);   // the longest it goes
        bool finite = true;
        float peak = 0.0f;
        const std::vector<double> e = impulse(tank, v.data(), 12.0f, finite, peak);
        ck("the plate stays finite at full decay", finite);
        ck("and bounded", peak < 2.0f);
        ck("it rings: energy a second after the hit", e.size() > 12 && e[10] > 1e-6);
        ck("and dies away rather than building up", e.back() < e[3] * 0.1);
    }
    {
        double shortRing = 0.0, longRing = 0.0;
        for (float decay : {0.1f, 0.9f}) {
            plate::Plate tank;
            tank.prepare(rate);
            const std::vector<float> v = values(decay, 1.0f);
            bool finite = true;
            float peak = 0.0f;
            const std::vector<double> e = impulse(tank, v.data(), 3.0f, finite, peak);
            double tail = 0.0;
            for (std::size_t i = 10; i < e.size(); ++i) tail += e[i];
            (decay < 0.5f ? shortRing : longRing) = tail;
        }
        ck("DECAY lengthens the tail", longRing > shortRing * 10.0);
    }
    {
        plate::Plate tank;
        tank.prepare(rate);
        const std::vector<float> v = values(0.6f, 0.0f);
        std::vector<float> l(256), r(256);
        for (std::size_t i = 0; i < l.size(); ++i) l[i] = r[i] = std::sin(static_cast<float>(i) * 0.05f);
        const std::vector<float> in = l;
        tank.process(l.data(), r.data(), 256, v.data());
        bool same = true;
        for (std::size_t i = 0; i < l.size(); ++i) same = same && std::fabs(l[i] - in[i]) < 1e-6f;
        ck("MIX at 0 leaves the signal as it was", same);
    }

    std::printf("\n%s\n", fails ? "FAILURES" : "all ok");
    return fails ? 1 : 0;
}
