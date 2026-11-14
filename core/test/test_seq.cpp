// The 1601: what it plays, what it modulates, and what happens when it takes the
// notes off the piano roll.
#include "Seq1601.hpp"
#include "SynthPatches.hpp"
#include "SynthPlayer.hpp"

#include "link_stub.hpp"

#include <cmath>
#include <cstdio>
#include <set>
#include <string>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-58s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

static int notesOn()
{
    int n = 0;
    for (const StubEvent& e : stubEvents) if (e.on) ++n;
    return n;
}
static int lastNoteOn()
{
    for (auto it = stubEvents.rbegin(); it != stubEvents.rend(); ++it)
        if (it->on) return it->note;
    return -1;
}

/// The last value sent for @p id, in its own units, or a sentinel if none was.
static float lastSent(odyssey::Param id)
{
    for (auto it = stubParams.rbegin(); it != stubParams.rend(); ++it)
        if (it->param == id) return odyssey::paramToValue(*odyssey::paramInfo(id), it->raw);
    return -999.0f;
}

/// Where an oscillator ends up, in semitones from the played note: what the board computes.
static float oscillatorAt(bool second)
{
    const float tune = lastSent(second ? odyssey::Param::vco2Tune : odyssey::Param::vco1Tune);
    const float oct = lastSent(second ? odyssey::Param::vco2Oct : odyssey::Param::vco1Oct);
    return tune + 12.0f * std::round(oct);
}

