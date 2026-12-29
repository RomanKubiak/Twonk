/// @file main.cpp
/// @brief bbe362: the BBE 362 Sonic Maximizer as a cell. Its circuit is lemus's bbe362 (upstream/,
///        AGPL-3.0), run at twice the core's rate.
///
/// The front: LO CONTOUR, PROCESS, FUNCTION, POWER. Added for an insert: INPUT, how hard the unit is
/// hit (its high band is driven by a level detector, so this changes the sound), and OUTPUT; POWER
/// off passes the dry sound as the rails fall instead of going silent; and once the unit has settled
/// on silence it rests, its hiss faded out.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>

#include "runtime/Cell.hpp"
#include "bbe362/core/unit.h"

namespace {

enum Value { vLo, vProcess, vFunction, vPower, vInput, vOutput, valueCount };
enum MeterId { mIn, mOut, mClipA, mClipB, mHighA, mHighB, mRail, meterCount };

constexpr float quiet = 1e-6f;   ///< -120 dBFS: under the unit's own hiss

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "bbe362");
    d.instances = 1;
    cell::setCategory(d, "exciter");
    cell::setAudio(d, 2, 2, 1, 1);
    cell::addParam(d, "lo", "LO CONTOUR", "PROCESS", 0.0f, 1.0f, 0.5f);
    cell::addParam(d, "process", "PROCESS", "PROCESS", 0.0f, 1.0f, 0.5f);
    cell::addOption(d, "function", "FUNCTION", "PROCESS", {"OUT", "IN"}, 1, cell::toggle);
    cell::addOption(d, "power", "POWER", "PROCESS", {}, 1, cell::toggle);
    cell::addParam(d, "input", "INPUT", "INSERT", -12.0f, 24.0f, 0.0f);
    cell::addParam(d, "output", "OUTPUT", "INSERT", -24.0f, 12.0f, 0.0f);
    for (const char* id : {"in", "out", "clip.a", "clip.b", "high.a", "high.b", "rail"}) cell::addMeter(d, id, cell::level);
}

class Maximizer final : public cell::Processor {
public:
    Maximizer()
    {
        cell::Descriptor d{};
        describe(d);
        for (int i = 0; i < valueCount; ++i) v[i] = d.params[i].def;
    }
    void prepare(float sampleRate) override
    {
        rate = sampleRate > 0.0f ? sampleRate : 48000.0;
        smooth = static_cast<float>(1.0 - std::exp(-1.0 / (0.005 * rate)));
        for (bbe362::Oversampler& o : fine) o.prepare(rate, 2, 20000.0);
        controls();
        unit.prepare(rate, 2);
        settle();
    }
    void reset() override
    {
        controls();
        unit.reset();
        settle();
    }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < valueCount; ++i)
            if (std::isfinite(values[i])) v[i] = values[i];
        controls();
        const bool on = v[vPower] > 0.5f;
        if (on != unit.on()) on ? unit.powerOn() : unit.powerOff();
    }
    void process(const cell::Io& io) override
    {
        const unsigned int n = std::min(io.frames, static_cast<unsigned int>(cell::maxFrames));
        float peak = 0.0f;
        for (std::size_t c = 0; c < 2; ++c)
            for (unsigned int i = 0; i < n; ++i) {
                const float x = std::isfinite(io.in[c][i]) ? io.in[c][i] : 0.0f;
                peak = std::max(peak, std::fabs(x));
                dry[c][i] = sound[c][i] = x;
            }
        m[mIn] = std::max(m[mIn], peak);
        float* both[2] = {sound[0].data(), sound[1].data()};
        const bool silent = peak < quiet;
        if (silent && awake <= 0.0f) {
            unit.idle(both, 2, static_cast<int>(n));   // its lamps and rails move on; its hiss is not heard
            for (unsigned int c = 0; c < 2; ++c) std::fill(io.out[c], io.out[c] + n, 0.0f);
            lamps();
            return;
        }
        unit.process(both, 2, static_cast<int>(n));
        still = silent && unit.restful(2) ? still + n : 0;
        const bool resting = still > static_cast<unsigned int>(0.1 * rate);
        const float toAwake = resting ? 0.0f : 1.0f, step = resting ? -1.0f / 1024.0f : 1.0f / 32.0f;
        const float toWet = static_cast<float>(unit.rails()), toGain = wantedGain();
        for (unsigned int i = 0; i < n; ++i) {
            wet = std::fabs(toWet - wet) < 1e-5f ? toWet : wet + (toWet - wet) * smooth;
            gain = std::fabs(toGain - gain) < 1e-5f ? toGain : gain + (toGain - gain) * smooth;
            if (awake != toAwake) awake = std::clamp(awake + step, 0.0f, 1.0f);
            for (std::size_t c = 0; c < 2; ++c) {
                double two[8];
                fine[c].up(static_cast<double>(dry[c][i]), two);   // the unit's own filters: the same phase
                const float straight = static_cast<float>(fine[c].down(two));
                float y = sound[c][i] * gain * wet;
                if (wet < 1.0f) y += straight * (1.0f - wet);
                io.out[c][i] = y * awake;
                m[mOut] = std::max(m[mOut], std::fabs(io.out[c][i]));
            }
        }
        lamps();
    }
    void readMeters(float* to, int count) override
    {
        if (count < meterCount) return;
        m[mRail] = static_cast<float>(unit.rails());
        std::copy(m.begin(), m.end(), to);
        m.fill(0.0f);
    }
    void paramText(int index, float value, char* out, std::size_t size) const override
    {
        const double x = static_cast<double>(value);
        if (index == vLo || index == vProcess) std::snprintf(out, size, "%.1f", 1.0 + 8.0 * x);   // the front's nine dots
        else if (index == vInput || index == vOutput) std::snprintf(out, size, "%+.1f dB", x);
        else cell::Processor::paramText(index, value, out, size);
    }

private:
    void controls()
    {
        unit.setControls({static_cast<double>(v[vLo]), static_cast<double>(v[vProcess]), v[vFunction] > 0.5f});
        unit.setInputGainDb(static_cast<double>(v[vInput]));
    }
    /// @brief After the unit's reset, which leaves it on: POWER as set, and nothing gliding.
    void settle()
    {
        if (v[vPower] < 0.5f) unit.setOff();
        for (bbe362::Oversampler& o : fine) o.reset();
        wet = static_cast<float>(unit.rails());
        gain = wantedGain();
        awake = 1.0f;
        still = 0;
    }
    float wantedGain() const { return v[vOutput] == 0.0f ? 1.0f : std::pow(10.0f, v[vOutput] / 20.0f); }
    void lamps()
    {
        for (int side = 0; side < 2; ++side) {
            const auto top = [&](int id, float x) { m[static_cast<std::size_t>(id + side)] = std::max(m[static_cast<std::size_t>(id + side)], x); };
            top(mClipA, static_cast<float>(unit.clipLed(side)));
            // how far the detector opens the high band, whatever PROCESS makes of it
            top(mHighA, static_cast<float>(bbe362::Channel::lawOf(unit.channel(side).detector()) * unit.rails()));
        }
    }

    bbe362::Unit unit;
    std::array<bbe362::Oversampler, 2> fine;       ///< The dry sound's way through the same filters
    std::array<std::array<float, cell::maxFrames>, 2> dry{}, sound{};
    double rate = 48000.0;
    float smooth = 0.01f, gain = 1.0f, wet = 1.0f, awake = 1.0f;
    unsigned int still = 0;
    std::array<float, meterCount> m{};
    float v[valueCount] = {};
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Maximizer>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
