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

    // --- the bucket brigade ----------------------------------------------------------
    {
        // a BBD set up: wet only, no LFO, no feedback, little age
        const auto setup = [](fx::Slot& slot, float time, int stagesIndex, float tone) {
            const fx::TypeInfo& info = fx::typeInfo(fx::bbd);
            for (int p = 0; p < fx::paramsPerSlot; ++p) slot.setParam(p, info.params[static_cast<std::size_t>(p)].def);
            slot.setParam(0, time);                                       // TIME
            slot.setParam(1, fx::optionValue(stagesIndex, 5));            // STAGES
            slot.setParam(3, 0.0f);                                       // DEPTH: still
            slot.setParam(4, 0.5f);                                       // FEEDBACK: none
            slot.setParam(5, 1.0f);                                       // MIX: wet only
            slot.setParam(7, tone);                                       // TONE
            slot.setParam(8, 0.0f);                                       // AGE: new
        };
        // where an impulse comes out: the delay the clock makes
        {
            fx::Slot slot;
            slot.setSampleRate(rate);
            slot.setType(fx::bbd);
            const float t = std::log(0.020f / 0.0005f) / std::log(2000.0f);   // 20 ms
            setup(slot, t, 2, 1.0f);
            std::vector<float> l(128), r(128);
            int peakAt = -1;
            float peak = 0.0f;
            bool finite = true;
            for (int b = 0; b < 40; ++b) {
                std::fill(l.begin(), l.end(), 0.0f), std::fill(r.begin(), r.end(), 0.0f);
                if (b == 0) l[0] = r[0] = 0.5f;
                slot.process(l.data(), r.data(), 128);
                for (int i = 0; i < 128; ++i) {
                    finite = finite && std::isfinite(l[i]);
                    if (std::fabs(l[i]) > peak) peak = std::fabs(l[i]), peakAt = b * 128 + i;
                }
            }
            std::printf("bbd: impulse out at %.2f ms\n", peakAt / rate * 1000.0);
            ck("the BBD delays by stages / clock (20 ms)", std::fabs(peakAt / rate - 0.020f) < 0.0015f && finite);
        }
        // a 6 kHz tone through 1024 stages: bright at 5 ms, gone at 300 ms (the clock below it)
        const auto through = [&](float seconds, int stagesIndex) {
            fx::Slot slot;
            slot.setSampleRate(rate);
            slot.setType(fx::bbd);
            setup(slot, std::log(seconds / 0.0005f) / std::log(2000.0f), stagesIndex, 1.0f);
            std::vector<float> l(128), r(128);
            double in = 0.0, out = 0.0;
            for (int b = 0; b < 600; ++b) {
                for (int i = 0; i < 128; ++i) l[i] = r[i] = 0.2f * std::sin(6.2831853f * 6000.0f * static_cast<float>(b * 128 + i) / rate);
                for (int i = 0; i < 128; ++i) in += l[i] * l[i];
                slot.process(l.data(), r.data(), 128);
                if (b > 200)
                    for (int i = 0; i < 128; ++i) out += l[i] * l[i];
            }
            return 10.0 * std::log10(std::max(out, 1e-12) / (in * 399.0 / 600.0));
        };
        const double shortGain = through(0.005f, 2), longGain = through(0.300f, 2), longMany = through(0.300f, 4);
        std::printf("bbd: 6 kHz through 1024 stages: %.1f dB at 5 ms, %.1f dB at 300 ms; 4096 stages at 300 ms: %.1f dB\n",
                    shortGain, longGain, longMany);
        ck("a short time on the BBD keeps the highs", shortGain > -6.0);
        ck("a long time on few stages loses them (the clock falls below them)", longGain < shortGain - 20.0);
        ck("more stages at the same time keep more of them", longMany > longGain + 6.0);
    }

    std::printf("\n%s\n", fails ? "FAILURES" : "all ok");
    return fails ? 1 : 0;
}
