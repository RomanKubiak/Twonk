// The TR-707's sound board as a cell (built only when its ROMs are there: src/DRUMS/TR707/rom/README.md): every
// sound on its own output and nowhere else, on its frame; the velocities; notes on one instant; then the
// built cell through the host, whose ten outputs come out whole.
#define main tr707Main
#include "DRUMS/TR707/main.cpp"
#undef main

#include "CELLS/CellHost.hpp"

#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

namespace {

int failures = 0;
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

/// @brief The cell alone, in blocks of @p block.
struct Rig {
    Tr707 cell;
    std::vector<float> values;
    std::array<std::vector<float>, cell::maxChannelsOut> out;
    Rig()
    {
        cell::Descriptor d{};
        describe(d);
        for (std::uint32_t i = 0; i < d.paramCount; ++i) values.push_back(d.params[i].def);
        cell.prepare(48000.0f);
        cell.setParams(values.data(), static_cast<int>(values.size()));
        play({}, 48000);   // powered on, its capacitors settle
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
    float peak(int c, int from = 0, int to = 1 << 30) const
    {
        float p = 0.0f;
        const std::vector<float>& x = out[static_cast<std::size_t>(c)];
        for (int i = from; i < std::min(to, static_cast<int>(x.size())); ++i) p = std::max(p, std::fabs(x[static_cast<std::size_t>(i)]));
        return p;
    }
    /// @brief The first frame of channel @p c over a hundredth of its peak.
    int start(int c) const
    {
        const float over = peak(c) * 0.01f;
        const std::vector<float>& x = out[static_cast<std::size_t>(c)];
        for (std::size_t i = 0; i < x.size(); ++i)
            if (std::fabs(x[i]) > over) return static_cast<int>(i);
        return -1;
    }
};

struct Sound {
    int note, channel;
    const char* name;
};
constexpr Sound sounds[] = {{35, 0, "BASS 1"}, {36, 0, "BASS 2"}, {38, 1, "SNARE 1"}, {40, 1, "SNARE 2"}, {41, 2, "LOW TOM"}, {45, 3, "MID TOM"},
                            {48, 4, "HI TOM"}, {37, 5, "RIM"}, {56, 5, "COWBELL"}, {39, 6, "CLAP"}, {54, 6, "TAMBOURINE"}, {42, 7, "HAT CLOSED"},
                            {46, 7, "HAT OPEN"}, {49, 8, "CRASH"}, {51, 9, "RIDE"}};

void alone()
{
    Rig rig;
    rig.play({}, 48000);
    for (int c = 0; c < channels; ++c) CHECK(rig.peak(c) == 0.0f);   // at rest it is silent to the last bit
    for (const Sound& s : sounds) {
        rig.play({}, 4 * 48000);
        rig.play({{1000, s.note, 100}}, 48000);
        float others = 0.0f;
        for (int c = 0; c < channels; ++c)
            if (c != s.channel) others = std::max(others, rig.peak(c));
        const float loud = rig.peak(s.channel);
        const int first = rig.start(s.channel);
        std::printf("tr707: %-11s peak %6.1f dB, the others %6.1f dB, starts %+.2f ms\n", s.name, 20.0 * std::log10(static_cast<double>(loud) + 1e-9),
                    20.0 * std::log10(static_cast<double>(others) + 1e-9), (first - 1000) / 48.0);
        CHECK(loud > 0.03f && loud < 1.5f);
        CHECK(others < loud * 0.02f);
        CHECK(first >= 1000 && first < 1000 + 240);
        for (const auto& x : rig.out)
            for (const float v : x) CHECK(std::isfinite(v));
        // half as hard is less loud
        rig.play({}, 4 * 48000);
        rig.play({{0, s.note, 40}}, 48000);
        CHECK(rig.peak(s.channel) < loud * 0.95f && rig.peak(s.channel) > 0.0f);
    }
    // the fader: down is silent
    rig.play({}, 4 * 48000);
    rig.set(pLevel, 0.0f);
    rig.play({{0, 36, 127}}, 24000);
    CHECK(rig.peak(0) < 1e-3f);
}

void together()
{
    // one instant: as loud, on one frame; else a pulse apart, the loudest first, and each as loud as alone
    Rig rig;
    const auto level = [&](const std::vector<Hit>& hits, int c) {
        rig.play({}, 4 * 48000);
        rig.play(hits, 24000);
        return rig.peak(c);
    };
    const float bass = level({{500, 36, 120}}, 0), hat = level({{500, 42, 40}}, 7);
    const int bassAt = level({{500, 36, 120}}, 0) > 0.0f ? rig.start(0) : 0;
    CHECK(std::fabs(level({{500, 42, 40}, {500, 36, 120}}, 0) / bass - 1.0f) < 0.05f);
    std::printf("tr707: the bass starts at %d alone, %d with the hat\n", bassAt, rig.start(0));
    CHECK(std::abs(rig.start(0) - bassAt) <= 4);   // the board goes round its eight voices in 40 us, wherever it is
    CHECK(std::fabs(rig.peak(7) / hat - 1.0f) < 0.05f);
    // the length of the block changes nothing
    rig.play({}, 4 * 48000);
    rig.play({{700, 38, 100}, {700, 49, 60}, {9000, 36, 90}}, 24000, 256);
    const auto a = rig.out;
    Rig other;
    other.play({}, 4 * 48000);
    Rig third;
    third.play({}, 4 * 48000);
    other.play({{700, 38, 100}, {700, 49, 60}, {9000, 36, 90}}, 24000, 64);
    third.play({{700, 38, 100}, {700, 49, 60}, {9000, 36, 90}}, 24000, 511);
    float most = 0.0f;
    for (std::size_t c = 0; c < channels; ++c)
        for (std::size_t i = 0; i < other.out[c].size(); ++i) most = std::max(most, std::fabs(other.out[c][i] - third.out[c][i]));
    CHECK(most < 1e-4f);
    // more notes than there is room for: no harm
    std::vector<Hit> many;
    for (int i = 0; i < 200; ++i) many.push_back({10 + i / 50, 35 + i % 22, 1 + i % 127});
    rig.play(many, 24000);
    for (const auto& x : rig.out)
        for (const float v : x) CHECK(std::isfinite(v));
}

/// @brief A step's own pitch, decay and filter: on its hit's voice, for that hit.
void shaped()
{
    const auto one = [](const Sound& s, const hit::Shape& shape, bool after = false) {
        Rig rig;
        rig.play({{0, s.note, 100, shape}}, 3 * 48000, 250);
        if (after) rig.play({{0, s.note, 100}}, 3 * 48000, 250);
        return rig.out[static_cast<std::size_t>(s.channel)];
    };
    const auto power = [](const std::vector<float>& x, int from, int to) {
        double e = 0.0;
        for (int i = from; i < to; ++i) e += static_cast<double>(x[static_cast<std::size_t>(i)]) * x[static_cast<std::size_t>(i)];
        return e;
    };
    // where 95 % of the energy has gone by, and how fast it moves against how loud it is (its brightness)
    const auto length = [&](const std::vector<float>& x) {
        const double all = power(x, 0, static_cast<int>(x.size()));
        double e = 0.0;
        std::size_t i = 0;
        for (; i < x.size() && e < 0.95 * all; ++i) e += static_cast<double>(x[i]) * x[i];
        return static_cast<double>(i);
    };
    const auto bright = [&](const std::vector<float>& x) {
        double d = 0.0;
        for (std::size_t i = 1; i < x.size(); ++i) d += static_cast<double>(x[i] - x[i - 1]) * (x[i] - x[i - 1]);
        return std::sqrt(d / power(x, 0, static_cast<int>(x.size())));
    };
    for (const Sound& s : sounds) {
        const std::vector<float> plain = one(s, {}), up = one(s, {12.0f, 0, 0, 0}), down = one(s, {-12.0f, 0, 0, 0}), tight = one(s, {0, -0.7f, 0, 0}),
                                 more = one(s, {0, 1.0f, 0, 0}), dull = one(s, {0, 0, -0.6f, 0.3f}), thin = one(s, {0, 0, 0.9f, 0});
        std::printf("tr707: %-11s length %5.0f ms, up %5.0f, down %5.0f, tight %5.0f, more %5.0f; brightness %.3f, up %.3f, down %.3f, dull %.3f, thin %.3f\n", s.name,
                    length(plain) / 48, length(up) / 48, length(down) / 48, length(tight) / 48, length(more) / 48, bright(plain), bright(up), bright(down),
                    bright(dull), bright(thin));
        // an octave is half or twice the sample's length, where its envelope does not end it (the closed hat, the cymbals)
        if (s.note != 42 && s.channel < 8) CHECK(length(up) < length(plain) * 0.75 && length(down) > length(plain) * 1.3);
        CHECK(bright(down) < bright(plain) * 0.92);
        CHECK(length(tight) < length(plain) * 0.85 && length(more) > length(plain));
        CHECK(bright(dull) < bright(plain) && bright(thin) > bright(plain));
        for (const auto* x : {&up, &down, &tight, &more, &dull, &thin})
            for (const float v : *x) CHECK(std::isfinite(v) && std::fabs(v) < 4.0f);
        // the next hit is the machine's own again
        Rig twice;
        twice.play({{0, s.note, 100}}, 3 * 48000, 250);
        twice.play({{0, s.note, 100}}, 3 * 48000, 250);
        const std::vector<float> after = one(s, {7.0f, -0.5f, -0.4f, 0.5f}, true), &own = twice.out[static_cast<std::size_t>(s.channel)];
        // (not to the bit: the board goes round its voices, and where it is by then differs)
        const int end = static_cast<int>(own.size());
        CHECK(std::fabs(power(after, 0, end) / power(own, 0, end) - 1.0) < 0.05);
        CHECK(std::fabs(length(after) / length(own) - 1.0) < 0.05 && std::fabs(bright(after) / bright(own) - 1.0) < 0.05);
    }
}

void hosted()
{
    CellHost host("tr707", "./tr707_test", 0);
    for (int i = 0; i < 500 && !host.live(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    CHECK(host.live());
    if (!host.live()) return;
    for (const bool sync : {true, false}) {
        host.setSynchronous(sync);
        std::array<float, cell::maxChannelsOut> peaks{};
        std::array<float, 256> l{}, r{};
        int whole = 0;
        for (int b = 0; b < 200; ++b) {
            if (b == 20) {
                CHECK(host.sendMidi(0, {0, {0x90, 36, 110, 0}}));
                CHECK(host.sendMidi(0, {0, {0x90, 51, 110, 0}}));
            }
            CHECK(host.beginBlock(0, 256, {}));
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            if (!host.endBlock(0, l.data(), r.data(), 256, CellHost::nowNs() + 100000000)) {
                CHECK(host.output(0, 0) == nullptr);
                continue;
            }
            ++whole;
            for (int c = 0; c < cell::maxChannelsOut; ++c)
                for (int i = 0; i < 256; ++i) {
                    const float x = host.output(0, c)[i];
                    if (c < 2) CHECK(x == (c == 0 ? l : r)[static_cast<std::size_t>(i)]);
                    peaks[static_cast<std::size_t>(c)] = std::max(peaks[static_cast<std::size_t>(c)], std::fabs(x));
                }
        }
        CHECK(whole > 180);
        CHECK(host.output(0, -1) == nullptr && host.output(0, cell::maxChannelsOut) == nullptr);
        for (int c = 0; c < cell::maxChannelsOut; ++c) CHECK((peaks[static_cast<std::size_t>(c)] > 0.03f) == (c == 0 || c == 9));
        std::printf("tr707: through the host %s, %d of 200 blocks whole\n", sync ? "at once" : "a block behind", whole);
    }
}

}  // namespace

int main()
{
    alone();
    together();
    shaped();
    hosted();
    std::printf(failures ? "tr707: %d FAILED\n" : "tr707: ok\n", failures);
    return failures ? 1 : 0;
}
