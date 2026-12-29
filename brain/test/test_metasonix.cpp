// METASONIX (src/MIXER/METASONIX). The tubes: their tabulated fast path gives the currents and slopes the
// templates do. The cell, run through CellHost: each MODEL makes a level near the track's (its makeup),
// every knob of it moves the sound and none of it leaves it unstable; the model changes without a NaN;
// the CV jack (a knob's volts, the sidechain) and the TM-1's sidechain carrier work; a NaN in comes
// back; every preset stays sane. The cost of each model is printed.
#include "CELLS/CellHost.hpp"
#include "MIXER/METASONIX/Tubes.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <map>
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
constexpr double rate = 48000.0;

bool waitFor(const std::function<bool()>& done, int ms)
{
    for (int i = 0; i < ms / 5; ++i) {
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return done();
}

unsigned int dice = 7;
double uniform() { return static_cast<double>((dice = dice * 1664525u + 1013904223u) >> 8) / 16777216.0; }
float noise() { return static_cast<float>(2.0 * uniform() - 1.0); }

/// @brief A tube's fast path against its template, over voltages it meets: currents to 1 % (or 2 uA)
///        and slopes to 2 % of the largest (or 5 uA/V).
template <class Tube> void tubeAgrees(const char* name, const Tube& t, const std::vector<std::pair<double, double>>& range)
{
    constexpr int n = Tube::pins - 1;
    ms::Table table;
    t.tabulate(table);
    double worstI = 0.0, worstD = 0.0;
    for (int trial = 0; trial < 4000; ++trial) {
        double v[n];
        ms::Dual<n> dv[n];
        for (int j = 0; j < n; ++j) {
            v[j] = range[static_cast<std::size_t>(j)].first + (range[static_cast<std::size_t>(j)].second - range[static_cast<std::size_t>(j)].first) * uniform();
            dv[j] = ms::Dual<n>::var(v[j], j);
        }
        ms::Dual<n> di[n];
        t.currents(dv, di);
        double i[n], d[n * n];
        t.fast(v, table, i, d);
        double scaleD = 0.0;
        for (int j = 0; j < n; ++j)
            for (int m = 0; m < n; ++m) scaleD = std::max(scaleD, std::fabs(di[j].d[static_cast<std::size_t>(m)]));
        for (int j = 0; j < n; ++j) {
            worstI = std::max(worstI, std::fabs(i[j] - di[j].v) / (0.01 * std::fabs(di[j].v) + 2e-6));
            for (int m = 0; m < n; ++m)
                worstD = std::max(worstD, std::fabs(d[j * n + m] - di[j].d[static_cast<std::size_t>(m)]) / (0.02 * scaleD + 5e-6));
        }
    }
    std::printf("metasonix: %-7s fast path: currents %.2f, slopes %.2f of their tolerance\n", name, worstI, worstD);
    CHECK(worstI <= 1.0 && worstD <= 1.0);
}

struct Rig {
    CellHost host{"metasonix", "./metasonix_test", 0};
    std::map<std::string, int> id;
    void set(const char* name, float v) { host.setParam(0, id.at(name), v); }
    double took = 0.0;   ///< seconds in process()
    void run(int blocks, const std::function<void(long, float&, float&, float&)>& make, std::vector<float>& outL, std::vector<float>& outR,
             std::vector<float>* meters = nullptr, int meter = 0)
    {
        outL.clear(), outR.clear();
        std::vector<float> l(frames), r(frames), sc(frames);
        for (int b = 0; b < blocks; ++b) {
            bool anySc = false;
            for (unsigned int i = 0; i < frames; ++i) {
                make(static_cast<long>(clock + i), l[i], r[i], sc[i]);
                anySc = anySc || sc[i] != 0.0f;
            }
            clock += frames;
            CellHost::BlockOptions o;
            o.deadlineNs = CellHost::nowNs() + 2000000000;
            o.sidechain = anySc ? sc.data() : nullptr;
            const auto t0 = std::chrono::steady_clock::now();
            CHECK(host.process(0, l.data(), r.data(), frames, {}, o));
            took += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            outL.insert(outL.end(), l.begin(), l.end());
            outR.insert(outR.end(), r.begin(), r.end());
            if (meters) {
                float m[8] = {};
                host.takeMeters(0, m, 8);
                meters->push_back(m[meter]);
            }
        }
    }
    long clock = 0;
};

double rms(const std::vector<float>& v, std::size_t from)
{
    double sum = 0.0;
    for (std::size_t i = from; i < v.size(); ++i) sum += static_cast<double>(v[i]) * v[i];
    return std::sqrt(sum / static_cast<double>(std::max<std::size_t>(1, v.size() - from)));
}
double db(double v) { return 20.0 * std::log10(std::max(v, 1e-9)); }
bool sane(const std::vector<float>& l, const std::vector<float>& r, float limit)
{
    for (std::size_t i = 0; i < l.size(); ++i)
        if (!std::isfinite(l[i]) || !std::isfinite(r[i]) || std::fabs(l[i]) > limit || std::fabs(r[i]) > limit) return false;
    return true;
}
double difference(const std::vector<float>& a, const std::vector<float>& b, std::size_t from)
{
    double sum = 0.0;
    for (std::size_t i = from; i < a.size(); ++i) sum += (static_cast<double>(a[i]) - b[i]) * (static_cast<double>(a[i]) - b[i]);
    return std::sqrt(sum / static_cast<double>(a.size() - from));
}

}  // namespace

