// The synth records in a session file: a roll and its patches must come back
// exactly as they went in, and an old file without them must still load.
#include "MIXER/ChannelMixer.hpp"
#include "DRUMS/DrumTabs.hpp"
#include "NOTES/KeyArp.hpp"
#include "MOD/ModMatrix.hpp"
#include "MOD/ModSources.hpp"
#include "DRUMS/TrackParams.hpp"
#include "VJ/OscSender.hpp"
#include "CORE/Parameters.hpp"
#include "SAMPLER/SamplePacks.hpp"
#include "DRUMS/Sequencer.hpp"
#include "POLY/PolySeq.hpp"
#include "SESSION/Session.hpp"
#include "NOTES/SEQ1601/Seq1601.hpp"
#include "CTRLR/SynthPatches.hpp"
#include "ROLL/SynthPlayer.hpp"
#include "ACID/TB303/Tb303Bank.hpp"
#include "VJ/VideoControl.hpp"
#include "MOD/XyPad.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-58s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

/// The NOTES page's part of a session, with one 1601 in it.
struct One1601 final : SessionPart {
    explicit One1601(Seq1601& s) : seq(s) {}
    std::string capture() const override
    {
        std::string out;
        for (const std::string& l : seq.save()) out += "source 1601 1 " + l + "\n";
        return out;
    }
    void apply(const std::string& body) override
    {
        seq = Seq1601{};
        const std::string head = "source 1601 1 ";
        for (std::size_t at = 0; at < body.size();) {
            const std::size_t end = std::min(body.find('\n', at), body.size());
            if (body.compare(at, head.size(), head) == 0) seq.load(body.substr(at + head.size(), end - at - head.size()));
            at = end + 1;
        }
    }
    Seq1601& seq;
};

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
    Session session(sequencer, params, packs, video, synth, patches);
    One1601 part(seq);
    session.setNoteSources(&part);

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
    Session session2(sequencer2, params2, packs2, video2, synth2, patches2);
    One1601 part2(seq2);
    session2.setNoteSources(&part2);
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
    ck("a drawn line came back as one moving note", line != other.end() && line->length() == 3);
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
    {   // a note off the steps, with what it holds and the sound it starts
        const std::string keep = session2.capture();
        SynthPattern& p = synth2.pattern(0);
        p.setLength(16);
        SynthPattern::Note n;
        n.at = 100, n.span = 50, n.pitch = 61, n.velocity = 77;
        n.setEvent("midi:cc74", 0.25f), n.setEvent("transport.swing", 0.75f);
        n.sound.source = SynthPattern::Sound::pack, n.sound.rack = 3, n.sound.bank = "tr808", n.sound.name = "long kick", n.sound.mode = SynthPattern::Sound::toggle;
        n.sound.sync = false, n.sound.alone = true, n.sound.attack = 0.5f, n.sound.start = 0.25f, n.sound.tune = -5;
        const std::uint32_t id = p.place(n);
        n = *p.find(id);
        const std::string rich = session2.capture();
        p.clear();
        session2.apply(rich);
        const auto& back = synth2.pattern(0).notes();
        const auto it = std::find_if(back.begin(), back.end(), [](const auto& x) { return x.at == 100; });
        ck("a note between the steps comes back, its events and its sound", it != back.end() && it->span == 50 && it->pitch == 61 && it->velocity == 77 && it->events == n.events && it->sound == n.sound);
        ck("and the file is the same again", session2.capture() == rich);
        session2.setStanding([](const std::string&) { return std::optional<float>(); });
        ck("a parameter no note holds is written as it is", session2.capture() == rich);
        session2.apply(keep);
    }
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
        Session s(seqr, ps, packs, vid, sy, pa);
        One1601 part3(sq);
        s.setNoteSources(&part3);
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

    // --- the pool: 48 more sampler tracks after the MIDI tracks --------------------
    {
        using K = Sequencer::Kind;
        ck("track 48 is a sampler track, its slot after the first 16",
           Sequencer::kindOf(48) == K::sampler && Sequencer::slotOf(48) == Sequencer::capacity);
        ck("the last track is the last sampler slot",
           Sequencer::kindOf(Sequencer::poolSize - 1) == K::sampler && Sequencer::slotOf(Sequencer::poolSize - 1) == Sequencer::samplerCapacity - 1);
        bool round = true;
        for (int t = 0; t < Sequencer::poolSize; ++t)
            round = round && Sequencer::trackOf(Sequencer::kindOf(t), Sequencer::slotOf(t)) == t;
        ck("every track's kind and slot lead back to it", round);
        // the parameters as the App registers them: per track in order, as many as its kind has
        int next = 1;
        bool dense = true;
        for (int t = 0; t < Sequencer::poolSize; ++t) {
            const K kind = Sequencer::kindOf(t);
            const int count = kind == K::sampler ? int(trackparams::pSamplerCount) : kind == K::drumSynth ? int(trackparams::pDrumCount) : int(trackparams::pMidiCount);
            for (int w = 0; w < count; ++w)
                dense = dense && trackparams::trackParamIndex(t, w) == next++;
        }
        ck("each track's parameters follow the last's, with no gap or overlap", dense);
        Sequencer s;
        while (s.addTrack(K::sampler) >= 0) {}
        ck("64 sampler tracks can be in use at once", s.lane(K::sampler).size() == static_cast<std::size_t>(Sequencer::samplerCapacity) &&
                                                          s.lane(K::sampler).back() == Sequencer::poolSize - 1);
    }

    // --- the DRUMS screen's kit tabs, and an older file's mixer numbers -------------
    {
        Sequencer sq;
        Parameters ps;
        VideoControl vid(ps, sources, osc);
        vid.registerParameters();
        Parameter& route = ps.add("mod.route.1.slot", "Slot", ParamKind::integer, -1, 100000, 1, -1, ParamRole::none, 0);
        SynthPlayer sy;
        SynthPatches pa;
        Seq1601 s1;
        Session s(sq, ps, packs, vid, sy, pa);
        One1601 part4(s1);
        s.setNoteSources(&part4);
        DrumTabs tabs;
        s.setDrumTabs(&tabs);
        const int a = sq.addTrack(Sequencer::Kind::sampler);
        const int b = sq.addTrack(Sequencer::Kind::sampler);
        tabs.tabs.push_back({"TR-909", "tr909", {b, a}});
        tabs.tabs.push_back({"CUSTOM 1", "", {}});
        const std::string file = s.capture();
        ck("the file says which pool its numbers count in", file.find("pool 96\n") != std::string::npos);
        ck("a kit tab is a record", file.find("drumtab tr909 " + std::to_string(b) + "," + std::to_string(a) + " TR-909\n") != std::string::npos);
        ck("an empty custom tab too", file.find("drumtab - - CUSTOM 1\n") != std::string::npos);
        tabs.tabs.clear();
        tabs.current = 1;
        s.apply(file);
        ck("the tabs come back, their tracks in order",
           tabs.tabs.size() == 2 && tabs.tabs[0].tracks == std::vector<int>{b, a} && tabs.tabs[0].machine == "tr909" &&
               tabs.tabs[1].name == "CUSTOM 1" && tabs.tabs[1].tracks.empty());
        ck("and MAIN is shown", tabs.current == -1);
        sq.removeTrack(a);
        tabs.prune(sq);
        ck("a track out of use leaves its tab", tabs.tabs[0].tracks == std::vector<int>{b});

        // a file from the 48-track pool: its mixer track 50 (the first after the pool) is 98 now
        constexpr int ic = ChannelMixer::insertCount;
        s.apply("param mod.route.1.slot " + std::to_string(50 * ic + 1) + "\n");
        ck("an older file's effect slot moves with its track", route.intValue() == 98 * ic + 1);
        ck("and the older file's tabs are none", tabs.tabs.empty());
        s.apply("param mod.route.1.slot " + std::to_string(20 * ic + 1) + "\n");
        ck("a slot of a track in the old pool stays", route.intValue() == 20 * ic + 1);
        s.apply("pool 96\nparam mod.route.1.slot " + std::to_string(50 * ic + 1) + "\n");
        ck("a file of this pool is taken as it is", route.intValue() == 50 * ic + 1);

        // a file from before the PIF and the Laika (two tracks fewer, and no SLICER): what came after them moves up
        const int before = ChannelMixer::firstMachineTrack() - ChannelMixer::moreSynthTracks - ChannelMixer::polyTracks - ChannelMixer::gameTracks - ChannelMixer::groupTracks - ChannelMixer::pifTracks - ChannelMixer::slicerTracks;
        const std::string head = "pool 96\nmixer " + std::to_string(before) + "\nparam mod.route.1.slot ";
        s.apply(head + std::to_string(ChannelMixer::waspTrack() * ic + 1) + "\n");
        ck("before the PIF: the Wasp's slot stays", route.intValue() == ChannelMixer::waspTrack() * ic + 1);
        s.apply(head + std::to_string((ChannelMixer::waspTrack() + 1) * ic + 1) + "\n");
        ck("...the mixer's first channel's moves past them", route.intValue() == ChannelMixer::mxrTrack(0) * ic + 1);
        s.apply(head + std::to_string(before * ic + 2) + "\n");
        ck("...and the buses'", route.intValue() == ChannelMixer::trackCount * ic + 2);
        s.apply("pool 96\nmixer " + std::to_string(ChannelMixer::trackCount) + "\nparam mod.route.1.slot " + std::to_string(ChannelMixer::mxrTrack(0) * ic + 1) + "\n");
        ck("a file of now is taken as it is", route.intValue() == ChannelMixer::mxrTrack(0) * ic + 1);
        // a file from before the groups (the last tracks): the tracks stay, what counts past them moves up
        // (and the SLICER: the mixer's channels a track lower)
        const int preGroups = ChannelMixer::firstMachineTrack() - ChannelMixer::moreSynthTracks - ChannelMixer::polyTracks - ChannelMixer::gameTracks - ChannelMixer::groupTracks - ChannelMixer::slicerTracks;
        const std::string pre = "pool 96\nmixer " + std::to_string(preGroups) + "\nparam mod.route.1.slot ";
        s.apply(pre + std::to_string(ChannelMixer::laikaTrack() * ic + 3) + "\n");
        ck("before the groups: the Laika's slot stays", route.intValue() == ChannelMixer::laikaTrack() * ic + 3);
        s.apply(pre + std::to_string((ChannelMixer::mxrTrack(15) - 1) * ic + 3) + "\n");
        ck("...a mixer channel's moves past the SLICER", route.intValue() == ChannelMixer::mxrTrack(15) * ic + 3);
        s.apply(pre + std::to_string(preGroups * ic + 2) + "\n");
        ck("...the buses' move past the groups", route.intValue() == ChannelMixer::trackCount * ic + 2);
        // a file from after the groups, before the SLICER
        const int preSlicer = ChannelMixer::firstMachineTrack() - ChannelMixer::moreSynthTracks - ChannelMixer::polyTracks - ChannelMixer::gameTracks - ChannelMixer::slicerTracks;
        const std::string older = "pool 96\nmixer " + std::to_string(preSlicer) + "\nparam mod.route.1.slot ";
        s.apply(older + std::to_string(ChannelMixer::slicerTrack() * ic + 1) + "\n");   // the mixer's first channel, then
        ck("before the SLICER: the mixer's first channel moves past it", route.intValue() == ChannelMixer::mxrTrack(0) * ic + 1);
        s.apply(older + std::to_string((ChannelMixer::groupTrack(0) - 1) * ic + 1) + "\n");
        ck("...and a group's", route.intValue() == ChannelMixer::groupTrack(0) * ic + 1);
        s.apply(older + std::to_string(preSlicer * ic + 2) + "\n");
        ck("...and the buses'", route.intValue() == ChannelMixer::trackCount * ic + 2);
        // a file from before the GAME (the very last track): every track stays, the buses move up one
        const int preGame = ChannelMixer::firstMachineTrack() - ChannelMixer::moreSynthTracks - ChannelMixer::polyTracks - ChannelMixer::gameTracks;
        const std::string recent = "pool 96\nmixer " + std::to_string(preGame) + "\nparam mod.route.1.slot ";
        s.apply(recent + std::to_string(ChannelMixer::groupTrack(7) * ic + 4) + "\n");
        ck("before the GAME: the last group's slot stays", route.intValue() == ChannelMixer::groupTrack(7) * ic + 4);
        s.apply(recent + std::to_string(preGame * ic + 2) + "\n");
        ck("...the buses' move past it", route.intValue() == ChannelMixer::trackCount * ic + 2);
        s.apply(recent + std::to_string(ChannelMixer::stripSlot(ChannelMixer::busCount + 1 + 3, 1) - (ChannelMixer::gameTracks + ChannelMixer::polyTracks + ChannelMixer::trackCount - ChannelMixer::firstMachineTrack() + ChannelMixer::moreSynthTracks) * ic) + "\n");   // the strips began those tracks' inserts lower
        ck("...a track's strip moves past it", route.intValue() == ChannelMixer::stripSlot(ChannelMixer::busCount + 1 + 3, 1));
        // a file from before the POLY page (the last track now): the same, and a drone's values past every slot
        const int prePoly = ChannelMixer::firstMachineTrack() - ChannelMixer::moreSynthTracks - ChannelMixer::polyTracks;
        const std::string beforePoly = "pool 96\nmixer " + std::to_string(prePoly) + "\nparam mod.route.1.slot ";
        s.apply(beforePoly + std::to_string(ChannelMixer::gameTrack() * ic + 4) + "\n");
        ck("before the POLY page: the GAME's slot stays", route.intValue() == ChannelMixer::gameTrack() * ic + 4);
        s.apply(beforePoly + std::to_string(prePoly * ic + 2) + "\n");
        ck("...the buses' move past it", route.intValue() == ChannelMixer::trackCount * ic + 2);
        s.apply(beforePoly + std::to_string((prePoly + ChannelMixer::busCount + 2) * ic + (ChannelMixer::busCount + 1 + prePoly) * 2) + "\n");
        ck("...and a drone's", route.intValue() == ChannelMixer::slotCount);
        // a file from before there could be more than one of a synth: the POLY page's slot stays, what counts past the tracks moves
        const int preMore = ChannelMixer::firstMachineTrack() - ChannelMixer::moreSynthTracks;
        const std::string beforeMore = "pool 96\nmixer " + std::to_string(preMore) + "\nparam mod.route.1.slot ";
        s.apply(beforeMore + std::to_string(ChannelMixer::polyTrack() * ic + 4) + "\n");
        ck("before the further synths: the POLY strip's slot stays", route.intValue() == ChannelMixer::polyTrack() * ic + 4);
        s.apply(beforeMore + std::to_string(preMore * ic + 2) + "\n");
        ck("...the buses' move past them", route.intValue() == ChannelMixer::trackCount * ic + 2);
        // a file from before the drum machines' outputs, the very last tracks now
        const int preMachines = ChannelMixer::firstMachineTrack();
        const std::string beforeMachines = "pool 96\nmixer " + std::to_string(preMachines) + "\nparam mod.route.1.slot ";
        s.apply(beforeMachines + std::to_string((preMachines - 1) * ic + 4) + "\n");
        ck("before the drum machines: the last synth's slot stays", route.intValue() == (preMachines - 1) * ic + 4);
        s.apply(beforeMachines + std::to_string(preMachines * ic + 2) + "\n");
        ck("...the buses' move past their strips", route.intValue() == ChannelMixer::trackCount * ic + 2);
        // a file from before the 99€ page's outputs, the very last tracks now
        const int preRack = ChannelMixer::rackTrack(0);
        const std::string beforeRack = "pool 96\nmixer " + std::to_string(preRack) + "\nparam mod.route.1.slot ";
        s.apply(beforeRack + std::to_string((preRack - 1) * ic + 4) + "\n");
        ck("before the 99€ page: the last drum machine's slot stays", route.intValue() == (preRack - 1) * ic + 4);
        s.apply(beforeRack + std::to_string(preRack * ic + 2) + "\n");
        ck("...the buses' move past its strips", route.intValue() == ChannelMixer::trackCount * ic + 2);

        // a file from before MACHINA's, the very last now, after the 99€ page's: only the numbers past the tracks move
        const int preMachina = ChannelMixer::machineTrack(drm::machina, 0);
        const int preMachinaSlots = (preMachina + ChannelMixer::busCount + 2) * ic + (ChannelMixer::busCount + 1 + preMachina) * 2;
        const std::string beforeMachina = "pool 96\nmixer " + std::to_string(preMachina) + "\nparam mod.route.1.slot ";
        s.apply(beforeMachina + std::to_string((preMachina - 1) * ic + 4) + "\n");
        ck("before MACHINA: the 99€ page's last output's slot stays", route.intValue() == (preMachina - 1) * ic + 4);
        s.apply(beforeMachina + std::to_string(preMachinaSlots + 1 + synths::each + drm::ry30) + "\n");
        ck("...the RY30's cell is still the RY30's", route.intValue() == ChannelMixer::slotCount + 1 + synths::each + drm::ry30);
        s.apply(beforeMachina + std::to_string(preMachinaSlots + 1 + synths::each + drm::machina) + "\n");
        ck("...and the rack's, which was next, the rack's", route.intValue() == ChannelMixer::slotCount + 1 + synths::each + drm::machines);

        // a file from before the Acid Lamas': MACHINA's stay, what counts past the tracks moves
        const int preLama = ChannelMixer::synthTrack(synths::lama, 0);
        const int preLamaSlots = (preLama + ChannelMixer::busCount + 2) * ic + (ChannelMixer::busCount + 1 + preLama) * 2;
        const std::string beforeLama = "pool 96\nmixer " + std::to_string(preLama) + "\nparam mod.route.1.slot ";
        s.apply(beforeLama + std::to_string((preLama - 1) * ic + 4) + "\n");
        ck("before the Acid Lamas: MACHINA's last slot stays", route.intValue() == (preLama - 1) * ic + 4);
        s.apply(beforeLama + std::to_string(preLama * ic + 2) + "\n");
        ck("...the buses' move past them", route.intValue() == ChannelMixer::trackCount * ic + 2);
        s.apply(beforeLama + std::to_string(preLamaSlots + 1 + synths::each + drm::machina) + "\n");
        ck("...MACHINA's cell is still MACHINA's", route.intValue() == ChannelMixer::slotCount + 1 + synths::each + drm::machina);
        s.apply(beforeLama + std::to_string(preLamaSlots + 1 + synths::each + drm::machines) + "\n");
        ck("...and the rack's the rack's", route.intValue() == ChannelMixer::slotCount + 1 + synths::each + drm::machines);

        // a file from before the VCS3s': the same of the Lamas'
        const int preVcs3 = ChannelMixer::synthTrack(synths::vcs3, 0);
        const int preVcs3Slots = (preVcs3 + ChannelMixer::busCount + 2) * ic + (ChannelMixer::busCount + 1 + preVcs3) * 2;
        const std::string beforeVcs3 = "pool 96\nmixer " + std::to_string(preVcs3) + "\nparam mod.route.1.slot ";
        s.apply(beforeVcs3 + std::to_string((preVcs3 - 1) * ic + 4) + "\n");
        ck("before the VCS3s: the last Acid Lama's slot stays", route.intValue() == (preVcs3 - 1) * ic + 4);
        s.apply(beforeVcs3 + std::to_string(preVcs3 * ic + 2) + "\n");
        ck("...the buses' move past them", route.intValue() == ChannelMixer::trackCount * ic + 2);
        s.apply(beforeVcs3 + std::to_string(preVcs3Slots + 1 + synths::each + drm::machines) + "\n");
        ck("...and the 99€ rack's is still the rack's", route.intValue() == ChannelMixer::slotCount + 1 + synths::each + drm::machines);

        // a file from before the MANGLERs': the same of the VCS3s'
        const int preMangler = ChannelMixer::synthTrack(synths::mangler, 0);
        const int preManglerSlots = (preMangler + ChannelMixer::busCount + 2) * ic + (ChannelMixer::busCount + 1 + preMangler) * 2;
        const std::string beforeMangler = "pool 96\nmixer " + std::to_string(preMangler) + "\nparam mod.route.1.slot ";
        s.apply(beforeMangler + std::to_string((preMangler - 1) * ic + 4) + "\n");
        ck("before the MANGLERs: the last VCS3's slot stays", route.intValue() == (preMangler - 1) * ic + 4);
        s.apply(beforeMangler + std::to_string(preMangler * ic + 2) + "\n");
        ck("...the buses' move past them", route.intValue() == ChannelMixer::trackCount * ic + 2);
        s.apply(beforeMangler + std::to_string(preManglerSlots + 1 + synths::each + drm::machines) + "\n");
        ck("...and the 99€ rack's is still the rack's", route.intValue() == ChannelMixer::slotCount + 1 + synths::each + drm::machines);

        // a file from before the AVRs', the very last now: the same of the MANGLERs'
        const int preAvr = ChannelMixer::synthTrack(synths::avr, 0);
        const int preAvrSlots = (preAvr + ChannelMixer::busCount + 2) * ic + (ChannelMixer::busCount + 1 + preAvr) * 2;
        const std::string beforeAvr = "pool 96\nmixer " + std::to_string(preAvr) + "\nparam mod.route.1.slot ";
        s.apply(beforeAvr + std::to_string((preAvr - 1) * ic + 4) + "\n");
        ck("before the AVRs: the last MANGLER's slot stays", route.intValue() == (preAvr - 1) * ic + 4);
        s.apply(beforeAvr + std::to_string(preAvr * ic + 2) + "\n");
        ck("...the buses' move past them", route.intValue() == ChannelMixer::trackCount * ic + 2);
        s.apply(beforeAvr + std::to_string(preAvrSlots + 1 + synths::each + drm::machines) + "\n");
        ck("...and the 99€ rack's is still the rack's", route.intValue() == ChannelMixer::slotCount + 1 + synths::each + drm::machines);

        // the POLY page's sequencer
        PolySeq::of(1).put(3, 60, 20, 90), PolySeq::of(1).put(3, 67, 20, 91);
        PolySeq::of(1).length = 48;
        const PolySeq::Grid chord = PolySeq::of(1).notes();
        const std::string withSeq = s.capture();
        s.apply("pool 96\nmixer " + std::to_string(ChannelMixer::trackCount) + "\n");
        ck("a POLY sequencer: gone with a file without one", PolySeq::of(1).empty() && PolySeq::of(1).length == 16);
        s.apply(withSeq);
        ck("...back with its own", PolySeq::of(1).notes() == chord && PolySeq::of(1).length == 48);
        PolySeq::resetAll();

        // a drum machine: its tracks are its own, in a tab that says so, and it all comes back
        const int first = Sequencer::trackOf(Sequencer::Kind::machine, 0);
        std::vector<int> all;
        for (int i = 0; i < drm::list[drm::tr707].soundCount; ++i)
            if (sq.useTrack(first + i)) all.push_back(first + i);
        ck("each of its sounds has a track", static_cast<int>(all.size()) == drm::list[drm::tr707].soundCount && sq.lane(Sequencer::Kind::machine) == all);
        ck("... past the mixer's own", first >= Sequencer::poolSize && ChannelMixer::machineOf(first) < 0);
        tabs.tabs.clear();
        tabs.tabs.push_back({"TR-707", drm::tabMachine(drm::tr707), all});
        tabs.prune(sq);
        ck("its tab keeps them", tabs.tabs[0].tracks == all);
        sq.tracks()[static_cast<std::size_t>(all[3])].stepAt(5).on = true;
        sq.tracks()[static_cast<std::size_t>(all[3])].stepAt(5).level = 0.75f;
        const std::string withMachine = s.capture();
        ck("the file has its lane and its tab", withMachine.find("lanes machine 96 ") != std::string::npos && withMachine.find("drumtab cell:tr707 ") != std::string::npos);
        s.apply("pool 96\nmixer " + std::to_string(ChannelMixer::trackCount) + "\n");
        ck("a file without it has none", sq.lane(Sequencer::Kind::machine).empty() && tabs.tabs.empty());
        s.apply(withMachine);
        ck("the machine's tracks, tab and steps come back", sq.lane(Sequencer::Kind::machine) == all && tabs.tabs.size() == 1 && tabs.tabs[0].tracks == all &&
                                                                sq.tracks()[static_cast<std::size_t>(all[3])].stepAt(5).on && std::fabs(sq.tracks()[static_cast<std::size_t>(all[3])].stepAt(5).level - 0.75f) < 0.01f);
    }

    // --- SAVE AS PACK: sounds of two packs as a pack of the user's --------------------
    {
        namespace fs = std::filesystem;
        const fs::path root = fs::temp_directory_path() / "twonk_test_packs";
        fs::remove_all(root);
        const auto pack = [&](const std::string& id, const std::string& sfz, const std::string& sounds, std::initializer_list<const char*> wavs) {
            fs::create_directories(root / "packs" / id / "wav");
            std::ofstream(root / "packs" / id / (id + ".sfz")) << sfz;
            std::ofstream(root / "packs" / id / (id + ".sounds")) << sounds;
            for (const char* w : wavs)
                std::ofstream(root / "packs" / id / "wav" / w) << "RIFF" << w;
        };
        pack("alpha", "<control>\ndefault_path=wav/\n<global>\nloop_mode=one_shot\n"
                      "<group> key=36 group=1 volume=-3\n<region> sample=kick 1.wav hivel=63\n<region> sample=kick2.wav lovel=64\n"
                      "<group> lokey=38 hikey=38 off_by=1\n<region> sample=snare.wav\n",
             "36\tkick\t2\n38\tsnare\t1\n", {"kick 1.wav", "kick2.wav", "snare.wav"});
        pack("beta", "<control>\ndefault_path=wav/\n<global>\n<region> key=36 sample=bd.wav // a comment\n",
             "36\tkick\t1\n", {"bd.wav"});
        SamplePacks p;
        p.load((root / "packs").string(), (root / "mine").string());
        ck("two packs are found", p.machines().size() == 2 && !p.machines()[0].user);
        std::string error;
        const int made = p.saveUserPack((root / "mine").string(), "Mixed Up", {{1, 0}, {0, 0}, {0, 1}}, error);
        ck("the pack is saved and listed after the others", made == 2 && error.empty() && p.machines()[2].user);
        const Machine& m = p.machines()[2];
        ck("its sounds: the first keeps its note, the clash moves to the lowest free one",
           m.sounds.size() == 3 && m.sounds[0].note == 36 && m.sounds[1].note == 37 && m.sounds[2].note == 38);
        ck("a name used twice gets its pack's", m.sounds[0].name == "kick" && m.sounds[1].name == "kick-alpha");
        std::ifstream in(m.sfzPath);
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        ck("a sample path with a space survives", text.find("sample=alpha/kick 1.wav key=37") != std::string::npos);
        ck("its group's opcodes are folded in, the choke group kept apart from other packs'",
           text.find("group=10001") != std::string::npos && text.find("volume=-3") != std::string::npos &&
               text.find("off_by=10001") != std::string::npos);
        ck("the samples are copied beside it", fs::exists(fs::path(m.sfzPath).parent_path() / "wav" / "beta" / "bd.wav") &&
                                                   fs::exists(fs::path(m.sfzPath).parent_path() / "wav" / "alpha" / "kick 1.wav"));
        ck("its id is the title's, its name the title in capitals", m.name == "my-mixed-up" && m.displayName == "MIXED UP");
        SamplePacks again;
        again.load((root / "packs").string(), (root / "mine").string());
        ck("it is found again on the next start, after the deployed packs",
           again.machines().size() == 3 && again.machines()[2].name == "my-mixed-up" && again.machines()[2].user);
        const int second = p.saveUserPack((root / "mine").string(), "Mixed Up", {{0, 1}}, error);
        ck("the same title again makes another pack", second == 3 && p.machines()[3].name == "my-mixed-up-2");
        fs::remove(root / "packs" / "alpha" / "wav" / "snare.wav");
        ck("a sample that cannot be copied fails the save", p.saveUserPack((root / "mine").string(), "broken", {{0, 1}}, error) < 0 &&
                                                               !error.empty());
        ck("and leaves nothing behind", !fs::exists(root / "mine" / "my-broken"));
        fs::remove_all(root);
    }

    // the keyboards' arpeggiators
    {
        // copied out: a load resets every KeyArp there is
        const auto values = [](const KeyArp& a) { return std::make_tuple(a.on, a.hold, a.sync, a.division, a.mode, a.scale, a.octaves, a.hz); };
        KeyArp& wasp = KeyArp::of(Seq1601::wasp);
        ck("an arp at its defaults is not in the file", session.capture().find("\narp ") == std::string::npos);
        std::string body;
        session.mark();
        wasp.on = true;
        ck("a change of one is a change of the session", session.captureIfChanged(body) && !session.captureIfChanged(body));
        bool each = true;
        for (int i = 0; i < KeyArp::scaleCount(); ++i) {   // every scale, step and mode by its name
            wasp.on = i % 2; wasp.hold = i % 3 == 0; wasp.sync = i % 5 == 0;
            wasp.scale = i; wasp.division = i % KeyArp::divisionCount;
            wasp.mode = i % KeyArp::modeCount; wasp.octaves = 1 + i % 4;
            wasp.setHz(0.1f + 0.7f * static_cast<float>(i));
            const auto want = values(wasp);
            body = session.capture();
            wasp.scale = 3; wasp.on = !wasp.on; wasp.hz = 9.0f; wasp.mode = 0; wasp.division = 1; wasp.octaves = 1; wasp.hold = !wasp.hold;
            session.apply(body);
            each = each && values(wasp) == want && session.capture() == body;
        }
        ck("every step, mode and scale comes back, FREE's tenths too", each);

        // a CTRLR instance's, there or added after the session was opened
        wasp.on = false;
        {
            KeyArp evolver;
            evolver.setKey("evolver_2");
            evolver.hold = true; evolver.octaves = 3; evolver.setHz(0.1f); evolver.sync = false;
            body = session.capture();
            evolver.hold = false; evolver.octaves = 1;
            session.apply(body);
            ck("a CTRLR instance's comes back by its name", evolver.hold && evolver.octaves == 3 && evolver.hz == 0.1f && !evolver.sync);
        }
        session.apply(body);
        ck("one whose instance is not there stays in the file", session.capture().find("arp evolver_2 on=0 latch=1") != std::string::npos);
        KeyArp late;
        late.setKey("evolver_2");
        ck("and is taken when it is added", late.hold && late.octaves == 3);

        // notes latched before do not play on into the session opened
        wasp.hold = true;
        wasp.input({});
        wasp.input(std::bitset<128>(1) << 60);
        const bool held = wasp.lit().test(60);
        body = session.capture();
        session.apply(body);
        ck("a session opened lets go of the notes latched", held && wasp.hold && wasp.lit().none());
        session.apply("arp\narp 44\narp 9999 on=1\narp 46 step=9/9 mode=NONE hz=x oct=99 scale=NO/SUCH ONE\n");
        ck("a file without them, or a broken record, gives the defaults", !wasp.hold && !late.hold && KeyArp::of(46).octaves == 4 &&
           KeyArp::of(46).division == KeyArp().division && KeyArp::of(46).hz == 8.0f && KeyArp::of(46).scale == 0);
        session.applyEmpty();
        ck("a clean start does too", session.capture().find("\narp ") == std::string::npos);
    }

    {   // the MC-202 comes and goes; a session from when it was always there keeps the one it used
        Mc202 mc;
        session.setMc202(&mc);
        const std::string factory = mc.capture();
        Parameter& here = params.add("mc202.1.here", "Here", ParamKind::boolean, 0, 1, 1, 0, ParamRole::none, 0);
        Parameter& on = params.add("mc202.1.on", "Power", ParamKind::boolean, 0, 1, 1, 0, ParamRole::none, 0);
        session.applyEmpty();
        ck("an empty session has no MC-202", !here.boolValue() && session.capture().find("\nmc202 ") == std::string::npos);
        session.apply(factory);
        ck("an old session that left it alone has none", !here.boolValue());
        session.apply(factory + "param mc202.1.on 1\n");
        ck("one that had it on keeps it", here.boolValue());
        on.set(0.0f), here.set(0.0f);
        session.apply("mc202 0 40.24.12.0\nmc202 1\n");
        ck("and one with a line of its own, switched off", here.boolValue() && mc.channel(0).count == 1);
        const std::string kept = session.capture();
        session.applyEmpty();
        ck("a new session after it starts from the first line again", !here.boolValue() && mc.capture() == factory);
        session.apply(kept);
        ck("its session brings it back", here.boolValue() && mc.channel(0).count == 1 && mc.channel(0).notes[0].pitch == 40);
        synths::refresh(params);
        ck("it is offered to the sequencers", synths::now().mc202 && Seq1601::targetOffered(Seq1601::mc202));
        synths::removeMc202(params);
        ck("removed, it is not", !synths::now().mc202 && !here.boolValue() && !Seq1601::targetOffered(Seq1601::mc202));
        synths::addMc202(params);
        ck("added, it is there and on", synths::now().mc202 && here.boolValue() && on.boolValue());
        synths::removeMc202(params);
        session.setMc202(nullptr);
    }

    {   // the X/Y pad: a ball left flying is no change to save, nor what it drives; a setting is
        XyPad::registerParams(params);
        params.add("test.driven", "Driven", ParamKind::real, 0, 1, 0.01f, 0.0f, ParamRole::none, 0);
        params.add("test.other", "Other", ParamKind::real, 0, 1, 0.01f, 0.0f, ParamRole::none, 0);
        XyPad pad(params);
        ModMatrix mods;
        session.setXyPad(&pad);
        session.setModMatrix(&mods);
        mods.applyRecord("param:xypad.x 1.0 param:test.driven");
        params.find("xypad.mode")->set(XyPad::bounce);
        params.find("xypad.friction")->set(0.0f);
        params.find("xypad.bounce")->set(1.0f);
        double t = 10.0;
        const auto fly = [&](int frames) {
            for (int i = 0; i < frames; ++i) {
                pad.update(t += 0.01, 0, false, 120.0);
                ModMatrix::ControlOutputs out;
                mods.evaluate(params, {}, out);
            }
        };
        for (int k = 0; k < 4; ++k) {
            pad.finger(0, true, 0.2f + 0.05f * static_cast<float>(k), 0.5f + 0.02f * static_cast<float>(k));
            fly(3);
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
        }
        pad.finger(0, false);
        fly(5);
        session.mark();
        const float x = params.find("xypad.x")->value(), driven = params.find("test.driven")->value();
        fly(37);
        std::string body;
        ck("a ball flying moves its point and what it drives", pad.moving() && params.find("xypad.x")->value() != x && params.find("test.driven")->value() != driven);
        ck("... and is no change to save", !session.captureIfChanged(body));
        params.find("test.other")->set(0.7f);
        ck("another setting is, and the file has what is driven too", session.captureIfChanged(body) && body.find("param test.other 0.7") != std::string::npos &&
                                                                          body.find("param test.driven ") != std::string::npos);
        ck("... but not where the point is", body.find("param xypad.x ") == std::string::npos && body.find("param xypad.mode 2") != std::string::npos);
        params.find("xypad.mode")->set(XyPad::hold);
        fly(2);
        ck("the ball stopped: what it left is saved, once", !pad.moving() && session.captureIfChanged(body) && !session.captureIfChanged(body));
        params.find("test.driven")->set(0.33f);
        ck("... and set by hand it is a change again", session.captureIfChanged(body));
        session.setXyPad(nullptr);
        session.setModMatrix(nullptr);
    }

    // the parameter locks: lanes, their steps, and none left of what was there before
    {
        Sequencer sq;
        Parameters p;
        VideoControl vid(p, sources, osc);
        vid.registerParameters();
        SynthPlayer sy;
        SynthPatches pa;
        Session session(sq, p, packs, vid, sy, pa);
        std::vector<plock::Lane>& locks = sq.tracks()[0].locks();
        locks.resize(2);
        locks[0].param = "track.0.sample.cutoff";
        locks[0].turn(3, true);
        locks[0].setValue(3, 0.25f);
        locks[0].step[3].ratchet = 4;
        locks[0].turn(63, true);
        locks[0].turn(63, false);   // off, its value kept
        locks[1].param = "machina.ma.t1.s3";
        const std::string text = session.capture();
        locks.clear();
        sq.tracks()[1].locks().resize(3);
        session.apply(text);
        ck("the lanes come back", locks.size() == 2 && locks[0].param == "track.0.sample.cutoff" && locks[1].param == "machina.ma.t1.s3" && sq.tracks()[1].locks().empty());
        ck("...with their steps", locks.size() == 2 && locks[0].step[3].on && std::fabs(locks[0].step[3].value - 0.25f) < 0.001f && locks[0].step[3].ratchet == 4 &&
                                      !locks[0].step[63].on && std::fabs(locks[0].step[63].value - 0.25f) < 0.001f && std::fabs(locks[0].last - 0.25f) < 0.001f && !locks[0].step[0].on);
        ck("...and are written the same again", session.capture() == text);
        sq.tracks()[0].locks()[0].param = "x";
        sq.addTrack(Sequencer::Kind::sampler);
        sq.removeTrack(0);
        ck("a track removed takes its lanes along", sq.tracks()[0].locks().empty());
    }

    // the 303s' RANDOM page: APPLY is a switch, and writes only for changes made while it is on
    {
        Tb303Bank::Live apply;
        Tb303Bank::Random settings;
        int frame = 10;
        ck("off, a change writes nothing", !apply.due(settings, frame++, 0) && (settings.seed = 5, !apply.due(settings, frame++, 0)));
        apply.toggle();
        ck("switched on, it writes once", apply.on() && apply.due(settings, frame++, 0) && !apply.due(settings, frame++, 0));
        settings.seed = 6;
        ck("a change writes at once, and once", apply.due(settings, frame++, 0) && !apply.due(settings, frame++, 0));
        settings.seed = 7;
        ck("a change made while the page was away does not", !apply.due(settings, frame += 50, 0) && !apply.due(settings, ++frame, 0));
        settings.seed = 8;
        ck("a session loading does not", !apply.due(settings, ++frame, 1) && !apply.due(settings, ++frame, 1));
        settings.seed = 9;
        ck("the next change does", apply.due(settings, ++frame, 1));
        apply.toggle();
        settings.seed = 10;
        ck("switched off, no more", !apply.on() && !apply.due(settings, ++frame, 1));
        Tb303Bank bank;
        const unsigned int before = bank.clears();
        bank.clear();
        ck("a load is seen by the bank's count", bank.clears() != before);
    }

    std::printf("\n%s\n", fails ? "FAILURES" : "all ok");
    return fails ? 1 : 0;
}
