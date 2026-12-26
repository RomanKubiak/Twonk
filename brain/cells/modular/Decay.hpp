#pragma once

#include <sys/random.h>

#include "Dsp.hpp"
#include "Rack.hpp"

/// @file Decay.hpp
/// @brief DECAY: a radioactive source before a Geiger tube. Each click is a decay; from the waits between them come a CV
///        and six patterns. After the idea of Nervous Squirrel's Ore-Some Volts, which has a real jar of uranium ore.
///
/// A nucleus does not age: n of them with a half-life T decay n ln2 / T times a second, at any moment, whatever has been.
/// So the wait for the next is -ln(chance) over that rate. It is done decay by decay, not by an average, chains included.
/// The chances are the kernel's (getrandom): the brain's has the chip's own noise generator in it.
namespace rack {

class Decay final : public Module {
public:
    enum Knob { amount, distance, speed, range, offset, glide };
    enum Setting { source, background, hold, automatic, fill };
    enum In { iCloser, iRefill, iClicks };
    enum Out { oClick, oCv, oPattern, oFirst = oPattern + 6, oLeft = oFirst + 3 };
    static constexpr double high = 8.0;                ///< The pulses, V.
    static constexpr double dead = 1e-4;               ///< What the tube does not see after a click, s.
    static constexpr double perSecond = 0.3;           ///< The background's clicks.
    static constexpr int sources = 6;
    struct Isotope {
        const char* name;
        std::array<double, 3> halfLife;                ///< s, each what the one before turns into; 0: none, or the ore's for ever
    };
    static constexpr std::array<Isotope, sources> isotopes{{
        {"URANIUM ORE", {0, 0, 0}},
        {"BARIUM-137M", {153.1, 0, 0}},
        {"FLUORINE-18", {6586, 0, 0}},
        {"TECHNETIUM-99M", {21624, 0, 0}},
        {"THORON CHAIN", {55.6, 0.145, 38304}},        // radon-220, polonium-216, lead-212
        {"RADON CHAIN", {1624, 1194, 1.64e-4}},        // lead-214, bismuth-214, polonium-214: a radon's daughters
    }};
    /// @brief The six patterns: how long the first, the second and the third of three waits are among themselves (2: the longest).
    static constexpr int patterns[6][3] = {{2, 0, 1}, {2, 1, 0}, {1, 2, 0}, {1, 0, 2}, {0, 2, 1}, {0, 1, 2}};

    unsigned clicks = 0;       ///< All there were, for the panel.
    double each = 0.0;         ///< Clicks a second, lately.

    static double activity(double k) { return std::pow(10.0, 5.0 * k - 1.0); }           ///< A fresh sample's decays a second.
    static double centimetres(double k) { return 30.0 * k * k; }
    static double faster(double k) { return std::pow(10.0, 4.0 * k - 1.0); }
    /// @brief The share of the decays a tube of 2 cm sees, that sees all of them when it touches.
    static double seen(double cm) { return 1.0 - cm / std::sqrt(cm * cm + 4.0); }

