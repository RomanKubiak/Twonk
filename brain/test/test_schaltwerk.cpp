// The Schaltwerk: steps in the track's time with its gate, the run modes, patterns changing with
// the master track, links, songs, the panel's menus and display, the arpeggiator, the memory.
#include "NOTES/SCHALTWERK/Schaltwerk.hpp"

#include <cstdio>
#include <string>
#include <vector>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-66s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

struct Log : Schaltwerk::Sink {
    struct Ev { char kind; int target, a, b; std::int64_t tick; };
    std::vector<Ev> ev;
    std::int64_t now = 0;
    void noteOn(int target, int note, int velocity) override { ev.push_back({'N', target, note, velocity, now}); }
    void noteOff(int target, int note) override { ev.push_back({'F', target, note, 0, now}); }
    void shortAt(int target, int status, int a, int b, std::uint64_t) override { ev.push_back({static_cast<char>('0' + (status >> 4)), target, a, b, now}); }
    int count(char k) const { int n = 0; for (const auto& e : ev) n += e.kind == k; return n; }
};

/// @brief Run @p ticks transport ticks from tick @p from.
static void runTicks(Schaltwerk& s, Log& log, std::int64_t from, int ticks)
{
    s.run(true, log);
    for (int k = 0; k < ticks; ++k) {
        log.now = from + k;
        s.tickAt(from + k, 0, log);
    }
}

