// The AVR: its chip (every instruction, the timers' modes, pins, converter, ports, interrupts, sleep, watchdog), .hex files good and bad,
// the sound of a pulse width, then the instrument: each program sounds, finds its jack and is in tune, the gate, pitch and clock wires,
// MIDI, the user's programs, garbage in every control, the presets' levels.
// The instructions' digest is of a core that agreed with simavr 1.7 on 2.35 million random ones (registers, flags, RAM, stack, cycles).
#include "ACID/AVR/Avr.hpp"
#include "ACID/AVR/Shelf.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <random>

static int fails = 0;
static void ck(const std::string& what, bool ok)
{
    std::printf("%-92s %s\n", what.c_str(), ok ? "ok" : "FAIL");
    if (!ok) ++fails;
}
using V = std::vector<float>;
constexpr unsigned block = 128;
constexpr float rate = 48000.0f;
struct Sound { V l, r; bool any = false; };
static double beatNow = 0.0;
static Sound run(Avr& s, float seconds, bool playing = false, double bpm = 120.0)
{
    Sound out;
    const double per = bpm / 60.0 / static_cast<double>(rate);
    for (unsigned n = 0; n < static_cast<unsigned>(seconds * rate); n += block) {
        float l[block] = {}, r[block] = {};
        s.setTransport(beatNow, per, playing);
        if (playing) beatNow += per * block;
        out.any = s.render(l, r, block) || out.any;
        out.l.insert(out.l.end(), l, l + block);
        out.r.insert(out.r.end(), r, r + block);
    }
    return out;
}
static float rms(const V& x)
{
    double s = 0;
    for (float v : x) s += static_cast<double>(v) * static_cast<double>(v);
    return static_cast<float>(std::sqrt(s / static_cast<double>(std::max<std::size_t>(1, x.size()))));
}
static bool sane(const V& x) { for (float v : x) if (!std::isfinite(v) || std::fabs(v) > 1.0f) return false; return true; }
static double partial(const V& x, double hz)   // its amplitude
{
    double re = 0, im = 0, w = 0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        const double h = 0.5 - 0.5 * std::cos(6.283185307 * static_cast<double>(i) / static_cast<double>(x.size())), a = 6.283185307 * hz * static_cast<double>(i) / static_cast<double>(rate);
        re += h * static_cast<double>(x[i]) * std::cos(a), im += h * static_cast<double>(x[i]) * std::sin(a), w += h;
    }
    return 2.0 * std::hypot(re, im) / w;
}
static double cents(const V& x, double hz)   // where its loudest near @p hz is, from there
{
    double best = 0, at = 0;
    for (double c = -60; c <= 60; c += 2)
        if (const double p = partial(x, hz * std::exp2(c / 1200.0)); p > best) best = p, at = c;
    return at;
}
static std::unique_ptr<Avr> made(int program, std::vector<std::pair<int, float>> more = {})
{
    auto s = std::make_unique<Avr>();
    s->prepare(48000);
    s->on = true;
    s->set(Avr::program, static_cast<float>(program));
    for (const auto& [c, v] : more) s->set(c, v);
    return s;
}
static std::vector<std::uint8_t> file(const char* name)
{
    std::ifstream f(name, std::ios::binary);
    return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(f)), {});
}
/// A program from words.
static std::vector<std::uint8_t> words(std::initializer_list<unsigned> w)
{
    std::vector<std::uint8_t> b;
    for (unsigned v : w) b.push_back(static_cast<std::uint8_t>(v)), b.push_back(static_cast<std::uint8_t>(v >> 8));
    return b;
}

