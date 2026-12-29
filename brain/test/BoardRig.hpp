#pragma once
// What the tests of the drum machines whose cells are on src/CELLS/runtime/BoardPlayer.hpp share: the cell alone in
// blocks of any length, what every such machine must do, and the built cell through the host.
#include "CELLS/CellHost.hpp"
#include "DRUMS/DrumMachines.hpp"

#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

inline int failures = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        if (!(c)) {                                                           \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);          \
            ++failures;                                                       \
        }                                                                     \
    } while (0)

struct Hit {
    int frame, note, velocity;
    hit::Shape shape{};
};

template <class Cell>
struct Rig {
    Cell cell;
    std::vector<float> values;
    int channels;
    std::array<std::vector<float>, cell::maxChannelsOut> out;
    explicit Rig(void (*describe)(cell::Descriptor&), float rate = 48000.0f)
    {
        cell::Descriptor d{};
        describe(d);
        channels = static_cast<int>(d.channelsOut);
        for (std::uint32_t i = 0; i < d.paramCount; ++i) values.push_back(d.params[i].def);
        cell.prepare(rate);
        cell.setParams(values.data(), static_cast<int>(values.size()));
        cell.reset();
    }
    void set(int i, float x)
    {
        values[static_cast<std::size_t>(i)] = x;
        cell.setParams(values.data(), static_cast<int>(values.size()));
    }
    void play(const std::vector<Hit>& hits, int frames, int block = 256)
    {
        for (auto& c : out) c.assign(static_cast<std::size_t>(frames), 0.0f);
        std::vector<cell::MidiEvent> events;
        for (int at = 0; at < frames; at += block) {
            cell::Io io{};
            io.frames = static_cast<unsigned int>(std::min(block, frames - at));
            events.clear();
            for (const Hit& h : hits)
                if (h.frame >= at && h.frame < at + static_cast<int>(io.frames))
                    hit::write(h.shape, h.note, h.velocity, [&](std::uint8_t a, std::uint8_t b, std::uint8_t c) {
                        events.push_back({static_cast<std::uint32_t>(h.frame - at), {a, b, c, 0}});
                    });
            io.midi = events.data();
            io.midiCount = static_cast<unsigned int>(events.size());
            for (std::size_t c = 0; c < out.size(); ++c) io.out[c] = out[c].data() + at;
            cell.process(io);
        }
    }
    const std::vector<float>& channel(int c) const { return out[static_cast<std::size_t>(c)]; }
    float peak(int c, int from = 0) const
    {
        float p = 0.0f;
        for (std::size_t i = static_cast<std::size_t>(from); i < channel(c).size(); ++i) p = std::max(p, std::fabs(channel(c)[i]));
        return p;
    }
    /// @brief The first frame of channel @p c over a fiftieth of its peak.
    int start(int c) const
    {
        const float over = peak(c) * 0.02f;
        for (std::size_t i = 0; i < channel(c).size(); ++i)
            if (std::fabs(channel(c)[i]) > over) return static_cast<int>(i);
        return -1;
    }
    bool finite() const
    {
        for (const auto& x : out)
            for (const float v : x)
                if (!std::isfinite(v) || std::fabs(v) > 8.0f) return false;
        return true;
    }
};

inline double power(const std::vector<float>& x)
{
    double e = 0.0;
    for (const float v : x) e += static_cast<double>(v) * v;
    return e;
}
/// @brief Where 95 % of its energy has gone by, and how fast it moves against how loud it is.
inline double length95(const std::vector<float>& x)
{
    const double all = power(x);
    double e = 0.0;
    std::size_t i = 0;
    for (; i < x.size() && e < 0.95 * all; ++i) e += static_cast<double>(x[i]) * x[i];
    return static_cast<double>(i);
}
inline double bright(const std::vector<float>& x)
{
    double d = 0.0;
    for (std::size_t i = 1; i < x.size(); ++i) d += static_cast<double>(x[i] - x[i - 1]) * (x[i] - x[i - 1]);
    return std::sqrt(d / power(x));
}