int main()
{
    // --- a track steps in its own time, its notes held for the gate time --------------------------
    {
        Schaltwerk s;
        Schaltwerk::Track& t = s.editPattern().track[0];
        t.target = Seq1601::tb1;
        t.step.fill(false);
        t.step[0] = t.step[1] = true;
        t.note = 40;
        Log log;
        s.pressStart();
        runTicks(s, log, 0, 12);
        ck("two steps on, 12 clocks at 6 a step: two notes", log.count('N') == 2);
        ck("the second on the 6th clock", log.ev.size() >= 3 && log.ev[2].kind == 'N' && log.ev[2].tick == 6);
        ck("each let go after the gate time (3 clocks)", log.ev.size() >= 2 && log.ev[1].kind == 'F' && log.ev[1].tick == 3);
        ck("at the track's note", log.ev[0].a == 40);
    }

    // --- the run modes ----------------------------------------------------------------------------
    {
        Schaltwerk s;
        Schaltwerk::Track& t = s.editPattern().track[0];
        t.target = Seq1601::tb1;
        t.step.fill(true);
        t.start = 2;
        t.end = 4;
        for (int k = 0; k < 16; ++k) t.stepNote[static_cast<std::size_t>(k)] = k;
        t.note = 60;
        const auto played = [&](std::uint8_t run, int octaves, int steps) {
            t.run = run;
            t.octaves = octaves;
            Log log;
            Schaltwerk copy = s;
            copy.pressStart();
            runTicks(copy, log, 0, steps * 6);
            std::string out;
            for (const auto& e : log.ev) if (e.kind == 'N' && e.target == Seq1601::tb1) out += std::to_string(e.a - 60) + " ";
            return out;
        };
        ck("forward 2 - 4: 1 2 3 1 2 3", played(Schaltwerk::forward, 0, 6) == "1 2 3 1 2 3 ");
        ck("backward: 3 2 1 3", played(Schaltwerk::backward, 0, 4) == "3 2 1 3 ");
        ck("alternate: the ends twice", played(Schaltwerk::alternate, 0, 7) == "1 2 3 3 2 1 1 ");
        ck("pendulum: the ends once", played(Schaltwerk::pendulum, 0, 5) == "1 2 3 2 1 ");
        ck("forward, 1 octave: the second pass 12 up", played(Schaltwerk::forward, 1, 6) == "1 2 3 13 14 15 ");
    }

    // --- patterns: recalled stopped at once, running at the master track's turn ----------------
    {
        Schaltwerk s;
        s.editPattern().track[0].note = 50;
        s.pressMenu(Schaltwerk::patternTools);   // STORE PATTERN to 5, OK
        s.turn(4);
        s.pressOk();
        ck("stored to pattern 5", s.stored(4).track[0].note == 50);
        s.editPattern().track[0].note = 30;
        s.pressMenu(Schaltwerk::noteMenu);   // out of the tools
        s.pressPattern(4);
        ck("pattern 5 called while stopped: in the edit buffer at once", s.editPattern().track[0].note == 50 && s.currentPattern() == 4);
        s.pressPattern(0);
        Log log;
        s.pressStart();
        runTicks(s, log, 0, 1);   // running now
        s.pressPattern(4);
        ck("called while running: it waits", s.pendingPattern() == 4 && s.currentPattern() == 0);
        runTicks(s, log, 1, 16 * 6);
        ck("...for the master track to come round", s.pendingPattern() == -1 && s.currentPattern() == 4);
    }

    // --- a 1-2 link plays its pair in turn ------------------------------------------------------
    {
        Schaltwerk s;
        s.pressPattern(2);   // pattern 3
        s.pressLink(0);
        ck("1-2 lit on pattern 3", s.linkLit(0));
        Log log;
        s.pressStart();
        runTicks(s, log, 0, 16 * 6 + 1);
        ck("after one round: pattern 4", s.currentPattern() == 3);
        runTicks(s, log, 16 * 6 + 1, 16 * 6);
        ck("then back to 3", s.currentPattern() == 2);
    }

    // --- a song: each step its pattern so many times, then the end ------------------------------
    {
        Schaltwerk s;
        Schaltwerk::Song& song = s.song(0);
        song.steps = {{1, 2, 0, 0xff}, {5, 1, 0, 0x01}, {0, 0, 0, 0xff}};
        s.pressSong(0);
        ck("song 1: its first step's pattern (2)", s.songMode() && s.currentPattern() == 1);
        Log log;
        s.pressStart();
        runTicks(s, log, 0, 2 * 96 + 1);
        ck("twice round, then step 2's pattern (6)", s.currentPattern() == 5);
        ck("with step 2's mutes: only track 1 on", s.trackOn(0) && !s.trackOn(1));
        runTicks(s, log, 2 * 96 + 1, 96);
        ck("at the end it stops", !s.running());
    }

    // --- the panel: several tracks edited at once, the display, the clipboard -------------------
    {
        Schaltwerk s;
        s.pressMenu(Schaltwerk::editModeMenu);
        s.turn(1);   // EditMode: multi
        s.pressSelect(2);
        s.pressSelect(4);   // tracks 1 (from the start), 3 and 5
        s.pressMenu(Schaltwerk::timingMenu);
        s.turn(6);   // StepTim 6 -> 12
        ck("every selected track to the same value", s.editPattern().track[0].stepTime == 12 && s.editPattern().track[2].stepTime == 12 &&
                                                       s.editPattern().track[4].stepTime == 12 && s.editPattern().track[1].stepTime == 6);
        ck("the display: the tracks selected", s.lcdLine(0) == "Track >1_3_5__m<");
        ck("the display: the parameter as the manual has it", s.lcdLine(1) == "StepTim:012=1/8 ");
        s.pressMenu(Schaltwerk::timingMenu);
        ck("pressed again: the group's next (GateTim)", s.lcdLine(1).rfind("GateTim:003=1/32", 0) == 0);
        const auto d = s.detail();
        ck("the clear display lists the group, the current marked", d.items.size() == 3 && d.items[1].current && d.items[0].label == "STEP TIME");
        s.pressClipboard();
        s.editPattern().track[0].note = 99;
        s.pressClipboard();
        ck("the clipboard keeps the pattern and gives it back", s.editPattern().track[0].note != 99 && !s.clipboardFull());
    }

    // --- the arpeggiator: notes held go into the steps, the end step with them ------------------
    {
        Schaltwerk s;
        Schaltwerk::Track& t = s.editPattern().track[1];
        t.inChannel = 1;
        t.note = 48;
        t.arpeggiator = Schaltwerk::input1;
        s.midiIn(0x90, 60, 100);
        s.midiIn(0x90, 64, 90);
        s.midiIn(0x90, 67, 80);
        ck("three keys: three step notes (against the track's C2)", t.stepNote[0] == 12 && t.stepNote[1] == 16 && t.stepNote[2] == 19);
        ck("the end step at 3, the first step on", t.end == 3 && t.step[0]);
        s.midiIn(0x80, 67, 0);
        ck("a key let go: the end step back to 2", t.end == 2);
    }

    // --- the gater sends the event again at nothing ----------------------------------------------
    {
        Schaltwerk s;
        Schaltwerk::Track& t = s.editPattern().track[0];
        t.target = Seq1601::evoA;
        t.event = Schaltwerk::controller;
        t.note = 7;
        t.gater = true;
        t.step.fill(false);
        t.step[0] = true;
        Log log;
        s.pressStart();
        runTicks(s, log, 0, 6);
        ck("a controller step: CC 7 at the velocity, then CC 7 at 0", log.ev.size() == 2 && log.ev[0].kind == ('0' + 0xb) && log.ev[0].a == 7 &&
                                                                       log.ev[0].b == 127 && log.ev[1].b == 0);
    }

    // --- the memory: patterns, songs and links back as they were ---------------------------------
    {
        Schaltwerk a;
        a.editPattern().track[3].note = 77;
        a.pressMenu(Schaltwerk::patternTools);
        a.turn(9);
        a.pressOk();
        a.song(2).steps = {{9, 3, 0, 0x0f}};
        a.pressPattern(9);
        a.pressLink(0);
        Schaltwerk b;
        const unsigned before = b.revision();
        ck("its memory loads", b.load(a.save()));
        ck("and is known to be another", b.revision() != before);
        ck("the patterns back", b.stored(9).track[3].note == 77);
        ck("the songs back", b.song(2).steps.size() == 1 && b.song(2).steps[0].repeat == 3);
        ck("the links back", b.linkLit(0));
        const unsigned loaded = b.revision();
        b.pressTempo(), b.pressTempo();   // MASTER TEMPO off
        ck("MASTER TEMPO is a change to save", !b.masterTempo() && b.revision() != loaded);
    }

    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
