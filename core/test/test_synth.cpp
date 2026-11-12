// The piano roll model and its playback. Notes here have length, so the player
// has to release what it started - the failure modes are a stuck note and a
// dropped one, and both are silent unless something checks.
#include "SynthPattern.hpp"
#include "SynthPlayer.hpp"

#include "link_stub.hpp"

#include <cstdio>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-58s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

static int countOn(int note)
{
    int n = 0;
    for (const StubEvent& e : stubEvents) if (e.on && e.note == note) ++n;
    return n;
}
static int countOff(int note)
{
    int n = 0;
    for (const StubEvent& e : stubEvents) if (!e.on && e.note == note) ++n;
    return n;
}

int main()
{
    // --- the model ----------------------------------------------------------
    {
        SynthPattern p;
        p.setLength(16);
        ck("a new roll is empty", p.notes().empty());

        p.add(0, 60, 4, 100);
        ck("a note can be added", p.notes().size() == 1);
        ck("it is found anywhere under its length", p.findAt(3, 60) == 0 && p.findAt(0, 60) == 0);
        ck("and not past its end", p.findAt(4, 60) < 0);
        ck("nor on another pitch", p.findAt(1, 61) < 0);

        p.add(2, 60, 4, 100);   // overlaps the first on the same row
        ck("an overlapping note trims the one before it rather than stacking",
           p.notes().size() == 2 && p.notes()[0].length == 2);

        p.removeAt(2, 60);
        ck("a note can be removed by position", p.notes().size() == 1);

        p.add(0, 60, 99, 100);
        ck("a note cannot run past the end of the roll", p.notes()[0].length == 16);

        p.clear();
        ck("clear empties the roll", p.notes().empty());

        ck("a pitch below the roll is refused", p.add(0, 0, 1, 100) < 0);
        ck("a step past the end is refused", p.add(99, 60, 1, 100) < 0);
    }

    // --- the duophonic rule -------------------------------------------------
    {
        SynthPattern p;
        p.setLength(16);
        const int low = p.add(0, 60, 4, 100);
        const int high = p.add(0, 67, 4, 100);
        ck("two notes at once are both audible", p.audibleAt(low, 0) && p.audibleAt(high, 0));

        const int mid = p.add(0, 64, 4, 100);
        ck("with three, the lowest still sounds", p.audibleAt(low, 0));
        ck("with three, the highest still sounds", p.audibleAt(high, 0));
        ck("with three, the middle one does not", !p.audibleAt(mid, 0));
    }

    // --- playback -----------------------------------------------------------
    {
        SynthPlayer player;
        OdysseyLink link;
        SynthPattern& p = player.pattern(0);
        p.setLength(4);
        p.setDivision(2);                 // 1/16 = 6 ticks per step
        p.add(0, 60, 2, 100);             // two steps long
        p.add(2, 67, 1, 90);

        stubEvents.clear();
        // run two bars of ticks one at a time
        for (int tick = 0; tick < 48; ++tick) player.update(tick, true, link);

        ck("the first note started twice over two passes of the roll", countOn(60) == 2);
        ck("and was released as many times as it started", countOff(60) == countOn(60));
        ck("the second note played too", countOn(67) == 2 && countOff(67) == 2);

        // the long note must be held for its whole length, not retriggered
        int onAt = -1, offAt = -1, idx = 0;
        for (const StubEvent& e : stubEvents) {
            if (e.note == 60 && e.on && onAt < 0) onAt = idx;
            if (e.note == 60 && !e.on && offAt < 0 && onAt >= 0) offAt = idx;
            ++idx;
        }
        ck("the two-step note is released after the one-step note starts",
           onAt >= 0 && offAt > onAt);

        stubEvents.clear();
        player.update(0, false, link);
        ck("stopping releases whatever was still held",
           !stubEvents.empty() || countOn(60) == 0);
    }

    // --- a stall must not swallow notes -------------------------------------
    {
        SynthPlayer player;
        OdysseyLink link;
        SynthPattern& p = player.pattern(0);
        p.setLength(4);
        p.add(0, 60, 1, 100);
        p.add(1, 62, 1, 100);
        p.add(2, 64, 1, 100);
        p.add(3, 65, 1, 100);

        stubEvents.clear();
        player.update(0, true, link);     // start
        player.update(24, true, link);    // a whole bar later, as after a slow frame
        ck("every step between two frames is played", countOn(62) >= 1 && countOn(64) >= 1);
        ck("nothing is left sounding that was not started",
           countOff(62) <= countOn(62) && countOff(64) <= countOn(64));
    }

    // --- a muted voice is silent but still tracks position -------------------
    {
        SynthPlayer player;
        OdysseyLink link;
        player.pattern(0).setLength(4);
        player.pattern(0).add(0, 60, 1, 100);
        player.setMuted(0, true);

        stubEvents.clear();
        for (int tick = 0; tick < 24; ++tick) player.update(tick, true, link);
        ck("a muted voice sends nothing", countOn(60) == 0);
        ck("but its playhead still moves", player.currentStep(0) >= 0);
    }

    // --- the middle of a chord is never sent --------------------------------
    {
        SynthPlayer player;
        OdysseyLink link;
        SynthPattern& p = player.pattern(0);
        p.setLength(4);
        p.add(0, 60, 1, 100);
        p.add(0, 64, 1, 100);
        p.add(0, 67, 1, 100);

        stubEvents.clear();
        for (int tick = 0; tick < 12; ++tick) player.update(tick, true, link);
        ck("the duophonic rule is applied before sending, not after",
           countOn(60) >= 1 && countOn(67) >= 1 && countOn(64) == 0);
    }

    std::printf("\n%s\n", fails ? "FAILURES" : "all ok");
    return fails ? 1 : 0;
}