/// @brief What each machine must do, by its row of drm::list.
template <class Cell>
void everySound(int which, void (*describe)(cell::Descriptor&))
{
    const drm::Machine& m = drm::list[which];
    for (int k = 0; k < m.soundCount; ++k) {
        const drm::Sound& s = m.sounds[k];
        const drm::Out& o = m.outs[s.out];
        Rig<Cell> rig(describe);
        rig.play({}, 4800);
        for (int c = 0; c < rig.channels; ++c) CHECK(rig.peak(c) == 0.0f);   // at rest silent to the bit
        rig.play({{1000, s.note, 100}}, 6 * 48000);
        const int c = o.right >= 0 && rig.peak(o.right) > rig.peak(o.left) ? o.right : o.left;
        const float loud = rig.peak(c);
        float others = 0.0f;
        for (int k2 = 0; k2 < rig.channels; ++k2)
            if (k2 != o.left && k2 != o.right) others = std::max(others, rig.peak(k2));
        const double late = (rig.start(c) - 1000) / 48.0;
        const std::vector<float> plain = rig.channel(c);
        std::printf("%s: %-10s peak %5.1f dB, others %6.1f, starts %+.2f ms, length %5.0f ms\n", m.id, s.name, 20.0 * std::log10(static_cast<double>(loud) + 1e-9),
                    20.0 * std::log10(static_cast<double>(others) + 1e-9), late, length95(plain) / 48.0);
        CHECK(loud > 0.03f && loud < 1.6f && others < loud * 0.01f && rig.finite());
        CHECK(late >= 0.0 && late < 6.0);
        CHECK(rig.peak(c, 6 * 48000 - 100) == 0.0f);   // and over, silent to the bit again
        // the same again, to the bit; softer is softer
        rig.play({{1000, s.note, 100}}, 6 * 48000);
        CHECK(rig.channel(c) == plain);
        rig.play({{1000, s.note, 30}}, 6 * 48000);
        CHECK(rig.peak(c) < loud * 0.95f && rig.peak(c) > 0.0f);
        // the step's own settings
        const auto shaped = [&](const hit::Shape& shape) {
            rig.play({{0, s.note, 100, shape}}, 6 * 48000);
            CHECK(rig.finite());
            return rig.channel(c);
        };
        const auto up = shaped({12.0f, 0, 0, 0}), down = shaped({-12.0f, 0, 0, 0}), tight = shaped({0, -0.7f, 0, 0}), dull = shaped({0, 0, -0.6f, 0}), thin = shaped({0, 0, 0.9f, 0});
        const double own = length95(plain) - 1000.0;
        std::printf("    an octave up %5.0f ms, down %5.0f, tight %5.0f; brightness %.3f, down %.3f, dull %.3f, thin %.3f\n", length95(up) / 48.0, length95(down) / 48.0, length95(tight) / 48.0,
                    bright(plain), bright(down), bright(dull), bright(thin));
        CHECK(length95(up) < own * 0.75 && length95(down) > own * 1.3);
        CHECK(bright(down) < bright(plain) && bright(dull) < bright(plain) && bright(thin) > bright(plain));
        CHECK(length95(tight) < own);
        rig.play({{1000, s.note, 100}}, 6 * 48000);
        CHECK(rig.channel(c) == plain);   // the next is the machine's own
    }
    // the length of the blocks changes nothing, nor does a crowd do harm; another rate plays as long
    const std::vector<Hit> hits = {{700, m.sounds[0].note, 100}, {700, m.sounds[1].note, 60}, {5000, m.sounds[4].note, 90}, {5111, m.sounds[3].note, 127}};
    Rig<Cell> a(describe), b(describe), slow(describe, 44100.0f);
    a.play(hits, 24000, 256);
    b.play(hits, 24000, 77);
    for (int c = 0; c < a.channels; ++c) CHECK(a.channel(c) == b.channel(c));
    std::vector<Hit> many;
    for (int i = 0; i < 300; ++i) many.push_back({10 + i / 50, 30 + i % 60, 1 + i % 127, {static_cast<float>(i % 25 - 12), 0.5f, 1.0f, 1.0f}});
    a.play(many, 24000);
    CHECK(a.finite());
    Rig<Cell> one(describe);
    one.play({{0, m.sounds[0].note, 100}}, 48000);
    slow.play({{0, m.sounds[0].note, 100}}, 44100);
    const int c0 = m.outs[m.sounds[0].out].left;
    CHECK(std::fabs(length95(one.channel(c0)) / 48000.0 - length95(slow.channel(c0)) / 44100.0) < 0.0005);
}

/// @brief The built cell: @p note comes out of the channels of @p mask.
inline void hosted(const char* id, const char* program, int note, unsigned mask)
{
    CellHost host(id, program, 0);
    for (int i = 0; i < 500 && !host.live(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    CHECK(host.live());
    if (!host.live()) return;
    for (const bool sync : {true, false}) {
        host.setSynchronous(sync);
        std::array<float, cell::maxChannelsOut> peaks{};
        std::array<float, 256> l{}, r{};
        int whole = 0;
        for (int b = 0; b < 150; ++b) {
            if (b == 20) CHECK(host.sendMidi(0, {0, {0x90, static_cast<std::uint8_t>(note), 110, 0}}));
            CHECK(host.beginBlock(0, 256, {}));
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            if (!host.endBlock(0, l.data(), r.data(), 256, CellHost::nowNs() + 100000000)) continue;
            ++whole;
            for (int c = 0; c < cell::maxChannelsOut; ++c)
                for (int i = 0; i < 256; ++i) peaks[static_cast<std::size_t>(c)] = std::max(peaks[static_cast<std::size_t>(c)], std::fabs(host.output(0, c)[i]));
        }
        CHECK(whole > 130);
        for (int c = 0; c < cell::maxChannelsOut; ++c) CHECK((peaks[static_cast<std::size_t>(c)] > 0.02f) == ((mask >> c & 1) != 0));
        std::printf("%s: through the host %s, %d of 150 blocks whole\n", id, sync ? "at once" : "a block behind", whole);
    }
}
