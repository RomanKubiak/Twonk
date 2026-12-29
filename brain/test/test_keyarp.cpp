// The keyboards' arpeggiator: what each mode and scale plays, the steps on the transport's
// divisions, FREE from 0.1 Hz, and that no note is left on.
#include "NOTES/KeyArp.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-70s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

struct Log : KeyArp::Out {
    struct E { int note; std::int64_t frame; bool on; };
    std::vector<E> all;
    std::int64_t now = 0, far = 0;
    void on(const KeyArp&, int n, int, std::uint64_t f) override { put(n, f, true); }
    void off(const KeyArp&, int n, std::uint64_t f) override { put(n, f, false); }
    void put(int n, std::uint64_t f, bool o)
    {
        const std::int64_t at = f ? static_cast<std::int64_t>(f) : now;
        far = std::max(far, at - now);
        all.push_back({n, at, o});
    }
    std::vector<int> notes() const { std::vector<int> v; for (const E& e : all) if (e.on) v.push_back(e.note); return v; }
    std::vector<std::int64_t> starts() const { std::vector<std::int64_t> v; for (const E& e : all) if (e.on) v.push_back(e.frame); return v; }
    int hanging() const { int n = 0; for (const E& e : all) n += e.on ? 1 : -1; return n; }
};

static std::bitset<128> keys(std::initializer_list<int> l) { std::bitset<128> b; for (int n : l) b.set(static_cast<std::size_t>(n)); return b; }

struct Rig {
    KeyArp arp;
    Log log;
    TransportLine::Snapshot line;
    std::bitset<128> down;
    Rig() { arp.on = true; arp.sync = false; arp.setHz(10.0f); }
    void run(double seconds)
    {
        const std::int64_t end = log.now + static_cast<std::int64_t>(seconds * line.rate);
        for (; log.now < end; log.now += 800) { arp.input(down); arp.pump(log, log.now, log.now + 2880, line); }
    }
    // the first @p n notes from here
    std::vector<int> first(std::size_t n) { log.all.clear(); down.reset(); run(0.3); log.all.clear(); down = held; run(0.1 * static_cast<double>(n) + 0.1); auto v = log.notes(); v.resize(n); return v; }
    std::bitset<128> held;
};

using V = std::vector<int>;
static int scale(const char* name) { for (int i = 0; i < KeyArp::scaleCount(); ++i) if (!std::strcmp(KeyArp::scaleAt(i).name, name)) return i; return -1; }

