// The NOTES page's sequencers played from a keyboard (KeyTrigger.hpp): when a key starts one, what
// it has missed, how it stops, transposes and is let go of; and each written by the recorder
// (SeqRecord.hpp).
#include "NOTES/DARKTIME/DarkTime.hpp"
#include "NOTES/HIVE/HivePlayer.hpp"
#include "NOTES/KeyTrigger.hpp"
#include "CORE/Parameters.hpp"
#include "NOTES/SCHALTWERK/Schaltwerk.hpp"
#include "NOTES/SeqRecord.hpp"

#include <algorithm>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {
int fails = 0;
void ck(const char* what, bool ok)
{
    std::printf("%-72s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++fails;
}

struct Played { std::int64_t tick; int target, note, lane; bool on; };
struct Log final : Seq1601::NoteSink {
    std::vector<Played> all;
    std::map<std::pair<int, int>, int> down;
    int now = 0;
    static std::int64_t tickOf(std::uint64_t frame) { return static_cast<std::int64_t>((frame + 500) / 1000); }
    void lane(int l) override { now = l; }
    void noteOn(int t, int n, int v) override { noteOnAt(t, n, v, 0); }
    void noteOff(int t, int n) override { noteOffAt(t, n, 0); }
    void noteOnAt(int t, int n, int, std::uint64_t f) override { all.push_back({tickOf(f), t, n, now, true}); ++down[{t, n}]; }
    void noteOffAt(int t, int n, std::uint64_t f) override { all.push_back({tickOf(f), t, n, now, false}); --down[{t, n}]; }
    void hit(const Hit& h) override { all.push_back({tickOf(h.frame), h.target, h.note, h.lane, true}); }
    bool nothingHeld() const { return std::all_of(down.begin(), down.end(), [](const auto& d) { return d.second == 0; }); }
    std::vector<std::pair<std::int64_t, int>> ons(int lane = -1) const
    {
        std::vector<std::pair<std::int64_t, int>> r;
        for (const Played& p : all)
            if (p.on && (lane < 0 || p.lane == lane)) r.push_back({p.tick, p.note});
        return r;
    }
};

/// The transport at 120 BPM, 1000 frames a tick, a window every 800 frames as the UI has them.
template <class T> struct Rig {
    Keyed<T> seq;
    Log log;
    SeqWindow w;
    template <class... A> explicit Rig(A... a) : seq(a...) { w.line.running = true; }
    std::int64_t frame = 0;
    void key(bool on, int note) { w.keys.push_back({on, note, w.line.tickAt(frame)}); }
    void to(std::int64_t tick)
    {
        while (frame < tick * 1000) {
            w.now = frame;
            w.horizon = frame + 5760;
            playWindow(seq, w, log);
            w.keys.clear();
            frame += 800;
        }
    }
};

using Notes = std::vector<std::pair<std::int64_t, int>>;

void set(Seq1601& s)
{
    s.load("row 0 1 0 36 24");
    s.load("row 1 2 0 36 24");
    s.setLength(8);
    for (int d = 0; d < 12; ++d) {
        s.setDivision(d);
        if (s.ticksPerStep() == 6) break;
    }
    for (int k = 0; k < 8; ++k) {
        s.setNote(0, k, 40 + k);
        s.setNote(1, k, 50 + k);
        s.setGate(0, k, true);
        s.setGate(0, k + 8, true);
    }
}

/// Record @p r's sequencer in time, as its page does a frame: keys at 1000 frames a tick, 6 ticks a step.
template <class T, class M, class F, class N> void inTime(const char* who, Rig<T>& r, M target, F refresh, N noteAt)
{
    for (const bool two : {false, true}) {
        rec::Recorder rec;
        rec.arm("x", rec::live);
        rec.setDuo(two);
        rec.setLane(0);
        const double start = rec::Recorder::now();
        // steps are a run of eight from here on; the second round is recorded, on steps known by then
        struct Key { double step; bool on; int note; };
        const std::vector<Key> keys = {{9.0, true, 50}, {9.8, false, 50},       // on the beat
                                       {10.75, true, 53}, {11.5, false, 53},    // early for step 12
                                       {13.3, true, 57}, {14.0, false, 57},     // late for 13
                                       {15.0, true, 48}, {15.05, true, 64}, {15.9, false, 48}, {15.9, false, 64}};
        const std::int64_t from = r.frame;
        std::size_t next = 0;
        int cycle = 8;
        std::int64_t zero = -1;
        while (r.frame < from + 26 * 6000) {
            refresh();
            r.w.now = r.frame;
            r.w.horizon = r.frame + 5760;
            playWindow(r.seq, r.w, r.log);
            r.seq.showUpTo(static_cast<std::uint64_t>(r.frame));
            auto t = target(0);
            cycle = t->steps();
            const double now = start + static_cast<double>(r.frame) / 48000.0;
            if (zero < 0 && t->heard() == 0.0) zero = r.frame - r.frame % 6000;
            if (zero >= 0)
                while (next < keys.size() && static_cast<double>(zero) + keys[next].step * 6000.0 <= static_cast<double>(r.frame)) {
                    const Key& k = keys[next++];
                    rec.push({k.on, k.note, 100, start + (static_cast<double>(zero) + k.step * 6000.0) / 48000.0});
                }
            rec.run("x", *t, now);
            r.frame += 800;
        }
        refresh();
        const auto at = [&](int lane, int step) { return noteAt(lane, step % cycle); };
        const bool one = at(0, 9) == 50 && at(0, 11) == 53 && at(0, 13) == 57;
        const bool last = two ? at(0, 15) == 48 && at(1, 15) == 64 : at(0, 15) == 64;
        ck((std::string(who) + (two ? ", TWO VOICES" : "") + ": REALTIME, each key on the step it was meant for").c_str(), next == keys.size() && one);
        ck(two ? "... two together, the lower to the first lane" : "... two together in ONE VOICE: the last", last);
        if (!one || !last)
            for (int l = 0; l < 2; ++l) {
                for (int s = 0; s < cycle; ++s) std::printf(" %d", noteAt(l, s));
                std::printf("  (of %d, start %lld)\n", cycle, static_cast<long long>(zero));
            }
    }
}

Notes firstOf(const Notes& n, std::size_t k) { return {n.begin(), n.begin() + static_cast<long>(std::min(k, n.size()))}; }
}  // namespace

