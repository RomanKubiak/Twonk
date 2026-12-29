// The DELAY insert through CellHost: its taps on the sample in time with the tempo, the way round and its filters,
// CROSS, the two ways of changing time, the LFO, FREEZE, DUCK, the longest time, the loop past 100 %, a NaN, the
// words, where the controllers stand, and every preset played.
#include "CELLS/CellHost.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

int failures = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        if (!(c)) {                                                           \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);          \
            ++failures;                                                       \
        }                                                                     \
    } while (0)

constexpr unsigned int frames = 256;
constexpr std::size_t sixteenth = 6000, eighth = 12000, quarter = 24000;   // at 120 BPM, 48 kHz
constexpr float of16 = 5.0f / 30, of8 = 9.0f / 30, of4 = 13.0f / 30, of8Bars = 1.0f;   // where TIME stands for them

bool waitFor(const std::function<bool()>& done, int ms)
{
    for (int i = 0; i < ms / 5; ++i) {
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return done();
}

struct Sound {
    std::vector<float> l, r;
    explicit Sound(std::size_t n) : l((n + frames - 1) / frames * frames), r(l.size()) {}
};

struct Rig {
    CellHost host{"delay", "./delay_test", 0};
    double beat = 0.0, tempo = 120.0;
    bool running = true;
    std::vector<float> defaults;

    void set(const std::string& id, float v)
    {
        const int i = host.paramIndex(id);
        if (i < 0) std::printf("no value %s\n", id.c_str()), ++failures;
        else host.setParam(0, i, v);
    }
    /// The first tap alone at @p time, nothing in the loop that colours, all wet; the line empty.
    void plain(float time)
    {
        for (std::size_t i = 0; i < defaults.size(); ++i) host.setParam(0, static_cast<int>(i), defaults[i]);
        set("t1_time", time), set("mix", 1.0f), set("low", 0.0f), set("high", 1.0f), set("feedback", 0.0f);
        beat = 0.0, tempo = 120.0;
        host.restartPipe(0);
    }
    void run(Sound& s)
    {
        bool ok = true;
        for (std::size_t i = 0; i + frames <= s.l.size(); i += frames) {
            cell::Transport t{};
            t.beat = beat, t.tempo = tempo, t.beatsPerFrame = tempo / 60.0 / 48000.0, t.flags = running ? cell::transportRunning : 0u;
            CellHost::BlockOptions o;
            o.deadlineNs = CellHost::nowNs() + 1000000000;
            ok = host.process(0, &s.l[i], &s.r[i], frames, t, o) && ok;
            beat += t.beatsPerFrame * frames;
        }
        CHECK(ok);
    }
};

float loudest(const std::vector<float>& x, std::size_t from, std::size_t upto)
{
    float p = 0.0f;
    for (std::size_t i = from; i < upto && i < x.size(); ++i) p = std::isfinite(x[i]) ? std::max(p, std::fabs(x[i])) : 1e9f;
    return p;
}
/// How much of @p hz there is in x[from, from + n), as a sine's amplitude.
double tone(const std::vector<float>& x, std::size_t from, std::size_t n, double hz)
{
    double a = 0.0, b = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        const double p = 6.283185307179586 * hz * static_cast<double>(i) / 48000.0;
        a += static_cast<double>(x[from + i]) * std::cos(p), b += static_cast<double>(x[from + i]) * std::sin(p);
    }
    return 2.0 * std::sqrt(a * a + b * b) / static_cast<double>(n);
}
void sine(Sound& s, std::size_t n, double hz, float level)
{
    for (std::size_t i = 0; i < n && i < s.l.size(); ++i) s.l[i] = s.r[i] = level * static_cast<float>(std::sin(6.283185307179586 * hz * static_cast<double>(i) / 48000.0));
}

}  // namespace

