/// @file test_groove.cpp
/// @brief GROOVE: the presets' tables, what they and HUMANIZE do to a track's steps, the make-up gain.
#include "DRUMS/Track.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    fails += !ok;
}
static bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }
static bool same(const Track::Step& a, const Track::Step& b)
{
    return a.on == b.on && a.level == b.level && a.pitch == b.pitch && a.cutoff == b.cutoff && a.reso == b.reso && a.decay == b.decay &&
           a.ratchet == b.ratchet && a.nudge == b.nudge;
}
static int number(const char* name)
{
    for (int i = 0; i < groove::presetCount(); ++i)
        if (std::strcmp(groove::presetName(i), name) == 0) return i;
    std::printf("no preset %s\n", name);
    ++fails;
    return 0;
}

int main()
{
    using namespace groove;
    // the tables
    {
        bool names = true, ranges = true, swings = true, filed = true;
        std::set<std::string> seen;
        std::set<int> used;
        for (int p = 0; p < presetCount(); ++p) {
            names = names && seen.insert(presetName(p)).second;
            swings = swings && presetSwing(p) >= 50 && presetSwing(p) <= 75;
            filed = filed && presetGroup(p) >= 0 && presetGroup(p) < groupCount();
            used.insert(presetGroup(p));
            for (const Track::Division& d : Track::divisions)
                for (int s = 0; s < Track::maxSteps; ++s) {
                    const Point c = curve(p, s, d.ticksPerStep);
                    ranges = ranges && c.level > 0.0f && c.level <= 1.0f && std::fabs(c.decay) <= 0.6f && std::fabs(c.time) <= 0.5f && c.tone <= 0.0f;
                }
        }
        ck("every preset has its own name", names);
        ck("a group, and every group a preset", filed && static_cast<int>(used.size()) == groupCount());
        ck("a swing SWING can have, and values in range at every division", swings && ranges);
        ck("OFF is the first", std::strcmp(presetName(0), "OFF") == 0 && !Settings().on());
    }

    Track t("t", 1, 1);
    for (int s = 0; s < 16; ++s) t.setStep(s, true);
    t.stepAt(3).level = 0.5f;
    t.stepAt(3).decay = 0.3f;
    t.stepAt(5).nudge = -0.2f;
    t.stepAt(6).ratchet = 3;

    const auto untouched = [&] {
        for (int s = 0; s < 16; ++s)
            if (!same(t.playing(s, s * 6), t.stepAt(s))) return false;
        return t.grooveGain() == 1.0f;
    };
    ck("OFF: the steps as they are", untouched());
    t.groove().v[preset] = static_cast<float>(number("8TH PUMP"));
    t.groove().v[amount] = 0.0f;
    ck("AMOUNT at 0: as they are, HUMANIZE or not", untouched());

    // the curve alone
    t.groove().v[amount] = 1.0f;
    t.groove().v[human] = 0.0f;
    ck("8TH PUMP: 100, 50, 80 % on the steps at full", near(t.playing(0, 0).level, 1.0f) && near(t.playing(1, 6).level, 0.5f) && near(t.playing(2, 12).level, 0.8f));
    ck("the step's own level and decay count in", near(t.playing(3, 18).level, 0.2f) && near(t.playing(3, 18).decay, 0.3f - 0.36f));
    ck("a soft hit is darker, an accent is not", t.playing(1, 6).cutoff < -0.1f && t.playing(0, 0).cutoff == 0.0f);
    ck("nudge, ratchet and the steps themselves are left alone", near(t.playing(5, 30).nudge, -0.2f) && t.playing(6, 36).ratchet == 3 && t.stepAt(1).level == 1.0f);
    t.groove().v[decay] = -1.0f;
    ck("DECAY the other way round", t.playing(1, 6).decay > 0.2f);
    t.groove().v[decay] = 1.0f;
    t.groove().v[amount] = 1.5f;
    ck("more than 100 %: deeper, and never silent", near(t.playing(1, 6).level, 0.25f) && t.playing(3, 18).level > 0.0f);
    t.groove().v[amount] = 1.0f;

    // divisions: the sixteenth a step falls on
    t.groove().v[preset] = static_cast<float>(number("BACKBEAT"));
    t.setDivision(5);   // 1/4
    ck("BACKBEAT on quarters: 2 and 4", near(t.playing(1, 24).level, 1.0f) && near(t.playing(3, 72).level, 0.5f) && t.playing(0, 0).level < 0.4f);
    t.setDivision(0);   // 1/32
    ck("on 1/32s: the second of two softer", near(t.playing(8, 24).level, 1.0f) && near(t.playing(9, 27).level, 0.7f));
    t.setDivision(Track::defaultDivision);

    // HUMANIZE
    t.groove().v[preset] = static_cast<float>(number("FLAT"));
    t.groove().v[human] = 1.0f;
    const auto bar = [&](int b) {
        std::array<Track::Step, 16> out;
        for (int s = 0; s < 16; ++s) out[static_cast<std::size_t>(s)] = t.playing(s, b * barTicks + s * 6);
        return out;
    };
    const auto alike = [&](int a, int b) {
        const auto x = bar(a), y = bar(b);
        for (std::size_t s = 0; s < 16; ++s)
            if (!same(x[s], y[s])) return false;
        return true;
    };
    t.groove().v[loop] = 0;
    ck("LOOP 1 BAR: every bar the same", alike(0, 1) && alike(0, 7));
    t.groove().v[loop] = 2;
    ck("4 BARS: four that differ, then again", !alike(0, 1) && !alike(1, 3) && alike(1, 5));
    t.groove().v[loop] = 3;
    ck("NEVER: not again", !alike(0, 4) && !alike(0, 8));
    ck("but the same played from the start", alike(3, 3));
    t.groove().v[loop] = 0;
    const auto before = bar(0);
    t.groove().v[seed] = 1234;
    bool other = false, sane = true;
    float widest = 0.0f;
    for (std::size_t s = 0; s < 16; ++s) {
        const Track::Step now = bar(0)[s];
        other = other || !same(before[s], now);
        sane = sane && now.level > 0.0f && now.level <= 1.0f && std::fabs(now.decay) <= 1.0f && std::fabs(now.nudge) <= 0.5f;
        widest = std::max(widest, std::fabs(now.nudge - t.stepAt(static_cast<int>(s)).nudge));
    }
    ck("DICE: another player", other);
    ck("in range, and moved in time but not by more than a quarter step", sane && widest > 0.02f && widest <= 0.25f);

    // every preset, everything up: a step stays within what it may be
    {
        bool ok = true;
        for (int p = 0; p < presetCount(); ++p) {
            t.groove().v = {static_cast<float>(p), 1.5f, 1, -1, 1, 1, 1, 3, 77, 1};
            for (int s = 0; s < 640; ++s) {
                const Track::Step now = t.playing(s % 16, s * 6);
                ok = ok && now.level > 0.0f && now.level <= 1.0f && std::fabs(now.decay) <= 1.0f && std::fabs(now.cutoff) <= 1.0f && std::fabs(now.nudge) <= 0.5f;
            }
        }
        ck("every preset at full tilt stays in range", ok);
    }

    // the make-up gain
    {
        Track m("m", 1, 1);
        m.groove().v[preset] = static_cast<float>(number("8TH PUMP"));
        ck("no steps: no make-up", m.grooveGain() == 1.0f);
        for (int s = 0; s < 16; ++s) m.setStep(s, true);
        const float all = m.grooveGain();
        ck("16 steps: what the accents took, under 6 dB", all > 1.2f && all < 2.0f);
        for (int s = 0; s < 16; ++s) m.setStep(s, s % 4 == 0);
        ck("only accented steps: none", near(m.grooveGain(), 1.0f));
        m.groove().v[preset] = static_cast<float>(number("BACKBEAT"));
        for (int s = 0; s < 16; ++s) m.setStep(s, s % 4 == 1);
        ck("only soft ones: 6 dB at most", near(m.grooveGain(), 2.0f));
        m.groove().v[makeup] = 0.0f;
        ck("MAKE-UP off", m.grooveGain() == 1.0f);
    }

    std::printf(fails ? "\n%d FAILED\n" : "\ntest_groove: all passed\n", fails);
    return fails ? 1 : 0;
}
