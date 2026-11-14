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
    synth.pattern(2).add(1, 48, 1, 127);
    synth.pattern(1).addGlide(2, {60.0f, 60.5f, 62.25f}, 90, true);
    synth.setMuted(1, true);
    patches.set(0, odyssey::Param::cutoff, 12345);
    patches.set(1, odyssey::Param::reso, 54321);
    patches.set(0, odyssey::Param::master, 1000);      // a global: shared by every voice
    patches.set(1, odyssey::modDepthParam(SynthPatches::slotVco1Fm), 40000);
    patches.set(1, odyssey::modSrcParam(SynthPatches::slotVco1Fm), 9000);

    seq.setLength(5);
    seq.setDivision(4);
    seq.setPlaysNotes(true);
    seq.setNoteGateBus(2);
    seq.setVoice(2);
    seq.row(0).dest = Seq1601::Dest::vco2Pitch;   // the last of the destinations, so a clamp would show
    seq.row(1).dest = Seq1601::Dest::param;
    seq.row(1).param = 19;
    seq.row(1).amount = 0.25f;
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
    ck("the file carries an edited patch value", saved.find("patch 0 19 12345") != std::string::npos);
    ck("a global is written once, not per voice", saved.find("patch g ") != std::string::npos);

    // defaults are left out, so the file stays small and a new parameter takes its default
    ck("untouched parameters are not written",
       saved.find("patch 2 ") == std::string::npos);
    ck("an edited mod slot is written", saved.find("patch 1 ") != std::string::npos);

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
    session2.apply(saved);

    ck("the roll length came back", synth2.pattern(0).length() == 32);
    ck("the division came back", synth2.pattern(0).division() == 4);
    ck("the notes came back", synth2.pattern(0).notes().size() == 2);
    ck("a note on another voice came back", synth2.pattern(2).notes().size() == 1);
    ck("a drawn line came back as one moving note",
       synth2.pattern(1).notes().size() == 1 && synth2.pattern(1).notes()[0].glides() &&
       synth2.pattern(1).notes()[0].length == 3);
    ck("and its pitches between the semitones survived the trip",
       synth2.pattern(1).notes()[0].pitchAt(3) == 60.5f &&
       synth2.pattern(1).notes()[0].pitchAt(4) == 62.25f);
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
       seq2.length() == 5 && seq2.division() == 4 && seq2.playsNotes() &&
       seq2.noteGateBus() == 2 && seq2.voice() == 2);
    ck("a row's destination and depth came back",
       seq2.row(1).dest == Seq1601::Dest::param && seq2.row(1).param == 19 &&
       seq2.row(1).amount == 0.25f);
    ck("an oscillator destination came back", seq2.row(0).dest == Seq1601::Dest::vco2Pitch);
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
       !seq2.playsNotes() && seq2.length() == 8 &&
       seq2.mode() == Seq1601::Mode::split && seq2.order() == Seq1601::Order::sequential &&
       seq2.bus3() == Seq1601::Bus3::off &&
       seq2.row(1).dest == Seq1601::Dest::off && seq2.gate(0, 0));
    ck("a bulk change is noticed, so the board gets resent",
       patches2.generation() > 0);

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
        sq.row(0).dest = Seq1601::Dest::vco1Pitch;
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
        ck("the 1601 starts over", sq.row(0).dest == Seq1601::Dest::off);
        std::string unused;
        ck("and the empty state counts as saved", !s.captureIfChanged(unused));
        const int added = seqr.addTrack(Sequencer::Kind::sampler);
        ck("a track can be added to it", added >= 0 && seqr.lane(Sequencer::Kind::sampler).size() == 1);
    }

    std::printf("\n%s\n", fails ? "FAILURES" : "all ok");
    return fails ? 1 : 0;
}
