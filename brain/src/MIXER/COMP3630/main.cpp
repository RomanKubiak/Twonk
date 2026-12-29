/// @file main.cpp
/// @brief comp3630: the Alesis 3630, a dual compressor/limiter with gate, as a cell. Its circuit is
///        lemus's a3630 (upstream/, AGPL-3.0), run at twice the core's rate.
///
/// Channel A is the left side, B the right; STEREO LINK gives both A's controls. SIDECHAIN EXTERNAL
/// plugs the slot's sidechain (inputs 2-3) into both SIDE CHAIN jacks; silence while no track is named.
///
/// Added for an insert: INPUT, a gain in front of the unit; MIX, against the dry sound, which goes
/// through the same half-band filters so the two stay in phase; POWER off passes the dry sound as
/// the rails fall instead of going silent; and once the unit has settled on silence it rests, its
/// hiss faded out, so an unused slot costs next to nothing and gives true silence.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>

#include "runtime/Cell.hpp"
#include "a3630/core/unit.h"

namespace {

enum Knob { kThreshold, kRatio, kAttack, kRelease, kOutput, kGate, kRate, kDetector, kKnee, kMeter, kBypass, perChannel };
enum Value { vLink = 2 * perChannel, vSidechain, vLevel, vPower, vInput, vMix, valueCount };
enum MeterId { mIn, mOut, mReductionA, mReductionB, mLevelA, mLevelB, mOpenA, mOpenB, mCloseA, mCloseB, mRail, meterCount };

constexpr float quiet = 1e-6f;   ///< -120 dBFS: under the unit's own hiss
constexpr double fullRail = 15.0;

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "comp3630");
    d.instances = 1;
    cell::setCategory(d, "compressor");
    cell::setAudio(d, 4, 2, 2, 1);   // the slot's pair, and the sidechain's
    for (const char side : {'a', 'b'}) {
        const char group[] = {'C', 'H', 'A', 'N', 'N', 'E', 'L', ' ', static_cast<char>(side - 'a' + 'A'), '\0'};
        char id[16];
        const auto named = [&](const char* what) {
            std::snprintf(id, sizeof id, "%c.%s", side, what);
            return id;
        };
        cell::addParam(d, named("thresh"), "THRESHOLD", group, 0.0f, 1.0f, 0.6f);
        cell::addParam(d, named("ratio"), "RATIO", group, 0.0f, 1.0f, 0.5f);
        cell::addParam(d, named("attack"), "ATTACK", group, 0.0f, 1.0f, 0.4f);
        cell::addParam(d, named("release"), "RELEASE", group, 0.0f, 1.0f, 0.4f);
        cell::addParam(d, named("output"), "OUTPUT", group, 0.0f, 1.0f, 0.5f);
        cell::addParam(d, named("gate"), "GATE THRESH", group, 0.0f, 1.0f, 0.0f);
        cell::addParam(d, named("rate"), "GATE RATE", group, 0.0f, 1.0f, 0.5f);
        cell::addOption(d, named("detector"), "DETECTOR", group, {"RMS", "PEAK"}, 0, cell::toggle);
        cell::addOption(d, named("knee"), "KNEE", group, {"SOFT", "HARD"}, 0, cell::toggle);
        cell::addOption(d, named("meter"), "DISPLAY", group, {"OUTPUT", "INPUT"}, 0, cell::toggle);
        cell::addOption(d, named("bypass"), "BYPASS", group, {"COMP", "BYPASS"}, 0, cell::toggle);
    }
    cell::addOption(d, "link", "STEREO LINK", "UNIT", {"DUAL MONO", "LINKED"}, 1, cell::toggle);
    cell::addOption(d, "sidechain", "SIDECHAIN", "UNIT", {"INTERNAL", "EXTERNAL"}, 0, cell::toggle);
    cell::addOption(d, "level", "LEVEL", "UNIT", {"+4 dBu", "-10 dBV"}, 0, cell::toggle);
    cell::addOption(d, "power", "POWER", "UNIT", {}, 1, cell::toggle);
    cell::addParam(d, "input", "INPUT", "INSERT", -24.0f, 24.0f, 0.0f);
    cell::addParam(d, "mix", "MIX", "INSERT", 0.0f, 1.0f, 1.0f);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
    for (const char* id : {"gr.a", "gr.b", "io.a", "io.b", "open.a", "open.b", "close.a", "close.b", "rail"}) cell::addMeter(d, id, cell::level);
}

