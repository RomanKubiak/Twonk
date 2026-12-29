// The LEX224: the cell against Cineol-X's engines run alone (the same to the bit, every program), its faders
// and their texts, programs changed with and without spillover, SPACE, and the rest after the sound.
#define main lex224Main
#include "MIXER/LEX224/main.cpp"
#undef main

#include <chrono>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include "CELLS/CellHost.hpp"

namespace {

int failures = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        if (!(c)) {                                                           \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);          \
            ++failures;                                                       \
        }                                                                     \
    } while (0)

constexpr unsigned block = 256;
using Sound = std::array<std::vector<float>, 2>;

struct Rig {
    Lex224 cell;
    std::vector<float> v;
    double slowest = 0.0;
    explicit Rig(int program, float mix = 1.0f, bool whole = true)
    {
        cell::Descriptor d{};
        describe(d);
        for (unsigned i = 0; i < d.paramCount; ++i) v.push_back(d.params[i].def);
        v[pProgram] = static_cast<float>(program);
        v[pMix] = mix;
        cell.setParams(v.data(), static_cast<int>(v.size()));
        cell.prepare(48000.0f);
        if (whole) cell.settle();
    }
    void set(int index, float value)
    {
        v[static_cast<std::size_t>(index)] = value;
        cell.setParams(v.data(), static_cast<int>(v.size()));
    }
    void play(const Sound& in, Sound& out)
    {
        for (std::size_t at = 0; at + block <= in[0].size(); at += block) {
            std::array<std::vector<float>, 2> o{std::vector<float>(block), std::vector<float>(block)};
            cell::Io io{};
            io.frames = block;
            for (std::size_t c = 0; c < 2; ++c) io.in[c] = in[c].data() + at, io.out[c] = o[c].data();
            const auto begun = std::chrono::steady_clock::now();
            cell.process(io);
            slowest = std::max(slowest, std::chrono::duration<double>(std::chrono::steady_clock::now() - begun).count());
            for (std::size_t c = 0; c < 2; ++c) out[c].insert(out[c].end(), o[c].begin(), o[c].end());
        }
    }
    std::string text(int index, float value)
    {
        char t[64] = "";
        cell.paramText(index, value, t, sizeof t);
        return t;
    }
};

/// @brief Noise in bursts, then nothing.
Sound bursts(std::size_t sounding, std::size_t all)
{
    Sound s{std::vector<float>(all), std::vector<float>(all)};
    unsigned seed = 1;
    for (std::size_t i = 0; i < std::min(sounding, all); ++i)
        for (auto& c : s) {
            seed = seed * 1664525u + 1013904223u;
            c[i] = (i / 6000) % 2 ? 0.0f : static_cast<float>(static_cast<int>(seed >> 8) - (1 << 23)) / static_cast<float>(1 << 23) * 0.3f;
        }
    return s;
}
double level(const std::vector<float>& x, std::size_t from, std::size_t to)
{
    double sum = 0.0;
    for (std::size_t i = from; i < to; ++i) sum += static_cast<double>(x[i]) * static_cast<double>(x[i]);
    return 10.0 * std::log10(sum / static_cast<double>(to - from) + 1e-20);
}
float jump(const std::vector<float>& x, std::size_t from, std::size_t to)
{
    float most = 0.0f;
    for (std::size_t i = from + 1; i < to; ++i) most = std::max(most, std::fabs(x[i] - x[i - 1]));
    return most;
}

/// @brief One program of the cell, all wet, against the engine alone, which gets its sound 16 frames late as SPACE's
///        clock hands it on (the units' own clocks do not divide ours, so their phase counts); then 170 frames more
///        (and the XL's 13 that make both units' alike).
void against(int program)
{
    const Sound in = bursts(48000, 96000 / block * block);
    Rig rig(program);
    Sound out, alone;
    rig.play(in, out);
    const std::size_t n = out[0].size();
    const auto late = [&in](std::size_t c, std::size_t i) { return i < 16 ? 0.0f : in[c][i - 16]; };
    if (isXl(program)) {
        auto engine = std::make_unique<xl::Runtime>();
        const auto& data = dataOf(program);
        engine->select(xlBank(), static_cast<unsigned>(program - originals));
        auto cells = data.controls.factory;
        data.resolve_controls(cells);
        engine->controls(cells, true, 0.0f, 1.0f, 1.0f, 0, 2, true);
        engine->set_dark_stability(0.0f);
        for (std::size_t i = 0; i < n; ++i) {
            Quad four;
            float a, b;
            engine->process(late(0, i), late(1, i), a, b, true, &four);
            alone[0].push_back(four[static_cast<std::size_t>(outputOf(program, 0))]);
            alone[1].push_back(four[static_cast<std::size_t>(outputOf(program, 1))]);
        }
    } else {
        auto engine = std::make_unique<native_hall::DesktopEngine48>();
        engine->prepare(bank(), static_cast<unsigned>(program));
        native_hall::Parameters p;
        p.program = static_cast<unsigned>(program);
        p.hall.bass = 17, p.hall.mid = 14, p.hall.crossover = 5, p.hall.treble = 23, p.hall.depth = 21, p.hall.diffusion = 1;
        p.hall.predelay_ms = native_hall::predelay_minima[program];
        p.hall.mode_enhancement = p.hall.decay_optimization = true;
        p.hall.modulation_period = 1, p.hall.modulation_step = 4, p.hall.optimization_response = 5;
        engine->set_parameters(p);
        for (std::size_t i = 0; i < n; ++i) {
            float a, b;
            engine->process(late(0, i), late(1, i), a, b, true);
            alone[0].push_back(a);
            alone[1].push_back(b);
        }
    }
    const std::size_t lag = 256 - 70 - 16 + (isXl(program) ? 13 : 0);
    double worst = 0.0;
    for (std::size_t c = 0; c < 2; ++c)
        for (std::size_t i = lag + 64; i < n; ++i) worst = std::max(worst, std::fabs(static_cast<double>(out[c][i] - alone[c][i - lag])));
    std::printf("  %-15s wet %+5.1f dB of the dry, its end %6.1f dBFS, worst difference %.1e\n", programNames[program],
                level(out[0], 2000, 48000) - level(in[0], 0, 46000), level(out[0], 90000, n), worst);
    CHECK(worst < 1e-6);
    CHECK(level(out[0], 2000, 48000) > -60.0);
}

}  // namespace

