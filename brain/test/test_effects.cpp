// The REVERB and DRIVE inserts: the plate must ring and die away rather than run off or go
// silent, and every drive model must stay bounded and actually change the signal.

#include "Effects.hpp"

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

/// Feed @p slot an impulse and @p seconds of silence; return the output energy per 100 ms.
static std::vector<double> impulse(fx::Slot& slot, float seconds, bool& finite, float& peak)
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
        slot.process(l.data(), r.data(), block);
        for (unsigned int i = 0; i < block; ++i) {
            finite = finite && std::isfinite(l[i]) && std::isfinite(r[i]);
            peak = std::max(peak, std::max(std::fabs(l[i]), std::fabs(r[i])));
            acc += static_cast<double>(l[i]) * l[i] + static_cast<double>(r[i]) * r[i];
            if (++frames == static_cast<unsigned int>(rate / 10)) { energy.push_back(acc); acc = 0.0; frames = 0; }
        }
    }
    return energy;
}

static void setReverb(fx::Slot& slot, float decay, float mix)
{
    const fx::TypeInfo& info = fx::typeInfo(fx::reverb);
    for (int p = 0; p < fx::paramsPerSlot; ++p) slot.setParam(p, info.params[static_cast<std::size_t>(p)].def);
    slot.setParam(0, decay);
    slot.setParam(5, mix);
}

int main()
{
    // --- the plate ------------------------------------------------------------------
    {
        fx::Slot slot;
        slot.setSampleRate(rate);
        slot.setType(fx::reverb);
        setReverb(slot, 1.0f, 1.0f);     // the longest it goes
        bool finite = true;
        float peak = 0.0f;
        const std::vector<double> e = impulse(slot, 12.0f, finite, peak);
        ck("the plate stays finite at full decay", finite);
        ck("and bounded", peak < 2.0f);
        ck("it rings: energy a second after the hit", e.size() > 12 && e[10] > 1e-6);
        ck("and dies away rather than building up", e.back() < e[3] * 0.1);
    }
    {
        double shortRing = 0.0, longRing = 0.0;
        for (float decay : {0.1f, 0.9f}) {
            fx::Slot slot;
            slot.setSampleRate(rate);
            slot.setType(fx::reverb);
            setReverb(slot, decay, 1.0f);
            bool finite = true;
            float peak = 0.0f;
            const std::vector<double> e = impulse(slot, 3.0f, finite, peak);
            double tail = 0.0;
            for (std::size_t i = 10; i < e.size(); ++i) tail += e[i];
            (decay < 0.5f ? shortRing : longRing) = tail;
        }
        ck("DECAY lengthens the tail", longRing > shortRing * 10.0);
    }
    {
        fx::Slot slot;
        slot.setSampleRate(rate);
        slot.setType(fx::reverb);
        setReverb(slot, 0.6f, 0.0f);
        std::vector<float> l(256), r(256);
        for (std::size_t i = 0; i < l.size(); ++i) l[i] = r[i] = std::sin(static_cast<float>(i) * 0.05f);
        const std::vector<float> in = l;
        slot.process(l.data(), r.data(), 256);
        bool same = true;
        for (std::size_t i = 0; i < l.size(); ++i) same = same && std::fabs(l[i] - in[i]) < 1e-6f;
        ck("MIX at 0 leaves the signal as it was", same);
    }

    // --- the drive models ---------------------------------------------------------------
    const fx::TypeInfo& drive = fx::typeInfo(fx::drive);
    const int models = drive.params[0].options;
    ck("DRIVE offers the board's six models and the Tone Bender", models == 7 && std::string(drive.params[0].names[6]) == "TBEND");
    ck("DRIVE has GATE, LO CUT and HI CUT, out of the way at 0", drive.paramCount == 8 && drive.params[5].def == 0.0f && drive.params[7].def == 0.0f);
    for (int m = 0; m < models; ++m) {
        fx::Slot slot;
        slot.setSampleRate(rate);
        slot.setType(fx::drive);
        for (int p = 0; p < fx::paramsPerSlot; ++p) slot.setParam(p, drive.params[static_cast<std::size_t>(p)].def);
        slot.setParam(0, fx::optionValue(m, models));
        slot.setParam(1, 1.0f);           // all the way up
        std::vector<float> l(4864), r(4864);   // whole 128-frame blocks
        for (std::size_t i = 0; i < l.size(); ++i) l[i] = r[i] = 0.8f * std::sin(static_cast<float>(i) * 2.0f * 3.14159f * 220.0f / rate);
        const std::vector<float> in = l;
        bool finite = true;
        float peak = 0.0f, diff = 0.0f;
        for (std::size_t at = 0; at < l.size(); at += 128) {
            slot.process(l.data() + at, r.data() + at, 128);
        }
        for (std::size_t i = 0; i < l.size(); ++i) {
            finite = finite && std::isfinite(l[i]);
            peak = std::max(peak, std::fabs(l[i]));
            diff = std::max(diff, std::fabs(l[i] - in[i]));
        }
        char what[64];
        std::snprintf(what, sizeof what, "%s: finite, bounded and not a bypass", drive.params[0].names[m]);
        ck(what, finite && peak < 4.0f && diff > 0.01f);
    }

    std::printf("\n%s\n", fails ? "FAILURES" : "all ok");
    return fails ? 1 : 0;
}
