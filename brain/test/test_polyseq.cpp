// The POLY page's sequencer: its notes, its time, its session line, the recorder's hand on it.
#include "POLY/PolySeq.hpp"

#include "NOTES/KeyArp.hpp"

#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

static int failures = 0;
static void check(bool ok, const std::string& what)
{
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) ++failures;
}

struct Heard : PolySeq::Out {
    struct E { bool on; int note, vel; std::int64_t frame; };
    std::vector<E> list;
    std::map<int, int> open;
    int doubled = 0;
    void on(int, int n, int v, std::uint64_t f) override { if (open[n]++) ++doubled; list.push_back({true, n, v, static_cast<std::int64_t>(f)}); }
    void off(int, int n, std::uint64_t f) override { --open[n]; list.push_back({false, n, 0, static_cast<std::int64_t>(f)}); }
    int hanging() const { int k = 0; for (const auto& [n, c] : open) k += c != 0; return k; }
    int count(int note, bool isOn = true) const { int k = 0; for (const E& e : list) k += e.on == isOn && e.note == note; return k; }
};
constexpr double rate = 48000.0;
static TransportLine::Snapshot line(bool running, double bpm = 120.0, std::int64_t anchor = 1000) { return {running, anchor, 0.0, bpm, rate}; }
/// The App's frames, 60 a second, from frame @p from for @p seconds.
static std::int64_t play(PolySeq& s, Heard& h, std::int64_t from, double seconds, const TransportLine::Snapshot& l)
{
    std::int64_t f = from;
    for (; f < from + static_cast<std::int64_t>(seconds * rate); f += 800) s.pump(h, f, f + 2880, l);
    return f;
}

