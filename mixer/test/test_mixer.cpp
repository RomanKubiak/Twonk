// The mixer's DSP and its SysEx, on the host.
#include "Mixer.hpp"
#include "Protocol.hpp"

#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

using namespace gmix;

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-64s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

namespace {
constexpr float fs = 48000.0f;
constexpr int block = 128;

struct Rig {
    std::unique_ptr<Mixer> m = std::make_unique<Mixer>();
    std::vector<float> dl = std::vector<float>(fs * 2), dr = std::vector<float>(fs * 2);
    float in[stripCount][block] = {};
    float out[outputCount][block] = {};
    Rig() { m->init(fs, dl.data(), dr.data(), dl.size()); }
    void run()
    {
        const float* ip[stripCount];
        float* op[outputCount];
        for (int i = 0; i < stripCount; ++i) ip[i] = in[i];
        for (int o = 0; o < outputCount; ++o) op[o] = out[o];
        m->process(ip, op, block);
    }
    void set(std::uint8_t t, std::uint8_t i, float v) { m->apply(t, i, toRaw(*spec(t, i), v)); }
    /// a steady signal on input @p ch for a few blocks (so the glides settle), then one more measured
    void steady(int ch, float v) { for (int b = 0; b < 4; ++b) { for (float& x : in[ch]) x = v; run(); } }
};
}  // namespace

