// The drone synth: grains from a recording, a wavetable at its note, the scan, the gate.
#include "DRONE/Drone.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

namespace {
int fails = 0;
void ck(const char* what, bool ok)
{
    std::printf("%-72s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++fails;
}
constexpr unsigned rate = 48000, block = 128;

/// Render @p seconds; return the peak and the RMS of the left side, and whether all was finite.
void run(Drone& d, float seconds, float& peak, double& rms, bool& finite, std::vector<float>* keep = nullptr)
{
    std::vector<float> l(block), r(block);
    peak = 0.0f;
    rms = 0.0;
    finite = true;
    unsigned total = 0;
    for (unsigned done = 0; done < static_cast<unsigned>(seconds * rate); done += block) {
        d.render(l.data(), r.data(), block, 0.0, 120.0 / 60.0 / rate, false);
        for (unsigned i = 0; i < block; ++i) {
            finite = finite && std::isfinite(l[i]) && std::isfinite(r[i]);
            peak = std::max(peak, std::fabs(l[i]));
            rms += static_cast<double>(l[i]) * l[i];
            ++total;
            if (keep) keep->push_back(l[i]);
        }
    }
    rms = std::sqrt(rms / std::max(1u, total));
}
}  // namespace

int main()
{
    // a loop to play: four seconds of a 220 Hz tone rising to 440
    auto loop = std::make_shared<Looper::Loop>();
    const std::size_t n = 4 * rate;
    loop->left.resize(n);
    double ph = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        ph += (220.0 + 220.0 * static_cast<double>(i) / n) / rate;
        loop->left[i] = 0.5f * static_cast<float>(std::sin(6.283185307 * ph));
    }
    loop->right = loop->left;
    loop->name = "TONE";

    // --- grains
    {
        Drone d;
        d.prepare(rate);
        d.setSource(Drone::fromLoop(loop, 2048, rate));
        d.on = true;
        d.setValue(Drone::attack, 0.0f);
        float peak;
        double rms;
        bool finite;
        run(d, 2.0f, peak, rms, finite);
        std::printf("grains: peak %.3f rms %.3f\n", peak, rms);
        ck("GRAIN: a held drone sounds, bounded", finite && rms > 0.02 && peak < 1.5f);
        // the scan moves at SCAN's speed; FREEZE holds it
        d.setValue(Drone::scan, 0.8f);   // 0.38x: a quarter second of the recording each half second
        run(d, 0.05f, peak, rms, finite);
        const float before = d.scanShown();
        run(d, 0.5f, peak, rms, finite);
        ck("the scan moves through the source", std::fabs(d.scanShown() - before) > 0.01f);
        d.scanMode = Drone::freeze;
        const float held = d.scanShown();
        run(d, 0.5f, peak, rms, finite);
        ck("FREEZE holds it where it is", std::fabs(d.scanShown() - held) < 1e-6f);
        std::array<float, 64> where{}, age{};
        ck("the grains are there to be shown", d.grainsShown(where, age) > 0);
        // let go: it fades over RELEASE, then rests
        d.on = false;
        d.setValue(Drone::release, 0.0f);
        run(d, 1.5f, peak, rms, finite);
        std::vector<float> l(block), r(block);
        ck("let go, it fades out and rests", !d.render(l.data(), r.data(), block, 0.0, 0.0, false));
    }

    // --- the wavetable: built-in SAW TO SQUARE at A3 (220 Hz)
    {
        Drone d;
        d.prepare(rate);
        d.setSource(Drone::builtin(0, rate));
        d.mode = Drone::wavetable;
        d.on = true;
        d.setValue(Drone::attack, 0.0f);
        d.setValue(Drone::note, (57.0f - 24.0f) / 72.0f);   // A3
        d.setValue(Drone::scan, 0.5f);                       // still
        float peak;
        double rms;
        bool finite;
        std::vector<float> out;
        run(d, 0.3f, peak, rms, finite);
        run(d, 1.0f, peak, rms, finite, &out);
        int ups = 0;
        for (std::size_t i = 1; i < out.size(); ++i) ups += out[i - 1] < 0.0f && out[i] >= 0.0f;
        std::printf("wavetable: %d cycles a second (A3 is 220)\n", ups);
        ck("WAVETABLE: an oscillator at its note", finite && std::abs(ups - 220) <= 2 && peak < 1.5f);
        const auto table = Drone::fromLoop(loop, 2048, rate);
        ck("a recording becomes frames (four seconds of 2048: 93, up to 128)", table->frames == static_cast<int>(n / 2048));
        ck("...each with its mipmaps", table->table.size() == static_cast<std::size_t>(table->frames) * Drone::Source::levels * 2048);
        // high notes take a band-limited level: no energy past Nyquist to fold back
        d.setValue(Drone::note, 1.0f);   // C7
        run(d, 0.3f, peak, rms, finite);
        ck("high notes stay bounded on their mipmap", finite && peak < 1.5f);
    }
    // --- KEYS: a held note opens it and is its pitch; let go, it closes
    {
        Drone d;
        d.prepare(rate);
        d.setSource(Drone::builtin(0, rate));
        d.mode = Drone::wavetable;
        d.keys = true;
        d.setValue(Drone::attack, 0.0f);
        d.setValue(Drone::release, 0.0f);
        d.setValue(Drone::scan, 0.5f);
        float peak;
        double rms;
        bool finite;
        run(d, 0.2f, peak, rms, finite);
        ck("KEYS: silent until a note is held", rms < 1e-5);
        d.noteEvent(45, 100);   // A2: 110 Hz
        std::vector<float> out;
        run(d, 0.2f, peak, rms, finite);
        run(d, 1.0f, peak, rms, finite, &out);
        int ups = 0;
        for (std::size_t i = 1; i < out.size(); ++i) ups += out[i - 1] < 0.0f && out[i] >= 0.0f;
        std::printf("keys: A2 held, %d cycles a second\n", ups);
        ck("...a held note plays at its pitch (A2: 110 Hz)", std::abs(ups - 110) <= 2);
        d.noteEvent(45, 0);
        run(d, 1.0f, peak, rms, finite);
        std::vector<float> l(block), r(block);
        ck("...let go, it closes", !d.render(l.data(), r.data(), block, 0.0, 0.0, false));
    }
    // --- LIVE INPUT: grains from the input as it comes
    {
        Drone d;
        d.prepare(rate);
        d.live = true;
        d.on = true;
        d.setValue(Drone::attack, 0.0f);
        std::vector<float> in(block), l(block), r(block);
        double energy = 0.0;
        unsigned t = 0;
        for (int b = 0; b < 750; ++b) {   // two seconds of a 330 Hz tone in
            for (unsigned i = 0; i < block; ++i, ++t) in[i] = 0.5f * std::sin(6.2831853f * 330.0f * static_cast<float>(t) / rate);
            d.render(l.data(), r.data(), block, 0.0, 0.0, false, in.data(), in.data());
            if (b > 400)
                for (unsigned i = 0; i < block; ++i) energy += static_cast<double>(l[i]) * l[i];
        }
        std::size_t len = 0, w = 0;
        d.liveRing(len, w);
        ck("LIVE INPUT: the input is kept in its ring (8 s)", len == static_cast<std::size_t>(8 * rate) && w == t % len);
        ck("...and grains are made of it", energy > 1.0);
        d.scanMode = Drone::freeze;   // FREEZE: the ring holds still
        d.render(l.data(), r.data(), block, 0.0, 0.0, false, in.data(), in.data());
        std::size_t w2 = 0;
        d.liveRing(len, w2);
        ck("...FREEZE stops the keeping", w2 == w);
    }
    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