int main()
{
    Rig rig;
    CellHost& host = rig.host;
    CHECK(waitFor([&] { return host.live(); }, 5000));
    host.setSynchronous(true);
    const auto d = std::make_unique<cell::Descriptor>();
    CHECK(host.descriptor(*d));
    CHECK(d->paramCount == 58 && std::string(d->category) == "delay" && (d->midiIn & cell::midiKnobs) != 0);
    for (unsigned i = 0; i < d->paramCount; ++i) rig.defaults.push_back(d->params[i].def);

    // the core's modulation reaches them all; the pedal is FREEZE, a track's CUT and RESO the two they are called after
    CHECK(d->paramCount <= static_cast<unsigned>(cell::modParams) && d->paramCount <= static_cast<unsigned>(cell::lastKnob - cell::firstKnob + 1));
    CHECK(host.paramIndex("freeze") == cell::knobOf(64) && host.paramIndex("reso") == cell::knobOf(71) && host.paramIndex("cutoff") == cell::knobOf(74));
    CHECK(cell::knobOf(19) == -1 && cell::knobOf(20) == 0 && cell::knobOf(96) == -1);

    // four taps, each on its sample, at its level and its side
    {
        rig.plain(of16);
        rig.set("t2_on", 1), rig.set("t2_time", of8), rig.set("t2_pan", -1), rig.set("t2_level", 0.8f);
        rig.set("t3_on", 1), rig.set("t3_time", of4), rig.set("t3_pan", 1), rig.set("t3_level", 0.8f);
        rig.set("t4_on", 1), rig.set("t4_time", 18.0f / 30), rig.set("t4_pan", 0), rig.set("t4_level", 0.4f);
        host.restartPipe(0);
        Sound s(60000);
        s.l[0] = s.r[0] = 0.5f;
        rig.run(s);
        const auto near = [](float a, float b) { return std::fabs(a - b) < 1e-4f; };
        CHECK(near(s.l[sixteenth], 0.5f) && near(s.r[sixteenth], 0.5f) && near(s.l[eighth], 0.5f) && near(s.r[eighth], 0.0f));
        CHECK(near(s.l[quarter], 0.0f) && near(s.r[quarter], 0.5f) && near(s.l[2 * quarter], 0.125f));
        CHECK(loudest(s.l, 0, sixteenth) < 1e-6f && loudest(s.l, sixteenth + 1, eighth) < 1e-6f && loudest(s.l, 2 * quarter + 1, s.l.size()) < 1e-6f);
        float m[8] = {};
        CHECK(waitFor([&] { return host.takeMeters(0, m, 8) == 6 && m[0] > 0.4f && m[2] > 0.4f && m[5] > 0.1f; }, 1000));
    }
    // FEEDBACK: half each time; the tempo doubled, half the time; TIME x 2
    {
        rig.plain(of16);
        rig.set("feedback", 0.5f);
        Sound s(30000);
        s.l[0] = s.r[0] = 0.5f;
        rig.run(s);
        std::printf("round: %.4f %.4f %.4f %.4f\n", static_cast<double>(s.l[6000]), static_cast<double>(s.l[12000]), static_cast<double>(s.l[18000]), static_cast<double>(s.l[24000]));
        for (int k = 1; k <= 4; ++k) CHECK(std::fabs(s.l[sixteenth * static_cast<std::size_t>(k)] / std::pow(0.5f, static_cast<float>(k)) - 1.0f) < 0.01f);
        rig.plain(of16);
        rig.tempo = 240.0;
        Sound fast(8000);
        fast.l[0] = 0.5f;
        rig.run(fast);
        CHECK(fast.l[3000] > 0.49f);
        rig.plain(of16);
        rig.set("time", 6.0f / 8);
        host.restartPipe(0);
        Sound twice(16000);
        twice.l[0] = 0.5f;
        rig.run(twice);
        CHECK(twice.l[12000] > 0.49f && loudest(twice.l, 0, 12000) < 1e-6f);
    }
    // CROSS at full: from side to side
    {
        rig.plain(of16);
        rig.set("feedback", 0.8f), rig.set("cross", 1);
        host.restartPipe(0);
        Sound s(20000);
        s.l[0] = s.r[0] = 0.5f;
        rig.run(s);
        CHECK(s.l[6000] > 0.49f && std::fabs(s.r[6000]) < 1e-4f && s.r[12000] > 0.38f && std::fabs(s.l[12000]) < 1e-3f && s.l[18000] > 0.3f);
    }
    // a tap's filter: what goes round is filtered again
    {
        double level[5][2];
        for (int type = 0; type < 5; ++type)
            for (int high = 0; high < 2; ++high) {
                rig.plain(of16);
                rig.set("t1_type", static_cast<float>(type)), rig.set("t1_cutoff", 0.5664f), rig.set("t1_reso", 0.3f);   // 1 kHz
                host.restartPipe(0);
                Sound s(18000);
                sine(s, s.l.size(), high ? 8000.0 : 125.0, 0.25f);
                rig.run(s);
                level[type][high] = 20.0 * std::log10(tone(s.l, 9600, 7680, high ? 8000.0 : 125.0) / 0.25);
            }
        std::printf("filters at 125 Hz / 8 kHz: off %.1f %.1f, low %.1f %.1f, band %.1f %.1f, high %.1f %.1f, notch %.1f %.1f dB\n", level[0][0], level[0][1],
                    level[1][0], level[1][1], level[2][0], level[2][1], level[3][0], level[3][1], level[4][0], level[4][1]);
        CHECK(std::fabs(level[0][0]) < 0.1 && std::fabs(level[0][1]) < 0.1);
        CHECK(level[1][0] > -3 && level[1][1] < -30 && level[2][0] < -10 && level[2][1] < -10 && level[3][0] < -30 && level[3][1] > -3 && level[4][0] > -3 && level[4][1] > -3);
        rig.plain(of16);
        rig.set("feedback", 1), rig.set("t1_type", 1), rig.set("t1_cutoff", 0.5664f), rig.set("t1_reso", 0);
        host.restartPipe(0);
        Sound s(24000);
        sine(s, 4000, 2000.0, 0.25f);
        rig.run(s);
        const double first = tone(s.l, 6500, 3000, 2000.0), second = tone(s.l, 12500, 3000, 2000.0);
        std::printf("2 kHz through 1 kHz: %.3f, again %.3f\n", first, second);
        CHECK(first < 0.12 && second < first * 0.4);
    }
    // the time changed: TAPE bends the pitch on the way, FADE does not, neither clicks
    for (int fade = 0; fade < 2; ++fade) {
        rig.plain(of8);
        rig.set("change", static_cast<float>(fade)), rig.set("glide", 0.55f);
        Sound a(36096), b(48000);
        sine(a, a.l.size(), 500.0, 0.25f);
        for (std::size_t i = 0; i < b.l.size(); ++i) b.l[i] = b.r[i] = 0.25f * static_cast<float>(std::sin(6.283185307179586 * 500.0 * static_cast<double>(i + a.l.size()) / 48000.0));
        rig.run(a);
        rig.set("t1_time", of16);
        rig.run(b);
        const auto crossings = [&](std::size_t from, std::size_t n) { int c = 0; for (std::size_t i = from + 1; i < from + n; ++i) c += b.l[i - 1] < 0.0f && b.l[i] >= 0.0f; return c; };
        const int early = crossings(4800, 4800), late = crossings(43000, 4800);
        float jump = 0.0f;
        for (std::size_t i = 1; i < b.l.size(); ++i) jump = std::max(jump, std::fabs(b.l[i] - b.l[i - 1]));
        std::printf("%s: %d cycles in 100 ms on the way, %d there, the steepest step %.3f\n", fade ? "FADE" : "TAPE", early, late, static_cast<double>(jump));
        CHECK(fade ? std::abs(early - 50) <= 1 : early > 54);
        CHECK(std::abs(late - 50) <= 1 && jump < 0.1f);
    }
    // the LFO: spread about the note it bends; on the filter alone, louder and softer
    {
        rig.plain(of16);
        rig.set("depth", 0.3f), rig.set("rate", 0.7f);
        Sound s(48000);
        sine(s, s.l.size(), 1000.0, 0.25f);
        rig.run(s);
        const double straight = tone(s.l, 14400, 28800, 1000.0);
        std::printf("bent: %.3f of 0.25 left at the note\n", straight);
        CHECK(straight < 0.15 && loudest(s.l, 14400, 43000) > 0.24f && loudest(s.l, 0, 48000) < 0.27f);
        rig.plain(of16);
        rig.set("t1_type", 1), rig.set("t1_cutoff", 0.4f), rig.set("lfofilter", 0.6f), rig.set("rate", 0.6f);
        Sound f(48000);
        sine(f, f.l.size(), 1000.0, 0.25f);
        rig.run(f);
        float low = 1.0f, high = 0.0f;
        for (std::size_t i = 9600; i + 480 < 48000; i += 480) low = std::min(low, loudest(f.l, i, i + 480)), high = std::max(high, loudest(f.l, i, i + 480));
        CHECK(high > low * 4.0f);
    }
    // FREEZE: the same again and again, for as long as it is held, whatever comes in; let go, it dies away
    {
        rig.plain(of8);
        rig.set("feedback", 0.3f), rig.set("low", 0.5f), rig.set("high", 0.5f);
        Sound a(14080), b(1048576), c(144128);
        sine(a, a.l.size(), 440.0, 0.25f);
        rig.run(a);
        rig.set("freeze", 1);
        sine(b, b.l.size(), 3000.0, 0.5f);
        rig.run(b);
        float worst = 0.0f;
        const std::size_t end = b.l.size() / eighth * eighth;
        for (std::size_t i = end - eighth; i < end; ++i) worst = std::max(worst, std::fabs(b.l[i] - b.l[i - 50 * eighth]));
        const float still = loudest(b.l, end - eighth, end);
        std::printf("frozen for %zu rounds: %.3f, no two rounds further apart than %.6f\n", b.l.size() / eighth, static_cast<double>(still), static_cast<double>(worst));
        CHECK(still > 0.2f && worst == 0.0f && tone(b.l, end - 9600, 9600, 3000.0) < 0.003);
        rig.set("freeze", 0);
        rig.run(c);
        CHECK(loudest(c.l, 130000, c.l.size()) < 1e-3f);
    }
    // DUCK: down under what comes in; MIX at 0: what came in, to the bit
    {
        float with[2];
        for (int k = 0; k < 2; ++k) {
            rig.plain(of16);
            rig.set("duck", static_cast<float>(k));
            host.restartPipe(0);
            Sound s(16000);
            sine(s, s.l.size(), 300.0, 0.4f);
            rig.run(s);
            with[k] = loudest(s.l, 9000, 15000);
        }
        CHECK(with[1] < with[0] * 0.3f);
        rig.plain(of16);
        rig.set("mix", 0);
        host.restartPipe(0);
        Sound s(12000);
        sine(s, s.l.size(), 777.0, 0.3f);
        const std::vector<float> was = s.l;
        rig.run(s);
        CHECK(s.l == was);
    }
    // 8 bars, 16 s, to the sample; at a tempo that makes them longer than the line, a shorter one in time
    {
        rig.plain(of8Bars);
        Sound s(768000 + 2048);
        s.l[0] = 0.5f;
        rig.run(s);
        CHECK(s.l[768000] > 0.49f && loudest(s.l, 0, 768000) < 1e-6f);
        rig.plain(of8Bars);
        rig.tempo = 30.0;   // 64 s: a half
        Sound slow(1536000 + 2048);
        slow.l[0] = 0.5f;
        rig.run(slow);
        CHECK(slow.l[1536000] > 0.49f && loudest(slow.l, 0, 1536000) < 1e-6f);
    }
    // past 100 % it sings and stays held; a NaN costs nothing after it
    {
        rig.plain(of16);
        rig.set("feedback", 1.2f), rig.set("t1_type", 2), rig.set("t1_reso", 0.9f), rig.set("drive", 0.6f);
        for (int t = 2; t <= 4; ++t) {
            const std::string id = "t" + std::to_string(t) + "_";
            rig.set(id + "on", 1), rig.set(id + "feed", 1), rig.set(id + "type", 1), rig.set(id + "reso", 1), rig.set(id + "time", 0.1f * static_cast<float>(t));
        }
        Sound s(960000);
        sine(s, 48000, 200.0, 0.9f);
        rig.run(s);
        const float at = loudest(s.l, 900000, s.l.size());
        std::printf("at 120 %%, after 20 s: %.2f\n", static_cast<double>(at));
        CHECK(at > 0.05f && loudest(s.l, 0, s.l.size()) < 24.0f);
        rig.plain(of16);
        rig.set("feedback", 0.5f);
        Sound n(24000);
        sine(n, n.l.size(), 200.0, 0.3f);
        n.l[100] = NAN, n.r[200] = INFINITY;
        rig.run(n);
        CHECK(loudest(n.l, 512, n.l.size()) < 2.0f && loudest(n.l, 12000, 24000) > 0.2f);
    }
    // the words follow what they hang on
    {
        rig.plain(of8);
        char text[64];
        const auto says = [&](const char* id, const char* what) {
            const bool yes = waitFor([&] { return host.paramText(0, host.paramIndex(id), text, sizeof text) && std::strcmp(text, what) == 0; }, 1000);
            if (!yes) std::printf("  %s says '%s', not '%s'\n", id, text, what);
            return yes;
        };
        CHECK(says("t1_time", "1/8") && says("time", "x 1") && says("t1_level", "+0.0 dB") && says("t1_pan", "MID") && says("high", "OFF") && says("low", "OFF"));
        rig.set("sync", 0), rig.set("t1_time", 0.5f), rig.set("time", 0.75f), rig.set("feedback", 1.1f);
        CHECK(says("t1_time", "141 ms") && says("time", "x 2.00") && says("feedback", "110 %") && says("rate", "0.45 Hz"));
        rig.set("lfosync", 1), rig.set("rate", 1.0f - of4);
        CHECK(says("rate", "1/4"));
    }
    // every preset: values it has, in their range; heard, and never too loud
    {
        std::ifstream in("../src/MIXER/DELAY/presets.txt");
        std::string name;
        std::map<std::string, float> values;
        int count = 0;
        const auto play = [&] {
            if (name.empty()) return;
            ++count;
            for (std::size_t i = 0; i < rig.defaults.size(); ++i) host.setParam(0, static_cast<int>(i), rig.defaults[i]);
            for (const auto& [id, v] : values) {
                const int i = host.paramIndex(id);
                if (i < 0 || v < d->params[i].min || v > d->params[i].max) std::printf("  %s: %s %g\n", name.c_str(), id.c_str(), static_cast<double>(v)), ++failures;
                else host.setParam(0, i, v);
            }
            rig.beat = 0.0;
            host.restartPipe(0);
            Sound s(960000);
            sine(s, 12000, 330.0, 0.5f);
            rig.run(s);
            const float p = loudest(s.l, 0, s.l.size()), tail = loudest(s.l, 12001, s.l.size()), end = loudest(s.l, 912000, s.l.size());
            std::printf("  %-24s peak %.2f, after it %.3f, at 20 s %.4f\n", name.c_str(), static_cast<double>(p), static_cast<double>(tail), static_cast<double>(end));
            CHECK(p < 2.0f && tail > 0.01f);
        };
        for (std::string text; std::getline(in, text);) {
            if (text.empty() || text[0] == '#') continue;
            if (text.rfind("preset ", 0) == 0) {
                play();
                name = text.substr(7), values.clear();
                continue;
            }
            std::istringstream f(text);
            std::string id;
            float v = 0;
            if (f >> id >> v) values[id] = v;
        }
        play();
        CHECK(count == 41);
    }
    CHECK(host.lateBlocks() == 0);
    std::printf(failures ? "\n%d FAILED\n" : "\ntest_delay: all passed\n", failures);
    return failures ? 1 : 0;
}
