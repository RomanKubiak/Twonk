// How much of one core a Pro-One takes: 10 s of a held note through a moving filter.
#include "ACID/PROONE/ProOne.hpp"
#include <chrono>
#include <cstdio>
#include <vector>
int main()
{
    static ProOne p;
    p.prepare(48000);
    p.on.store(true);
    p.set(ProOne::bPulse, 1.0f);
    p.set(ProOne::modOscBAmount, 0.5f);   // OSC B on OSC A FREQ: the audio-rate path
    p.set(ProOne::destAFreq, 2.0f);
    p.set(ProOne::destFilter, 2.0f);
    p.noteOn(48, 100);
    std::vector<float> l(128), r(128);
    const auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < 48000 * 10 / 128; ++b) p.render(l.data(), r.data(), 128);
    const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("10 s of audio in %.3f s: %.1f %% of a core\n", s, s * 10.0);
}
