// The spring and bbd cells: each one's scan (--describe), the cell sample for sample the unit
// it wraps (Spring.hpp, BucketBrigade.hpp) run here at its defaults, SHAKE knocking the tank from
// silence, and the BBD's TIME gliding when it is moved (no step, as a turned clock does).
#include "BucketBrigade.hpp"
#include "CellHost.hpp"
#include "Spring.hpp"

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

bool block(CellHost& host, float* l, float* r)
{
    CellHost::BlockOptions o;
    o.deadlineNs = CellHost::nowNs() + 1000000000;
    return host.process(0, l, r, frames, {}, o);
}

/// @brief Half a second of a tone burst through @p host and through @p unit (in place, the
///        same blocks): the worst difference.
template <typename F>
float compare(CellHost& host, F unit)
{
    std::vector<float> l(frames), r(frames), wl(frames), wr(frames);
    float worst = 0.0f;
    for (unsigned int b = 0; b < 95; ++b) {
        for (unsigned int i = 0; i < frames; ++i) {
            const double t = (b * frames + i) / static_cast<double>(rate);
            const float env = b < 10 ? 1.0f : 0.0f;   // a burst, then its tail
            l[i] = wl[i] = static_cast<float>(env * 0.4 * std::sin(2 * M_PI * 330.0 * t));
            r[i] = wr[i] = static_cast<float>(env * 0.3 * std::sin(2 * M_PI * 495.0 * t));
        }
        unit(wl.data(), wr.data());
        CHECK(block(host, l.data(), r.data()));
        for (unsigned int i = 0; i < frames; ++i) worst = std::max(worst, std::max(std::fabs(l[i] - wl[i]), std::fabs(r[i] - wr[i])));
    }
    return worst;
}

}  // namespace

int main()
{
    // --- spring
    {
        const std::string json = describe("spring_test");
        CHECK(json.find("\"name\":\"spring\"") != std::string::npos);
        CHECK(json.find("\"category\":\"reverb\"") != std::string::npos);
        CHECK(json.find("\"shake\"") != std::string::npos);
        CellHost host("spring", "./spring_test", 0);
        CHECK(waitFor([&] { return host.live(); }, 5000));
        host.setSynchronous(true);
        char text[64];
        CHECK(host.paramText(0, host.paramIndex("length"), text, sizeof text) && std::strstr(text, "ms") != nullptr);
        spring::Tank tank;
        tank.prepare(rate);
        std::vector<float> v = {0.5f, 0.6f, 0.69f, 0.9f, 0.5f, 0.2f, 0.5f, 0.7f, 0.2f, 0.0f, 0.3f, 0.0f};
        const float worst = compare(host, [&](float* l, float* r) { tank.process(l, r, frames, v.data()); });
        std::printf("spring cell: worst %.2g against the tank, late %llu\n", static_cast<double>(worst),
                    static_cast<unsigned long long>(host.lateBlocks()));
        CHECK(worst < 1e-5f);
        CHECK(host.lateBlocks() == 0);
        // SHAKE: held, it knocks the tank, heard in silence
        std::vector<float> l(frames, 0.0f), r(frames, 0.0f);
        for (int b = 0; b < 400; ++b) {   // let the burst's tail die
            std::fill(l.begin(), l.end(), 0.0f), std::fill(r.begin(), r.end(), 0.0f);
            block(host, l.data(), r.data());
        }
        float before = 0.0f, after = 0.0f;
        for (int b = 0; b < 20; ++b) {
            std::fill(l.begin(), l.end(), 0.0f), std::fill(r.begin(), r.end(), 0.0f);
            block(host, l.data(), r.data());
            for (float s : l) before = std::max(before, std::fabs(s));
        }
        host.setParam(0, host.paramIndex("shake"), 1.0f);
        for (int b = 0; b < 40; ++b) {
            std::fill(l.begin(), l.end(), 0.0f), std::fill(r.begin(), r.end(), 0.0f);
            block(host, l.data(), r.data());
            for (float s : l) after = std::max(after, std::fabs(s));
        }
        host.setParam(0, host.paramIndex("shake"), 0.0f);
        std::printf("spring cell: silence %.2g, knocked %.2g\n", static_cast<double>(before), static_cast<double>(after));
        CHECK(after > 1e-3f && after > 100.0f * before);
    }

    // --- bbd
    {
        const std::string json = describe("bbd_test");
        CHECK(json.find("\"name\":\"bbd\"") != std::string::npos);
        CHECK(json.find("\"category\":\"delay\"") != std::string::npos);
        CHECK(json.find("\"stages\"") != std::string::npos);
        CellHost host("bbd", "./bbd_test", 0);
        CHECK(waitFor([&] { return host.live(); }, 5000));
        host.setSynchronous(true);
        char text[64];
        CHECK(host.paramText(0, host.paramIndex("stages"), text, sizeof text) && std::strcmp(text, "1024") == 0);
        bbd::Unit chip;
        chip.prepare(rate);
        std::vector<float> v = {0.35f, 2.0f, 0.4f, 0.3f, 0.5f, 0.5f, 1.0f, 0.6f, 0.2f, 0.4f};
        const float worst = compare(host, [&](float* l, float* r) { chip.process(l, r, frames, v.data(), nullptr); });
        std::printf("bbd cell: worst %.2g against the chip, late %llu\n", static_cast<double>(worst), static_cast<unsigned long long>(host.lateBlocks()));
        CHECK(worst < 1e-5f);
        CHECK(host.lateBlocks() == 0);
        // TIME moved a long way between two blocks: a steady tone through it bends, it does not
        // click - no sample jumps further than the tone itself moves
        host.setParam(0, host.paramIndex("depth"), 0.0f);
        host.setParam(0, host.paramIndex("feedback"), 0.5f);
        host.setParam(0, host.paramIndex("time"), 0.2f);
        std::vector<float> l(frames), r(frames), out;
        unsigned int n = 0;
        const auto tone = [&](int blocks) {
            for (int b = 0; b < blocks; ++b, ++n) {
                for (unsigned int i = 0; i < frames; ++i)
                    l[i] = r[i] = static_cast<float>(0.3 * std::sin(2 * M_PI * 220.0 * (n * frames + i) / rate));
                block(host, l.data(), r.data());
                out.insert(out.end(), l.begin(), l.end());
            }
        };
        tone(60);
        host.setParam(0, host.paramIndex("time"), 0.45f);
        tone(60);
        float jump = 0.0f;
        for (std::size_t i = 60 * frames - 4 * frames; i + 1 < out.size(); ++i) jump = std::max(jump, std::fabs(out[i + 1] - out[i]));
        const float most = static_cast<float>(0.3 * 2 * M_PI * 220.0 / rate);   // the tone's own steepest step, wet only
        std::printf("bbd cell: TIME moved, the steepest step %.3g (the tone's own %.3g)\n", static_cast<double>(jump), static_cast<double>(most));
        CHECK(jump < 4.0f * most);
    }

    if (failures == 0) std::printf("test_spring_cell: all passed\n");
    return failures == 0 ? 0 : 1;
}