    void prepare(double r) override { rate = r, clear(); }
    void clear() override
    {
        out = {}, now = 0.0, last = -1e18, count = 0, waits = {};
        target = cv = 0.0, each = 0.0, lit = -1, refilled = heard = false;
        for (Pulse& p : pulses) p = {};
        left = wait();
        put();
    }
    void set(const float* k, const float* s) override
    {
        const auto on = [s](int i) { return static_cast<int>(std::lround(s[i])); };
        const std::array<double, 4> is{static_cast<double>(k[amount]), static_cast<double>(k[speed]), static_cast<double>(on(source)), static_cast<double>(on(fill))};
        near = static_cast<double>(k[distance]), span = static_cast<double>(k[range]), base = static_cast<double>(k[offset]);
        const double t = 10.0 * std::pow(static_cast<double>(k[glide]), 3.0);
        follow = t < 1e-4 ? 1.0 : 1.0 - std::exp(-1.0 / (t * rate));
        around = on(background) == 1 ? perSecond : 0.0, gates = on(hold) == 1, again = on(automatic) == 1;
        aim();
        if (is != sample_) sample_ = is, put();   // another sample, or the same anew
    }
    void sample(int) override
    {
        // --- a new sample: by a trigger, or as the last is spent ---
        if (in[iRefill] > 1.0) {
            if (!refilled) put();
            refilled = true;
        } else if (in[iRefill] < 0.5) refilled = false;
        const double see = has(iCloser) ? seen(centimetres(std::clamp(near - in[iCloser] * 0.1, 0.0, 1.0))) : share;

        each *= fade;
        if (has(iClicks)) {   // a real counter, or anything: its clicks
            if (in[iClicks] > 1.0 && !heard && now - last > 0.001 * rate) click(now);
            heard = in[iClicks] > (heard ? 0.5 : 1.0);
        } else {
            // --- what decays in this sample: each at its own moment ---
            double at = 0.0;
            for (int most = 0; most < 32; ++most) {
                std::array<double, 4> r{};
                double all = around;
                for (std::size_t i = 0; i < 3; ++i) all += r[i] = ore ? (i == 0 ? fresh : 0.0) : nuclei[i] * odds[i];
                all /= rate;
                if (left > all * (1.0 - at)) {
                    left -= all * (1.0 - at);
                    break;
                }
                at += left / all, left = wait();
                double which = chance() * all * rate;
                std::size_t i = 0;
                while (i < 3 && which > r[i]) which -= r[i++];
                if (i == 3) {
                    if (around > 0.0) click(now + at);   // not the sample's: from the room
                    continue;
                }
                if (r[i] <= 0.0) continue;
                if (!ore) {
                    nuclei[i] -= 1.0;
                    if (i < 2 && odds[i + 1] > 0.0) nuclei[i + 1] += 1.0;
                }
                if (chance() <= see && click(now + at)) pulses[7 + i].fire(length);
            }
            if (again && !ore && nuclei[0] * odds[0] + nuclei[1] * odds[1] + nuclei[2] * odds[2] < 0.01 * fresh) put();
        }
        now += 1.0;

        cv += (target - cv) * follow;
        out[oClick] = pulses[0].next();
        out[oCv] = std::clamp(base + span * cv, -5.0, 10.0);
        for (std::size_t p = 0; p < 6; ++p) {
            const double x = pulses[1 + p].next();
            out[oPattern + p] = gates ? (lit == static_cast<int>(p) ? high : 0.0) : x;
        }
        for (std::size_t i = 0; i < 3; ++i) out[oFirst + i] = pulses[7 + i].next();
        out[oLeft] = ore ? 10.0 : 10.0 * nuclei[0] / first;
    }
    bool text(bool isKnob, int index, float value, char* to, std::size_t size) const override
    {
        if (!isKnob) return false;
        const double v = static_cast<double>(value);
        switch (index) {
        case amount: std::snprintf(to, size, activity(v) < 9.95 ? "%.1f /S" : "%.0f /S", activity(v)); return true;
        case distance:
            if (centimetres(v) < 0.05) std::snprintf(to, size, "CONTACT");
            else std::snprintf(to, size, "%.1f CM", centimetres(v));
            return true;
        case speed: std::snprintf(to, size, faster(v) < 9.95 ? "X %.1f" : "X %.0f", faster(v)); return true;
        case glide: {
            const double t = 10.0 * v * v * v;
            if (t < 1e-4) std::snprintf(to, size, "OFF");
            else std::snprintf(to, size, t < 1.0 ? "%.0f MS" : "%.1f S", t < 1.0 ? t * 1000.0 : t);
            return true;
        }
        default: return false;
        }
    }

private:
    struct Pulse {
        int left = 0;
        bool dip = false, up = false;
        void fire(int samples) { dip = up, left = samples; }   // one on another: down for a sample between them
        double next()
        {
            if (dip) return dip = up = false, 0.0;
            up = left > 0;
            return up ? --left, high : 0.0;
        }
    };
    double chance()   ///< Over 0, up to 1.
    {
        if (drawn >= pool.size()) {
            if (getrandom(pool.data(), sizeof pool, 0) != static_cast<ssize_t>(sizeof pool)) {   // (never: 256 bytes always come)
                for (std::uint64_t& x : pool) spare = spare * 6364136223846793005u + 1442695040888963407u, x = spare;
            }
            drawn = 0;
        }
        return static_cast<double>((pool[drawn++] >> 11) + 1) * 0x1p-53;
    }
    double wait() { return -std::log(chance()); }
    void aim()
    {
        share = seen(centimetres(near)), length = static_cast<int>(0.02 * rate), fade = std::exp(-1.0 / (3.0 * rate));
    }
    void put()   ///< A fresh sample.
    {
        const Isotope& is = isotopes[static_cast<std::size_t>(std::clamp(static_cast<int>(sample_[2]), 0, sources - 1))];
        fresh = activity(sample_[0]), ore = is.halfLife[0] <= 0.0, nuclei = {};
        for (std::size_t i = 0; i < 3; ++i) odds[i] = is.halfLife[i] > 0.0 ? 0.693147180559945 * faster(sample_[1]) / is.halfLife[i] : 0.0;
        first = ore ? 1.0 : std::max(1.0, std::round(fresh / odds[0]));
        nuclei[0] = first;
    }
    bool click(double at)
    {
        if (at - last < dead * rate) return false;
        waits = {waits[1], waits[2], at - last}, last = at;
        ++clicks, count = std::min(count + 1, 4), each += 1.0 / 3.0;
        pulses[0].fire(static_cast<int>(0.002 * rate));
        if (count >= 3) target = waits[1] / (waits[1] + waits[2]);   // where the middle one of three is
        if (count >= 4) {
            const auto rank = [this](std::size_t i) { return (waits[i] > waits[(i + 1) % 3] ? 1 : 0) + (waits[i] > waits[(i + 2) % 3] ? 1 : 0); };
            for (int p = 0; p < 6; ++p)
                if (rank(0) == patterns[p][0] && rank(1) == patterns[p][1]) lit = p, pulses[static_cast<std::size_t>(1 + p)].fire(length);
        }
        return true;
    }

