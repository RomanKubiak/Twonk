// The core's old inserts as cells - ladder, eq, comp, drive and plate: each one's scan
// (--describe), the cell sample for sample the unit it wraps run here at its defaults, the
// compressor ducked by its sidechain (EXTERNAL), and every drive model bounded and not a bypass.
#include "CELLS/CellHost.hpp"
#include "MIXER/COMP/Compressor.hpp"
#include "Drive.hpp"
#include "MIXER/EQ/Equalizer.hpp"
#include "MIXER/FILTER/LadderFilter.hpp"
#include "MIXER/PLATE/Plate.hpp"
#include "MIXER/DRIVE/ToneBender.hpp"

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

std::string describe(const char* program)
{
    FILE* p = popen((std::string("./") + program + " --describe").c_str(), "r");
    std::string json;
    char buf[512];
    while (p && std::fgets(buf, sizeof buf, p)) json += buf;
    if (p) pclose(p);
    return json;
}

bool block(CellHost& host, float* l, float* r, const float* sidechain = nullptr)
{
    CellHost::BlockOptions o;
    o.deadlineNs = CellHost::nowNs() + 1000000000;
    o.sidechain = sidechain;
    return host.process(0, l, r, frames, {}, o);
}

/// @brief Half a second of a tone burst, then its tail, through @p host and through @p unit
///        (in place, the same blocks): the worst difference.
template <typename F>
float compare(CellHost& host, F unit, float amplitude = 0.4f)
{
    std::vector<float> l(frames), r(frames), wl(frames), wr(frames);
    float worst = 0.0f;
    for (unsigned int b = 0; b < 95; ++b) {
        for (unsigned int i = 0; i < frames; ++i) {
            const double t = (b * frames + i) / static_cast<double>(rate);
            const float env = b < 40 ? 1.0f : 0.0f;
            l[i] = wl[i] = static_cast<float>(env * amplitude * std::sin(2 * M_PI * 330.0 * t));
            r[i] = wr[i] = static_cast<float>(env * amplitude * 0.75 * std::sin(2 * M_PI * 495.0 * t));
        }
        unit(wl.data(), wr.data());
        CHECK(block(host, l.data(), r.data()));
        for (unsigned int i = 0; i < frames; ++i) worst = std::max(worst, std::max(std::fabs(l[i] - wl[i]), std::fabs(r[i] - wr[i])));
    }
    return worst;
}

bool start(CellHost& host)
{
    const bool ok = waitFor([&] { return host.live(); }, 5000);
    host.setSynchronous(true);
    return ok;
}

void report(const char* name, float worst, CellHost& host)
{
    std::printf("%s cell: worst %.2g against its unit, late %llu\n", name, static_cast<double>(worst),
                static_cast<unsigned long long>(host.lateBlocks()));
    CHECK(worst < 1e-5f);
    CHECK(host.lateBlocks() == 0);
}

}  // namespace