int main()
{
    {   // as it was: no KEYS, on the grid
        Rig<Seq1601> r;
        set(r.seq);
        r.to(40);
        ck("without KEYS it plays with the transport", firstOf(r.log.ons(0), 3) == Notes{{0, 40}, {6, 41}, {12, 42}});
    }
    {   // LATCH, from the next bar
        Rig<Seq1601> r;
        set(r.seq);
        r.seq.keys.mode = KeyTrigger::latch;
        r.seq.keys.quantize = 5;
        r.to(10);
        r.key(true, 62);
        r.to(12);
        r.key(false, 62);
        r.to(90);
        ck("LATCH: silent until the next bar", r.log.all.empty());
        r.to(130);
        ck("... then from its first step, on the bar, two semitones up", firstOf(r.log.ons(0), 3) == Notes{{96, 42}, {102, 43}, {108, 44}});
        ck("... its other row with it", firstOf(r.log.ons(1), 2) == Notes{{96, 52}, {102, 53}});
        r.key(true, 65);   // another key: only the pitch
        r.to(140);
        ck("another key transposes it as it goes on", r.log.ons(0).back().second == 40 + 5 + static_cast<int>((r.log.ons(0).back().first - 96) / 6));
        r.key(true, 65);
        r.to(260);
        const Notes n = r.log.ons();
        ck("the same key again stops it on the next bar", !n.empty() && n.back().first == 186);
        ck("... and nothing is left on", r.log.nothingHeld());
    }
    {   // a little late
        Rig<Seq1601> r;
        set(r.seq);
        r.seq.keys.mode = KeyTrigger::latch;
        r.seq.keys.quantize = 5;
        r.to(100);
        r.key(true, 60);
        r.to(130);
        const Notes n = r.log.ons(0);
        ck("a key just after the bar still starts on it: step 2 is where it would be", std::find(n.begin(), n.end(), std::pair<std::int64_t, int>{102, 41}) != n.end());
        ck("... and step 1 is caught up, once", std::count_if(n.begin(), n.end(), [](const auto& p) { return p.second == 40; }) == 1);
    }
    {   // GATE
        Rig<Seq1601> r;
        set(r.seq);
        r.seq.keys.mode = KeyTrigger::gate;
        r.seq.keys.quantize = 3;
        r.to(20);
        r.key(true, 60);
        r.to(60);
        const std::size_t before = r.log.ons().size();
        r.key(false, 60);
        r.to(64);
        ck("GATE plays from the next beat", firstOf(r.log.ons(0), 1) == Notes{{24, 40}} && before > 4);
        const std::size_t after = r.log.ons().size();
        r.to(120);
        ck("... and stops when the key is let go of", r.log.ons().size() == after && r.log.nothingHeld());
    }
    {   // ONCE, one row, RESTART
        Rig<Seq1601> r;
        set(r.seq);
        r.seq.keys.mode = KeyTrigger::once;
        r.seq.keys.each = true;
        r.seq.keys.quantize = 1;
        r.to(7);
        r.key(true, 37);   // row B
        r.key(true, 63);   // no row's: transposes
        r.to(150);
        ck("ONCE, a key each: row B alone, once through, three up",
           r.log.ons(0).empty() && r.log.ons(1).size() == 8 && r.log.ons(1).front() == std::pair<std::int64_t, int>{6, 53} && r.log.ons(1).back() == std::pair<std::int64_t, int>{48, 60});
        ck("... let go of at the end", r.log.nothingHeld() && r.seq.keys.playing() == 0);
    }
    {   // RUN ON
        Rig<Seq1601> r;
        set(r.seq);
        r.seq.keys.mode = KeyTrigger::latch;
        r.seq.keys.runOn = true;
        r.seq.keys.quantize = 1;
        r.to(16);
        r.key(true, 60);
        r.to(40);
        ck("RUN ON comes in where it would be by now", firstOf(r.log.ons(0), 2) == Notes{{18, 43}, {24, 44}});
    }
    {   // the transport stopped and started: what is latched starts with it
        Rig<Seq1601> r;
        set(r.seq);
        r.seq.keys.mode = KeyTrigger::latch;
        r.seq.keys.quantize = 1;
        r.key(true, 60);
        r.to(20);
        r.w.line.running = false;
        r.to(30);
        ck("the transport stopping lets go of its notes", r.log.nothingHeld());
        r.log.all.clear();
        r.w.line.running = true;
        r.w.line.anchorTick = 0.0;
        r.w.line.anchorFrame = r.frame;
        const std::int64_t from = Log::tickOf(static_cast<std::uint64_t>(r.frame));
        r.to(60);
        const Notes n = r.log.ons(0);
        ck("... and what is latched starts with it again", !n.empty() && n.front().second == 40 && std::abs(n.front().first - from) <= 1);
    }
    {   // the HIVE: an octagon a key
        Parameters params;
        Rig<HivePlayer> r;
        HiveSettings h;
        for (std::size_t o = 0; o < 2; ++o) {
            h.layout[o].on = true;
            h.layout[o].col = static_cast<int>(o);
            h.gens[o].fill = 4;
            h.voices[o].target = 1;
            h.voices[o].note = 60 + static_cast<int>(o);
        }
        r.seq.set(h);
        r.seq.keys.mode = KeyTrigger::gate;
        r.seq.keys.each = true;
        r.seq.keys.quantize = 3;
        r.to(10);
        r.key(true, 37);
        r.to(60);
        ck("HIVE: octagon 2's key plays octagon 2, from the beat", r.log.ons(0).empty() && !r.log.ons(1).empty() && r.log.ons(1).front().first >= 24);
        r.key(true, 36);
        r.to(100);
        ck("... octagon 1's joins it on the next", !r.log.ons(0).empty() && r.log.ons(0).front().first >= 72);
        r.key(false, 37);
        r.to(104);
        const std::size_t n = r.log.ons(1).size();
        r.to(150);
        ck("... and it goes when its key does, the other playing on", r.log.ons(1).size() == n && r.log.ons(0).back().first > 130);
    }
    {   // the Dark Time, all of it
        Parameters params;
        const DarkTime::Settings at = DarkTime::registerParameters(params, 0);
        Rig<DarkTime> r(0);
        at[DarkTime::sTargetA]->set(1);
        rec::DarkTimeTarget rec(r.seq, at, 0);
        r.seq.read(at);
        std::vector<int> before;
        for (int s = 8; s < 16; ++s) before.push_back(r.seq.noteOf(s));
        rec.prepare(rec::step, 0, false);
        const int line[8] = {24, 60, 31, 84, 48, 47, 36, 72};
        for (int s = 0; s < 8; ++s) rec.write(0, s, line[s], 100);
        rec.rest(0, 5);
        r.seq.read(at);
        bool same = true, kept = true;
        for (int s = 0; s < 8; ++s) same = same && r.seq.noteOf(s) == line[s];
        for (int s = 8; s < 16; ++s) kept = kept && r.seq.noteOf(s) == before[static_cast<std::size_t>(s - 8)];
        ck("DARK TIME: recorded notes are the notes it has, five octaves of them", same);
        ck("... the other row's are what they were", kept);
        r.seq.keys.mode = KeyTrigger::latch;
        r.seq.keys.quantize = 5;
        r.key(true, 61);
        r.to(200);
        const Notes n = r.log.ons(0);
        ck("... and a key plays them, a semitone up", !n.empty() && n.front() == std::pair<std::int64_t, int>{0, 25} && n[1].second == 61);
        ck("... with a rest where one was recorded", std::none_of(n.begin(), n.end(), [](const auto& p) { return p.second == 48; }));
        r.key(true, 61);
        r.to(420);
        ck("... stopped, nothing is left on", r.log.nothingHeld() && r.seq.keys.playing() == 0);
    }
    {   // the Schaltwerk: two tracks written, one started
        Rig<Schaltwerk> r;
        for (std::size_t t = 0; t < 2; ++t) r.seq.editPattern().track[t].target = 1;
        rec::SchaltwerkTarget rec(r.seq, 0);
        rec.clear(0, true);
        for (int s = 0; s < 4; ++s) {
            rec.write(0, s * 4, 60 + s, 100);
            rec.write(1, s * 4, 72 + s, 100);
        }
        r.seq.keys.mode = KeyTrigger::latch;
        r.seq.keys.each = true;
        r.seq.keys.quantize = 5;
        r.to(20);
        r.key(true, 37);
        r.to(196);
        const Notes n = r.log.ons(1);
        ck("SCHALTWERK: track 2's key plays track 2 as recorded, from the bar",
           r.log.ons(0).empty() && n.size() >= 4 && n[0].second == 72 && n[1].second == 73 && n[2].second == 74 && n[0].first == 96);
        r.key(true, 37);
        r.to(420);
        ck("... stopped, nothing is left on", r.log.nothingHeld());
    }
    {   // the 1601 written
        Seq1601 s;
        rec::Seq1601Target rec(s);
        rec.prepare(rec::step, 0, true);
        rec.write(0, 0, 24, 100);
        rec.write(0, 1, 96, 100);
        rec.write(1, 0, 60, 100);
        rec.write(0, 2, 55, 100);
        ck("1601: notes far apart widen the row's range, and stay what they were", s.noteFor(0, 0) == 24 && s.noteFor(0, 1) == 96 && s.noteFor(0, 2) == 55 && s.noteFor(1, 0) == 60);
        rec.rest(0, 1);
        ck("... a rest closes the gate", s.gate(s.row(0).gateBus, 0) && !s.gate(s.row(0).gateBus, 1));
        s.setMode(Seq1601::Mode::single);
        s.setLength(16);
        rec.write(0, 12, 30, 100);
        ck("... 16/1: step 13 is on row B, for both outputs", s.noteFor(1, 4) == 30 && s.gate(s.row(0).gateBus, 12));
    }
    {   // REALTIME, each of them: struck on, early and late of a step's beat, one voice and two
        Rig<Seq1601> a;
        set(a.seq);
        a.seq.setEnabled(false);
        inTime("1601", a, [&](int) { return std::make_unique<rec::Seq1601Target>(a.seq); }, [] {},
               [&](int l, int s) { return a.seq.gate(a.seq.row(l).gateBus, l * 8 + s) ? a.seq.noteFor(l, s) : -1; });
        Rig<Schaltwerk> b;
        inTime("SCHALTWERK", b, [&](int l) { return std::make_unique<rec::SchaltwerkTarget>(b.seq, l); }, [] {}, [&](int l, int s) {
            const Schaltwerk::Track& t = b.seq.editView().track[static_cast<std::size_t>(l)];
            return t.step[static_cast<std::size_t>(s)] ? t.note + t.stepNote[static_cast<std::size_t>(s)] : -1;
        });
        Parameters params;
        const DarkTime::Settings at = DarkTime::registerParameters(params, 0);
        at[DarkTime::sRun]->set(0);
        Rig<DarkTime> c(0);
        inTime("DARK TIME", c, [&](int l) { return std::make_unique<rec::DarkTimeTarget>(c.seq, at, l); }, [&] { c.seq.read(at); },
               [&](int l, int s) { return at[static_cast<std::size_t>(DarkTime::sPad + l * 8 + s)]->intValue() == DarkTime::padOn ? c.seq.noteOf(l * 8 + s) : -1; });
    }
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
