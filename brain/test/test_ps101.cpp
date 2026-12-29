// The PS-101 (src/MIXER/PS101): the real cell run through CellHost. The notches land where eight first-order
// all-passes put them, as deep as the spec's -20 dB with DEPTH clockwise; DEPTH counter-clockwise is flat;
// IN/OUT and the power switch let the input through; the oscillator, the follower (on the input and on the
// sidechain) and REMOTE move the control voltage; MAIN + AUX and TWO UNITS; a NaN; every preset stays sane.
#include "CELLS/CellHost.hpp"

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
float noise() { return static_cast<float>((dice = dice * 1664525u + 1013904223u) >> 8) / 8388608.0f - 1.0f; }

/// @brief The cell's corner for a control voltage, and where its digital all-passes put a phase.
double corner(double cv) { return 15.4 + (6000.0 - 15.4) * cv * cv; }
/// @brief The frequency where each of the sections turns @p degrees (bilinear, prewarped at the corner).
double at(double cv, double degrees) { return rate / M_PI * std::atan(std::tan(M_PI * corner(cv) / rate) * std::tan(degrees * M_PI / 360.0)); }

struct Rig {
    CellHost host{"ps101", "./ps101_test", 0};
    std::map<std::string, int> id;
    void set(const char* name, float v) { host.setParam(0, id.at(name), v); }
    /// @brief @p blocks of @p l / @p r made by @p make (frame number -> left, right), the sidechain @p sc
    void run(int blocks, const std::function<void(long, float&, float&, float&)>& make, std::vector<float>& outL, std::vector<float>& outR,
             std::vector<float>* meters = nullptr, int meter = 0)
    {
        outL.clear(), outR.clear();
        std::vector<float> l(frames), r(frames), sc(frames);
        bool anySc = false;
        for (int b = 0; b < blocks; ++b) {
            for (unsigned int i = 0; i < frames; ++i) {
                make(static_cast<long>(clock + i), l[i], r[i], sc[i]);
                anySc = anySc || sc[i] != 0.0f;
            }
            clock += frames;
            CellHost::BlockOptions o;
            o.deadlineNs = CellHost::nowNs() + 1000000000;
            o.sidechain = anySc ? sc.data() : nullptr;
            CHECK(host.process(0, l.data(), r.data(), frames, {}, o));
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

}  // namespace

int main()
{
    std::string json;
    char buf[512];
    FILE* p = popen("./ps101_test --describe", "r");
    while (p && std::fgets(buf, sizeof buf, p)) json += buf;
    if (p) pclose(p);
    CHECK(json.find("\"name\":\"ps101\"") != std::string::npos && json.find("\"category\":\"modulation\"") != std::string::npos);

    Rig rig;
    CHECK(waitFor([&] { return rig.host.live(); }, 5000));
    rig.host.setSynchronous(true);
    for (const char* n : {"inout", "depth", "osc", "phase", "threshold", "release", "function", "power", "remote", "outputs", "envfrom"}) {
        rig.id[n] = rig.host.paramIndex(n);
        CHECK(rig.id[n] >= 0);
    }
    std::vector<float> l, r;
    const auto tone = [](double hz, float a) {
        return [hz, a](long n, float& L, float& R, float& sc) { L = R = static_cast<float>(a * std::sin(2.0 * M_PI * hz * n / rate)); sc = 0.0f; };
    };
    const std::size_t settled = 60 * frames;   // a gliding knob and the networks' transient long gone

    // MANUAL, the knob half way: the first notch (8 x 22.5 = 180 degrees), the first peak (8 x 45 = 360)
    rig.set("function", 0.0f), rig.set("phase", 0.5f), rig.set("depth", 1.0f);
    const double notch = at(0.5, 22.5), peak = at(0.5, 45.0);
    rig.run(90, tone(notch, 0.25f), l, r);
    const double notchDb = db(rms(l, settled) / (0.25 / std::sqrt(2.0)));
    rig.run(90, tone(peak, 0.25f), l, r);
    const double peakDb = db(rms(l, settled) / (0.25 / std::sqrt(2.0)));
    std::printf("ps101: notch %.0f Hz %.1f dB, peak %.0f Hz %+.1f dB\n", notch, notchDb, peak, peakDb);
    CHECK(notchDb < -18.0 && notchDb > -22.0);   // the spec's -20 dB
    CHECK(peakDb > 5.0 && peakDb < 6.0);         // and +6

    // DEPTH fully counter-clockwise: the phased signal alone, flat
    rig.set("depth", 0.0f);
    rig.run(90, tone(notch, 0.25f), l, r);
    CHECK(std::fabs(db(rms(l, settled) / (0.25 / std::sqrt(2.0)))) < 0.2);
    rig.set("depth", 1.0f);

    // MAIN + AUX: the fourth section's tap has no notch where the eighth's does
    rig.run(90, tone(notch, 0.25f), l, r);
    CHECK(db(rms(r, settled)) > db(rms(l, settled)) + 12.0);
    // TWO UNITS: each side its own
    rig.set("outputs", 1.0f);
    rig.run(40, [](long n, float& L, float& R, float& sc) { L = 0.3f * noise(); R = 0.0f; sc = 0.0f; (void)n; }, l, r);
    CHECK(rms(l, settled / 2) > 0.05 && rms(r, 0) < 1e-6);
    rig.set("outputs", 0.0f);

    // OUT, and the power off: the input as it came, once the key's fade is over
    for (const char* key : {"inout", "power"}) {
        rig.set(key, 0.0f);
        std::vector<float> wantL, wantR;
        dice = 7;
        for (int i = 0; i < 30 * static_cast<int>(frames); ++i) wantL.push_back(0.3f * noise()), wantR.push_back(-0.2f * noise());
        dice = 7;
        rig.run(30, [](long n, float& L, float& R, float& sc) { L = 0.3f * noise(); R = -0.2f * noise(); sc = 0.0f; (void)n; }, l, r);
        float worst = 0.0f;
        for (std::size_t i = 4 * frames; i < l.size(); ++i) worst = std::max({worst, std::fabs(l[i] - wantL[i]), std::fabs(r[i] - wantR[i])});
        CHECK(worst < 1e-5f);
        rig.set(key, 1.0f);
    }

    // the oscillator: at 10 Hz the control goes over its whole range in a second; at 0.1 Hz hardly
    std::vector<float> cv;
    const auto silence = [](long, float& L, float& R, float& sc) { L = R = sc = 0.0f; };
    rig.set("function", 1.0f), rig.set("osc", 1.0f);
    rig.run(188, silence, l, r, &cv, 2);
    CHECK(*std::min_element(cv.begin(), cv.end()) < 0.1f && *std::max_element(cv.begin(), cv.end()) > 0.9f);
    cv.clear();
    rig.set("osc", 0.0f);
    rig.run(188, silence, l, r, &cv, 2);
    CHECK(*std::max_element(cv.begin(), cv.end()) - *std::min_element(cv.begin(), cv.end()) < 0.25f);

    // the follower: a loud burst opens it in tens of milliseconds, RELEASE 0.1 s lets it go
    rig.set("function", 2.0f), rig.set("threshold", 1.0f), rig.set("release", 0.0f);
    cv.clear();
    rig.run(200, silence, l, r, &cv, 5);
    CHECK(cv.back() < 1e-3f);
    cv.clear();
    rig.run(20, tone(200.0, 0.8f), l, r, &cv, 5);
    CHECK(cv[4] > 0.95f);   // 27 ms in
    cv.clear();
    rig.run(94, silence, l, r, &cv, 5);
    CHECK(cv.back() < 0.01f);   // half a second
    // the spec: with THRESHOLD clockwise, peaks of -6 dB give full phasing; -20 dB ones hardly any
    for (const auto& [level, want] : std::vector<std::pair<float, bool>>{{0.5f, true}, {0.1f, false}}) {
        rig.run(200, silence, l, r);
        cv.clear();
        rig.run(60, tone(200.0, level), l, r, &cv, 5);
        std::printf("ps101: follower at %.0f dB peaks: %.2f\n", db(level), static_cast<double>(cv.back()));
        CHECK(want ? cv.back() > 0.95f : cv.back() < 0.6f);
    }
    rig.run(200, silence, l, r);
    // ... on the sidechain: the input alone does not open it, the sidechain does
    rig.set("envfrom", 1.0f);
    cv.clear();
    rig.run(20, tone(200.0, 0.8f), l, r, &cv, 5);
    CHECK(cv.back() < 1e-3f);
    cv.clear();
    rig.run(20, [](long n, float& L, float& R, float& sc) { L = R = 0.0f; sc = static_cast<float>(0.8 * std::sin(2.0 * M_PI * 200.0 * n / rate)); }, l, r, &cv, 5);
    CHECK(cv.back() > 0.9f);
    rig.set("envfrom", 0.0f);

    // REMOTE: the value is the control voltage
    rig.set("function", 3.0f), rig.set("remote", 0.7f);
    cv.clear();
    rig.run(30, silence, l, r, &cv, 2);
    CHECK(std::fabs(cv.back() - 0.7f) < 1e-3f);

    // a NaN clears the networks, and the sound comes back
    rig.run(4, [](long n, float& L, float& R, float& sc) { L = n % 300 == 0 ? NAN : 0.1f; R = 0.1f; sc = 0.0f; }, l, r);
    rig.run(20, tone(440.0, 0.2f), l, r);
    bool finite = true;
    for (std::size_t i = 0; i < l.size(); ++i) finite = finite && std::isfinite(l[i]) && std::isfinite(r[i]);
    CHECK(finite && rms(l, 10 * frames) > 0.01);

    // the presets: every value one the cell has, a second of noise through each, finite and under +12 dB
    std::ifstream in("../src/MIXER/PS101/presets.txt");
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
    CHECK(presets.size() == 13);
    const std::map<std::string, float> defaults = {{"inout", 1}, {"depth", 1}, {"osc", 0.35f}, {"phase", 0.5f}, {"threshold", 0.6f}, {"release", 0.83f},
                                                   {"function", 1}, {"power", 1}, {"remote", 0}, {"outputs", 0}, {"envfrom", 0}};
    for (const auto& [name, values] : presets) {
        for (const auto& [key, def] : defaults) {   // a value the preset does not name is its default
            const auto it = values.find(key);
            rig.set(key.c_str(), it == values.end() ? def : it->second);
        }
        for (const auto& kv : values)
            if (!rig.id.count(kv.first)) {
                std::printf("  %s: no %s\n", name.c_str(), kv.first.c_str());
                CHECK(false);
            }
        rig.run(188, [](long, float& L, float& R, float& sc) { L = 0.25f * noise(); R = 0.25f * noise(); sc = 0.25f * noise(); }, l, r);
        float worst = 0.0f;
        bool ok = true;
        for (std::size_t i = 0; i < l.size(); ++i) ok = ok && std::isfinite(l[i]) && std::isfinite(r[i]), worst = std::max({worst, std::fabs(l[i]), std::fabs(r[i])});
        if (!ok || worst > 1.0f) std::printf("  %s: peak %.2f\n", name.c_str(), static_cast<double>(worst));
        CHECK(ok && worst < 1.0f);
    }

    if (failures == 0) std::printf("test_ps101: all passed\n");
    return failures == 0 ? 0 : 1;
}
