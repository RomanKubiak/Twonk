// The modulation matrix, the tuned feedback loop, the delay taps and the
// distortions - the parts added after the first scaffold.
#include "DelayLines.hpp"
#include "Distortion.hpp"
#include "ExternalInput.hpp"
#include "Feedback.hpp"
#include "Highpass.hpp"
#include "Mod.hpp"

#include <cmath>
#include <cstdio>
#include <set>
#include <vector>

using namespace evolver;

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-60s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

int main()
{
    // ---- the matrix sums rather than replaces ------------------------------
    {
        ModValues values;
        values.set(ModSource::lfo1, 1.0f);
        values.set(ModSource::env3, 0.5f);

        ModMatrix matrix;
        matrix.clear();
        matrix.apply(ModSlot{ModSource::lfo1, ModDest::lowpassFreq, 0.5f}, values);
        matrix.apply(ModSlot{ModSource::env3, ModDest::lowpassFreq, 0.4f}, values);
        const float total = matrix.at(ModDest::lowpassFreq);
        std::printf("two routings onto one destination: %.2f\n", total);
        ck("destinations sum their routings", std::fabs(total - 0.7f) < 1e-5f);
        ck("an untouched destination is zero", matrix.at(ModDest::resonance) == 0.0f);
    }

    // ---- a slot with no source or no destination does nothing --------------
    {
        ModValues values;
        values.set(ModSource::lfo1, 1.0f);
        ModMatrix matrix;
        matrix.clear();
        matrix.apply(ModSlot{ModSource::none, ModDest::lowpassFreq, 1.0f}, values);
        matrix.apply(ModSlot{ModSource::lfo1, ModDest::none, 1.0f}, values);
        ck("a slot with no source contributes nothing",
           matrix.at(ModDest::lowpassFreq) == 0.0f);
    }

    // ---- "all" destinations spread to their members ------------------------
    // These are a shorthand on the front panel, not places in their own right,
    // so the matrix spreads them rather than making every reader check.
    {
        ModValues values;
        values.set(ModSource::lfo2, 1.0f);
        ModMatrix matrix;
        matrix.clear();
        matrix.apply(ModSlot{ModSource::lfo2, ModDest::oscAllFreq, 0.25f}, values);
        bool spread = true;
        for (int i = 0; i < 4; i++) {
            const auto dest = static_cast<ModDest>(static_cast<int>(ModDest::osc1Freq) + i);
            if (std::fabs(matrix.at(dest) - 0.25f) > 1e-5f) spread = false;
        }
        ck("oscillator-all frequency reaches all four oscillators", spread);

        matrix.clear();
        matrix.apply(ModSlot{ModSource::lfo2, ModDest::delayAllTime, 0.5f}, values);
        ck("delay-all time reaches every tap",
           std::fabs(matrix.at(ModDest::delay1Time) - 0.5f) < 1e-5f &&
           std::fabs(matrix.at(ModDest::delay3Time) - 0.5f) < 1e-5f);
    }

    // ---- the tuned feedback loop sings at the pitch it is set to -----------
    // The frequency control is a loop length, so what it does is settable only
    // by listening to what comes out: drive the loop and count zero crossings.
    {
        std::vector<float> line(4096);
        Feedback loop;
        loop.init(line.data(), static_cast<int>(line.size()), 44100.0f);
        loop.set(24.0f, 0.95f, false);      // 24 semitones above C1, so C3 (the unit sings 132 Hz there)

        float value = 1.0f;     // one impulse to set it going
        std::vector<float> sung;
        for (int i = 0; i < 44100; i++) {
            value = loop.process(value);
            if (i > 22050) sung.push_back(value);
        }
        // its period: the loop passes the whole band, so it sings with all its harmonics
        int period = 0;
        double best = -1e9;
        for (int lag = 100; lag < 600; lag++) {
            double sum = 0.0;
            for (std::size_t i = 0; i < 8000; i++) sum += static_cast<double>(sung[i]) * sung[i + static_cast<std::size_t>(lag)];
            if (sum > best * 1.001) best = sum, period = lag;
        }
        const float measured = 44100.0f / static_cast<float>(period);
        const float wanted = 440.0f * std::exp2((24.0f + 24.0f - 69.0f) / 12.0f);   // step s: note 24 + s
        std::printf("loop set to %.1f Hz, measured %.1f Hz\n", wanted, measured);
        ck("the loop oscillates near the pitch it was tuned to",
           measured > wanted * 0.9f && measured < wanted * 1.1f);
    }

    // ---- a quiet loop does not run away ------------------------------------
    {
        std::vector<float> line(4096);
        Feedback loop;
        loop.init(line.data(), static_cast<int>(line.size()), 44100.0f);
        loop.set(24.0f, 0.2f, false);
        float value = 1.0f;
        float peak = 0.0f;
        for (int i = 0; i < 44100; i++) {
            value = loop.process(value);
            peak = std::fmax(peak, std::fabs(value));
        }
        std::printf("a loop at amount 0.2 settles to %.4f\n", std::fabs(value));
        ck("a quiet loop decays instead of singing", std::fabs(value) < 0.05f);
        ck("...and never blows up on the way", peak < 4.0f);
    }

    // ---- delay taps land where they were put -------------------------------
    {
        std::vector<float> line(44100);
        DelayLines delay;
        delay.init(line.data(), line.size(), 44100.0f);
        for (int t = 0; t < delayTapCount; t++) delay.setTap(t, 0.0f, 0.0f);
        delay.setTap(0, 0.100f, 1.0f);
        delay.setTap(1, 0.250f, 1.0f);
        delay.setFeedback(0.0f, 0.0f);

        std::vector<int> hits;
        for (int i = 0; i < 20000; i++) {
            const float out = delay.process(i == 0 ? 1.0f : 0.0f);
            if (out > 0.5f) hits.push_back(i);
        }
        std::printf("taps at 100 ms and 250 ms came back at");
        for (int h : hits) std::printf(" %.0f ms", h * 1000.0 / 44100.0);
        std::printf("\n");
        ck("both taps came back once each", hits.size() == 2);
        ck("the first at 100 ms",
           !hits.empty() && std::abs(hits[0] - 4410) <= 2);
        ck("the second at 250 ms",
           hits.size() > 1 && std::abs(hits[1] - 11025) <= 2);
    }

    // ---- the diode distortion compresses rather than amplifies -------------
    {
        Distortion dirt;
        dirt.set(0.0f);
        ck("zero distortion passes the signal through", dirt.process(0.42f, 0) == 0.42f);

        dirt.set(0.8f);
        const float quiet = dirt.process(0.05f, 0);
        const float loud = dirt.process(0.9f, 0);
        std::printf("distortion: 0.05 -> %.3f, 0.90 -> %.3f\n", quiet, loud);
        ck("a loud input is compressed against a quiet one",
           loud / 0.9f < quiet / 0.05f);
        ck("and stays bounded", std::fabs(dirt.process(40.0f, 0)) < 2.0f);
        float low = 0.0f;
        for (int i = 0; i < 48; i++) low = dirt.process(-0.5f, 0);   // the lowpass behind it settles
        ck("and keeps its sign", low < 0.0f);
    }

    // ---- the hack is a quantiser -------------------------------------------
    {
        Hack trash;
        trash.set(0);
        ck("hack zero is out of the way", trash.process(0.123456f) == 0.123456f);

        trash.set(14);          // the rudest setting: two bits left
        const float a = trash.process(0.30f);
        const float b = trash.process(0.32f);
        std::printf("hack 14: 0.30 -> %.3f, 0.32 -> %.3f\n", a, b);
        ck("the rudest hack quantises two near values together", a == b);
        ck("...without running away", std::fabs(a) <= 1.0f);

        // Fourteen steps off a sixteen-bit word leaves two bits, which is four
        // amplitude steps across the range and nothing in between.
        std::set<float> levels;
        for (int i = 0; i <= 400; i++)
            levels.insert(trash.process(-1.0f + 2.0f * static_cast<float>(i) / 400.0f));
        std::printf("hack 14 produces %zu distinct levels\n", levels.size());
        ck("fourteen steps leaves two bits, so four levels", levels.size() <= 5);

        // Truncation, not rounding: a shift takes the bottom bits off rather
        // than choosing the nearer value, so the error is one-sided.
        trash.set(8);
        float errorSum = 0.0f;
        for (int i = 0; i < 1000; i++) {
            const float x = -0.9f + 1.8f * static_cast<float>(i) / 1000.0f;
            errorSum += trash.process(x) - x;
        }
        std::printf("hack 8 mean error: %+.5f (truncation tilts, rounding would not)\n",
                    errorSum / 1000.0f);
        ck("the quantisation error is one-sided, as truncation makes it",
           errorSum < 0.0f);
    }

    // ---- the external input routes and measures ----------------------------
    {
        ExternalInput input;
        input.init(44100.0f);
        input.set(1.0f, InputMode::leftToBoth, 0);
        float l = 0.0f, r = 0.0f;
        input.process(0.5f, -0.25f, &l, &r);
        ck("left-to-both sends the left jack to both channels", l == 0.5f && r == 0.5f);

        input.set(1.0f, InputMode::stereo, 0);
        input.process(0.5f, -0.25f, &l, &r);
        ck("stereo keeps the jacks apart", l == 0.5f && r == -0.25f);

        for (int i = 0; i < 4410; i++) input.process(0.8f, 0.8f, &l, &r);
        std::printf("peak %.3f, follower %.3f after a steady 0.8\n",
                    input.peak(), input.follower());
        ck("the peak detector sees the signal", input.peak() > 0.7f);
        ck("the envelope follower settles on it", input.follower() > 0.7f);
    }

    // ---- the highpass is four poles and rings only a little ------------------
    // Twelve decibels an octave means the gain quarters for every halving of
    // the frequency below the corner, which is measurable without trusting the
    // coefficient arithmetic.
    {
        const float fs = 44100.0f;
        const float corner = 1000.0f;
        auto gainAt = [&](float hz) {
            Highpass filter;
            filter.init(fs);
            filter.setCutoff(corner);
            float peak = 0.0f;
            const int run = static_cast<int>(fs * 0.5f);
            for (int i = 0; i < run; i++) {
                const float in = std::sin(6.2831853f * hz * static_cast<float>(i) / fs);
                const float out = filter.process(in);
                if (i > run / 2) peak = std::fmax(peak, std::fabs(out));
            }
            return peak;
        };
        const float low = gainAt(corner / 4.0f);
        const float lower = gainAt(corner / 8.0f);
        const float slope = low / lower;
        std::printf("highpass: %.4f at fc/4, %.4f at fc/8, ratio %.2f (16.0 is 24 dB)\n",
                    low, lower, slope);
        ck("the highpass rolls off at about twenty-four decibels an octave (four poles, as the manual has it)",
           slope > 12.0f && slope < 18.0f);   // 16 is 24 dB; a corner an octave and more away reads a little under

        // Q 0.85: a little ringing at the corner, as the unit's (hp_lift, run 86), no more.
        float worst = 0.0f;
        for (float hz : {200.0f, 500.0f, 900.0f, 1000.0f, 1100.0f, 1300.0f, 1600.0f, 2000.0f, 5000.0f})
            worst = std::fmax(worst, gainAt(hz));
        std::printf("highpass worst gain across the band: %.3f\n", worst);
        ck("the highpass peaks gently near its corner (under 2 dB)", worst > 1.0f && worst < 1.26f);
        ck("and passes the top band through", gainAt(8000.0f) > 0.95f);
    }

    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