int main()
{
    // --- ladder
    {
        const std::string json = describe("filter_test");   // the FILTER cell, its LADDER model (the default)
        CHECK(json.find("\"name\":\"filter\"") != std::string::npos && json.find("\"category\":\"filter\"") != std::string::npos);
        CellHost host("filter", "./filter_test", 0);
        CHECK(start(host));
        char text[64];
        CHECK(host.paramText(0, host.paramIndex("mode"), text, sizeof text) && std::strcmp(text, "LP24") == 0);
        CHECK(host.paramText(0, host.paramIndex("cutoff"), text, sizeof text) && std::strstr(text, "kHz") != nullptr);
        ladder::LadderFilter f;
        f.setSampleRate(rate);
        const auto apply = [&] {
            f.setMode(ladder::LadderFilter::lp24);
            f.setCutoff(std::min(20.0f * std::pow(1000.0f, 0.75f), rate * 0.45f));
            f.setResonance(0.2f);
            f.setDrive(1.0f);
        };
        apply();
        f.reset();
        std::array<float, 2> last{}, dc{};
        const float dcCoef = 1.0f - std::exp(-2.0f * 3.14159265358979f * 10.0f / rate);
        const float worst = compare(host, [&](float* l, float* r) {
            apply();
            f.processBlock(l, r, frames, false, 0.0f, 1.0f, dcCoef, last, dc);
        });
        report("ladder", worst, host);
    }

    // --- eq
    {
        const std::string json = describe("eq_test");
        CHECK(json.find("\"name\":\"eq\"") != std::string::npos && json.find("\"category\":\"eq\"") != std::string::npos);
        CellHost host("eq", "./eq_test", 0);
        CHECK(start(host));
        // a shape that uses every section: the defaults are flat, which would prove nothing
        const float v[fx::eqValueCount] = {0.8f, 0.3f, 0.6f, 0.7f, 0.3f, 0.8f};
        const char* ids[fx::eqValueCount] = {"low", "mid", "midfreq", "high", "locut", "hicut"};
        for (int i = 0; i < fx::eqValueCount; ++i) host.setParam(0, host.paramIndex(ids[i]), v[i]);
        fx::Equalizer eq;
        eq.setSampleRate(rate);
        const float worst = compare(host, [&](float* l, float* r) {
            eq.configure(v);
            eq.process(l, r, frames);
        });
        report("eq", worst, host);
        char text[64];   // the cell's own text for the value it has (after a block, as the values reach it)
        CHECK(host.paramText(0, host.paramIndex("locut"), text, sizeof text) && std::strstr(text, "Hz") != nullptr);
    }

    // --- comp: INTERNAL against the unit, then EXTERNAL ducked by a loud sidechain
    {
        const std::string json = describe("comp_test");
        CHECK(json.find("\"name\":\"comp\"") != std::string::npos && json.find("\"category\":\"compressor\"") != std::string::npos);
        CHECK(json.find("\"sidechain\"") != std::string::npos);
        CellHost host("comp", "./comp_test", 0);
        CHECK(start(host));
        fx::Compressor comp;
        comp.setSampleRate(rate);
        const float worst = compare(host, [&](float* l, float* r) { comp.process(l, r, frames, fx::compDefaults); }, 0.8f);
        report("comp", worst, host);
        float m[4] = {};
        host.takeMeters(0, m, 4);
        std::printf("comp cell: reduction meter %.1f dB\n", 20.0 * std::log10(std::max(m[2], 1e-6f)));
        CHECK(m[2] < 0.9f);   // a loud tone was compressed

        // EXTERNAL: a quiet tone left alone with the sidechain silent, pulled down by a loud one
        host.setParam(0, host.paramIndex("sidechain"), 1.0f);
        const auto level = [&](float sc) {
            std::vector<float> l(frames), r(frames), side(frames);
            double sum = 0.0;
            for (unsigned int b = 0; b < 100; ++b) {
                for (unsigned int i = 0; i < frames; ++i) {
                    const double t = (b * frames + i) / static_cast<double>(rate);
                    l[i] = r[i] = static_cast<float>(0.05 * std::sin(2 * M_PI * 200.0 * t));
                    side[i] = static_cast<float>(sc * std::sin(2 * M_PI * 60.0 * t));
                }
                CHECK(block(host, l.data(), r.data(), sc > 0.0f ? side.data() : nullptr));
                if (b >= 50) for (float s : l) sum += static_cast<double>(s) * s;
            }
            return 10.0 * std::log10(sum / (50.0 * frames));
        };
        const double alone = level(0.0f), ducked = level(0.9f);
        std::printf("comp cell EXTERNAL: sidechain silent %.1f dB, loud %.1f dB\n", alone, ducked);
        CHECK(ducked < alone - 6.0);
    }

    // --- drive: RAT at its defaults against the board's model, then every model flat out
    {
        const std::string json = describe("drive_test");
        CHECK(json.find("\"name\":\"drive\"") != std::string::npos && json.find("\"category\":\"distortion\"") != std::string::npos);
        CellHost host("drive", "./drive_test", 0);
        CHECK(start(host));
        char text[64];
        CHECK(host.paramText(0, host.paramIndex("model"), text, sizeof text) && std::strcmp(text, "RAT") == 0);
        CHECK(host.paramText(0, host.paramIndex("gate"), text, sizeof text) && std::strcmp(text, "OFF") == 0);
        odyssey::Drive dl, dr;
        dl.init(rate);
        dr.init(rate);
        odyssey::DrivePatch patch;
        patch.model = static_cast<odyssey::DriveModel>(1 + 3);
        patch.drive = 0.5f;
        patch.tone = 0.5f;
        patch.level = 0.7f;
        const float worst = compare(host, [&](float* l, float* r) {
            // as the cell does: a mono block (the burst's silent tail) shaped once, on the left
            const bool mono = std::equal(l, l + frames, r);
            for (unsigned int i = 0; i < frames; ++i) l[i] = dl.process(l[i], patch), r[i] = mono ? l[i] : dr.process(r[i], patch);
        });
        report("drive", worst, host);

        const char* models[] = {"CLIP", "DIODE", "GERM", "RAT", "MUFF", "FOLD", "TBEND"};
        host.setParam(0, host.paramIndex("drive"), 1.0f);
        for (int model = 0; model < 7; ++model) {
            host.setParam(0, host.paramIndex("model"), static_cast<float>(model));
            std::vector<float> l(frames), r(frames);
            bool finite = true;
            float peak = 0.0f, diff = 0.0f;
            for (unsigned int b = 0; b < 20; ++b) {
                for (unsigned int i = 0; i < frames; ++i)
                    l[i] = r[i] = 0.8f * std::sin(static_cast<float>(b * frames + i) * 2.0f * 3.14159f * 220.0f / rate);
                const std::vector<float> in = l;
                block(host, l.data(), r.data());
                for (unsigned int i = 0; i < frames; ++i) {
                    finite = finite && std::isfinite(l[i]);
                    peak = std::max(peak, std::fabs(l[i]));
                    if (b >= 4) diff = std::max(diff, std::fabs(l[i] - in[i]));
                }
            }
            char what[64];
            std::snprintf(what, sizeof what, "drive %s: peak %.2f, change %.2f", models[model], static_cast<double>(peak), static_cast<double>(diff));
            std::printf("%s\n", what);
            CHECK(finite && peak < 4.0f && diff > 0.01f);
        }
    }

    // --- plate
    {
        const std::string json = describe("plate_test");
        CHECK(json.find("\"name\":\"plate\"") != std::string::npos && json.find("\"category\":\"reverb\"") != std::string::npos);
        CellHost host("plate", "./plate_test", 0);
        CHECK(start(host));
        char text[64];
        CHECK(host.paramText(0, host.paramIndex("predelay"), text, sizeof text) && std::strcmp(text, "10 ms") == 0);
        plate::Plate tank;
        tank.prepare(rate);
        const float v[plate::valueCount] = {0.6f, 0.4f, 0.1f, 0.8f, 0.3f, 0.3f};
        const float worst = compare(host, [&](float* l, float* r) { tank.process(l, r, frames, v); });
        report("plate", worst, host);
    }

    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