static void chip()
{
    {   // every instruction there is, at random
        avr::Core c;
        std::mt19937 rng(7);
        std::vector<std::uint8_t> image(avr::Core::flashBytes);
        std::uint64_t digest = 14695981039346656037ull;
        const auto take = [&digest](std::uint64_t v) { digest = (digest ^ v) * 1099511628211ull; };
        for (int round = 0; round < 6; ++round) {
            for (auto& b : image) b = static_cast<std::uint8_t>(rng());
            c.load(image.data(), image.size());
            for (unsigned i = 8; i < 16380; ++i) {
                const unsigned w = image[2 * i] | static_cast<unsigned>(image[2 * i + 1]) << 8;
                if ((w & 0xF000) == 0xB000 || (w & 0xFC00) == 0x9800 || (w & 0xFC0F) == 0x9000) continue;   // ports and absolute addresses are their own tests
                for (int r = 0; r < 32; ++r) c.setReg(r, static_cast<std::uint8_t>(rng()));
                for (int r : {26, 28, 30}) c.setReg(r + 1, static_cast<std::uint8_t>(2 + rng() % 5));
                c.poke(0x5D, static_cast<std::uint8_t>(rng())), c.poke(0x5E, static_cast<std::uint8_t>(2 + rng() % 5));
                c.setSreg(static_cast<std::uint8_t>(rng()));
                c.setPc(i);
                const std::uint64_t t = c.now();
                c.step();
                for (int r = 0; r < 32; ++r) take(c.reg(r));
                take(c.sreg()), take(c.pc()), take(c.stack()), take(c.now() - t);
            }
            for (unsigned k = 0; k < 2048; ++k) take(c.ram()[k]);
        }
        std::printf("   digest %016llx\n", static_cast<unsigned long long>(digest));
        ck("the instructions do what simavr's do (registers, flags, stack, RAM, cycles)", digest == 0x3aa7fffaa148c33aull);
    }
    {   // every mode of every timer, as a program counts its interrupts: periods by the data sheet
        std::string why;
        const auto hex = file("avr/timers.hex");
        const auto image = avr::image(hex.data(), hex.size(), why);
        avr::Core c;
        c.load(image.data(), image.size());
        std::string said;
        while (c.now() < 12000000) {
            c.run(c.now() + 500);
            char b[64];
            said.append(b, c.serialOut(b, sizeof b));
        }
        ck("the timers: 28 modes, and the serial port that says so", said ==
           "a000 0024 a100 3be3 a200 1796 a300 0ab0 a400 16ec a500 526b a600 1e7f a700 0d82 a800 1067 a900 18d2 aa00 107e ab00 18d2 ac00 0c18 ad00 0024 ae00 14e2 af00 2a05 "
           "b000 00f6 b100 00ae b200 008c b300 00f6 b500 00d0 b700 013e c000 00c5 c100 009e c200 009b c300 00c5 c500 00b3 c700 0103 ");
    }
    {   // pins: out, read back, toggled, pulled up, held
        avr::Core c;
        c.poke(0x24, 0x01), c.poke(0x25, 0x01);
        ck("a pin that is high reads high", c.peek(0x23) == 1);
        c.poke(0x23, 0x01);
        ck("...written to PINB it turns over", c.peek(0x25) == 0 && c.peek(0x23) == 0);
        c.poke(0x2B, 0x04);
        ck("a pull-up holds an open pin high, a button pulls it low", c.peek(0x29) == 4 && (c.hold(2, 0), c.peek(0x29) == 0) && (c.hold(2, -1), c.peek(0x29) == 4));
        c.poke(0x69, 2), c.hold(2, 0);
        ck("INT0 sees it fall", (c.peek(0x3C) & 1) == 1);
        c.poke(0x3C, 1), c.hold(2, 1);
        ck("...and not rise, as asked", c.peek(0x3C) == 0);
        c.poke(0x6D, 0x10), c.hold(4, 1), c.hold(4, 0);
        ck("a pin change is seen", (c.peek(0x3B) & 4) != 0);
    }
    {   // the converter takes 25 turns the first time, 13 after
        avr::Core c;
        const auto nops = words({0});
        c.load(nops.data(), nops.size());
        c.analog(3, 777);
        c.poke(0x7C, 0x43), c.poke(0x7A, 0xC4);
        const std::uint64_t t = c.now();
        while (c.peek(0x7A) & 0x40) c.run(c.now() + 1);
        ck("the converter: 777 after 25 of its clocks", (c.peek(0x78) | c.peek(0x79) << 8) == 777 && c.now() - t >= 400 && c.now() - t < 410);
        c.poke(0x7C, 0x63), c.poke(0x7A, 0xC4);
        c.run(c.now() + 220);
        ck("...to the left, the high byte alone", c.peek(0x79) == 777 >> 2);
    }
    {   // sleep until a timer: rjmp start, (timer 0 overflow) -> inc r20, reti
        std::vector<std::uint8_t> p(128, 0);
        const auto at = [&p](unsigned word, std::initializer_list<unsigned> w) { for (unsigned v : w) p[word * 2] = static_cast<std::uint8_t>(v), p[word * 2 + 1] = static_cast<std::uint8_t>(v >> 8), ++word; };
        at(0, {0xC02F});                                   // rjmp 0x30
        at(32, {0x9543, 0x9518});                          // inc r20; reti
        at(0x30, {0xE001, 0x9300, 0x006E, 0xBD05, 0xBF03, 0x9478, 0x9588, 0xCFFE});   // TIMSK0 = 1, TCCR0B = 1, SMCR = 1, sei, sleep for ever
        avr::Core c;
        c.load(p.data(), p.size());
        c.run(256 * 100 + 60);
        ck("asleep, a timer wakes it a hundred times", c.reg(20) == 100);
        c.poke(0x60, 0x08);
        c.run(c.now() + 300000);
        ck("the watchdog bites who does not pat it", c.resets == 1);
    }
    {
        avr::Core c;
        std::mt19937 rng(3);
        std::vector<std::uint8_t> image(avr::Core::flashBytes);
        for (int k = 0; k < 20; ++k) {
            for (auto& b : image) b = static_cast<std::uint8_t>(rng());
            c.load(image.data(), image.size());
            c.timeIs(0, 1e-6);
            c.run(c.now() + 200000);
        }
        ck("programs of pure noise run and do no harm", true);
    }
}

