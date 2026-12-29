// The 1601: the notes its outputs play on the engines, gated by their buses, and the
// voltages and gates it offers the MOD matrix.
#include "NOTES/NoteRoutes.hpp"
#include "NOTES/SEQ1601/Seq1601.hpp"

#include <algorithm>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-58s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

/// Records what the sequencer plays.
struct Sink : Seq1601::NoteSink {
    struct Event { int target, note; bool on; };
    std::vector<Event> events;
    void noteOn(int target, int note, int) override { events.push_back({target, note, true}); }
    void noteOff(int target, int note) override { events.push_back({target, note, false}); }
    int held(int target) const   ///< notes on at @p target, ons minus offs
    {
        int n = 0;
        for (const Event& e : events) if (e.target == target) n += e.on ? 1 : -1;
        return n;
    }
    int lastOn(int target) const
    {
        for (auto it = events.rbegin(); it != events.rend(); ++it) if (it->on && it->target == target) return it->note;
        return -1;
    }
};

int main()
{
    // --- every engine has a name, once ----------------------------------------
    {
        std::set<std::string> names;
        for (int t = 0; t < Seq1601::targetCount; ++t) names.insert(Seq1601::targetName(t));
        ck("every target has a name of its own", static_cast<int>(names.size()) == Seq1601::targetCount);
        // as the ROUTING page patches them: each to a jack and back, but those kept for old sessions
        bool back = true, hive = true;
        for (int t = 0; t < Seq1601::targetCount; ++t) {
            const bool old = t == Seq1601::proOne2 || (t >= Seq1601::vacmod1 && t <= Seq1601::vacmod4);
            const noteroutes::Route r = noteroutes::routeOf(t);
            back = back && (old || (noteroutes::targetOf(r) == t && r.unit < std::max(1, noteroutes::units(r.place))));
        }
        for (int t = 0; t < 2 * noteroutes::hiveTracks + Seq1601::targetCount; ++t) {
            const int seq = t - 2 * noteroutes::hiveTracks;
            const bool old = seq == Seq1601::proOne2 || (seq >= Seq1601::vacmod1 && seq <= Seq1601::vacmod4);
            hive = hive && (old || noteroutes::hiveTargetOf(noteroutes::hiveRouteOf(t)) == t);
        }
        ck("every target is a jack's and comes back from it", back);
        ck("and a HIVE's, the samplers and drums too", hive);
        ck("no jack takes a voice it has not", noteroutes::targetOf({MidiHub::oddy, 3}) == Seq1601::off && noteroutes::targetOf({MidiHub::schaltwerkIn, 0}) == Seq1601::off);
        fxlines::effects()[2] = "RESONATOR";
        ck("a line is offered while an effect is on it", Seq1601::targetOffered(Seq1601::fx1 + 2) && !Seq1601::targetOffered(Seq1601::fx1 + 3) &&
                                                              Seq1601::targetName(Seq1601::fx1 + 2) == "FX 3 RESONATOR" && !Seq1601::targetOffered(Seq1601::vacmod1));
        fxlines::effects()[2].clear();
        {   // the synths that come and go: named, offered while they are there
            bool own = true;
            for (int k = 0; k < synths::kinds; ++k)
                for (int i = 0; i < synths::each; ++i) {
                    const int t = Seq1601::synthTarget(k, i);
                    const synths::Id id = Seq1601::synthOf(t), out = MidiHub::synthOf(MidiHub::synthOut(k, i));
                    own = own && id.kind == k && id.index == i && out.kind == k && out.index == i && noteroutes::routeOf(t).place == MidiHub::synthOut(k, i);
                }
            ck("each synth has a target and a destination of its own", own && Seq1601::synthTarget(synths::wasp, 0) == Seq1601::wasp && MidiHub::synthOut(synths::poly, 0) == MidiHub::polyOut);
            const int second = Seq1601::synthTarget(synths::wasp, 1);
            const bool before = Seq1601::targetOffered(second);
            synths::now().here[synths::wasp][1] = true;
            ck("one is offered while it is there", !before && Seq1601::targetOffered(second) && !Seq1601::targetOffered(Seq1601::wasp) && Seq1601::targetName(second) == "WASP 2");
            synths::now().polyName[2] = "JD-990";
            ck("the POLY page's go by the synth they are", Seq1601::targetName(Seq1601::synthTarget(synths::poly, 2)) == "JD-990 3" && Seq1601::targetName(Seq1601::poly) == "POLY");
            synths::now() = {};
        }
        ck("the Odyssey, the Evolvers and the 303s are all there",
           names.count("ODDY V1") && names.count("EVO A") && names.count("EVO D") && names.count("303-4"));
    }

    // --- two outputs on two engines, each gated by its own bus ----------------
    {
        Seq1601 seq;
        Sink sink;
        seq.setLength(2);
        seq.setDivision(2);                          // 6 ticks a stage
        seq.row(0).target = Seq1601::evoA;
        seq.row(1).target = Seq1601::tb2;
        seq.row(1).gateBus = 1;                      // bus 2: set on the second stage only
        seq.setGate(1, 8 + 1, true);                 // row B's stage 2 (the B gates are 8 - 15)
        seq.row(0).cv[0] = 0.0f;  seq.row(0).cv[1] = 0.5f;
        seq.row(1).cv[1] = 7.0f / 24.0f;

        seq.update(0, true, sink);
        ck("stage 1: output A strikes its note on the Evolver", sink.lastOn(Seq1601::evoA) == 36);
        ck("stage 1: output B is silent, its bus is not set", sink.held(Seq1601::tb2) == 0);
        for (int tick = 1; tick <= 6; ++tick) seq.update(tick, true, sink);
        ck("stage 2: A moves up an octave", sink.lastOn(Seq1601::evoA) == 48);
        ck("stage 2: B plays the 303 a fifth up", sink.lastOn(Seq1601::tb2) == 43);
        ck("each holds one note at a time", sink.held(Seq1601::evoA) == 1 && sink.held(Seq1601::tb2) == 1);

        seq.update(7, false, sink);
        ck("stopping lets every note go", sink.held(Seq1601::evoA) == 0 && sink.held(Seq1601::tb2) == 0);
    }

    // --- the MOD sources: the outputs' voltages and the gates ------------------
    {
        Seq1601 seq;
        Sink sink;
        seq.row(0).cv[0] = 0.25f;
        seq.row(1).cv[0] = 0.75f;
        seq.setGate(2, 0, true);
        seq.update(0, true, sink);
        ck("output A reads the stage it is on", seq.output(0) == 0.25f);
        ck("output B reads its own row", seq.output(1) == 0.75f);
        ck("the gates read the stage's switches", seq.gateOpen(0) && !seq.gateOpen(1) && seq.gateOpen(2));
        seq.update(1, false, sink);
        ck("stopped, the gates close", !seq.gateOpen(0) && !seq.gateOpen(2));
        ck("stopped, the outputs hold their voltage", seq.output(0) == 0.25f);
        ck("an output with no engine plays nothing", sink.events.empty());
    }

    // --- 16/1: one run of sixteen, A then B ------------------------------------
    {
        Seq1601 seq;
        Sink sink;
        seq.setMode(Seq1601::Mode::single);
        seq.setLength(16);
        seq.setDivision(2);
        seq.row(0).target = Seq1601::oddy1;
        seq.row(1).cv[0] = 1.0f;                     // slider 9
        for (int tick = 0; tick <= 6 * 8; ++tick) seq.update(tick, true, sink);
        ck("the ninth stage is row B's first slider", seq.stagePlaying(1, 0) && sink.lastOn(Seq1601::oddy1) == 60);
    }

    // --- START / STOP under a running transport --------------------------------
    {
        Seq1601 seq;
        Sink sink;
        seq.row(0).target = Seq1601::oddy2;
        seq.update(0, true, sink);
        seq.setEnabled(false);
        seq.update(1, true, sink);
        ck("STOP lets go and halts, the transport running on", sink.held(Seq1601::oddy2) == 0 && seq.currentStage() < 0);
    }

    // --- from the audio clock: steps queued ahead, each with its frame -----------
    {
        struct Timed : Sink {
            std::vector<std::uint64_t> frames;
            void noteOnAt(int target, int note, int velocity, std::uint64_t frame) override
            {
                frames.push_back(frame);
                noteOn(target, note, velocity);
            }
        };
        Seq1601 seq;
        Timed sink;
        seq.setLength(2);
        seq.row(0).target = Seq1601::evoA;
        seq.row(0).cv[0] = 0.0f;  seq.row(0).cv[1] = 0.5f;
        seq.run(true, sink);
        seq.stepAt(1000, sink);   // queued ahead of the audio: heard at 1000 and 7000
        seq.stepAt(7000, sink);
        ck("each step's note carries the frame it is heard at", sink.frames.size() == 2 && sink.frames[0] == 1000 && sink.frames[1] == 7000);
        ck("the notes follow the stages as before", sink.lastOn(Seq1601::evoA) == 48);
        seq.showUpTo(999);
        ck("before its frame is heard, the screen does not show the step", seq.currentStage() < 0);
        seq.showUpTo(1000);
        ck("at its frame, the first stage shows", seq.currentStage() == 0 && seq.output(0) == 0.0f);
        seq.showUpTo(7000);
        ck("and the next at its own", seq.currentStage() == 1 && seq.output(0) == 0.5f);
        seq.run(false, sink);
        ck("stopped: notes let go, nothing shown", sink.held(Seq1601::evoA) == 0 && seq.currentStage() < 0);
        seq.stepAt(13000, sink);
        ck("a step while stopped plays nothing", sink.frames.size() == 2);
    }

    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
