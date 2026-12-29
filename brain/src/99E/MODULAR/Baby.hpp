#pragma once

#include "Dsp.hpp"
#include "Rack.hpp"

/// @file Baby.hpp
/// @brief A compact 10-step clocked sequencer. A RESET plays the first step; so does the first clock of all.
namespace rack {

class Baby final : public Module {
public:
    enum Knob { clock, step0, step1, step2, step3, step4, step5, step6, step7, step8, step9 };
    enum Setting {};
    enum In { iClock, iReset };
    enum Out { oCv, oGate, oTrig, oEoc, outs };

    void prepare(double r) override { rate = r, clear(); }
    void clear() override
    {
        out = {}, step = -1, phase = 0.0, sinceReset = 1 << 20, eocLeft = gateLeft = trigLeft = 0;
        clockUp = resetUp = false, lastCv = targetCv = cv = 0.0;
    }
    void set(const float* k, const float*) override
    {
        each = 0.25 * std::pow(80.0, static_cast<double>(k[clock])) / rate;
        for (int i = 0; i < 10; ++i) steps[static_cast<std::size_t>(i)] = static_cast<double>(k[step0 + i]);
    }
    void sample(int) override
    {
        const bool clockNow = has(iClock) ? in[iClock] > 2.0 : false;
        if (sinceReset < 1 << 20) ++sinceReset;
        if (clockNow && !clockUp && sinceReset > static_cast<int>(0.003 * rate)) advance();   // a clock that comes with the reset is the first step's
        clockUp = clockNow;

        if (!has(iClock)) {
            phase += each;
            if (phase >= 1.0) {
                phase -= 1.0;
                advance();
            }
        } else {
            phase = 0.0;
        }

        const bool resetNow = has(iReset) && in[iReset] > 2.0;
        if (resetNow && !resetUp) step = 0, sinceReset = 0, phase = 0.0, retrigger();
        resetUp = resetNow;

        if (gateLeft > 0) --gateLeft;
        if (trigLeft > 0) --trigLeft;
        if (eocLeft > 0) --eocLeft;
        out[oGate] = gateLeft > 0 ? 5.0 : 0.0;
        out[oTrig] = trigLeft > 0 ? 5.0 : 0.0;
        out[oEoc] = eocLeft > 0 ? 5.0 : 0.0;

        if (step >= 0) targetCv = stepVoltage(step);   // its knob is heard while it stands there
        cv += (targetCv - cv);
        out[oCv] = std::clamp(cv, -rail, rail);
        lamp[0] = step + 1;
    }

    bool text(bool isKnob, int index, float value, char* to, std::size_t size) const override
    {
        if (!isKnob) return false;
        if (index == clock) {
            const double hz = 0.25 * std::pow(80.0, static_cast<double>(value));
            std::snprintf(to, size, hz < 10.0 ? "%.2f Hz" : "%.1f Hz", hz);
            return true;
        }
        if (index >= step0 && index <= step9) {
            std::snprintf(to, size, "%+.2f V", static_cast<double>(value) * 10.0 - 5.0);
            return true;
        }
        return false;
    }

private:
    double stepVoltage(int n) const
    {
        const double x = steps[static_cast<std::size_t>(n)];
        return (x - 0.5) * 10.0;
    }
    void retrigger()
    {
        targetCv = lastCv = stepVoltage(step);
        gateLeft = gateSamples;
        trigLeft = std::max(1, static_cast<int>(0.002 * rate));
    }
    void advance()
    {
        step = (step + 1) % sequenceLength;
        if (step == sequenceLength - 1) eocLeft = std::max(1, static_cast<int>(0.002 * rate));
        retrigger();
    }

    double rate = 48000.0;
    std::array<double, 10> steps{};
    double each = 0.0;   ///< Of its own clock, a sample.
    int sequenceLength = 10;
    int step = -1, sinceReset = 1 << 20;
    double phase = 0.0, cv = 0.0, targetCv = 0.0, lastCv = 0.0;
    int gateLeft = 0, trigLeft = 0, eocLeft = 0, gateSamples = 240;
    bool clockUp = false, resetUp = false;
};

inline Panel babyPanel()
{
    static const char* stepIds[] = {"step1", "step2", "step3", "step4", "step5", "step6", "step7", "step8", "step9", "step10"};
    static const char* stepLabels[] = {"STEP 1", "STEP 2", "STEP 3", "STEP 4", "STEP 5", "STEP 6", "STEP 7", "STEP 8", "STEP 9", "STEP 10"};
    Panel p{
        "ba",
        {{"clock", "CLOCK", 0, 1, 0.5, {}, "Hz"}},
        {},
        {{"clock", "CLOCK"}, {"reset", "RESET"}},
        {{"cv", "CV"}, {"gate", "GATE"}, {"trig", "TRIG"}, {"eoc", "EOC"}},
        {"step"}
    };
    for (int i = 0; i < 10; ++i) p.knobs.push_back({stepIds[i], stepLabels[i], 0, 1, 0.5, {}, "%.2f"});
    return p;
}

}  // namespace rack