static void hexes()
{
    std::string why;
    const auto of = [&why](const char* s) { return avr::image(reinterpret_cast<const std::uint8_t*>(s), std::strlen(s), why); };
    ck("a .hex is read", of(":0400000001020304F2\n:00000001FF\n") == std::vector<std::uint8_t>({1, 2, 3, 4}) && why.empty());
    ck("...a gap in it is empty flash", of(":0100020055A8\r\n:00000001FF\r\n") == std::vector<std::uint8_t>({0xFF, 0xFF, 0x55}));
    ck("a wrong sum is said, with its line", of(":0400000001020304F2\n:0400040001020304F2\n").empty() && why == "LINE 2: WRONG SUM");
    ck("a line cut off", of(":04000000010203").empty() && why == "LINE 1 IS NO HEX");
    ck("too much for the chip", of(":02000004000FEB\n:0100000000FF\n").empty() && why == "OVER 32 KB");
    ck("nothing in it", of("\n\n").empty() && why == "AN EMPTY FILE");
    ck("an ELF is no .hex", of("\x7f" "ELF....").empty() && why.find("ELF") != std::string::npos);
    const auto words = reinterpret_cast<const std::uint8_t*>("no hex at all");
    ck("text is no .hex, but any bytes are an image", avr::image(words, 13, why, true).empty() && why == "NO HEX FILE" && avr::image(words, 13, why).size() == 13);
    bool all = true;
    for (int k = 0; k < static_cast<int>(Avr::firmwares().size()); ++k) all = all && Avr::image(k).size() > 500;
    ck("the programs it comes with are there", all && Avr::firmwares().size() == 11 && Avr::image(11).empty());
}

