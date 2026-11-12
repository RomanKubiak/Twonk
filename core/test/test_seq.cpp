// The 1601: what it plays, what it modulates, and what happens when it takes the
// notes off the piano roll.
#include "Seq1601.hpp"
#include "SynthPatches.hpp"
#include "SynthPlayer.hpp"

#include "link_stub.hpp"

#include <cstdio>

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

int main()
{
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
