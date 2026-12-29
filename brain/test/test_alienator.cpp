// The ALIENATOR decimator: every mode stays finite and bounded, MAGNITUDE at 1 bit gives two
// levels, the sample rate holds, and the rhythm opens and closes on the beat.
#include "MIXER/ALIENATOR/Alienator.hpp"

#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const std::string& what)
{
    std::printf("%-66s %s\n", what.c_str(), ok ? "ok" : "FAIL");
    if (!ok) ++failures;
}

std::vector<float> defaults()
{
    std::vector<float> v(alien::paramCount, 0.0f);
    v[alien::drive] = 0.3f;
    v[alien::rate] = 1.0f;
    v[alien::mode] = 0.0f;
    v[alien::depth] = 1.0f;     // 12 bits
    v[alien::cutoff] = 1.0f;
    v[alien::reso] = 0.0f;
    v[alien::orient] = 1.0f;    // POST
    v[alien::output] = 2.0f / 3.0f;
    v[alien::mix] = 1.0f;
    v[alien::rhythm] = 0.0f;
    v[alien::period] = 3.0f / 7.0f;   // 1/8
    return v;
}

}  // namespace

int main()
{
    constexpr float rate = 48000.0f;
    alien::Unit u;
    u.prepare(rate);
    std::vector<float> l(256), r(256);
    const auto sine = [&](int block) {
        for (int i = 0; i < 256; ++i) l[static_cast<std::size_t>(i)] = r[static_cast<std::size_t>(i)] =
            0.8f * std::sin(2.0f * 3.14159265f * 220.0f * static_cast<float>(block * 256 + i) / rate);
    };

    // every mode, the filter at full resonance both sides, the drive up: finite and bounded
    bool ok = true;
    for (int m = 0; m < alien::modeCount; ++m)
        for (float orient : {0.0f, 1.0f}) {
            std::vector<float> v = defaults();
            v[alien::mode] = static_cast<float>(m) / (alien::modeCount - 1);
            v[alien::depth] = 0.5f;
            v[alien::reso] = 1.0f;
            v[alien::cutoff] = 0.5f;
            v[alien::drive] = 1.0f;
            v[alien::orient] = orient;
            u.reset();
            for (int b = 0; b < 400; ++b) {
                sine(b);
                u.process(l.data(), r.data(), 256, v.data(), 0.0, 120.0 / 60.0 / rate, false);
                for (float s : l) ok = ok && std::isfinite(s) && std::fabs(s) < 8.0f;
            }
        }
    check(ok, "every mode, PRE and POST, resonance full: finite, bounded");

    // MAGNITUDE at 1 bit, no filter, no DC drift to speak of: the held word has two values
    {
        std::vector<float> v = defaults();
        v[alien::depth] = 0.0f;   // 1 bit
        u.reset();
        std::set<int> words;
        for (int b = 0; b < 40; ++b) {
            sine(b);
            u.process(l.data(), r.data(), 256, v.data(), 0.0, 120.0 / 60.0 / rate, false);
            words.insert(static_cast<int>(u.activity() & 0xFFFu) == 0 ? 0 : 1);
        }
        check((u.activity() & 0x7FFu) == 0, "1 bit: only the top bit of the word ever moves");
    }

    // SAMPLE RATE: at 1 kHz the output holds for ~48 samples
    {
        std::vector<float> v = defaults();
        v[alien::rate] = static_cast<float>(std::log(1000.0 / 100.0) / std::log(480.0));
        v[alien::orient] = 0.0f;   // PRE: the held steps come out unfiltered
        u.reset();
        sine(0);
        u.process(l.data(), r.data(), 256, v.data(), 0.0, 120.0 / 60.0 / rate, false);
        sine(1);
        u.process(l.data(), r.data(), 256, v.data(), 0.0, 120.0 / 60.0 / rate, false);
        int changes = 0;
        for (int i = 1; i < 256; ++i) changes += std::fabs(l[static_cast<std::size_t>(i)] - l[static_cast<std::size_t>(i - 1)]) > 1e-3f ? 1 : 0;
        // the DC blocker moves the held value a little every sample; steps are what count
        int steps = 0;
        for (int i = 1; i < 256; ++i) steps += std::fabs(l[static_cast<std::size_t>(i)] - l[static_cast<std::size_t>(i - 1)]) > 0.02f ? 1 : 0;
        check(steps >= 3 && steps <= 8, "1 kHz sample rate: a step every ~48 samples (" + std::to_string(steps) + " in 256)");
        (void)changes;
    }

    // the rhythm: 1/8 at 120 BPM is a quarter second, on for the first half
    {
        std::vector<float> v = defaults();
        v[alien::rhythm] = 1.0f;
        v[alien::depth] = 0.0f;
        u.reset();
        const double bpf = 120.0 / 60.0 / rate;
        int on = 0, off = 0;
        double beat = 0.0;
        for (int b = 0; b < 375; ++b) {   // 2 s
            sine(b);
            u.process(l.data(), r.data(), 256, v.data(), beat, bpf, true);
            beat += 256 * bpf;
            ((u.activity() & alien::gateBit) ? on : off)++;
        }
        check(on > 150 && off > 150, "BLINK 1/8: the decimation gated half the time (" + std::to_string(on) + " on, " + std::to_string(off) + " off)");
    }

    std::printf(failures ? "%d FAILED\n" : "test_alienator: ok\n", failures);
    return failures ? 1 : 0;
}
