// The 2K2M cell: its scan (--describe, four inputs), the cell sample for sample the circuit
// (Tube2k2m.hpp) run here - INTERNAL, then EXTERNAL fed by the slot's sidechain - and its
// reduction meter: a loud sidechain pulls a quiet track down, the same track with the sidechain
// silent passes, and the meter says so.
#include "CELLS/CellHost.hpp"
#include "MIXER/TUBE2K2M/Tube2k2m.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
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
constexpr float rate = 48000.0f;

bool waitFor(const std::function<bool()>& f, int ms)
{
    for (int i = 0; i < ms; ++i) {
        if (f()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return f();
}

float db(float a) { return 20.0f * std::log10(std::max(a, 1e-9f)); }

/// @brief The panel's defaults, as the cell starts.
k2m::Settings defaults()
{
    k2m::Settings s;
    s.inputDb = 0.0f;
    s.threshold = 0.6f;
    s.attack = 0.15f;
    s.release = 0.3f;
    s.drive = 0.5f;
    s.bias = 0.55f;
    s.mix = 1.0f;
    s.outputDb = 0.0f;
    return s;
}

/// @brief A second of a 200 Hz tone at @p a (left) and 300 Hz (right) through the cell and
///        through @p unit, the sidechain 60 Hz at @p sc (0: none sent). The worst difference
///        between them; @p rmsOut the cell's output level over the last half.
float run(CellHost& host, k2m::Unit& unit, const k2m::Settings& s, float a, float sc, float& rmsOut)
{
    std::vector<float> l(frames), r(frames), wl(frames), wr(frames), side(frames);
    float worst = 0.0f;
    double sum = 0.0;
    std::size_t n = 0;
    for (unsigned int b = 0; b < 190; ++b) {
        for (unsigned int i = 0; i < frames; ++i) {
            const double t = (b * frames + i) / static_cast<double>(rate);
            l[i] = wl[i] = static_cast<float>(a * std::sin(2 * M_PI * 200.0 * t));
            r[i] = wr[i] = static_cast<float>(a * std::sin(2 * M_PI * 300.0 * t));
            side[i] = static_cast<float>(sc * std::sin(2 * M_PI * 60.0 * t));
        }
        std::vector<float> quiet(frames, 0.0f);
        unit.process(wl.data(), wr.data(), frames, s, s.external ? (sc > 0.0f ? side.data() : quiet.data()) : nullptr);
        CellHost::BlockOptions o;
        o.deadlineNs = CellHost::nowNs() + 1000000000;
        o.sidechain = sc > 0.0f ? side.data() : nullptr;
        CHECK(host.process(0, l.data(), r.data(), frames, {}, o));
        if (b == 95) {   // the meters from here: the last half, settled
            float m[8];
            host.takeMeters(0, m, 8);
        }
        for (unsigned int i = 0; i < frames; ++i) {
            worst = std::max(worst, std::max(std::fabs(l[i] - wl[i]), std::fabs(r[i] - wr[i])));
            if (b >= 95) sum += static_cast<double>(l[i]) * l[i], ++n;
        }
    }
    rmsOut = static_cast<float>(std::sqrt(sum / static_cast<double>(n)));
    return worst;
}

}  // namespace

int main()
{
    // the scan's answer
    {
        FILE* p = popen("./tube2k2m_test --describe", "r");
        CHECK(p != nullptr);
        std::string json;
        char buf[512];
        while (p && std::fgets(buf, sizeof buf, p)) json += buf;
        if (p) pclose(p);
        CHECK(json.find("\"name\":\"tube2k2m\"") != std::string::npos);
        CHECK(json.find("\"category\":\"compressor\"") != std::string::npos);
        CHECK(json.find("\"in\":4") != std::string::npos);
        CHECK(json.find("\"sidechain\"") != std::string::npos);
    }

    CellHost host("tube2k2m", "./tube2k2m_test", 0);
    CHECK(waitFor([&] { return host.live(); }, 5000));
    host.setSynchronous(true);
    const auto set = [&](const char* id, float v) {
        const int i = host.paramIndex(id);
        CHECK(i >= 0);
        host.setParam(0, i, v);
    };
    char text[64];
    CHECK(host.paramText(0, host.paramIndex("sidechain"), text, sizeof text) && std::strcmp(text, "INTERNAL") == 0);
    CHECK(host.paramText(0, host.paramIndex("output"), text, sizeof text) && std::strcmp(text, "+0.0 dB") == 0);

    // INTERNAL: the circuit's own answer
    k2m::Unit unit;
    unit.prepare(rate);
    float loud = 0.0f;
    const float worstInt = run(host, unit, defaults(), 0.5f, 0.0f, loud);
    float m[8] = {};
    const int meters = host.takeMeters(0, m, 8);
    std::printf("2k2m cell: INTERNAL worst %.2g, out %.1f dB, reduction meter %.1f dB, late %llu\n", static_cast<double>(worstInt),
                static_cast<double>(db(loud)), static_cast<double>(db(m[2])), static_cast<unsigned long long>(host.lateBlocks()));
    CHECK(worstInt < 1e-5f);
    CHECK(meters == 3);
    CHECK(host.lateBlocks() == 0);

    // EXTERNAL: a quiet track, a loud sidechain pulls it down; with the sidechain silent it passes
    set("sidechain", 1.0f);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    k2m::Settings ext = defaults();
    ext.external = true;
    float ducked = 0.0f, open = 0.0f;
    const float worstExt = run(host, unit, ext, 0.05f, 2.0f, ducked);
    host.takeMeters(0, m, 8);
    const float duckMeter = m[2];
    const float worstOpen = run(host, unit, ext, 0.05f, 0.0f, open);
    host.takeMeters(0, m, 8);
    std::printf("2k2m cell: EXTERNAL worst %.2g / %.2g, ducked %.1f dB (meter %.1f dB), sidechain silent %.1f dB (meter %.1f dB)\n",
                static_cast<double>(worstExt), static_cast<double>(worstOpen), static_cast<double>(db(ducked)), static_cast<double>(db(duckMeter)),
                static_cast<double>(db(open)), static_cast<double>(db(m[2])));
    CHECK(worstExt < 1e-5f && worstOpen < 1e-5f);
    CHECK(db(ducked) < db(open) - 3.0f);     // the sidechain compresses it
    CHECK(db(duckMeter) < -3.0f);            // and the meter shows it
    CHECK(db(m[2]) > db(duckMeter) + 3.0f);  // less once the sidechain is silent

    // STEREO: a loud left, a quiet right. LINKED pulls the right down with the left; DUAL leaves it
    // its own; MONO puts the one channel on both sides
    set("sidechain", 0.0f);
    const auto stereo = [&](float mode, float& gainRight, float& sideDiff) {
        set("stereo", mode);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        std::vector<float> l(frames), r(frames);
        double in = 0.0, out = 0.0;
        sideDiff = 0.0f;
        for (unsigned int b = 0; b < 190; ++b) {
            for (unsigned int i = 0; i < frames; ++i) {
                const double t = (b * frames + i) / static_cast<double>(rate);
                l[i] = static_cast<float>(1.5 * std::sin(2 * M_PI * 200.0 * t));
                r[i] = static_cast<float>(0.02 * std::sin(2 * M_PI * 300.0 * t));
                if (b >= 95) in += static_cast<double>(r[i]) * r[i];
            }
            CellHost::BlockOptions o;
            o.deadlineNs = CellHost::nowNs() + 1000000000;
            CHECK(host.process(0, l.data(), r.data(), frames, {}, o));
            for (unsigned int i = 0; i < frames; ++i) {
                if (b >= 95) out += static_cast<double>(r[i]) * r[i];
                sideDiff = std::max(sideDiff, std::fabs(l[i] - r[i]));
            }
        }
        gainRight = db(static_cast<float>(std::sqrt(out / in)));
    };
    float linkedRight = 0.0f, dualRight = 0.0f, monoRight = 0.0f, diff = 0.0f, monoDiff = 0.0f;
    stereo(1.0f, linkedRight, diff);
    stereo(2.0f, dualRight, diff);
    stereo(0.0f, monoRight, monoDiff);
    std::printf("2k2m cell: STEREO the quiet right's gain: LINKED %.1f dB, DUAL %.1f dB; MONO's sides differ by %g\n",
                static_cast<double>(linkedRight), static_cast<double>(dualRight), static_cast<double>(monoDiff));
    CHECK(dualRight > linkedRight + 3.0f);   // its own detector: not pulled down by the left
    CHECK(monoDiff < 1e-6f);                 // one channel on both sides
    set("stereo", 1.0f);

    if (failures == 0) std::printf("test_2k2m_cell: all passed\n");
    return failures == 0 ? 0 : 1;
}
