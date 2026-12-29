// The SWARM drone: silent until triggered, the pitch where the ribbon puts it, the voices
// spread by the swarm ribbon and the cluster presets, the trigger switches as the guide has them.
#include "DRONE/Swarmatron.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-64s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

static double rms(Swarmatron& s, int blocks, std::vector<float>* keep = nullptr)
{
    std::vector<float> l(256), r(256);
    double sum = 0;
    int n = 0;
    for (int b = 0; b < blocks; ++b) {
        if (!s.render(l.data(), r.data(), 256)) std::fill(l.begin(), l.end(), 0.0f);
        for (float v : l) sum += static_cast<double>(v) * v, ++n;
        if (keep) keep->insert(keep->end(), l.begin(), l.end());
    }
    return std::sqrt(sum / n);
}

/// @brief Zero crossings (rising) per second of @p x at 48 kHz.
static double rate(const std::vector<float>& x)
{
    int c = 0;
    for (std::size_t i = 1; i < x.size(); ++i) c += x[i - 1] < 0.0f && x[i] >= 0.0f;
    return c / (x.size() / 48000.0);
}

int main()
{
    Swarmatron s;
    s.prepare(48000);
    s.on.store(true);
    s.setKnob(Swarmatron::filterSwarm, 1.0f);   // the filter open
    s.setKnob(Swarmatron::envAmount, 0.5f);
    s.setKnob(Swarmatron::attack, 0.0f);
    s.setKnob(Swarmatron::sustain, 1.0f);
    for (auto& t : s.trim) t.store(0.0f);        // the voices in unison
    ck("silent with nothing pressed", rms(s, 20) == 0.0);

    // the ribbon pressed: a note, at the floor plus the ribbon's way up the range
    s.sine.store(true);
    s.setKnob(Swarmatron::pitchFloor, 7.0f / 14.0f);   // 128 Hz at the left end
    s.setKnob(Swarmatron::pitchRange, 0.1f);           // one octave across
    s.pitchRibbon.store(0.5f);                          // half way: 181 Hz
    s.pitchDown.store(true);
    std::vector<float> x;
    rms(s, 40);
    const double level = rms(s, 200, &x);
    std::printf("level %.3f, pitch %.1f Hz (181 expected)\n", level, rate(x));
    ck("the ribbon pressed plays", level > 0.05);
    ck("at the pitch the ribbon puts it", std::fabs(rate(x) - 181.0) < 4.0);

    // released: the envelope lets it go
    s.pitchDown.store(false);
    s.setKnob(Swarmatron::release, 0.0f);
    rms(s, 50);
    ck("released, it falls silent", rms(s, 20) < 1e-4);

    // the swarm ribbon spreads the voices: the spectrum widens (more crossings than one note's)
    s.pitchDown.store(true);
    s.swarmRibbon.store(0.6f);
    s.setKnob(Swarmatron::swarmRange, 1.0f);
    x.clear();
    rms(s, 40);
    rms(s, 200, &x);
    std::printf("spread %.1f semitones, crossings %.0f/s\n", s.spreadShown(), rate(x));
    ck("the swarm ribbon spreads them", s.spreadShown() > 10.0f && rate(x) > 300.0);
    // the cluster's fifths preset replaces the ribbon
    s.setKnob(Swarmatron::cluster, 0.4f);
    rms(s, 4);
    ck("cluster preset 2 spreads them a fifth apart", std::fabs(s.spreadShown() - 7.0f) < 0.01f);
    s.setKnob(Swarmatron::cluster, 0.0f);

    // A and B both on: only the external trigger (MIDI) opens it
    s.pitchDown.store(false);
    rms(s, 50);
    s.trigA.store(true);
    s.trigB.store(true);
    s.pitchDown.store(true);
    ck("A and B on: the ribbon alone does not trigger", rms(s, 40) < 1e-4);
    s.noteEvent(57, 100);   // A3, and the pitch is the note's now
    s.swarmRibbon.store(0.0f);
    x.clear();
    rms(s, 40);
    rms(s, 200, &x);
    std::printf("MIDI A3: %.1f Hz\n", rate(x));
    ck("...a note does, at its own pitch", std::fabs(rate(x) - 220.0) < 4.0);
    s.noteEvent(57, 0);
    // I cuts the audio while held
    s.interrupt.store(true);
    rms(s, 60);
    ck("I silences it", rms(s, 20) < 1e-4);

    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