int main()
{
    // --- the spec's numbers -----------------------------------------------------------------
    {
        const ParamSpec& f = inputParams[inMidFreq];
        ck("log curve: the ends are the range", std::fabs(toValue(f, 0) - 150.0f) < 0.01f && std::fabs(toValue(f, rawMax) - 8000.0f) < 1.0f);
        ck("log curve: 1 kHz goes there and back", std::fabs(toValue(f, toRaw(f, 1000.0f)) - 1000.0f) < 1.0f);
        ck("toggle: high half is on", toValue(inputParams[inMute], 9000) == 1.0f && toValue(inputParams[inMute], 100) == 0.0f);
        ck("choice: every source round trips", [] { for (int s = 0; s < sourceCount; ++s) if (toValue(outputParams[outSource], toRaw(outputParams[outSource], s)) != s) return false; return true; }() && toValue(outputParams[outSource], toRaw(outputParams[outSource], srcDirect)) == srcDirect);
        ck("-60 dB is silence", dbToGain(-60.0f) == 0.0f && std::fabs(dbToGain(0.0f) - 1.0f) < 1e-6f);
    }

    // --- the main mix: fader, pan, mute, solo -------------------------------------------------
    {
        Rig r;
        r.steady(0, 0.5f);
        ck("input 1 centred: half of it at -3 dB on both sides", std::fabs(r.out[0][block - 1] - 0.5f * 0.7071f) < 1e-3f && std::fabs(r.out[1][block - 1] - 0.5f * 0.7071f) < 1e-3f);
        ck("output 9 plays input 1 before its fader", std::fabs(r.out[8][block - 1] - 0.5f) < 1e-6f);
        r.set(0, inPan, -1.0f);
        r.steady(0, 0.5f);
        ck("panned hard left: all on the left", std::fabs(r.out[0][block - 1] - 0.5f) < 1e-3f && std::fabs(r.out[1][block - 1]) < 1e-3f);
        r.set(0, inGain, -6.0f);
        r.steady(0, 0.5f);
        ck("-6 dB on the fader", std::fabs(r.out[0][block - 1] - 0.5f * dbToGain(-6.0f)) < 1e-3f);
        r.set(0, inMute, 1.0f);
        r.steady(0, 0.5f);
        ck("muted: nothing in the mix", std::fabs(r.out[0][block - 1]) < 1e-6f);
        ck("muted: the direct out still plays (before the fader)", std::fabs(r.out[8][block - 1] - 0.5f) < 1e-6f);
        r.set(0, inMute, 0.0f);
        r.set(1, inSolo, 1.0f);
        r.steady(0, 0.5f);
        ck("another channel soloed: input 1 leaves the mix", std::fabs(r.out[0][block - 1]) < 1e-6f);
        // a fader move glides: no step bigger than the move spread over the block
        Rig g;
        g.steady(0, 1.0f);
        g.set(0, inGain, -60.0f);
        for (float& x : g.in[0]) x = 1.0f;
        g.run();
        float worst = 0.0f;
        for (int i = 1; i < block; ++i) worst = std::max(worst, std::fabs(g.out[0][i] - g.out[0][i - 1]));
        ck("a fader pulled down glides over the block (no click)", worst < 0.71f / block * 1.5f && std::fabs(g.out[0][block - 1]) < 1e-3f);
    }

    // --- the queue from the MIDI loop ---------------------------------------------------------
    {
        Rig r;
        r.m->post(0, inGain, toRaw(inputParams[inGain], -60.0f));
        ck("a posted change is not applied before the block", r.m->raw(0, inGain) != toRaw(inputParams[inGain], -60.0f));
        r.run();
        ck("... and is after it", r.m->raw(0, inGain) == toRaw(inputParams[inGain], -60.0f));
        int accepted = 0;
        for (int i = 0; i < 300; ++i) accepted += r.m->post(0, inPan, i) ? 1 : 0;
        ck("the queue holds 256 and refuses the rest", accepted == 256);
    }

    // --- the delay ------------------------------------------------------------------------------
    {
        Rig r;
        r.set(0, inSendDelay, 0.0f);
        r.set(targetDelay, dlTimeL, 100.0f);
        r.set(targetDelay, dlTimeR, 100.0f);
        r.set(targetDelay, dlFeedback, 0.0f);
        r.set(targetDelay, dlDamp, 20000.0f);
        for (int b = 0; b < 400; ++b) r.run();   // the read heads glide onto 100 ms first
        int at = -1;
        for (int b = 0; b < 60 && at < 0; ++b) {
            for (float& x : r.in[0]) x = 0.0f;
            if (b == 0) r.in[0][0] = 1.0f;
            r.run();
            for (int i = 0; i < block && at < 0; ++i) if (std::fabs(r.out[6][i]) > 0.2f) at = b * block + i;   // output 7: delay L
        }
        std::printf("impulse into the delay at 100 ms: out at %d samples\n", at);
        ck("the delay's echo comes 100 ms later", at >= 4790 && at <= 4810);
    }

    // --- the reverb -----------------------------------------------------------------------------
    {
        Rig r;
        r.set(0, inSendReverb, 0.0f);
        r.set(targetReverb, rvDecay, 1.0f);
        r.set(targetReverb, rvPredelay, 0.0f);
        r.run();   // the send glides up from silence over a block first
        double early = 0.0, late = 0.0;
        for (int b = 0; b < 3 * 375; ++b) {   // 3 s
            for (float& x : r.in[0]) x = 0.0f;
            if (b == 0) r.in[0][0] = 1.0f;
            r.run();
            for (int i = 0; i < block; ++i) {
                const double e = r.out[4][i] * r.out[4][i] + r.out[5][i] * r.out[5][i];   // outputs 5/6: reverb
                if (b < 75) early += e; else if (b >= 2 * 375) late += e;
            }
        }
        const double dropDb = 10.0 * std::log10(early / (late + 1e-30));
        std::printf("reverb, 1 s decay: energy %.2g in the first 0.2 s, the last second %.0f dB under it\n", early, dropDb);
        ck("the reverb rings, and has died away 2 s later", early > 1e-3 && dropDb > 60.0);
    }

    // --- the compressor and the EQ ------------------------------------------------------------
    {
        Rig r;
        r.set(0, inCompOn, 1.0f);
        r.set(0, inThreshold, -20.0f);
        r.set(0, inRatio, 4.0f);
        r.set(0, inAttack, 1.0f);
        for (int b = 0; b < 200; ++b) {
            for (int i = 0; i < block; ++i) r.in[0][i] = std::sin(6.2831853f * 1000.0f * (b * block + i) / fs);
            r.run();
        }
        const float gr = r.m->gainReduction(0);
        std::printf("0 dBFS into a 4:1 at -20 dB: %.1f dB of reduction\n", gr);
        ck("the compressor takes off about 15 dB", gr < -13.0f && gr > -16.0f);

        Rig e;
        e.set(0, inEqOn, 1.0f);
        e.set(0, inLowGain, 12.0f);
        e.set(0, inLowFreq, 200.0f);
        double inE = 0.0, outE = 0.0;
        for (int b = 0; b < 100; ++b) {
            for (int i = 0; i < block; ++i) e.in[0][i] = 0.1f * std::sin(6.2831853f * 50.0f * (b * block + i) / fs);
            e.run();
            if (b > 50) for (int i = 0; i < block; ++i) { inE += e.in[0][i] * e.in[0][i]; outE += e.out[8][i] * e.out[8][i]; }
        }
        const double boost = 10.0 * std::log10(outE / inE);
        std::printf("50 Hz through a +12 dB low shelf at 200 Hz: %+.1f dB\n", boost);
        ck("the low shelf lifts 50 Hz by about 12 dB", boost > 10.5 && boost < 12.5);
    }

    // --- everything up at once stays finite ---------------------------------------------------
    {
        Rig r;
        for (int ch = 0; ch < stripCount; ++ch) { r.set(ch, inSendDelay, 0.0f); r.set(ch, inSendReverb, 0.0f); r.set(ch, inGain, 12.0f); }
        r.set(targetDelay, dlFeedback, 0.95f);
        r.set(targetDelay, dlToReverb, 0.0f);
        r.set(targetReverb, rvDecay, 20.0f);
        unsigned seed = 1;
        bool finite = true;
        for (int b = 0; b < 2000; ++b) {
            for (auto& c : r.in) for (float& x : c) { seed = seed * 1664525u + 1013904223u; x = (static_cast<float>(seed >> 8) / 8388608.0f - 1.0f); }
            r.run();
            for (auto& o : r.out) for (float y : o) finite = finite && std::isfinite(y) && std::fabs(y) < 1e4f;
        }
        ck("32 loud strips, 95% delay feedback, 20 s reverb: no blow-up", finite);
    }

    // --- the audio interface: the core's 16 USB channels each way ------------------------------
    {
        Rig r;
        r.set(targetInput + 2, inGain, -60.0f);   // input 3: fader down, inverted, EQ on, muted
        r.set(targetInput + 2, inInvert, 1.0f);
        r.set(targetInput + 2, inEqOn, 1.0f);
        r.set(targetInput + 2, inLowGain, 12.0f);
        r.set(targetInput + 2, inMute, 1.0f);
        r.steady(2, 0.25f);
        ck("USB out 3 records input 3 as it comes in (fader, mute, invert, EQ aside)", std::fabs(r.out[analogCount + 2][block - 1] - 0.25f) < 1e-6f);
        ck("...and it is not in the main mix", std::fabs(r.out[0][block - 1]) < 1e-6f);
        bool all = true;
        for (int o = 0; o < usbCount; ++o) all = all && defaultSource[analogCount + o] == srcRaw + o;
        ck("every USB out records the analogue input of its number", all);
    }
    {
        Rig r;
        r.steady(analogCount + 0, 0.5f);   // USB 1 (the core's left)
        ck("USB in 1 reaches the main mix left only", std::fabs(r.out[0][block - 1] - 0.5f) < 1e-3f && std::fabs(r.out[1][block - 1]) < 1e-3f);
        for (float& x : r.in[analogCount]) x = 0.0f;
        r.steady(analogCount + 1, 0.5f);   // USB 2 (the core's right)
        ck("USB in 2 reaches it right only", std::fabs(r.out[1][block - 1] - 0.5f) < 1e-3f && std::fabs(r.out[0][block - 1]) < 1e-3f);
        r.set(targetOutput + 5, outSource, static_cast<float>(srcRaw + analogCount + 1));
        r.steady(analogCount + 1, 0.5f);
        ck("an analogue output can play a USB channel untouched", std::fabs(r.out[5][block - 1] - 0.5f) < 1e-6f);
    }

    // --- the SysEx ----------------------------------------------------------------------------
    {
        std::uint8_t buf[proto::metersLength + 16];
        const std::size_t n = proto::buildSet(buf, targetReverb, rvDecay, 12345);
        proto::Message m;
        ck("set: built and read back", n == 10 && proto::parse(buf, n, m) && m.command == proto::set && m.target == targetReverb &&
                                            m.index == rvDecay && m.raw == 12345);
        ck("set: every byte after F0 is 7-bit", [&] { for (std::size_t i = 1; i + 1 < n; ++i) if (buf[i] & 0x80) return false; return true; }());
        float a[stripCount] = {}, b[outputCount] = {}, c[stripCount] = {};
        a[0] = 1.0f;
        c[3] = -6.0f;
        const std::size_t mn = proto::buildMeters(buf, a, b, c);
        ck("meters: the length, 0 dB and 6 dB of reduction", mn == proto::metersLength && std::fabs(proto::peakDb(buf[5]) - 0.0f) < 0.6f && buf[5 + stripCount + outputCount + 3] == 24);
        proto::Status s;
        s.boards = 2; s.kHz = 44; s.psramMb = 16;
        const std::size_t sn = proto::buildStatus(buf, s);
        proto::Status back;
        ck("status: read back", proto::parse(buf, sn, m) && proto::readStatus(m, back) && back.boards == 2 && back.kHz == 44 && back.psramMb == 16);
        const std::uint8_t other[] = {0xF0, 0x01, 0x20, 0x01, 0x01, 0x00, 0x00, 0x00, 0xF7};   // an Evolver message
        ck("someone else's SysEx is not ours", !proto::parse(other, sizeof other, m));
    }

    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
