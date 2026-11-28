// The synth records in a session file: a roll and its patches must come back
// exactly as they went in, and an old file without them must still load.
#include "ModSources.hpp"
#include "OscSender.hpp"
#include "Parameters.hpp"
#include "SamplePacks.hpp"
#include "Sequencer.hpp"
#include "Session.hpp"
#include "Seq1601.hpp"
#include "SynthPatches.hpp"
#include "SynthPlayer.hpp"
#include "VideoControl.hpp"

#include <algorithm>
#include <cstdio>
#include <string>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-58s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

int main()
{
    Sequencer sequencer;
    Parameters params;
    SamplePacks packs;
    ModSources sources;
    OscSender osc;
    VideoControl video(params, sources, osc);
    video.registerParameters();   // the app does this before any session is applied
    SynthPlayer synth;
    SynthPatches patches;
    Seq1601 seq;
    Session session(sequencer, params, packs, video, synth, patches, seq);

    // --- set something up ---------------------------------------------------
    synth.pattern(0).setLength(32);
    synth.pattern(0).setDivision(4);
    synth.pattern(0).add(0, 60, 4, 100);
    synth.pattern(0).add(8, 67, 2, 80);
    synth.pattern(1).add(8, 48, 1, 127);   // the board has two voices: the other one, clear of the line below
    synth.pattern(1).addGlide(2, {60.0f, 60.5f, 62.25f}, 90, true);
    synth.setMuted(1, true);
    patches.set(0, odyssey::Param::cutoff, 12345);
    patches.set(1, odyssey::Param::reso, 54321);
    patches.set(0, odyssey::Param::master, 1000);      // a global: shared by every voice
    patches.set(1, odyssey::modDepthParam(SynthPatches::slotVco1Fm), 40000);
    patches.set(1, odyssey::modSrcParam(SynthPatches::slotVco1Fm), 9000);

    seq.setLength(5);
    seq.setDivision(4);
    seq.setEnabled(false);
    seq.row(0).target = Seq1601::tb4;   // the last of the engines, so a clamp would show
    seq.row(0).gateBus = 2;
    seq.row(1).target = Seq1601::evoB;
    seq.row(0).cv[3] = 0.75f;
    seq.setGate(1, 2, true);
    seq.setGate(0, 0, false);
    seq.setGate(2, 11, true);        // a gate on row B, which is the upper eight
    seq.setMode(Seq1601::Mode::single);
    seq.setOrder(Seq1601::Order::random);
    seq.setBus3(Seq1601::Bus3::reset);

    const std::string saved = session.capture();
    ck("the file carries the rolls", saved.find("roll 0 32 4 0") != std::string::npos);
    ck("the file carries the notes", saved.find("note 0 0 60 4 100") != std::string::npos);
    ck("the file carries a muted voice", saved.find("roll 1 ") != std::string::npos &&
                                         saved.find("roll 1 16 2 1") != std::string::npos);
    // the board's patches are the CTRLR page's ODDY instances' parameters now: not written here
    ck("the file carries no odyssey patch lines", saved.find("patch ") == std::string::npos);

    // --- load it back into a fresh state ------------------------------------
    Sequencer sequencer2;
    Parameters params2;
    SamplePacks packs2;
    ModSources sources2;
    OscSender osc2;
    VideoControl video2(params2, sources2, osc2);
    video2.registerParameters();
    SynthPlayer synth2;
    SynthPatches patches2;
    Seq1601 seq2;
    Session session2(sequencer2, params2, packs2, video2, synth2, patches2, seq2);
    // an old session's patch lines still read (the App brings them across to the ODDY instances)
    const auto id = [](odyssey::Param p) { return std::to_string(static_cast<unsigned>(p)); };
    const std::string old = saved + "patch 0 " + id(odyssey::Param::cutoff) + " 12345\n" + "patch 1 " + id(odyssey::Param::reso) + " 54321\n" +
                            "patch g " + id(odyssey::Param::master) + " 1000\n" +
                            "patch 1 " + id(odyssey::modDepthParam(SynthPatches::slotVco1Fm)) + " 40000\n" +
                            "patch 1 " + id(odyssey::modSrcParam(SynthPatches::slotVco1Fm)) + " 9000\n";
    session2.apply(old);
    ck("an old session's patch lines are counted, for the App to bring across", session2.legacyPatchLines() == 5);

    ck("the roll length came back", synth2.pattern(0).length() == 32);
    ck("the division came back", synth2.pattern(0).division() == 4);
    ck("the notes came back", synth2.pattern(0).notes().size() == 2);
    const auto& other = synth2.pattern(1).notes();
    const auto line = std::find_if(other.begin(), other.end(), [](const auto& n) { return n.glides(); });
    ck("a note on another voice came back", other.size() == 2 && std::any_of(other.begin(), other.end(), [](const auto& n) { return !n.glides(); }));
    ck("a drawn line came back as one moving note", line != other.end() && line->length == 3);
    ck("and its pitches between the semitones survived the trip",
       line != other.end() && line->pitchAt(3) == 60.5f && line->pitchAt(4) == 62.25f);
    ck("the mute came back", synth2.muted(1) && !synth2.muted(0));
    ck("a per-voice patch value came back", patches2.raw(0, odyssey::Param::cutoff) == 12345);
    ck("and only on its own voice",
       patches2.raw(1, odyssey::Param::cutoff) != 12345);
    ck("another voice's value came back", patches2.raw(1, odyssey::Param::reso) == 54321);
    ck("a mod slot's depth came back",
       patches2.raw(1, odyssey::modDepthParam(SynthPatches::slotVco1Fm)) == 40000);
    ck("a mod slot's source came back",
       patches2.raw(1, odyssey::modSrcParam(SynthPatches::slotVco1Fm)) == 9000);
    ck("and only on its own voice",
       patches2.raw(0, odyssey::modDepthParam(SynthPatches::slotVco1Fm)) == 32768);
    ck("a slot's destination is left at what the panel fixes it to",
       patches2.raw(1, odyssey::modDstParam(SynthPatches::slotVco1Fm)) ==
           SynthPatches::modDefault(odyssey::modDstParam(SynthPatches::slotVco1Fm)));

    ck("a global came back for every voice",
       patches2.raw(0, odyssey::Param::master) == 1000 &&
       patches2.raw(2, odyssey::Param::master) == 1000);

    ck("the sequencer's settings came back",
       seq2.length() == 5 && seq2.division() == 4 && !seq2.enabled());
    ck("each output's engine and gate bus came back",
       seq2.row(0).target == Seq1601::tb4 && seq2.row(0).gateBus == 2 && seq2.row(1).target == Seq1601::evoB &&
           seq2.row(1).gateBus == 0);
    ck("a stage voltage came back", seq2.row(0).cv[3] == 0.75f);
    ck("the gates came back", seq2.gate(1, 2) && !seq2.gate(0, 0) && seq2.gate(0, 1));
    ck("a gate on the upper eight came back", seq2.gate(2, 11));
    ck("the layout, order and bus-3 mode came back",
       seq2.mode() == Seq1601::Mode::single && seq2.order() == Seq1601::Order::random &&
       seq2.bus3() == Seq1601::Bus3::reset);

    ck("saving it again gives the same file", session2.capture() == saved);

    // --- loading must not inherit the previous state ------------------------
    session2.apply("page 0\n");
    ck("a file with no synth records clears the rolls", synth2.pattern(0).notes().empty());
    ck("and puts the mod slots back to their defaults",
       patches2.raw(1, odyssey::modDepthParam(SynthPatches::slotVco1Fm)) == 32768);
    ck("and puts the patches back to their defaults",
       patches2.raw(0, odyssey::Param::cutoff) ==
           odyssey::paramFromValue(*odyssey::paramInfo(odyssey::Param::cutoff),
                                   odyssey::paramInfo(odyssey::Param::cutoff)->def));
    ck("and unmutes", !synth2.muted(1));
    ck("and puts the sequencer back to how it starts",
       seq2.enabled() && seq2.length() == 8 &&
       seq2.mode() == Seq1601::Mode::split && seq2.order() == Seq1601::Order::sequential &&
       seq2.bus3() == Seq1601::Bus3::off &&
       seq2.row(1).target == Seq1601::off && seq2.gate(0, 0));
    ck("a bulk change is noticed, so the board gets resent",
       patches2.generation() > 0);

    // --- an old session's six-way DIVs come back on the 17-step table, at the same timing ---
    {
        using odyssey::Param;
        const auto six = [](int i) { return std::to_string(odyssey::paramFromValue(*odyssey::paramInfo(Param::lfoDiv), static_cast<float>(i))); };
        const std::string old = "patch 1 " + std::to_string(static_cast<unsigned>(Param::lfoDiv)) + " " + six(1) + "\n" +   // ran an 8th
                                "patch 1 " + std::to_string(static_cast<unsigned>(Param::shDiv)) + " " + six(3) + "\n";      // 1/8
        session2.apply(old);
        const auto index = [&](Param id) {
            const odyssey::ParamInfo* info = odyssey::paramInfo(id);
            return odyssey::choiceOf(patches2.raw(1, id), static_cast<int>(info->max) + 1);
        };
        ck("an old LFO DIV is carried onto the new table (1 was an 8th)", index(Param::lfoDivision) == 11);
        ck("an old S&H DIV too (1/8)", index(Param::shDivision) == 11);
        ck("one it did not have stays at its default (RT RATE 1/1)", index(Param::retrigDivision) == 2);
        const std::string both = old + "patch 1 " + std::to_string(static_cast<unsigned>(Param::lfoDivision)) + " " +
                                 std::to_string(odyssey::paramFromValue(*odyssey::paramInfo(Param::lfoDivision), 3.0f)) + "\n";
        session2.apply(both);
        ck("a session with the new division keeps it, whatever its old DIV says", index(Param::lfoDivision) == 3);
    }

    // --- junk must not be taken seriously -----------------------------------
    session2.apply("note 99 0 60 1 100\npatch 9 19 100\npatch 0 60000 5\nroll 7 8 2 0\n");
    ck("records naming a voice that does not exist are ignored",
       synth2.pattern(0).notes().empty());
    ck("an unknown parameter id is ignored",
       patches2.raw(0, odyssey::Param::cutoff) ==
           odyssey::paramFromValue(*odyssey::paramInfo(odyssey::Param::cutoff),
                                   odyssey::paramInfo(odyssey::Param::cutoff)->def));

    // --- EMPTY: a clean start, with no tracks at all ---------------------------
    {
        Sequencer seqr;
        Parameters ps;
        VideoControl vid(ps, sources, osc);
        vid.registerParameters();
        Parameter& tempo = ps.add("transport.tempo", "Tempo", ParamKind::integer, 40, 300, 1, 120,
                                  ParamRole::tempo, 0);
        Parameter& level = ps.add("track0.level", "Level", ParamKind::real, -60, 6, 0.5f, 0,
                                  ParamRole::trackLevel, 0);
        SynthPlayer sy;
        SynthPatches pa;
        Seq1601 sq;
        Session s(seqr, ps, packs, vid, sy, pa, sq);
        tempo.set(97.0f);
        level.set(-12.0f);
        sy.pattern(0).add(0, 60, 4, 100);
        pa.set(0, odyssey::Param::cutoff, 12345);
        sq.row(0).target = Seq1601::oddy2;
        const unsigned before = pa.generation();

        s.applyEmpty();
        ck("EMPTY leaves no sampler tracks", seqr.lane(Sequencer::Kind::sampler).empty());
        ck("and no drum synth tracks", seqr.lane(Sequencer::Kind::drumSynth).empty());
        ck("a track's settings go back to their defaults", level.value() == 0.0f);
        ck("the tempo stays", tempo.intValue() == 97);
        ck("the synth roll is cleared", sy.pattern(0).notes().empty());
        ck("the synth patch is back to its defaults",
           pa.raw(0, odyssey::Param::cutoff) ==
               odyssey::paramFromValue(*odyssey::paramInfo(odyssey::Param::cutoff),
                                       odyssey::paramInfo(odyssey::Param::cutoff)->def));
        ck("and the board is told", pa.generation() != before);
        ck("the 1601 starts over", sq.row(0).target == Seq1601::off);
        std::string unused;
        ck("and the empty state counts as saved", !s.captureIfChanged(unused));
        const int added = seqr.addTrack(Sequencer::Kind::sampler);
        ck("a track can be added to it", added >= 0 && seqr.lane(Sequencer::Kind::sampler).size() == 1);
    }

    std::printf("\n%s\n", fails ? "FAILURES" : "all ok");
    return fails ? 1 : 0;
}