int main()
{
    // --- the destination list names every entry, and names it once ----------
    {
        std::set<std::string> names;
        bool allNamed = true;
        for (int i = 0; i < Seq1601::destinationCount(); ++i) {
            const std::string name = Seq1601::destinationName(i);
            allNamed = allNamed && !name.empty();
            names.insert(name);
        }
        ck("every destination has a name", allNamed);
        ck("no two destinations share one (TUNE is VCO1 TUNE or VCO2 TUNE)",
           static_cast<int>(names.size()) == Seq1601::destinationCount());
        ck("the oscillators can be picked one by one",
           names.count("VCO1 PITCH") == 1 && names.count("VCO2 PITCH") == 1 &&
           names.count("VCO1 TUNE") == 1 && names.count("VCO2 TUNE") == 1);
        bool roundTrip = true;
        for (int i = 0; i < Seq1601::destinationCount(); ++i) {
            Seq1601::Row row;
            Seq1601::setDestination(row, i);
            roundTrip = roundTrip && Seq1601::destinationOf(row) == i;
        }
        ck("every list entry patches the row it names", roundTrip);
    }

    // --- 8/2 with a row on each oscillator: two lines at once ---------------
    {
        Seq1601 seq;
        SynthPatches patches;
        OdysseyLink link;
        seq.setMode(Seq1601::Mode::split);
        seq.setPlaysNotes(true);
        seq.setLength(2);
        seq.setDivision(2);                       // 6 ticks a stage
        seq.row(0).dest = Seq1601::Dest::vco1Pitch;
        seq.row(1).dest = Seq1601::Dest::vco2Pitch;
        seq.row(0).cv[0] = 0.0f;  seq.row(1).cv[0] = 0.5f;     // a fifth-ish apart: 0 and +12
        seq.row(0).cv[1] = 0.5f;  seq.row(1).cv[1] = 0.25f;    // and crossed: +12 under +6
        patches.set(0, odyssey::Param::vco2Tune, odyssey::paramFromValue(*odyssey::paramInfo(odyssey::Param::vco2Tune), 0.0f));

        stubEvents.clear();
        stubParams.clear();
        seq.update(0, true, link, patches);
        ck("stage 1: VCO1 plays its row", std::fabs(oscillatorAt(false) - 0.0f) < 0.01f);
        ck("stage 1: VCO2 plays its own row", std::fabs(oscillatorAt(true) - 12.0f) < 0.01f);
        ck("one note carries both", notesOn() == 1);
        for (int tick = 1; tick <= 6; ++tick) seq.update(tick, true, link, patches);
        ck("stage 2: VCO1 moved up", std::fabs(oscillatorAt(false) - 12.0f) < 0.01f);
        ck("stage 2: VCO2 below it, still its own line", std::fabs(oscillatorAt(true) - 6.0f) < 0.01f);

        seq.update(7, false, link, patches);
        ck("stopping puts both oscillators back to the patch",
           std::fabs(lastSent(odyssey::Param::vco1Tune)) < 0.01f &&
           std::fabs(lastSent(odyssey::Param::vco2Tune)) < 0.01f &&
           std::fabs(lastSent(odyssey::Param::vco2Oct)) < 0.01f);
    }

    // --- an oscillator row keeps the patch's own tuning ----------------------
    {
        Seq1601 seq;
        SynthPatches patches;
        OdysseyLink link;
        const auto& tune = *odyssey::paramInfo(odyssey::Param::vco2Tune);
        const auto& oct = *odyssey::paramInfo(odyssey::Param::vco2Oct);
        patches.set(0, odyssey::Param::vco2Tune, odyssey::paramFromValue(tune, 0.25f));
        patches.set(0, odyssey::Param::vco2Oct, odyssey::paramFromValue(oct, -1.0f));
        seq.row(1).dest = Seq1601::Dest::vco2Pitch;
        seq.row(1).cv[0] = 19.0f / 24.0f;         // +19 semitones
        stubParams.clear();
        seq.update(0, true, link, patches);
        ck("detune and octave stay under the row's semitones",
           std::fabs(oscillatorAt(true) - (0.25f - 12.0f + 19.0f)) < 0.02f);
    }

    // --- a plain pitch row still plays both oscillators ----------------------
    {
        Seq1601 seq;
        SynthPatches patches;
        OdysseyLink link;
        seq.setPlaysNotes(true);
        seq.row(0).dest = Seq1601::Dest::pitch;
        seq.row(1).dest = Seq1601::Dest::vco2Pitch;
        seq.row(0).cv[0] = 0.5f;                  // +12
        seq.row(1).cv[0] = 7.0f / 24.0f;          // VCO2 +7 over it
        stubEvents.clear();
        seq.update(0, true, link, patches);
        ck("the pitch row picks the note", !stubEvents.empty() && stubEvents.back().note == 36 + 12);
        ck("and the oscillator row rides on top of it", std::fabs(oscillatorAt(true) - (0.07f + 7.0f)) < 0.05f);
    }

    // --- a row set to pitch plays, gated by its bus -------------------------
    {
        Seq1601 seq;
        SynthPatches patches;
        OdysseyLink link;
        seq.setPlaysNotes(true);
        seq.row(0).dest = Seq1601::Dest::pitch;
        seq.setLength(4);
        seq.setDivision(2);                       // 1/16 = 6 ticks
        for (int s = 0; s < 4; ++s) seq.setGate(0, s, true);

        stubEvents.clear();
        for (int tick = 0; tick < 24; ++tick) seq.update(tick, true, link, patches);
        ck("a gated stage plays a note", notesOn() == 4);

        // a stage with its gate off is silent
        seq.setGate(0, 2, false);
        stubEvents.clear();
        for (int tick = 24; tick < 48; ++tick) seq.update(tick, true, link, patches);
        ck("a stage with no gate is silent", notesOn() == 3);

        // another bus does not gate unless it is the chosen one
        seq.setNoteGateBus(1);
        stubEvents.clear();
        for (int tick = 48; tick < 72; ++tick) seq.update(tick, true, link, patches);
        ck("only the chosen gate bus plays", notesOn() == 0);
    }

    // --- the voltage sets the pitch, and the keyboard transposes it ---------
    {
        Seq1601 seq;
        SynthPatches patches;
        OdysseyLink link;
        seq.setPlaysNotes(true);
        seq.row(0).dest = Seq1601::Dest::pitch;
        seq.setLength(1);
        seq.row(0).cv[0] = 0.0f;
        ck("the bottom of the slider is the base note", seq.noteFor(0, 0) == 36);
        seq.row(0).cv[0] = 1.0f;
        ck("the top is two octaves up", seq.noteFor(0, 0) == 60);
        seq.row(0).cv[0] = 0.5f;
        ck("half way is one octave up", seq.noteFor(0, 0) == 48);

        seq.setTranspose(7);
        ck("transposing shifts the whole sequence", seq.noteFor(0, 0) == 55);

        stubEvents.clear();
        for (int tick = 0; tick < 12; ++tick) seq.update(tick, true, link, patches);
        ck("and what it plays is transposed too", lastNoteOn() == 55);
    }

    // --- a row set to a parameter offsets it rather than replacing it -------
    {
        Seq1601 seq;
        SynthPatches patches;
        OdysseyLink link;
        seq.setLength(2);
        seq.row(1).dest = Seq1601::Dest::param;
        // find the cutoff's place in the table
        int cutoffIndex = -1;
        for (std::size_t i = 0; i < odyssey::paramInfoCount; ++i)
            if (odyssey::paramInfoTable[i].id == odyssey::Param::cutoff)
                cutoffIndex = static_cast<int>(i);
        seq.row(1).param = cutoffIndex;
        seq.row(1).amount = 1.0f;
        seq.row(1).cv[0] = 1.0f;
        seq.row(1).cv[1] = 0.0f;

        const std::uint16_t before = patches.raw(0, odyssey::Param::cutoff);
        stubEvents.clear();
        for (int tick = 0; tick < 12; ++tick) seq.update(tick, true, link, patches);
        ck("driving a parameter does not change the stored patch",
           patches.raw(0, odyssey::Param::cutoff) == before);
        ck("and it sends no notes", notesOn() == 0);
    }

    // --- taking the notes: the roll transposes instead of playing -----------
    {
        SynthPlayer player;
        OdysseyLink link;
        SynthPattern& p = player.pattern(0);
        p.setLength(4);
        p.add(0, 67, 1, 100);

        player.setDiverted(0, true);
        stubEvents.clear();
        for (int tick = 0; tick < 12; ++tick) player.update(tick, true, link);
        ck("a diverted voice sends no notes of its own", notesOn() == 0);
        ck("but reports what it would have played", player.divertedNote(0) == 67);

        player.setDiverted(0, false);
        stubEvents.clear();
        for (int tick = 24; tick < 36; ++tick) player.update(tick, true, link);
        ck("giving the notes back makes it play again", notesOn() > 0);
    }

    // --- stopping releases the note and puts the parameter back -------------
    {
        Seq1601 seq;
        SynthPatches patches;
        OdysseyLink link;
        seq.setPlaysNotes(true);
        seq.row(0).dest = Seq1601::Dest::pitch;
        seq.setLength(2);
        for (int tick = 0; tick < 12; ++tick) seq.update(tick, true, link, patches);
        stubEvents.clear();
        seq.update(0, false, link, patches);
        int offs = 0;
        for (const StubEvent& e : stubEvents) if (!e.on) ++offs;
        ck("stopping releases what it was holding", offs >= 1);
        ck("and the playhead clears", seq.currentStage() < 0);
    }

    // --- a stall must not lose stages ---------------------------------------
    {
        Seq1601 seq;
        SynthPatches patches;
        OdysseyLink link;
        seq.setPlaysNotes(true);
        seq.row(0).dest = Seq1601::Dest::pitch;
        seq.setLength(4);
        for (int s = 0; s < 4; ++s) seq.setGate(0, s, true);
        stubEvents.clear();
        seq.update(0, true, link, patches);
        seq.update(24, true, link, patches);     // a whole bar in one frame
        ck("every stage between two frames is played", notesOn() >= 4);
    }

    // --- 16/1 runs both rows as one sequence --------------------------------
    {
        Seq1601 seq;
        SynthPatches patches;
        OdysseyLink link;
        seq.setPlaysNotes(true);
        seq.row(0).dest = Seq1601::Dest::pitch;
        seq.setMode(Seq1601::Mode::single);
        ck("16/1 allows sixteen stages", seq.maxLength() == 16);
        seq.setLength(16);
        for (int s = 0; s < 16; ++s) seq.setGate(0, s, true);
        seq.row(0).cv.fill(0.0f);
        seq.row(1).cv.fill(1.0f);        // the upper eight are two octaves higher

        stubEvents.clear();
        for (int tick = 0; tick < 6 * 16; ++tick) seq.update(tick, true, link, patches);
        int low = 0, high = 0;
        for (const StubEvent& e : stubEvents)
            if (e.on) { if (e.note == 36) ++low; else if (e.note == 60) ++high; }
        ck("16/1 plays row A then row B", low == 8 && high == 8);

        seq.setMode(Seq1601::Mode::split);
        ck("going back to 8/2 brings the length down", seq.length() == 8);
    }

    // --- 8/2 gives each row its own gates ------------------------------------
    {
        Seq1601 seq;
        SynthPatches patches;
        OdysseyLink link;
        seq.setPlaysNotes(true);
        seq.row(1).dest = Seq1601::Dest::pitch;   // row B provides the note
        seq.setLength(4);
        for (int s = 0; s < 16; ++s) seq.setGate(0, s, false);
        for (int s = 8; s < 12; ++s) seq.setGate(0, s, true);   // only row B's gates
        stubEvents.clear();
        for (int tick = 0; tick < 24; ++tick) seq.update(tick, true, link, patches);
        ck("a row is gated by its own eight gates", notesOn() == 4);
    }

    // --- bus 3 as skip and as reset ------------------------------------------
    {
        Seq1601 seq;
        SynthPatches patches;
        OdysseyLink link;
        seq.setPlaysNotes(true);
        seq.row(0).dest = Seq1601::Dest::pitch;
        seq.setLength(4);
        for (int s = 0; s < 16; ++s) seq.setGate(0, s, true);
        seq.row(0).cv[0] = 0.0f; seq.row(0).cv[1] = 0.0f;
        seq.row(0).cv[2] = 1.0f;                  // the stage we will skip
        seq.row(0).cv[3] = 0.0f;
        seq.setGate(2, 2, true);                  // mark stage 3 on bus 3

        seq.setBus3(Seq1601::Bus3::skip);
        stubEvents.clear();
        for (int tick = 0; tick < 6 * 12; ++tick) seq.update(tick, true, link, patches);
        int skipped = 0;
        for (const StubEvent& e : stubEvents) if (e.on && e.note == 60) ++skipped;
        ck("a stage marked on bus 3 is skipped", skipped == 0);

        seq.setBus3(Seq1601::Bus3::off);
        stubEvents.clear();
        for (int tick = 0; tick < 6 * 12; ++tick) seq.update(tick, true, link, patches);
        int played = 0;
        for (const StubEvent& e : stubEvents) if (e.on && e.note == 60) ++played;
        ck("with bus 3 off that stage plays again", played > 0);

        // reset: stage 3 sends the run back to the first, so stage 4 never plays
        seq.row(0).cv[3] = 0.9f;                  // make stage 4 tell itself apart
        seq.setBus3(Seq1601::Bus3::reset);
        stubEvents.clear();
        for (int tick = 0; tick < 6 * 16; ++tick) seq.update(tick, true, link, patches);
        int afterReset = 0;
        for (const StubEvent& e : stubEvents) if (e.on && e.note == seq.noteFor(0, 3)) ++afterReset;
        ck("a stage marked on bus 3 resets the run", afterReset == 0);
    }

    // --- random order visits stages out of sequence --------------------------
    {
        Seq1601 seq;
        SynthPatches patches;
        OdysseyLink link;
        seq.setPlaysNotes(true);
        seq.row(0).dest = Seq1601::Dest::pitch;
        seq.setLength(8);
        for (int s = 0; s < 16; ++s) seq.setGate(0, s, true);
        for (int s = 0; s < 8; ++s) seq.row(0).cv[s] = static_cast<float>(s) / 7.0f;
        seq.setOrder(Seq1601::Order::random);
        stubEvents.clear();
        for (int tick = 0; tick < 6 * 40; ++tick) seq.update(tick, true, link, patches);
        bool inOrder = true;
        int seen = 0, previous = -1;
        for (const StubEvent& e : stubEvents) {
            if (!e.on) continue;
            if (previous >= 0 && e.note <= previous) inOrder = false;
            previous = e.note;
            ++seen;
        }
        ck("random order does not just count up", seen > 8 && !inOrder);
    }

    std::printf("\n%s\n", fails ? "FAILURES" : "all ok");
    return fails ? 1 : 0;
}
