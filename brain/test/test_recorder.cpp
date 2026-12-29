#include "NOTES/NoteRecorder.hpp"
#include "CORE/Parameters.hpp"
#include "NOTES/StepSeq.hpp"

#include <cmath>
#include <cstdio>
#include <map>
#include <memory>

/// @file test_recorder.cpp
/// @brief Notes recorded step by step and in realtime, one voice and two.

namespace {
int failures = 0;
void ck(const char* what, bool ok)
{
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    failures += ok ? 0 : 1;
}

/// @brief A sequencer that only remembers.
struct Fake : rec::Target {
    int n = 8, laneCount = 2;
    double at = -1.0;
    std::map<std::pair<int, int>, int> notes;
    int steps() const override { return n; }
    int lanes() const override { return laneCount; }
    double heard() const override { return at; }
    void write(int lane, int step, int note, int) override { notes[{lane, step}] = note; }
    void rest(int lane, int step) override { notes[{lane, step}] = -1; }
    void clear(int, bool) override { notes.clear(); }
    int get(int lane, int step) const { const auto it = notes.find({lane, step}); return it == notes.end() ? 0 : it->second; }
};

struct Synth {
    std::array<std::unique_ptr<Parameter>, StepSeq::count> p;
    int shown = -1;
    Synth()
    {
        const float destDef[3] = {1.0f, 0.0f, 0.0f}, amountDef[3] = {1.0f, 0.75f, 0.75f};
        for (int o = 0; o < StepSeq::count; ++o) {
            std::string key, name;
            int positions = 0;
            float def = 0.0f;
            StepSeq::describe(o, key, name, positions, def, 10, destDef, amountDef);
            p[static_cast<std::size_t>(o)] = std::make_unique<Parameter>(key, name, positions ? ParamKind::integer : ParamKind::real, 0.0f,
                                                                       positions ? static_cast<float>(positions - 1) : 1.0f, 0.01f, def, ParamRole::none, o);
        }
    }
    rec::StepSeqTarget target() { return {[this](int c) { return p[static_cast<std::size_t>(c)].get(); }, [this] { return shown; }, 48, 9}; }
};
}  // namespace