int main()
{
    CHECK(sound<native_hall::BankHeader>(lex224_bank) && sound<xl::BankHeader>(lex224_xl_bank));
    {
        std::vector<unsigned char> whole(lex224_xl_bank, lex224_xl_bank + sizeof(xl::BankHeader) + sizeof(xl::Bank));
        auto read = std::make_unique<xl::Bank>();
        CHECK(xl::read_bank(whole.data(), whole.size(), *read));   // sum and all
    }
    // every program, a few at a time
    for (int first = 0; first < programCount; first += 4) {
        std::vector<std::thread> at;
        for (int p = first; p < std::min(first + 4, programCount); ++p) at.emplace_back(against, p);
        for (auto& t : at) t.join();
    }

    // the faders: texts as the units showed them, and where they stand by themselves
    {
        Rig rig(2);
        CHECK(rig.text(pFader, -1.0f) == "3.4 S");
        CHECK(rig.text(pFader + 5, -1.0f) == "24 MS" && rig.text(pFader + 5, 20.0f) == "44 MS");
        CHECK(rig.text(pSpace, 1.0f) == "10.2 KHZ");
        rig.set(pProgram, 6.0f);
        CHECK(rig.text(pFader, -1.0f) == "3.0 S" && rig.text(pFader + 3, -1.0f) == "6.30 KHZ" && rig.text(pFader + 5, -1.0f) == "24 MS");
        CHECK(rig.text(pLeft, -1.0f) == "A" && rig.text(pRight, -1.0f) == "C");
        rig.set(pProgram, 20.0f);
        CHECK(rig.text(pLeft, -1.0f) == "C" && rig.text(pRight, -1.0f) == "A");
        rig.set(pProgram, 23.0f);
        CHECK(rig.text(pLeft, -1.0f) == "A" && rig.text(pRight, -1.0f) == "B");
        CHECK(rig.text(pProgram, 23.0f) == "HALL / HALL");
    }
    // every fader changes what is heard in some program; every one of them is on a page (pages.lua)
    {
        std::ifstream f("../src/MIXER/LEX224/pages.lua");
        const std::string pages((std::istreambuf_iterator<char>(f)), {});
        for (const Fader& x : faders)
            if (pages.find("\"" + std::string(x.id) + "\"") == std::string::npos) std::printf("  %s is on no page\n", x.id), ++failures;
    }
    // a longer decay is longer
    for (int program : {2, 6}) {
        double ends[2];
        for (int k = 0; k < 2; ++k) {
            Rig rig(program);
            rig.set(pFader, k ? 230.0f : 40.0f);
            rig.set(pFader + 1, k ? 230.0f : 40.0f);
            Sound out;
            rig.play(bursts(24000, 96000), out);
            ends[k] = level(out[0], 80000, 95000);
        }
        std::printf("lex224: %s after a second and more: short %.1f, long %.1f dBFS\n", programNames[program], ends[0], ends[1]);
        CHECK(ends[1] > ends[0] + 12.0);
    }
    // MIX 0 is the dry sound itself, at once
    {
        Rig rig(9, 0.0f);
        const Sound in = bursts(24000, 24064);
        Sound out;
        rig.play(in, out);
        bool same = true;
        for (std::size_t i = 0; i < out[0].size(); ++i) same &= out[0][i] == in[0][i] && out[1][i] == in[1][i];
        CHECK(same);
    }
    // from program to program: at once, or the last one ringing on; no click; and the time the change takes
    for (const bool spill : {false, true}) {
        Rig rig(7);
        rig.set(pSpill, spill ? 1.0f : 0.0f);
        Sound out;
        rig.play(bursts(48000, 48128), out);
        const std::size_t at = out[0].size();
        rig.set(pProgram, 2.0f);
        const Sound nothing{std::vector<float>(48128), std::vector<float>(48128)};
        rig.play(nothing, out);
        const double after = level(out[0], at + 4800, at + 14400);
        std::printf("lex224: 100 to 300 ms after a change %s spillover: %.1f dBFS; steps of %.3f, %.3f before\n", spill ? "with" : "without", after,
                    static_cast<double>(jump(out[0], at, out[0].size())), static_cast<double>(jump(out[0], 4800, at)));
        CHECK(spill ? after > -50.0 : after < -90.0);
        CHECK(jump(out[0], at, out[0].size()) <= jump(out[0], 4800, at));
    }
    // ... and while the second player is still being made: cut, but nothing breaks
    {
        Rig rig(7, 1.0f, false);
        Sound out;
        for (const int p : {7, 12, 2, 20}) {
            rig.set(pProgram, static_cast<float>(p));
            rig.play(bursts(4800, 4800 / block * block), out);
        }
        CHECK(level(out[0], out[0].size() - 2400, out[0].size()) > -60.0);
        for (float x : out[0]) CHECK(std::isfinite(x));
    }
    // all of them in a row, faster than their tails go, with SPACE and everything else moving: nothing breaks
    {
        Rig rig(0);
        rig.set(pSpill, 1.0f);
        Sound out;
        unsigned seed = 7;
        for (int k = 0; k < 120; ++k) {
            const auto roll = [&seed] { return static_cast<float>((seed = seed * 1664525u + 1013904223u) >> 16) / 65536.0f; };
            if (k % 2) rig.set(pProgram, std::floor(roll() * 28.0f));
            rig.set(pFader + static_cast<int>(roll() * faderCount), std::floor(roll() * 250.0f));
            rig.set(pSpace, roll());
            rig.set(pDirt, roll());
            rig.play(bursts(1024, 1024), out);
        }
        float most = 0.0f;
        for (const auto& c : out)
            for (float x : c) most = std::isfinite(x) ? std::max(most, std::fabs(x)) : 1e9f;
        std::printf("lex224: everything moved at once: peak %.2f, the slowest block %.2f ms here\n", static_cast<double>(most), rig.slowest * 1000.0);
        CHECK(most < 4.0f);
    }
    // a slower clock, a longer tail
    {
        double ends[2];
        for (int k = 0; k < 2; ++k) {
            Rig rig(9);
            rig.set(pSpace, static_cast<float>(k));
            Sound out;
            rig.play(bursts(24000, 96000), out);
            ends[k] = level(out[0], 72000, 95000);
        }
        std::printf("lex224: PLATE's tail at the full clock %.1f, at half %.1f dBFS\n", ends[0], ends[1]);
        CHECK(ends[1] > ends[0] + 6.0);
    }
    // the noise of a unit left alone, and that every program comes to rest
    {
        std::array<double, programCount> rest{}, noise{};
        std::vector<std::thread> at;
        for (int w = 0; w < 4; ++w)
            at.emplace_back([&, w] {
                for (int p = w; p < programCount; p += 4) {
                    Rig rig(p);
                    Sound out;
                    rig.play(bursts(9600, 9600 / block * block), out);
                    const Sound quietly{std::vector<float>(48000 / block * block), std::vector<float>(48000 / block * block)};
                    rest[static_cast<std::size_t>(p)] = -1.0;
                    for (int s = 1; s <= 24; ++s) {
                        Sound o;
                        rig.play(quietly, o);
                        const double l = level(o[0], 0, o[0].size());
                        if (l < -190.0) {
                            rest[static_cast<std::size_t>(p)] = s;
                            break;
                        }
                        noise[static_cast<std::size_t>(p)] = l;
                    }
                }
            });
        for (auto& t : at) t.join();
        for (std::size_t p = 0; p < rest.size(); ++p) {
            std::printf("  %-15s at rest after %2.0f s; the second before %.1f dBFS\n", programNames[p], rest[p], noise[p]);
            CHECK(rest[p] > 0.0);
        }
    }
    // a NaN does no harm
    {
        Rig rig(3);
        Sound in = bursts(4800, 9600 / block * block), out;
        in[0][100] = std::nanf("");
        rig.play(in, out);
        for (float x : out[0]) CHECK(std::isfinite(x));
    }
    // as a process of its own
    {
        CellHost host("lex224", "./lex224_test", 0);
        for (int i = 0; i < 1000 && !host.live(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        CHECK(host.live());
        CHECK(host.paramIndex("lf") == pFader);
    }
    if (failures) std::printf("%d FAILED\n", failures);
    else std::printf("all lex224 tests passed\n");
    return failures != 0;
}