int main()
{
    {
        Rig r;
        r.held = keys({60, 64, 67});
        const auto mode = [&](int m, V want) { r.arp.mode = m; return r.first(want.size()) == want; };
        ck("UP", mode(KeyArp::up, {60, 64, 67, 60}));
        ck("DOWN", mode(KeyArp::down, {67, 64, 60, 67}));
        ck("UP-DN, the ends once", mode(KeyArp::upDown, {60, 64, 67, 64, 60, 64}));
        ck("DN-UP", mode(KeyArp::downUp, {67, 64, 60, 64, 67, 64}));
        ck("CONVERGE and DIVERGE", mode(KeyArp::converge, {60, 67, 64, 60}) && mode(KeyArp::diverge, {64, 67, 60, 64}));
        ck("THIRDS", mode(KeyArp::thirds, {60, 67, 64, 72, 67, 76}));
        ck("PEDAL", mode(KeyArp::pedal, {60, 64, 60, 67, 60, 64}));
        r.arp.mode = KeyArp::walk;
        const V w = r.first(40);
        bool steps = true;
        for (std::size_t i = 1; i < w.size(); ++i) steps = steps && w[i] != w[i - 1] && std::abs(w[i] - w[i - 1]) <= 4;
        ck("WALK goes a note at a time", steps);
        r.arp.octaves = 2;
        ck("two octaves", mode(KeyArp::up, {60, 64, 67, 72, 76, 79, 60}));
        r.held = keys({60});
        r.arp.octaves = 1;
        bool one = true;
        for (int m = 0; m < KeyArp::modeCount; ++m) { r.arp.mode = m; for (int n : r.first(4)) one = one && (n == 60 || (m == KeyArp::thirds && n % 12 == 0)); }
        ck("one key plays in every mode", one);
    }
    {
        Rig r;
        r.held = keys({62});
        r.arp.scale = scale("BHAIRAV");
        ck("a raga runs from its key", r.first(8) == V({62, 63, 66, 67, 69, 70, 73, 62}));
        r.arp.mode = KeyArp::upDown;
        r.held = keys({60});
        r.arp.scale = scale("BHIMPALASI");
        ck("Bhimpalasi: five notes up, seven down", r.first(13) == V({60, 63, 65, 67, 70, 72, 70, 69, 67, 65, 63, 62, 60}));
        r.arp.mode = KeyArp::up;
        r.arp.scale = scale("HIJAZ");
        r.held = keys({60, 64});
        ck("a second key starts a run of the same scale", r.first(14) == V({60, 61, 64, 65, 67, 68, 70, 64, 65, 67, 68, 70, 72, 73}));
        r.held = keys({60, 66});
        ck("a key outside the scale takes the note below", r.first(8)[7] == 65);
        bool inside = true, down = true, unique = true;
        std::set<std::string> names;
        for (int s = 1; s < KeyArp::scaleCount(); ++s) {
            const KeyArp::Scale& sc = KeyArp::scaleAt(s);
            unique = unique && names.insert(std::string(sc.group) + sc.name).second && (sc.up & 1) && (sc.down & 1);
            r.arp.scale = s;
            r.held = keys({57, 60, 126});
            for (int m = 0; m < KeyArp::modeCount; ++m) { r.arp.mode = m; r.arp.octaves = 4; for (int n : r.first(6)) { inside = inside && n >= 0 && n < 128; down = down && ((sc.up | sc.down) >> ((n - 57 + 120) % 12) & 1); } }
        }
        ck("every scale in every mode stays in its notes and the range", inside && down);
        ck("every scale has its own name and its tonic", unique);
    }
    {
        Rig r;
        r.arp.setHz(0.1f);
        r.down = keys({60});
        r.run(25.0);
        const auto s = r.log.starts();
        ck("0.1 Hz: a step every ten seconds", s.size() == 3 && s[1] == 480000 && s[2] == 960000);
        ck("nothing is sent further ahead than the window", r.log.far <= 2880);
        r.arp.setHz(10.0f);
        r.log.all.clear();
        r.run(1.0);
        ck("turned up it goes on at once", r.log.starts().size() >= 10);
        r.arp.setHz(0.1f);
        r.run(1.0);
        r.log.all.clear();
        r.arp.on = false; r.run(0.2); r.arp.on = true;
        r.run(0.2);   // a slow note on
        r.down.reset();
        r.run(0.1);
        ck("a slow note ends with its key", r.log.hanging() == 0);
        r.arp.setHz(0.26f); const float a = r.arp.hz; r.arp.setHz(0.0f); const float b = r.arp.hz; r.arp.setHz(99.0f);
        ck("the rate is in tenths, 0.1 to 30", std::fabs(a - 0.3f) < 1e-6f && std::fabs(b - 0.1f) < 1e-6f && r.arp.hz == 30.0f);
    }
    {
        bool grid = true, order = true, off = true;
        for (int d = 0; d < KeyArp::divisionCount; ++d) {
            if (d && KeyArp::divisionTicks(d) >= KeyArp::divisionTicks(d - 1)) order = false;
            Rig r;
            r.arp.sync = true; r.line.running = true; r.line.anchorFrame = 1234; r.arp.division = d;
            r.down = keys({60, 64});
            r.run(18.0);
            const auto s = r.log.starts();
            grid = grid && s.size() >= 2;
            const double step = KeyArp::divisionTicks(d);
            for (std::size_t i = 0; i < s.size(); ++i) {
                const double at = r.line.tickAt(s[i]) / step;
                grid = grid && std::fabs(at - std::round(at)) * step < 0.01 && (!i || std::fabs(static_cast<double>(s[i] - s[i - 1]) - step / r.line.ticksPerFrame()) < 2.0);
            }
            r.down.reset(); r.run(0.2);
            off = off && r.log.hanging() == 0;
        }
        ck("the divisions go from slow to fast", order);
        ck("every division stays on the transport's grid, none left out", grid);
        ck("and leaves no note on", off);
        ck("the default is a sixteenth", KeyArp::divisionTicks(KeyArp().division) == 6.0);
        Rig r;
        r.arp.sync = true; r.line.running = true; r.arp.division = 0;
        r.down = keys({60});
        r.run(1.0);
        r.arp.division = 8;   // from four bars to a beat
        r.log.all.clear();
        r.run(2.0);
        const auto s = r.log.starts();
        ck("another division is taken up on its next step", s.size() >= 4 && s[0] % 24000 == 0 && s[1] - s[0] == 24000);
        r.line.bpm = 60; r.line.anchorFrame = r.log.now; r.line.anchorTick = 100.0;   // slower, and elsewhere
        r.log.all.clear();
        r.run(3.0);
        bool on = r.log.starts().size() >= 2;
        for (std::size_t i = 1; i < r.log.starts().size(); ++i) { const double b = r.line.tickAt(r.log.starts()[i]) / 24.0; on = on && std::fabs(b - std::round(b)) < 0.001; }
        ck("it follows a change of tempo", on);
    }
    std::printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    return fails != 0;
}