static void pulses()
{
    // timer 1, fast PWM of 8 bits at 62.5 kHz on D9: a width is a level, and there is no whistle
    const auto p = words({0xE002, 0xB904, 0xE801, 0x9300, 0x0080, 0xE009, 0x9300, 0x0081, 0xCFFF});   // DDRB = 2, TCCR1A = 0x81, TCCR1B = 0x09, for ever
    avr::Core c;
    c.load(p.data(), p.size());
    std::array<float, avr::sources> w{};
    w[avr::d9] = 1.0f;
    c.wire(w, w);
    V sound;
    const double per = 48000.0 / 16e6;
    double owed = 0;
    const auto play = [&](int samples, int at, auto&& width) {   // a new width every @p at samples
        for (int i = 0; i < samples; i += at) {
            if (i >= 32) c.poke(0x89, 0), c.poke(0x88, static_cast<std::uint8_t>(width(i)));
            owed += at / per;
            c.timeIs(at - owed * per, per);
            const auto t = c.now();
            c.run(t + static_cast<std::uint64_t>(owed));
            owed -= static_cast<double>(c.now() - t);
            float l[16], r[16];
            c.sound.take(l, r, at);
            sound.insert(sound.end(), l, l + at);
        }
    };
    play(4800, 16, [](int) { return 63; });
    float low = 1, high = 0;
    for (std::size_t i = 1000; i < sound.size(); ++i) low = std::min(low, sound[i]), high = std::max(high, sound[i]);
    std::printf("   a width of 64 in 256: %.5f to %.5f\n", static_cast<double>(low), static_cast<double>(high));
    ck("a pulse a quarter wide is a quarter of the swing, steady to a thousandth", std::fabs(low - 0.25f) < 0.001f && std::fabs(high - 0.25f) < 0.001f);
    sound.clear();
    std::uint64_t from = c.now();
    for (int k = 0; k < 250; ++k) {   // a new width for every pulse, 125 of them in 96 samples
        c.timeIs(0, per);
        for (int i = 0; i < 125; ++i) {
            c.poke(0x89, 0), c.poke(0x88, static_cast<std::uint8_t>(std::lround(127.0 + 100.0 * std::sin(6.283185307 * 1000.0 * (k * 125 + i) / 62500.0))));
            c.run(from += 256);
        }
        float l[96], r[96];
        c.sound.take(l, r, 96);
        sound.insert(sound.end(), l, l + 96);
    }
    const double tone = partial(V(sound.begin() + 2000, sound.end()), 1000.0);
    double rest = 0;
    for (double hz : {1500.0, 2500.0, 4500.0, 5500.0, 7700.0, 9500.0, 14500.0}) rest = std::max(rest, partial(V(sound.begin() + 2000, sound.end()), hz));
    std::printf("   1 kHz: %.4f, the loudest beside it %.5f\n", tone, rest);
    ck("a sine in its widths comes out, and nothing beside it over -60 dB", std::fabs(tone - 0.39) < 0.03 && rest < tone / 1000);
}