int main()
{
    constexpr std::int64_t sixteenth = 6000;   // at 120
    {
        PolySeq s(0);
        check(s.put(0, 60, 4, 100) == 0 && s.put(0, 64, 4, 100) == 1 && s.put(0, 67, 4, 100) == 2 && s.put(0, 71, 4, 90) == 3, "a chord of four goes on four lanes");
        check(s.put(0, 74, 1, 100) == -1, "a fifth does not");
        check(s.put(2, 50, 2, 100) == 0 && s.notes()[0][0].length == 2, "where all four are held, one ends for it");
        check(s.put(0, 64, 8, 80) == 1 && s.notes()[1][0].length == 8 && s.notes()[1][0].velocity == 80, "the same again: it is changed, not doubled");
        check(s.covering(1, 7) == 0 && s.covering(1, 8) == -1, "a note covers its length");
        s.reset();
        s.put(0, 60, 1, 100), s.put(4, 62, 1, 100);
        check(s.setLength(0, 0, 8) == 1 && s.notes()[1][0].length == 8 && s.notes()[0][0].pitch == -1, "made longer over the next one: on a lane with room");
        s.reset();
        for (int l = 0; l < 4; ++l) s.put(0, 60 + l, 1, 100), s.put(4, 70 + l, 1, 100);
        check(s.setLength(0, 0, 8) == 0 && s.notes()[0][0].length == 4, "no lane has room: up to the next");
        check(s.move(0, 0, 0, 2) && s.notes()[0][2].pitch == 60 && s.notes()[0][2].length == 2, "moved, it stops at the next note");
        check(s.move(1, 0, 2, 0) && s.notes()[2][0].pitch == 61 && s.notes()[1][0].pitch == 62, "moved onto another of its step: they change places");
        s.shiftPitch(0, 63, 60);
        check(s.notes()[1][0].pitch == 62, "a transposition off the keys is none");
        s.shiftPitch(0, 3, 12);
        check(s.notes()[1][0].pitch == 74 && s.notes()[0][4].pitch == 70, "transposed where it is asked, only there");
    }
    {
        PolySeq s(0);
        s.put(0, 60, 16, 100), s.put(0, 64, 2, 100), s.put(8, 65, 4, 100);
        s.twice();
        check(s.length == 32 && s.notes()[0][16].pitch == 60 && s.pitchesAt(16).size() == 2 && s.notes()[1][24].pitch == 65, "twice: the pattern again behind itself");
        s.twice(), s.twice();
        check(s.length == 64, "up to 64 steps");
        const auto two = s.copy(0, 15);
        s.setNotes({});
        s.paste(two, 16, 40);
        check(s.pitchesAt(40).size() == 2 && s.pitchesAt(48).size() == 1 && s.notes()[0][40].length == 16, "copied and put elsewhere, lengths too");
        s.paste(two, 16, 56);
        check(s.notes()[s.find(56, 60)][56].length == 8, "past the end: cut there");
    }
    {
        PolySeq s(0);
        Heard h;
        s.put(0, 60, 4, 101), s.put(0, 64, 2, 100), s.put(4, 62, 1, 100);
        s.length = 8, s.run = true, s.gate = 0.5f;
        std::int64_t f = play(s, h, 0, 0.99, line(true));
        bool ons = true;
        std::map<int, std::int64_t> on, off;
        for (const auto& e : h.list) (e.on ? on : off).emplace(e.note, e.frame);
        ons = on[60] == 1000 && on[64] == 1000 && on[62] == 1000 + 4 * sixteenth;
        check(ons && h.list[0].vel == 101, "the steps are on the transport's frames");
        check(std::llabs(off[60] - (1000 + 7 * sixteenth / 2)) < 60 && std::llabs(off[64] - (1000 + 3 * sixteenth / 2)) < 60, "notes last their length, the gate of its last step");
        f = play(s, h, f, 2.9, line(true));
        check(h.count(60) == 4 && h.doubled == 0, "round and round");   // 4 s is four rounds, the look ahead does not reach a fifth
        play(s, h, f, 0.02, line(false));
        check(h.hanging() == 0 && s.heard() < 0.0, "STOP: nothing hangs");
    }
    {   // a tempo with steps that fall between ticks, the division changed, no step lost or doubled
        PolySeq s(0);
        Heard h;
        s.put(0, 60, 1, 100);
        s.length = 1, s.run = true, s.division = 17;   // 1/16T
        play(s, h, 0, 10.0, line(true, 133.7));
        const double each = 60.0 / 133.7 / 6.0;
        check(std::abs(h.count(60) - (10.0 + 0.06 - 1000 / rate) / each) < 1.5, "1/16T at 133.7: " + std::to_string(h.count(60)) + " in ten seconds");
        double worst = 0.0;
        int k = 0;
        for (const auto& e : h.list) if (e.on) worst = std::max(worst, std::fabs(static_cast<double>(e.frame) - 1000.0 - each * rate * k++));
        check(worst <= 1.0 && h.doubled == 0, "each on its frame");
    }
    {   // held for the whole of 64 steps, gate 100 %
        PolySeq s(0);
        Heard h;
        s.length = 64, s.run = true, s.gate = 1.0f;
        s.put(0, 48, 64, 100), s.put(0, 55, 64, 100), s.put(32, 60, 32, 100);
        play(s, h, 0, 16.5, line(true));
        std::vector<std::int64_t> ons, offs;
        for (const auto& e : h.list) if (e.note == 48) (e.on ? ons : offs).push_back(e.frame);
        check(ons.size() == 3 && offs.size() == 2 && offs[0] < ons[1] && ons[1] - offs[0] < 100, "a note as long as 64 steps, on again without a gap");
        check(h.doubled == 0, "its key let go before it is struck again");
        // shortened while it sounds: ends where it ends now; deleted: at once
        s.setLength(s.find(0, 55), 0, 1);
        h.list.clear();
        const std::int64_t at = static_cast<std::int64_t>(16.6 * rate);
        s.pump(h, at, at + 2880, line(true));
        check(h.count(55, false) == 1 && h.count(48, false) == 0, "shortened under it: it ends");
        s.erase(s.find(0, 48), 0);
        s.pump(h, at + 800, at + 3680, line(true));
        check(h.count(48, false) == 1, "deleted under it: it ends");
    }
    {   // ALWAYS: by itself while the transport stands, from the first step
        PolySeq s(0);
        Heard h;
        s.put(0, 60, 1, 100), s.put(1, 61, 1, 100);
        s.length = 4, s.run = true;
        play(s, h, 0, 1.0, line(false));
        check(h.list.empty(), "with the transport: silent while it stands");
        s.always = true;
        const std::int64_t f = play(s, h, 48000, 1.0, line(false));
        check(h.count(60) == 3 && h.list.front().on && h.list.front().note == 60 && h.list.front().frame == 48000, "always: from its first step, now");
        auto slower = line(false, 60.0);
        h.list.clear();
        play(s, h, f, 2.0, slower);
        check(h.count(60) == 2, "at the tempo, also when it is turned");
        s.silence(h);
        check(h.hanging() == 0, "and let go");
    }
    {   // the transport jumps
        PolySeq s(0);
        Heard h;
        s.length = 16, s.run = true;
        s.put(0, 60, 8, 100), s.put(12, 72, 1, 100);
        play(s, h, 0, 0.3, line(true));
        TransportLine::Snapshot later{true, 14400, 24.0 / 4 * 12, 120.0, rate};   // onto step 13
        play(s, h, 14400, 0.1, later);
        check(h.count(72) == 1 && h.count(60, false) == 1 && h.hanging() <= 1, "a jump: what sounded ends, it goes on from there");
    }
    {   // the ways round
        PolySeq s(0);
        s.length = 4;
        const auto way = [&](int d) { s.direction = d; std::string t; for (int n = 0; n < 8; ++n) t += static_cast<char>('1' + s.position(n)); return t; };
        check(way(PolySeq::forward) == "12341234" && way(PolySeq::back) == "43214321" && way(PolySeq::pingPong) == "12344321", "forward, back, there and back");
        s.direction = PolySeq::random;
        std::array<int, 4> seen{};
        for (int n = 0; n < 4000; ++n) ++seen[static_cast<std::size_t>(s.position(n))];
        check(*std::min_element(seen.begin(), seen.end()) > 850 && s.position(77) == s.position(77), "random: every step as often");
        for (const int d : {PolySeq::back, PolySeq::pingPong}) {
            Heard h;
            PolySeq b(0);
            b.length = 4, b.run = true, b.direction = d;
            b.put(0, 60, 4, 100), b.put(1, 64, 2, 100);
            play(b, h, 0, 0.94, line(true));   // eight steps, less the look ahead
            check(h.count(60) == 2 && h.count(64) == 2 && h.doubled == 0, std::string(PolySeq::directionName(d)) + ": each note once a round");
        }
    }
    {   // the session's line
        PolySeq::resetAll();
        check(PolySeq::capture().empty(), "untouched: nothing in the session");
        PolySeq& s = PolySeq::of(2);
        s.put(0, 60, 16, 90), s.put(0, 63, 16, 91), s.put(63, 70, 1, 127);
        s.run = s.always = true, s.length = 64, s.division = 17, s.direction = PolySeq::pingPong, s.gate = 0.35f, s.transpose = -5;
        const std::string text = PolySeq::capture();
        const PolySeq::Grid was = s.notes();
        PolySeq::resetAll();
        check(PolySeq::of(2).empty(), "reset");
        PolySeq::restore(text.substr(8, text.size() - 9));
        check(PolySeq::of(2).notes() == was && PolySeq::capture() == text, "written and read back: " + text.substr(0, 90));
        PolySeq::restore("3 len=900 gate=9 step=7/7 notes=0:0:60:5:100,0:2:61:99:100,9:9:9:9:9,junk");
        const PolySeq& j = PolySeq::of(2);
        check(j.length == 64 && j.gate <= 1.0f && j.division == 14 && j.notes()[0][0].length == 2 && j.notes()[0][2].length == 62, "a damaged one: what can be read");
        PolySeq::restore("99 len=4"), PolySeq::restore("");
        PolySeq::resetAll();
        PolySeq& c = PolySeq::of(PolySeq::polys + 6);   // the CHIP page's are after them, on a line of their own
        c.put(3, 48, 2, 70);
        const std::string chips = PolySeq::capture();
        check(chips.rfind("chipseq 7 ", 0) == 0 && PolySeq::owner(PolySeq::polys + 6) == "chip.7", "a chip's: " + chips.substr(0, 60));
        PolySeq::resetAll();
        PolySeq::restore(chips.substr(8, chips.size() - 9), true);
        check(PolySeq::capture() == chips, "and read back");
        PolySeq::restore("9 len=4", true);
        check(PolySeq::capture() == chips, "there is no ninth chip");
        PolySeq::resetAll();
    }
    {   // the recorder's hand
        PolySeq s(0);
        s.length = 16;
        PolySeqTarget t(s);
        t.setPoly(true);
        for (int k = 0; k < 4; ++k) t.write(k, 3, 60 + 3 * k, 100);
        for (int k = 0; k < 4; ++k) t.setLength(k, 3, 5);
        check(s.pitchesAt(3) == std::vector<int>({60, 63, 66, 69}) && s.notes()[2][3].length == 5, "a chord with its lengths");
        t.write(0, 6, 72, 100);
        check(s.pitchesAt(6).size() == 1 && s.pitchesAt(3).size() == 4, "a note into it");
        t.setPoly(false);
        t.write(0, 3, 50, 100);
        check(s.pitchesAt(3) == std::vector<int>({50}), "one voice: in place of what was there");
        t.rest(0, 3);
        check(s.pitchesAt(3).empty(), "a rest");
        t.clear(0, false);
        check(s.empty(), "clear");
    }
    std::printf(failures ? "%d FAILED\n" : "all right\n", failures);
    return failures ? 1 : 0;
}
