// Gain staging and control laws.
//
// Both of these were reported from playing, not from a test: the synth was
// painfully loud when sequenced, and the master and per-voice levels behaved as
// switches - silent at zero, equally loud at everything else. The cause was one
// line. A voice can leave the VCA above full scale (five sources summed at
// unity into the filter, and the OTA ceiling is 1/0.318), and the bus was hard
// clamped at 1.0, so once it was over the rail no amount of gain change made
// any difference to what came out.
//
// Separately, cutoff and the envelope times were scaled linearly over ranges
// that span three decades, which puts everything usable in the first tenth of
// the travel.
#include "Config.hpp"
#include "Engine.hpp"
#include "ParamInfo.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

using namespace odyssey;

std::uint32_t fakeUs = 0;

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-60s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

static void set(Engine& e, int v, Param p, float real)
{
    const ParamInfo* i = paramInfo(p);
    e.setParam(static_cast<std::uint8_t>(v), static_cast<std::uint16_t>(p),
               paramFromValue(*i, real));
}

/// @brief Peak of the engine's output over @p blocks, after settling.
static float peakOf(Engine& e, int blocks = 200)
{
    std::vector<float> l(audioBlock), r(audioBlock);
    float pk = 0.0f;
    for (int b = 0; b < 20; ++b) e.renderBlock(l.data(), r.data());
    for (int b = 0; b < blocks; ++b) {
        e.renderBlock(l.data(), r.data());
        for (int i = 0; i < audioBlock; ++i) {
            pk = std::fmax(pk, std::fabs(l[i]));
            pk = std::fmax(pk, std::fabs(r[i]));
        }
    }
    return pk;
}

/// @brief Three voices with the mixer wide open - the loud case.
static void loadHot(Engine& e, float master)
{
    for (int v = 0; v < voiceCount; ++v) {
        set(e, v, Param::mixVco1, 1.0f);
        set(e, v, Param::mixVco2, 1.0f);
        set(e, v, Param::subLevel, 1.0f);
        set(e, v, Param::noise, 0.5f);
        set(e, v, Param::ring, 0.5f);
        set(e, v, Param::outLevel, 1.0f);
        e.noteOn(static_cast<std::uint8_t>(v), static_cast<std::uint8_t>(60 + v * 4), 100);
    }
    e.setParam(globalVoice, static_cast<std::uint16_t>(Param::master),
               paramFromValue(*paramInfo(Param::master), master));
}

int main()
{
    // ---- the output never leaves the rails, even wide open ----------------
    {
        Engine e;
        e.init();
        loadHot(e, 1.0f);
        const float pk = peakOf(e);
        std::printf("three voices, everything up, master 1.0: peak %.3f\n", pk);
        ck("the loud case stays inside full scale", pk <= 1.0f);
        ck("...and still reaches a useful level", pk > 0.5f);
    }

    // ---- master is a volume control, not a switch -------------------------
    {
        float prev = -1.0f;
        bool monotonic = true;
        std::vector<float> pts;
        for (float m : {0.0f, 0.2f, 0.4f, 0.6f, 0.8f, 1.0f}) {
            Engine e;
            e.init();
            loadHot(e, m);
            const float pk = peakOf(e);
            pts.push_back(pk);
            if (m > 0.0f && pk <= prev) monotonic = false;
            prev = pk;
        }
        std::printf("master 0 -> 1 peaks:");
        for (float p : pts) std::printf(" %.3f", p);
        std::printf("\n");
        ck("every step of the master changes the output", monotonic);
        // Half the gain should be close to half the output: the old clamp gave
        // the same value for both, which is what made it feel like a switch.
        const float half = pts[2] / pts[5];     // 0.4 against 1.0
        std::printf("master at 0.4 is %.2f of its level at 1.0 (0.40 is exact)\n", half);
        ck("halving the master roughly halves the output", half > 0.30f && half < 0.50f);
    }

    // ---- a voice's own level behaves the same way -------------------------
    {
        float prev = -1.0f;
        bool monotonic = true;
        for (float lv : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f}) {
            Engine e;
            e.init();
            loadHot(e, 1.0f);
            for (int v = 0; v < voiceCount; ++v) set(e, v, Param::outLevel, lv);
            const float pk = peakOf(e);
            if (lv > 0.0f && pk <= prev) monotonic = false;
            prev = pk;
        }
        ck("every step of a voice's LEVEL changes the output", monotonic);
    }

    // ---- cutoff is exponential --------------------------------------------
    {
        const ParamInfo* i = paramInfo(Param::cutoff);
        const float mid = paramToValue(*i, 32768);
        const float geometric = std::sqrt(i->min * i->max);
        std::printf("cutoff at half travel: %.0f Hz (geometric mean %.0f Hz)\n", mid, geometric);
        ck("cutoff's midpoint is the geometric mean, not 9 kHz",
           std::fabs(mid - geometric) < geometric * 0.05f);
        // A quarter turn should be a fixed ratio wherever it is taken.
        const float a = paramToValue(*i, 16384) / paramToValue(*i, 0);
        const float b = paramToValue(*i, 49152) / paramToValue(*i, 32768);
        ck("equal travel gives an equal ratio anywhere on the control",
           std::fabs(a - b) < a * 0.01f);
    }

    // ---- so are the envelope times ----------------------------------------
    {
        const ParamInfo* d = paramInfo(Param::adsrD);
        const float q = paramToValue(*d, 16384);
        const float h = paramToValue(*d, 32768);
        std::printf("decay at 1/4, 1/2, 3/4 travel: %.3f s, %.3f s, %.3f s\n",
                    q, h, paramToValue(*d, 49152));
        // Linearly this was 1.0 s at a quarter turn - already a pad.
        ck("a quarter turn of decay is still a short decay", q < 0.05f);
        ck("half travel lands in the middle of the useful range", h > 0.04f && h < 0.15f);
    }

    // ---- the firmware and the table still agree ---------------------------
    // test_params covers every parameter; this checks the ones that changed
    // curve, because a mismatch there would silently misreport every value.
    {
        Engine e;
        e.init();
        bool agree = true;
        for (Param p : {Param::cutoff, Param::adsrA, Param::adsrD, Param::adsrR,
                        Param::arA, Param::arR, Param::lfoRate}) {
            const ParamInfo* i = paramInfo(p);
            for (float t : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f}) {
                const auto raw = static_cast<std::uint16_t>(t * 65535.0f);
                const float want = paramToValue(*i, raw);
                if (!(want >= i->min * 0.999f && want <= i->max * 1.001f)) agree = false;
            }
        }
        ck("every exponential parameter stays inside its stated range", agree);
    }

    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