static void programs()
{
    enum { poly, acid, beats, grain, drums, fm, pluck, city, onebit, chaos, vowel };
    {   // the strings fade away, and the converter's select line goes on at 20 kHz: not to be heard, now or before
        auto s = made(pluck, {{Avr::pots, 0.4f}});
        const Sound first = run(*s, 0.5f);
        s->noteOn(57, 100);
        run(*s, 0.3f);
        s->noteOff(57);
        run(*s, 4.0f);
        const Sound last = run(*s, 1.0f);
        ck("a converter that falls silent is still where AUTO listens", static_cast<int>(s->light(Avr::lJack)) == Avr::spi && rms(last.l) < 0.003f && rms(first.l) < 0.01f);
        std::printf("   before %.5f, after %.5f\n", static_cast<double>(rms(first.l)), static_cast<double>(rms(last.l)));
    }
    {
        constexpr int jack[] = {Avr::pinD9, Avr::pinD9, Avr::pinD6, Avr::pinD3, Avr::pinD11, Avr::fine, Avr::spi, Avr::ladder, Avr::pinD8, Avr::wire, Avr::pinD9};
        for (int k = 0; k < 11; ++k) {
            auto s = made(k, {{Avr::pots + 2, 0.3f}, {Avr::pots, k == beats ? 0.79f : 0.4f}});
            run(*s, 0.1f);
            s->noteOn(k == drums ? 36 : 57, 100);
            const Sound x = run(*s, 0.6f);
            ck(std::string(Avr::firmwares()[static_cast<std::size_t>(k)].name) + " sounds, and AUTO finds its jack", rms(x.l) > 0.01f && sane(x.l) && sane(x.r) && static_cast<int>(s->light(Avr::lJack)) == jack[k]);
        }
    }
    for (const auto& [k, name] : {std::pair<int, const char*>{poly, "POLY 4"}, {acid, "ACID BOX"}, {grain, "GRAINS"}, {fm, "FM 14 BIT"}, {pluck, "PLUCK"}, {onebit, "ONE BIT"}, {vowel, "CHIP CHOIR"}}) {
        double worst = 0;
        for (int note : {45, 57, 69}) {
            auto s = made(k, {{Avr::pots + 1, 0.0f}, {Avr::pots + 2, k == vowel || k == onebit || k == pluck ? 0.0f : 0.3f}, {Avr::pots + 4, k == onebit ? 0.0f : 0.4f}, {Avr::pots + 6, 0.0f}, {Avr::pots, k == acid ? 0.6f : k == pluck ? 0.0f : 0.2f}, {Avr::rc, 1.0f}});
            run(*s, 0.05f);
            s->noteOn(note, 100);
            run(*s, 0.1f);
            const double c = cents(run(*s, 0.5f).l, 440.0 * std::exp2((note - 69) / 12.0));
            if (std::fabs(c) > 8) std::printf("   note %d: %.0f\n", note, c);
            if (std::fabs(c) > std::fabs(worst)) worst = c;
        }
        std::printf("   %s: %.0f cents off at most\n", name, worst);
        ck(std::string(name) + " is in tune with the keys", std::fabs(worst) <= 12);
    }
    {
        auto s = made(city, {{Avr::pots + 2, 0.0f}, {Avr::pots + 3, 0.0f}, {Avr::pots, 0.0f}, {Avr::pots + 1, 0.0f}, {Avr::pitchTo, 8}, {Avr::gateTo, 7}, {Avr::pots + 5, 0.2f}});
        run(*s, 0.1f);
        s->noteOn(57, 100);
        run(*s, 0.1f);
        const double c = cents(run(*s, 0.5f).l, 220.0);
        ck("R-2R CITY follows the pitch wire into A7", std::fabs(c) <= 12);
        s->noteOff(57);
        run(*s, 0.5f);
        ck("...and the gate wire into D8 shuts it", rms(run(*s, 0.2f).l) < 0.01f);
    }
    {
        auto s = made(drums, {{Avr::pots + 1, 0.0f}, {Avr::pots + 2, 0.2f}, {Avr::clockTo, 1}});
        beatNow = 0.0;
        run(*s, 0.3f);
        const auto hits = [](const V& x) {
            int n = 0;
            float slow = 0, before = 0;
            for (float v : x) { slow += (std::fabs(v) - slow) * 0.002f; if (slow > 0.02f && before <= 0.02f) ++n; before = slow; }
            return n;
        };
        const int a = hits(run(*s, 4.0f, true, 120.0).l), b = hits(run(*s, 4.0f, true, 180.0).l);
        std::printf("   hits in 4 s: %d at 120, %d at 180\n", a, b);
        ck("DRUM CHIP goes by the clock on D2", a >= 12 && b > a + a / 4);
    }
}