class Comp final : public cell::Processor {
public:
    Comp()
    {
        cell::Descriptor d{};
        describe(d);
        for (int i = 0; i < valueCount; ++i) v[i] = d.params[i].def;
    }
    void prepare(float sampleRate) override
    {
        rate = sampleRate > 0.0f ? sampleRate : 48000.0;
        fresh.setControls(controls());
        fresh.powerOn();
        fresh.prepare(rate, 2);   // warm: a slot being filled is not a power-on
        for (a3630::Oversampler& o : fine) o.prepare(rate, 2, 20000.0);
        smooth = static_cast<float>(1.0 - std::exp(-1.0 / (0.005 * rate)));
        reset();
    }
    void reset() override
    {
        // settling the circuit takes seconds of its time: that was done once, in prepare
        unit = fresh;
        unit.setControls(controls());
        powered = v[vPower] > 0.5f;
        if (!powered) unit.setCold();
        for (a3630::Oversampler& o : fine) o.reset();
        gain = wantedGain();
        wet = wantedWet();
        awake = 1.0f;
        asleep = false;
        still = 0;
    }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < valueCount; ++i)
            if (std::isfinite(values[i])) v[i] = values[i];
        const a3630::Controls c = controls();
        const bool on = v[vPower] > 0.5f;
        if (c == unit.controls() && on == powered) return;
        wake();
        unit.setControls(c);
        if (on != powered) on ? unit.powerOn() : unit.powerOff();
        powered = on;
    }
    void process(const cell::Io& io) override
    {
        const unsigned int n = std::min(io.frames, static_cast<unsigned int>(cell::maxFrames));
        const bool external = v[vSidechain] > 0.5f;
        float peak = 0.0f, key = 0.0f;
        const float toGain = wantedGain();
        for (unsigned int i = 0; i < n; ++i) {
            gain += (toGain - gain) * smooth;
            for (std::size_t c = 0; c < 2; ++c) {
                const float x = std::isfinite(io.in[c][i]) ? io.in[c][i] : 0.0f;
                peak = std::max(peak, std::fabs(x));
                dry[c][i] = x;
                sound[c][i] = std::fabs(gain - 1.0f) < 1e-5f ? x : x * gain;
                if (external) key = std::max(key, std::fabs(io.in[2 + c][i]));
            }
        }
        m[mIn] = std::max(m[mIn], peak);
        const bool silent = peak < quiet && !(key >= quiet);
        if (asleep && silent) {
            slept += n;
            for (unsigned int c = 0; c < 2; ++c) std::fill(io.out[c], io.out[c] + n, 0.0f);
            return;
        }
        wake();
        unit.process(sound[0].data(), sound[1].data(), sound[0].data(), sound[1].data(), static_cast<int>(n), external ? io.in[2] : nullptr,
                     external ? io.in[3] : nullptr);
        // settled for a tenth of a second in all since the sound stopped; not in one piece, as its own hiss
        // keeps the level display's rectifier trembling about what settled() allows
        if (!silent) still = 0;
        else if (unit.settled()) still += n;
        const bool resting = still > static_cast<unsigned int>(0.1 * rate);
        const float toAwake = resting ? 0.0f : 1.0f, step = resting ? -1.0f / 1024.0f : 1.0f / 32.0f;
        const float toWet = wantedWet();
        for (unsigned int i = 0; i < n; ++i) {
            wet = std::fabs(toWet - wet) < 1e-5f ? toWet : wet + (toWet - wet) * smooth;
            if (awake != toAwake) awake = std::clamp(awake + step, 0.0f, 1.0f);
            for (std::size_t c = 0; c < 2; ++c) {
                double two[8];
                fine[c].up(static_cast<double>(dry[c][i]), two);   // the unit's own filters: the same phase
                const float straight = static_cast<float>(fine[c].down(two));
                float y = sound[c][i] * wet;
                if (wet < 1.0f) y += straight * (1.0f - wet);
                io.out[c][i] = y * awake;
                m[mOut] = std::max(m[mOut], std::fabs(io.out[c][i]));
            }
        }
        if (awake <= 0.0f) {
            asleep = true;
            slept = 0;
            unit.beginSleep();
        }
        lamps();
    }
    void readMeters(float* to, int count) override
    {
        if (count < meterCount) return;
        m[mRail] = static_cast<float>(unit.rail() / fullRail);
        std::copy(m.begin(), m.end(), to);
        m.fill(0.0f);
    }
    void paramText(int index, float value, char* out, std::size_t size) const override
    {
        const double x = static_cast<double>(value);
        const auto time = [&](double s) {
            if (s >= 0.9995) std::snprintf(out, size, "%.1f s", s);
            else std::snprintf(out, size, s < 0.00995 ? "%.1f ms" : "%.0f ms", s * 1000.0);
        };
        if (index == vInput) std::snprintf(out, size, "%+.1f dB", x);
        else if (index == vMix) std::snprintf(out, size, "%.0f%%", x * 100.0);
        else if (index >= 2 * perChannel) cell::Processor::paramText(index, value, out, size);
        else switch (index % perChannel) {
            case kThreshold: std::snprintf(out, size, "%+.1f dBu", a3630::thresholdDbu(x)); return;
            case kRatio: {
                const double r = a3630::ratioValue(x);
                if (r >= 100.0) std::snprintf(out, size, "INF:1");
                else std::snprintf(out, size, "%.1f:1", r);
                return;
            }
            case kAttack: time(a3630::attackTau(x)); return;
            case kRelease: time(a3630::releaseTau(x)); return;
            case kOutput: std::snprintf(out, size, "%+.1f dB", a3630::outputDb(x)); return;
            case kGate: {
                const double db = a3630::gateThresholdDbu(x);
                if (std::isinf(db)) std::snprintf(out, size, "OFF");
                else std::snprintf(out, size, "%+.0f dBu", db);
                return;
            }
            case kRate: time(a3630::gateRateTau(x)); return;
            default: cell::Processor::paramText(index, value, out, size); return;
            }
    }