    double rate = 48000.0;
    // the sample
    std::array<double, 4> sample_{0.4, 0.25, 0.0, 0.0};
    std::array<double, 3> nuclei{}, odds{};            ///< How many there are, each one's chance a second.
    double fresh = 10.0, first = 1.0;
    bool ore = true;
    // the tube
    double near = 0.0, share = 1.0, around = perSecond;
    double left = 1.0, now = 0.0, last = -1e18;        ///< Of the wait for the next decay; samples.
    std::array<double, 3> waits{};
    int count = 0, lit = -1, length = 960;
    std::array<Pulse, 10> pulses{};                    ///< The click, the patterns, the chain's three.
    double span = 5.0, base = 0.0, follow = 1.0, target = 0.0, cv = 0.0, fade = 1.0;
    bool gates = false, again = false, refilled = false, heard = false;
    std::array<std::uint64_t, 32> pool{};
    std::size_t drawn = 32;
    std::uint64_t spare = 1;
};

inline Panel decayPanel()
{
    return {"dc",
            {{"amount", "SAMPLE", 0, 1, 0.3f}, {"dist", "DISTANCE", 0, 1, 0}, {"speed", "TIME", 0, 1, 0.25f}, {"range", "RANGE", 0, 10, 5, {}, "%.1f V"}, {"offset", "OFFSET", -5, 5, 0, {}, "%+.1f V"}, {"glide", "GLIDE", 0, 1, 0}},
            {{"source", "SOURCE", 0, 5, 0, {"URANIUM ORE", "BARIUM-137M", "FLUORINE-18", "TECHNETIUM-99M", "THORON CHAIN", "RADON CHAIN"}}, {"room", "BACKGROUND", 0, 1, 1, {"OFF", "ON"}},
             {"hold", "PATTERNS", 0, 1, 0, {"TRIGGERS", "GATES"}}, {"auto", "WHEN SPENT", 0, 1, 0, {"STAYS", "REFILLS"}}, {"fill", "REFILL", 0, 1, 0, {"I", "II"}}},
            {{"closer", "CLOSER"}, {"refill", "REFILL"}, {"clicks", "CLICKS"}},
            {{"click", "CLICK"}, {"cv", "CV"}, {"p1", "LSM"}, {"p2", "LMS"}, {"p3", "MLS"}, {"p4", "MSL"}, {"p5", "SLM"}, {"p6", "SML"}, {"d1", "1ST"}, {"d2", "2ND"}, {"d3", "3RD"}, {"left", "LEFT"}}};
}

}  // namespace rack