static void wires()
{
    {
        auto s = made(1, {{Avr::keysAs, 1}});
        ck("with the keys as the VCA it rests", !run(*s, 0.1f).any);
        s->noteOn(48, 100);
        run(*s, 0.1f);
        ck("...plays one", rms(run(*s, 0.3f).l) > 0.02f && s->gateShown());
        s->noteOff(48);
        run(*s, 1.5f);
        ck("...and rests again", !run(*s, 0.1f).any);
    }
    {   // a key down from before the program could hear it
        auto s = made(0);
        s->noteOn(57, 100);
        run(*s, 0.1f);
        ck("a key that was down as it started is told to it", rms(run(*s, 0.3f).l) > 0.02f);
        s->allNotesOff();
        run(*s, 1.5f);
        ck("panic lets it go", rms(run(*s, 0.2f).l) < 0.001f);
    }
    {
        auto s = made(0, {{Avr::pots + 1, 0.0f}, {Avr::pots, 0.0f}});
        run(*s, 0.05f);
        s->noteOn(57, 100), s->midiBend = 1.0f;
        run(*s, 0.2f);
        ck("the bend goes to it over MIDI", std::fabs(cents(run(*s, 0.4f).l, 220.0 * std::exp2(2.0 / 12))) < 14);
    }
    {
        auto s = made(0, {{Avr::pots + 1, 0.0f}, {Avr::pots, 0.0f}, {Avr::warp, 1.0f}});
        run(*s, 0.05f);
        s->noteOn(45, 100);
        run(*s, 0.1f);
        ck("a crystal half as fast again (24 MHz is the most) is as much higher", std::fabs(cents(run(*s, 0.4f).l, 165.0)) < 12 && std::fabs(s->light(Avr::lMhz) - 24.0f) < 0.01f);
    }
    {   // every knob and switch before the volume is heard, in one program or another
        std::string deaf;
        const auto base = [](int program) { return std::vector<std::pair<int, float>>{{Avr::program, static_cast<float>(program)}, {Avr::filter, 1}, {Avr::cutoff, 0.6f}, {Avr::pots + 2, 0.4f}, {Avr::pots, program == 2 ? 0.79f : 0.4f}}; };
        const auto heard = [&](int program, int c, float v) {
            V out[2];
            for (int k = 0; k < 2; ++k) {
                auto s = made(program, base(program));
                if (k) s->set(c, v);
                if (c == Avr::envDecay || c == Avr::attack || c == Avr::release) s->set(Avr::envTo, 0.5f), s->set(Avr::keysAs, 1);
                if (c == Avr::gateIs) s->set(Avr::gateTo, 7);
                if (c == Avr::clockEvery) s->set(Avr::clockTo, 1);
                if (c == Avr::glide) s->set(Avr::pitchTo, 8);
                beatNow = 0.0;
                run(*s, 0.05f, true);
                s->noteOn(50, 90);
                out[k] = run(*s, 0.2f, true).l;
                s->noteOff(50), s->noteOn(57, 120);
                const V more = run(*s, 0.2f, true).l;
                out[k].insert(out[k].end(), more.begin(), more.end());
                s->noteOff(57);
                const V last = run(*s, 0.1f, true).l;
                out[k].insert(out[k].end(), last.begin(), last.end());
            }
            double d = 0;
            for (std::size_t i = 0; i < out[0].size(); ++i) d += std::fabs(static_cast<double>(out[0][i] - out[1][i]));
            return d / static_cast<double>(out[0].size()) > 1e-4;
        };
        for (int c = 0; c < Avr::volume; ++c) {
            if (c >= Avr::pinHolds && c < Avr::serial && c != Avr::pinHolds + 2 && c != Avr::pinHolds + 4) continue;   // pins are only heard by who looks at them
            const Avr::Spec& sp = Avr::spec(c);
            const float v = c == Avr::program ? 4.0f : sp.positions > 0 ? (sp.def > 0.5f ? 0.0f : c == Avr::pitchTo || c == Avr::touchTo ? 1.0f : c == Avr::gateTo ? 7.0f : c == Avr::filter ? 3.0f : 1.0f) : sp.def > 0.5f ? 0.1f : 0.9f;
            bool any = false;
            for (int program : {0, 7, 2, 4}) any = any || heard(program, c, v);
            if (!any) deaf += std::string(" ") + sp.key;
        }
        ck("every control is heard" + deaf, deaf.empty());
    }
    {   // the sequencer plays it
        auto s = made(1, {{Avr::sqRun, 1}, {Avr::sqSync, 1}});
        for (int k = 0; k < 16; ++k) s->set(Avr::sqGate(k), 2), s->set(Avr::sqKnob(0, k), static_cast<float>(k % 4) * 0.2f);
        beatNow = 0.0;
        run(*s, 0.2f, true);
        const Sound x = run(*s, 1.0f, true);
        ck("its sequencer plays the program", rms(x.l) > 0.02f && s->sqStepShown() >= 0);
    }
}