int main()
{
    using rec::Recorder;
    Recorder& r = Recorder::get();
    double t = Recorder::now();
    const auto play = [&](rec::Target& target, bool on, int note) {
        r.push({on, note, 100, t});
        r.run("x", target, t);
    };
    {   // step by step, one voice
        Fake f;
        r.arm("x", rec::step);
        r.setDuo(false);
        for (int n : {60, 62}) { play(f, true, n); play(f, false, n); }
        r.rest(f);
        play(f, true, 64), play(f, true, 65), play(f, false, 64), play(f, false, 65);   // legato: two steps
        ck("one voice: each key a step, a rest, legato", f.get(0, 0) == 60 && f.get(0, 1) == 62 && f.get(0, 2) == -1 && f.get(0, 3) == 64 && f.get(0, 4) == 65);
        ck("the cursor is on the step after", r.cursor("x") == 5 && r.cursor("y") == -1);
        r.tie(f);
        ck("TIE: the same note again", f.get(0, 5) == 65 && r.cursor("x") == 6);
        r.back(f);
        play(f, true, 70), play(f, false, 70);
        ck("BACK: played again in its place", f.get(0, 5) == 70);
        r.lane();
        r.setLane(1);
        play(f, true, 50), play(f, false, 50);
        ck("the other lane", f.get(1, 6) == 50 && f.get(0, 6) == 0);
        play(f, true, 51), play(f, false, 51);
        ck("round to the first step", r.cursor("x") == 0);
    }
    {   // step by step, two voices
        Fake f;
        r.arm("x", rec::off);
        r.arm("x", rec::step);
        r.setDuo(true);
        play(f, true, 67), play(f, true, 60), play(f, false, 67), play(f, false, 60);
        play(f, true, 62), play(f, false, 62);
        ck("two keys fill the two lanes, the lower the first", f.get(0, 0) == 60 && f.get(1, 0) == 67);
        ck("one key: the other lane rests", f.get(0, 1) == 62 && f.get(1, 1) == -1 && r.cursor("x") == 2);
    }
    {   // in realtime: the steps change every 0.2 s
        Fake f;
        r.arm("x", rec::off);
        r.arm("x", rec::live);
        r.setDuo(false);
        play(f, true, 40), play(f, false, 40);
        ck("standing, nothing is recorded", f.notes.empty());
        const auto runTo = [&](double to) {
            for (; t < to - 1e-9; t += 0.02) {
                const double was = t;
                f.at = std::floor((was - 1000.0) / 0.2);
                f.at = f.at - 8.0 * std::floor(f.at / 8.0);
                r.run("x", f, t);
            }
        };
        t = 1000.0;
        r.run("x", f, t);
        runTo(1000.0 + 0.2 * 9 + 0.04);   // step 9 = 1 again, a little late
        play(f, true, 60);
        ck("a little late: on that step", f.get(0, 1) == 60);
        runTo(1000.0 + 0.2 * 10 + 0.16);   // just before step 3
        play(f, false, 60), play(f, true, 64);
        ck("a little early: for the next one, once it is heard", f.get(0, 2) == 0 && f.get(0, 3) == 0);
        runTo(1000.0 + 0.2 * 11 + 0.05);
        ck("... then it is there", f.get(0, 3) == 64);
        play(f, false, 64);
        r.setDuo(true);
        runTo(1000.0 + 0.2 * 13 + 0.03);
        play(f, true, 72), play(f, true, 55);
        ck("two voices struck together: both lanes", f.get(0, 5) == 55 && f.get(1, 5) == 72);
        runTo(1000.0 + 0.2 * 15 + 0.03);
        play(f, false, 55), play(f, true, 57);
        ck("the held one keeps its lane, the new one takes the free", f.get(0, 7) == 57 && f.get(1, 7) == 0);
        t += 1.0;
        r.idle(t);
        ck("its page gone: it stops", !r.active());
    }
    {   // the synths' step sequencer, through its parameters
        Synth s;
        rec::StepSeqTarget target = s.target();
        s.p[StepSeq::knob(0, 3)]->set(7.0f / 24.0f);   // a fifth, at 2 OCT
        ck("it reads what a page plays", target.noteAt(0, 3) == 55);
        t = Recorder::now();
        r.arm("x", rec::step);
        r.setDuo(true);
        r.setLane(0);
        play(target, true, 40), play(target, true, 71), play(target, false, 40), play(target, false, 71);
        const int a = target.pageOf(0), b = target.pageOf(1);
        ck("two pages, one on each pitch", a == 0 && b == 1);
        ck("the notes are on them", target.noteAt(a, 0) == 40 && target.noteAt(b, 0) == 71);
        ck("what was there plays as before", target.noteAt(0, 3) == 55);
        ck("the step is ON", s.p[StepSeq::gates]->intValue() == 2);
        play(target, true, 45), play(target, false, 45);
        ck("one key: both voices play it", target.noteAt(a, 1) == 45 && target.noteAt(b, 1) == 45);
        r.rest(target);
        ck("a rest is OFF", s.p[StepSeq::gates + 2]->intValue() == 1);
        // and the sequencer itself plays those notes
        StepSeq seq;
        seq.setSecondPitch(9);
        std::array<std::atomic<float>, StepSeq::count> c;
        for (int o = 0; o < StepSeq::count; ++o) c[static_cast<std::size_t>(o)].store(s.p[static_cast<std::size_t>(o)]->value());
        c[StepSeq::run].store(1.0f);
        seq.setTransport(0.0, 120.0 / 60.0 / 48000.0, true);
        seq.begin(c.data(), 48000.0f);
        for (unsigned i = 0; i < 64; ++i) seq.sample(i);
        seq.begin(c.data(), 48000.0f);
        ck("StepSeq plays them", std::lround(48.0f + seq.semis()) == 40 && std::lround(48.0f + seq.semis2()) == 71 && seq.drivesFirst() && seq.drivesSecond());
        seq.setMonitor(true);
        seq.key(true, 60);
        ck("recorded, a key held has the voice", !seq.driving());
        seq.key(false, 60);
        ck("... and lets it go", seq.driving());
    }
    {   // the piano roll, on the transport
        SynthPattern roll;
        double tick = -1.0;
        rec::RollTarget target(roll, [&] { return tick; }, 0.5 / 24.0);   // 120 BPM: a 16th 0.125 s
        r.arm("x", rec::off);
        r.arm("x", rec::live);
        r.setDuo(true);
        const auto at = [&](double seconds) { t = 2000.0 + seconds; tick = seconds / (0.5 / 24.0); r.run("x", target, t); };
        at(0.0);
        at(0.51), play(target, true, 60);
        at(0.63), play(target, true, 67);
        at(0.77), play(target, false, 67);
        at(1.02), play(target, false, 60);
        at(1.2);
        const int a = roll.findAt(4, 60), b = roll.findAt(5, 67);
        ck("the roll: two notes, their lengths", roll.notes().size() == 2 && a >= 0 && b >= 0 && roll.notes()[static_cast<std::size_t>(a)].length() == 4 &&
                                                    roll.notes()[static_cast<std::size_t>(b)].length() == 1);
        r.arm("x", rec::off);
        r.arm("x", rec::step);
        r.setDuo(false);
        play(target, true, 50), play(target, false, 50);
        r.tie(target);
        r.tie(target);
        ck("step by step: TIE makes it longer", roll.findAt(2, 50) >= 0 && roll.notes()[static_cast<std::size_t>(roll.findAt(0, 50))].length() == 3 && r.cursor("x") == 3);
    }
    {   // the roll, polyphonic
        SynthPattern roll;
        roll.setLength(16);
        double tick = -1.0;
        rec::RollTarget target(roll, [&] { return tick; }, 0.5 / 24.0);
        const auto has = [&](int step, int note, int length) {
            const int k = roll.findAt(step, note);
            return k >= 0 && roll.notes()[static_cast<std::size_t>(k)].start() == step && roll.notes()[static_cast<std::size_t>(k)].length() == length;
        };
        r.arm("x", rec::off);
        r.arm("x", rec::step);
        r.setCount(Recorder::poly);
        for (const int n : {60, 64, 67, 71}) play(target, true, n);
        for (const int n : {60, 64, 67, 71}) play(target, false, n);
        for (const int n : {65, 57, 60}) play(target, true, n);
        for (const int n : {65, 57, 60}) play(target, false, n);
        r.tie(target);
        ck("POLY step by step: a chord of four, then one of three, tied", roll.notes().size() == 7 && has(0, 60, 1) && has(0, 71, 1) && has(1, 57, 2) && has(1, 60, 2) && has(1, 65, 2) && r.cursor("x") == 3);
        r.back(target), r.back(target), r.back(target);
        play(target, true, 50), play(target, false, 50);
        ck("... played again, the chord there is replaced", has(0, 50, 1) && roll.findAt(0, 60) < 0 && roll.findAt(0, 71) < 0 && roll.notes().size() == 4);
        r.clear(target);
        r.arm("x", rec::live);
        r.setCount(Recorder::poly);
        double from = 0.0;
        const auto at = [&](double seconds) { t = 3000.0 + seconds; tick = (seconds - from) / (0.5 / 24.0); r.run("x", target, t); };
        at(0.0);
        for (const int n : {48, 60, 64, 67, 72}) at(0.51 + n * 0.0002), play(target, true, n);
        at(0.77), play(target, false, 72);
        at(0.78), play(target, true, 74);   // the melody goes on over the chord held
        at(1.02);
        for (const int n : {48, 60, 64, 67, 74}) play(target, false, n);
        at(1.3);
        ck("POLY in realtime: five notes together, each its own length", has(4, 48, 4) && has(4, 60, 4) && has(4, 64, 4) && has(4, 67, 4) && has(4, 72, 2) && has(6, 74, 2) && roll.notes().size() == 6);
        for (double s = 1.4; s < 2.5; s += 0.05) at(s);
        at(2.51), play(target, true, 55);   // round again
        at(2.6), play(target, false, 55);
        at(2.8);
        ck("... another time round adds to it", roll.notes().size() == 7 && has(4, 55, 1) && has(4, 48, 4));
        // standing: the first key starts it
        r.clear(target);
        r.arm("x", rec::off);
        r.arm("x", rec::live);
        bool started = false;
        r.start = [&] { started = true; };
        tick = -1.0;
        t = 4000.0;
        r.run("x", target, t);
        play(target, true, 62);
        ck("REALTIME, the transport standing: the first key starts it", started && roll.notes().empty());
        from = 1000.03;
        for (double s = 1000.05; s < 1000.3; s += 0.02) at(s);
        play(target, false, 62);
        at(1000.4);
        ck("... and is the first note", roll.notes().size() == 1 && has(0, 62, 2));
        r.start = nullptr;
        r.arm("x", rec::off);
        r.setCount(Recorder::one);
    }
    std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