int main()
{
    // the tubes, over what their circuits put on them (volts against the cathode)
    tubeAgrees("6AU6", ms::tube::t6AU6, {{-8, 2}, {0, 150}, {0, 150}});
    tubeAgrees("6AK5", ms::tube::t6AK5, {{-6, 2}, {0, 60}, {0, 60}});
    tubeAgrees("6CY5", ms::tube::t6CY5, {{-6, 2}, {0, 60}, {0, 60}});
    tubeAgrees("13Z10p", ms::tube::t13Z10p, {{-20, 2}, {0, 110}, {0, 110}});
    tubeAgrees("6BQ7", ms::tube::t6BQ7, {{-10, 2}, {0, 60}});
    tubeAgrees("6BN6", ms::tube::t6BN6, {{-6, 3}, {0, 130}, {0, 130}});
    tubeAgrees("13Z10g", ms::tube::t13Z10g, {{-6, 3}, {0, 110}, {0, 110}});
    tubeAgrees("6AR8", ms::tube::t6AR8, {{-6, 2}, {20, 60}, {-15, 15}, {-15, 15}, {0, 60}, {0, 60}});

    std::string json;
    char buf[512];
    FILE* p = popen("./metasonix_test --describe", "r");
    while (p && std::fgets(buf, sizeof buf, p)) json += buf;
    if (p) pclose(p);
    CHECK(json.find("\"name\":\"metasonix\"") != std::string::npos && json.find("\"category\":\"distortion\"") != std::string::npos);

    Rig rig;
    CHECK(waitFor([&] { return rig.host.live(); }, 10000));
    rig.host.setSynchronous(true);
    const std::map<std::string, float> defaults = {
        {"model", 0},     {"input", 0},    {"output", 0},    {"mix", 1},       {"bplus", 1},    {"cvjack", 0},  {"cv", 0},
        {"outputs", 0},   {"tx1level", 0.5f}, {"grind", 0.3f}, {"strangle", 0.6f}, {"pound", 0.5f}, {"suckbass", 0},
        {"tx2level", 0.5f}, {"ream", 0.5f}, {"screw", 0.5f},  {"fist", 0.5f},   {"tm1level", 0.5f}, {"pulse", 0.6f}, {"beam", 0.5f},
        {"cartune", 0.5f}, {"carlevel", 0.5f}, {"range", 0}, {"carrier", 0},   {"scrotum", 0.5f}, {"mega", 0.5f}, {"upyaass", 0.5f},
        {"double", 0},    {"smash", 0}};
    for (const auto& kv : defaults) {
        rig.id[kv.first] = rig.host.paramIndex(kv.first.c_str());
        CHECK(rig.id[kv.first] >= 0);
    }
    const auto reset = [&] {
        for (const auto& [key, v] : defaults) rig.set(key.c_str(), v);
    };
    std::vector<float> l, r, l0, r0;
    const auto tone = [](double hz, float a) {
        return [hz, a](long n, float& L, float& R, float& sc) { L = R = static_cast<float>(a * std::sin(2.0 * M_PI * hz * n / rate)); sc = 0.0f; };
    };
    const std::size_t settled = 40 * frames;
    const char* models[] = {"TX-1", "TX-2", "TM-1", "TM-7"};
    const std::vector<std::vector<const char*>> knobs = {{"tx1level", "grind", "strangle", "pound"},
                                                         {"tx2level", "ream", "screw", "fist"},
                                                         {"tm1level", "pulse", "beam", "cartune", "carlevel"},
                                                         {"scrotum", "mega", "upyaass"}};
    const std::vector<std::vector<const char*>> switches = {{"suckbass"}, {}, {"range"}, {"double", "smash"}};

    for (int m = 0; m < 4; ++m) {
        reset();
        rig.set("model", static_cast<float>(m));
        rig.run(20, tone(220.0, 0.0f), l, r);   // the fade over, the operating point found
        rig.took = 0.0;
        rig.run(80, tone(220.0, 0.25f), l0, r0);
        const double cost = rig.took / (80.0 * frames / rate);
        const double level = db(std::max(rms(l0, settled), rms(r0, settled)));
        std::printf("metasonix: %s at -12 dB in: %+.1f / %+.1f dB out, %.0f %% of a core\n", models[m], db(rms(l0, settled)), db(rms(r0, settled)), 100.0 * cost);
        CHECK(sane(l0, r0, 2.0f));
        CHECK(level > -24.0 && level < 0.0);   // the makeup: near the track's level
        // each knob, at either end, changes the sound and keeps it finite
        for (const char* k : knobs[static_cast<std::size_t>(m)]) {
            double moved = 0.0;
            for (float at : {0.0f, 1.0f}) {
                rig.set(k, at);
                rig.run(60, tone(220.0, 0.25f), l, r);
                if (!sane(l, r, 4.0f)) std::printf("  %s %s %.0f: not sane\n", models[m], k, static_cast<double>(at));
                CHECK(sane(l, r, 4.0f));
                moved = std::max({moved, difference(l, l0, settled), difference(r, r0, settled)});
            }
            rig.set(k, defaults.at(k));
            if (moved < 1e-3) std::printf("  %s %s: does nothing (%.5f)\n", models[m], k, moved);
            CHECK(moved > 1e-3);
        }
        for (const char* s : switches[static_cast<std::size_t>(m)]) {
            rig.set(s, 1.0f);
            rig.run(60, tone(220.0, 0.25f), l, r);
            CHECK(sane(l, r, 4.0f));
            if (difference(l, l0, settled) < 1e-3 && difference(r, r0, settled) < 1e-3) std::printf("  %s %s: does nothing\n", models[m], s);
            CHECK(difference(l, l0, settled) > 1e-3 || difference(r, r0, settled) > 1e-3);
            rig.set(s, 0.0f);
        }
        // B+ sagging and pushed
        for (float b : {0.6f, 1.2f}) {
            rig.set("bplus", b);
            rig.run(40, tone(220.0, 0.25f), l, r);
            CHECK(sane(l, r, 4.0f));
        }
        rig.set("bplus", 1.0f);
        // driven hard: +24 dB in, a loud noise
        rig.set("input", 24.0f);
        rig.run(40, [](long, float& L, float& R, float& sc) { L = R = 0.5f * noise(); sc = 0.0f; }, l, r);
        CHECK(sane(l, r, 8.0f));
        rig.set("input", 0.0f);
    }

    // the CV jack: a knob's volts move POUND's pentode (TX-1), the sidechain too
    reset();
    rig.run(40, tone(220.0, 0.25f), l0, r0);
    rig.set("cvjack", 1.0f), rig.set("cv", 8.0f);
    rig.run(40, tone(220.0, 0.25f), l, r);
    CHECK(difference(l, l0, 20 * frames) > 1e-3);
    rig.set("cvjack", 2.0f);
    rig.run(40, [](long n, float& L, float& R, float& sc) { L = R = static_cast<float>(0.25 * std::sin(2.0 * M_PI * 220.0 * n / rate)); sc = 0.8f; }, l, r);
    CHECK(difference(l, l0, 20 * frames) > 1e-3 && sane(l, r, 4.0f));

    // the TM-1: its carrier meter follows CARRIER TUNE; the sidechain carrier rings the input
    reset();
    rig.set("model", 2.0f);
    std::vector<float> hz;
    rig.set("cartune", 0.2f);
    rig.run(20, tone(220.0, 0.0f), l, r, &hz, 3);
    const float low = hz.back();
    rig.set("cartune", 0.8f);
    hz.clear();
    rig.run(20, tone(220.0, 0.0f), l, r, &hz, 3);
    std::printf("metasonix: TM-1 carrier %.0f Hz to %.0f Hz\n", static_cast<double>(low), static_cast<double>(hz.back()));
    CHECK(hz.back() > 1.8f * low);   // VR4 audio taper, 0.2 to 0.8: 97k to 50k
    rig.set("carrier", 1.0f), rig.set("carlevel", 1.0f);
    rig.run(60, [](long n, float& L, float& R, float& sc) {
        L = R = static_cast<float>(0.25 * std::sin(2.0 * M_PI * 220.0 * n / rate));
        sc = static_cast<float>(0.9 * std::sin(2.0 * M_PI * 1000.0 * n / rate));
    }, l, r);
    CHECK(sane(l, r, 4.0f));
    // L and R are the 6AR8's two plates: the carrier throws the beam between them, so they differ
    CHECK(difference(l, r, settled) > 0.01);

    // changing the model mid-note: no NaN, no click past full scale
    reset();
    rig.run(10, tone(220.0, 0.25f), l, r);
    for (int m : {1, 2, 3, 0}) {
        rig.set("model", static_cast<float>(m));
        rig.run(10, tone(220.0, 0.25f), l, r);
        CHECK(sane(l, r, 2.0f));
    }

    // a NaN in, and the sound comes back
    rig.run(4, [](long n, float& L, float& R, float& sc) { L = n % 300 == 0 ? NAN : 0.1f; R = 0.1f; sc = 0.0f; }, l, r);
    rig.run(30, tone(220.0, 0.25f), l, r);
    bool finite = true;
    for (std::size_t i = 0; i < l.size(); ++i) finite = finite && std::isfinite(l[i]) && std::isfinite(r[i]);
    CHECK(finite && rms(l, 15 * frames) > 0.01);

    // the presets: every value one the cell has, noise through each, finite and under +12 dB
    std::ifstream in("../src/MIXER/METASONIX/presets.txt");
    std::vector<std::pair<std::string, std::map<std::string, float>>> presets;
    for (std::string line; std::getline(in, line);) {
        if (line.empty() || line[0] == '#') continue;
        if (line.rfind("preset ", 0) == 0) {
            presets.push_back({line.substr(7), {}});
            continue;
        }
        std::istringstream f(line);
        std::string key;
        float v = 0.0f;
        if (!presets.empty() && f >> key >> v) presets.back().second[key] = v;
    }
    CHECK(presets.size() >= 12);
    for (const auto& [name, values] : presets) {
        for (const auto& [key, def] : defaults) {
            const auto it = values.find(key);
            rig.set(key.c_str(), it == values.end() ? def : it->second);
        }
        for (const auto& kv : values)
            if (!rig.id.count(kv.first)) {
                std::printf("  %s: no %s\n", name.c_str(), kv.first.c_str());
                CHECK(false);
            }
        rig.run(60, [](long n, float& L, float& R, float& sc) {
            L = R = static_cast<float>(0.25 * std::sin(2.0 * M_PI * 110.0 * n / rate)) + 0.05f * noise();
            sc = static_cast<float>(0.5 * std::sin(2.0 * M_PI * 700.0 * n / rate));   // a carrier, a CV, for those that take one
        }, l, r);
        const double out = db(std::max(rms(l, settled), rms(r, settled)));
        std::printf("  preset %-24s %+.1f dB\n", name.c_str(), out);
        CHECK(sane(l, r, 4.0f) && out > -36.0 && out < 6.0);
    }

    if (failures == 0) std::printf("test_metasonix: all passed\n");
    return failures == 0 ? 0 : 1;
}