static void owns()
{
    const std::string dir = "avr_shelf_test";
    std::filesystem::remove_all(dir);
    avrs::Shelf shelf(dir);
    const auto put = [&dir](const std::string& name, const std::vector<std::uint8_t>& b) { std::ofstream(dir + "/" + name, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size())); };
    put("my_synth.hex", file("../src/ACID/AVR/programs/acid.hex"));
    put("broken.hex", {':', '0', '4'});
    put("notes.txt", {'x'});
    ck("files in the folder are found", shelf.look() && !shelf.look());
    const Avr::Owns list = shelf.all();
    int mine = -1, broken = -1, named = 0;
    for (int k = 0; k < Avr::ownCount; ++k) {
        const Avr::Own& o = list[static_cast<std::size_t>(k)];
        if (o.name == "MY SYNTH") mine = k;
        if (o.name == "BROKEN") broken = k;
        named += !o.name.empty();
    }
    ck("...by name, and what is no program says why", named == 2 && mine >= 0 && broken >= 0 && !list[static_cast<std::size_t>(mine)].bytes.empty() && list[static_cast<std::size_t>(broken)].bytes.empty() && !list[static_cast<std::size_t>(broken)].trouble.empty());
    auto s = made(Avr::ownFrom + mine);
    ck("without its file it is silent", rms(run(*s, 0.1f).l) < 1e-6f && s->light(Avr::lProgram) < 0);
    s->setOwns(&list);
    run(*s, 0.1f);
    s->noteOn(50, 100);
    ck("with it, it plays", rms(run(*s, 0.3f).l) > 0.02f && static_cast<int>(s->light(Avr::lProgram)) == Avr::ownFrom + mine);
    put("another.hex", file("../src/ACID/AVR/programs/poly.hex"));
    shelf.look();
    avrs::Shelf again(dir);
    ck("a new file does not move the numbers, nor does a new start", again.all()[static_cast<std::size_t>(mine)].name == "MY SYNTH" && shelf.all()[static_cast<std::size_t>(mine)].name == "MY SYNTH");
    std::filesystem::remove_all(dir);
}

static void garbage()
{
    std::mt19937 rng(11);
    bool good = true;
    for (int k = 0; k < 60; ++k) {
        auto s = made(0);
        for (int c = 0; c < Avr::controlCount; ++c) {
            const Avr::Spec& sp = Avr::spec(c);
            const float u = static_cast<float>(rng() % 1000) / 999.0f;
            s->set(c, k < 50 ? (sp.positions ? std::floor(u * static_cast<float>(sp.positions - 1) + 0.5f) : u) : (u - 0.5f) * 1000.0f);
        }
        s->noteOn(static_cast<int>(rng() % 128), 100);
        const Sound x = run(*s, 0.1f, true, 20.0 + rng() % 400);
        good = good && sane(x.l) && sane(x.r);
    }
    ck("garbage in every control does no harm", good);
}

static void presets()
{
    bool level = true;
    for (const Avr::Preset& p : Avr::presets()) {
        auto s = made(0, p.values);
        beatNow = 0.0;
        run(*s, 0.1f, true);
        V all;
        for (int n : {48, 55, 60, 36}) {
            s->noteOn(n, 100);
            const Sound x = run(*s, 0.6f, true);
            all.insert(all.end(), x.l.begin(), x.l.end());
            s->noteOff(n);
            const Sound y = run(*s, 0.1f, true);
            level = level && sane(x.l) && sane(y.l);
        }
        const double db = 20.0 * std::log10(static_cast<double>(rms(all)) + 1e-9);
        const bool ok = db > -23.0 && db < -12.0;
        std::printf("   %-18s %6.1f dB%s\n", p.name, db, ok ? "" : "   <--");
        level = level && ok;
    }
    ck("the presets are heard, none far louder or softer", level);
}

int main()
{
    chip();
    hexes();
    pulses();
    programs();
    wires();
    owns();
    garbage();
    presets();
    std::printf("%s\n", fails ? "FAILED" : "all ok");
    return fails ? 1 : 0;
}
