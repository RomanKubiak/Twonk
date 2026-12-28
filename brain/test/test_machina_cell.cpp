// MACHINA as a cell: its sixteen tracks, their drums, effects, pan and outputs, and rest. How the drums sound is
// test_machina's and tools/mdref's.
#define main machinaMain
#include "../cells/machina/main.cpp"
#undef main
#include "BoardRig.hpp"

#include <time.h>

namespace {

double cpuSeconds()
{
    timespec t{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return static_cast<double>(t.tv_sec) + 1e-9 * static_cast<double>(t.tv_nsec);
}

/// How often it changes sides in its second tenth of a second: its pitch, past the bend and the click.
int crossings(const std::vector<float>& x)
{
    int n = 0;
    for (std::size_t i = 4800; i < 9600; ++i) n += (x[i] > 0.0f) != (x[i - 1] > 0.0f);
    return n;
}

/// A sine of 1 kHz as a board's sound.
struct Tone {
    static constexpr int outputs = 1, steps = 1;
    int at = 0;
    static double rate() { return 44100.0; }
    bool hit(int, int, const hit::Shape&) { return true; }
    void frame(float to[1][1]) { to[0][0] = static_cast<float>(std::sin(6.283185307179586 * 1000.0 * at++ / 44100.0)); }
    static bool busy() { return true; }
    static bool settled() { return true; }
    void rest() { at = 0; }
};

}  // namespace

int main()
{
    static_assert(channels <= cell::maxChannelsOut);
    // the tables agree
    const drm::Machine& m = drm::list[drm::machina];
    CHECK(m.soundCount == tracks);
    for (int t = 0; t < tracks; ++t) CHECK(m.sounds[t].note == firstNote + t);
    CHECK(!machina::makeDrum(models[0].machine));
    for (int i = 1; i < modelCount; ++i) CHECK(machina::makeDrum(models[i].machine) != nullptr);
    CHECK(paramCount <= cell::maxParams);
    static cell::Descriptor d;
    describe(d);
    CHECK(static_cast<int>(d.paramCount) == paramCount && static_cast<int>(d.meterCount) == tracks);
    CHECK(std::string(d.params[at(2, oEffect + machina::Track::EqGain)].id) == "t3.eqg" && std::string(d.params[at(15, oOut)].id) == "t16.out");

    // the kit it comes with: each on its sample, on the pair alone, over by itself and silent to the bit
    for (int t = 0; t < tracks; ++t) {
        Rig<Cell> rig(describe);
        rig.play({}, 2400);
        for (int c = 0; c < channels; ++c) CHECK(rig.peak(c) == 0.0f);
        rig.play({{1000, firstNote + t, 100}}, 12 * 48000);
        const float loud = std::max(rig.peak(0), rig.peak(1));
        const int start = std::max(rig.start(0), rig.start(1));
        std::printf("machina: %2d %s peak %5.1f dB, starts %+.2f ms, length %5.0f ms\n", t + 1, models[kit[t].model].name, 20.0 * std::log10(static_cast<double>(loud) + 1e-9), (start - 1000) / 48.0,
                    length95(rig.channel(0)) / 48.0);
        CHECK(loud > 0.03f && loud < 1.5f && rig.finite());
        CHECK(start >= 1000 && start < 1300);
        for (int c = 2; c < channels; ++c) CHECK(rig.peak(c) == 0.0f);
        CHECK(rig.peak(0, 12 * 48000 - 100) == 0.0f && rig.peak(1, 12 * 48000 - 100) == 0.0f);
        rig.play({{1000, firstNote + t, 40}}, 48000);
        CHECK(std::max(rig.peak(0), rig.peak(1)) < 0.6f * loud);
    }

    // to the core's rate and nothing else: a sine through the player is that sine, up in rate as well as down
    for (const double host : {44100.0, 48000.0, 96000.0}) {
        board::Player<Tone, r100::Resampler> player;
        player.prepare(host);
        std::vector<float> out(static_cast<std::size_t>(host));
        const cell::MidiEvent on{0, {0x90, 60, 100, 0}};
        for (std::size_t i = 0; i + 100 <= out.size(); i += 100) {
            cell::Io io{};
            io.frames = 100;
            io.midi = &on;
            io.midiCount = i == 0;
            io.out[0] = out.data() + i;
            player.process(io, [](int, int) {});
        }
        float off = 0.0f;
        for (std::size_t i = 200; i + 100 < out.size(); ++i) off = std::max(off, std::fabs(out[i] - static_cast<float>(std::sin(6.283185307179586 * 1000.0 * static_cast<double>(i) / host))));
        std::printf("machina: 1 kHz at %.0f Hz is off by %.1f dB\n", host, 20.0 * std::log10(static_cast<double>(off) + 1e-9));
        CHECK(off < 1e-3f);
    }

    // values: the volume, the pan, the outputs, a track that is off, a step's own settings
    Rig<Cell> rig(describe);
    const auto one = [&](const hit::Shape& shape = {}) {
        rig.play({{0, firstNote, 100, shape}}, 3 * 48000);
        CHECK(rig.finite());
    };
    one();
    const float loud = rig.peak(0);
    const std::vector<float> plain = rig.channel(0);
    CHECK(std::fabs(rig.peak(1) / loud - 1.0f) < 0.001f);
    one({-12.0f, 0, 0, 0});
    CHECK(crossings(rig.channel(0)) < 0.7 * crossings(plain));
    one({0, -0.7f, 0, 0});
    CHECK(length95(rig.channel(0)) < length95(plain));
    one({0, 0, 0.8f, 0});
    CHECK(bright(rig.channel(0)) > bright(plain));
    one();
    CHECK(rig.channel(0) == plain);
    rig.set(at(0, oEffect + machina::Track::Volume), 64.0f);
    one();
    CHECK(std::fabs(rig.peak(0) / loud - 0.254f) < 0.01f);
    rig.set(at(0, oEffect + machina::Track::Volume), 127.0f);
    rig.set(at(0, oPan), -64.0f);
    one();
    CHECK(rig.peak(1) < 1e-6f && std::fabs(rig.peak(0) / loud - 1.414f) < 0.01f);
    for (int o = 1; o <= 4; ++o) {
        rig.set(at(0, oOut), static_cast<float>(o));
        one();
        for (int c = 0; c < channels; ++c) CHECK(c == o + 1 ? std::fabs(rig.peak(c) / loud - 1.0f) < 0.001f : rig.peak(c) == 0.0f);
    }
    rig.set(at(0, oModel), 0.0f);
    one();
    CHECK(rig.peak(2) == 0.0f && rig.peak(5) == 0.0f);

    // every drum on every other track, thrown about while they sound; the length of the blocks changes nothing
    std::vector<Hit> many;
    for (int i = 0; i < 400; ++i) many.push_back({i * 120, firstNote + i * 7 % tracks, 1 + i * 31 % 127, {static_cast<float>(i % 25 - 12), 0.5f, i % 3 - 1.0f, 1.0f}});
    Rig<Cell> a(describe), b(describe);
    for (int i = 0; i < 3 * modelCount; ++i) {
        for (int t = 0; t < tracks; ++t)
            for (int of = 0; of < perTrack; ++of) {
                const cell::ParamInfo& p = d.params[at(t, of)];
                const float v = of == oModel ? static_cast<float>((i + t) % modelCount) : p.min + (p.max - p.min) * static_cast<float>((i * 37 + t * 11 + of * 53) % 128) / 127.0f;
                a.values[static_cast<std::size_t>(at(t, of))] = b.values[static_cast<std::size_t>(at(t, of))] = v;
            }
        a.set(pTrim, 0.0f);
        b.set(pTrim, 0.0f);
        a.play(many, 9600, 256);
        b.play(many, 9600, 77);
        CHECK(a.channel(0) == b.channel(0) && a.channel(3) == b.channel(3));
        for (int c = 0; c < channels; ++c)
            for (const float x : a.channel(c)) CHECK(std::isfinite(x) && std::fabs(x) < 100.0f);
    }
    // values no one can set
    a.set(at(3, oSynth), std::nanf(""));
    a.set(at(4, oModel), 1e9f);
    a.play(many, 4800);
    CHECK(std::isfinite(a.channel(0)[4799]));

    // all sixteen at once, eight times a second
    std::vector<Hit> busy;
    for (int i = 0; i < 80; ++i)
        for (int t = 0; t < tracks; ++t) busy.push_back({i * 6000, firstNote + t, 100});
    Rig<Cell> all(describe);
    const double from = cpuSeconds();
    all.play(busy, 10 * 48000);
    std::printf("machina: sixteen tracks at once take %.1f %% of a core here, peak %.2f\n", (cpuSeconds() - from) * 10.0, static_cast<double>(all.peak(0)));

    hosted("machina", "./machina_test", firstNote, 3);
    std::printf(failures ? "machina cell: %d FAILED\n" : "machina cell: ok\n", failures);
    return failures != 0;
}