private:
    a3630::Controls controls() const
    {
        a3630::Controls c;
        for (int side = 0; side < 2; ++side) {
            const float* k = v + side * perChannel;
            a3630::ChannelControls& to = c.ch[side];
            to.threshold = static_cast<double>(k[kThreshold]);
            to.ratio = static_cast<double>(k[kRatio]);
            to.attack = static_cast<double>(k[kAttack]);
            to.release = static_cast<double>(k[kRelease]);
            to.output = static_cast<double>(k[kOutput]);
            to.gateThreshold = static_cast<double>(k[kGate]);
            to.gateRate = static_cast<double>(k[kRate]);
            to.peak = k[kDetector] > 0.5f;
            to.softKnee = k[kKnee] < 0.5f;
            to.monitorOutput = k[kMeter] < 0.5f;
            to.bypass = k[kBypass] > 0.5f;
            to.minus10 = v[vLevel] > 0.5f;
            to.sideChain = v[vSidechain] > 0.5f;
        }
        c.link = v[vLink] > 0.5f;
        return c;
    }
    float wantedGain() const { return v[vInput] == 0.0f ? 1.0f : std::pow(10.0f, v[vInput] / 20.0f); }
    /// @brief MIX, and none of the unit as its rails go: POWER off passes the dry sound.
    float wantedWet() const { return std::clamp(v[vMix], 0.0f, 1.0f) * static_cast<float>(std::clamp(unit.rail() / fullRail, 0.0, 1.0)); }
    void wake()
    {
        if (!asleep) return;
        unit.endSleep(slept);
        asleep = false;
        still = 0;
    }
    /// @brief The ladders as how many of their twelve LEDs are lit (a part of one: it flickers).
    void lamps()
    {
        for (int side = 0; side < 2; ++side) {
            const a3630::Lamps& l = unit.lamps(side);
            float reduction = 0.0f, level = 0.0f;
            for (const float x : l.gr) reduction += x;
            for (const float x : l.io) level += x;
            const auto top = [&](int id, float x) { m[static_cast<std::size_t>(id + side)] = std::max(m[static_cast<std::size_t>(id + side)], x); };
            top(mReductionA, reduction);
            top(mLevelA, level);
            top(mOpenA, l.open);
            top(mCloseA, l.close);
        }
    }

    a3630::Unit unit, fresh;                       ///< The one that plays; one settled in prepare, to start from
    std::array<a3630::Oversampler, 2> fine;        ///< The dry sound's way through the same filters
    std::array<std::array<float, cell::maxFrames>, 2> dry{}, sound{};
    double rate = 48000.0;
    float smooth = 0.01f, gain = 1.0f, wet = 1.0f, awake = 1.0f;
    bool powered = true, asleep = false;
    unsigned int still = 0;
    std::int64_t slept = 0;
    std::array<float, meterCount> m{};
    float v[valueCount] = {};
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Comp>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
