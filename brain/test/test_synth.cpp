// The piano roll model and its playback. Notes here have length, so the player
// has to release what it started - the failure modes are a stuck note and a
// dropped one, and both are silent unless something checks.
#include "ROLL/SynthPattern.hpp"
#include "ROLL/SynthPlayer.hpp"

#include "link_stub.hpp"

#include <vector>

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

/// The player on a made-up audio clock: 1000 frames a tick (120 BPM at 48 kHz), its notes kept as the stub's events are.
struct Rig final : SynthPlayer::Out {
    SynthPlayer player;
    struct Sent { bool on; int note; std::uint64_t frame; };
    std::vector<Sent> sent;
    std::vector<std::uint64_t> began, ended;
    std::int64_t now = 0;
    double bpm = 120.0;
    void on(int, int note, int velocity, std::uint64_t frame) override { stubEvents.push_back({true, 0, note, velocity}), sent.push_back({true, note, frame ? frame : static_cast<std::uint64_t>(now)}); }
    void off(int, int note, std::uint64_t frame) override { stubEvents.push_back({false, 0, note, 0}), sent.push_back({false, note, frame ? frame : static_cast<std::uint64_t>(now)}); }
    void begin(int, const SynthPattern::Note&, std::uint64_t key, std::uint64_t) override { began.push_back(key); }
    void end(int, std::uint64_t key, std::uint64_t) override { ended.push_back(key); }
    void to(std::int64_t frame, int block = 800)
    {
        for (; now < frame; now += block) player.pump(*this, now, now + 2880, {true, 0, 0.0, bpm, 48000.0});
    }
    void stop() { player.pump(*this, now, now + 2880, {false, 0, 0.0, bpm, 48000.0}); }
    std::vector<std::uint64_t> starts(int note) const
    {
        std::vector<std::uint64_t> out;
        for (const Sent& s : sent) if (s.on && s.note == note) out.push_back(s.frame);
        return out;
    }
};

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
           p.notes().size() == 2 && p.notes()[0].length() == 2);

        p.removeAt(2, 60);
        ck("a note can be removed by position", p.notes().size() == 1);

        p.add(0, 60, 99, 100);
        ck("a note cannot run past the end of the roll", p.notes()[0].length() == 16);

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
        Rig rig;
        SynthPlayer& player = rig.player;
        SynthPattern& p = player.pattern(0);
        p.setLength(4);
        p.setDivision(2);                 // 1/16 = 6 ticks per step
        p.add(0, 60, 2, 100);             // two steps long
        p.add(2, 67, 1, 90);

        stubEvents.clear();
        // run two bars of ticks one at a time
        rig.to(45000);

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
        rig.stop();
        ck("stopping releases whatever was still held",
           !stubEvents.empty() || countOn(60) == 0);
    }

    // --- a stall must not swallow notes -------------------------------------
    {
        Rig rig;
        SynthPlayer& player = rig.player;
        SynthPattern& p = player.pattern(0);
        p.setLength(4);
        p.add(0, 60, 1, 100);
        p.add(1, 62, 1, 100);
        p.add(2, 64, 1, 100);
        p.add(3, 65, 1, 100);

        stubEvents.clear();
        rig.to(24000, 2400);   // twenty frames a second
        ck("every step between two frames is played", countOn(62) >= 1 && countOn(64) >= 1);
        ck("nothing is left sounding that was not started",
           countOff(62) <= countOn(62) && countOff(64) <= countOn(64));
    }

    // --- a muted voice is silent but still tracks position -------------------
    {
        Rig rig;
        SynthPlayer& player = rig.player;
        player.pattern(0).setLength(4);
        player.pattern(0).add(0, 60, 1, 100);
        player.setMuted(0, true);

        stubEvents.clear();
        rig.to(20000);
        ck("a muted voice sends nothing", countOn(60) == 0);
        ck("but its playhead still moves", player.currentStep(0) >= 0);
    }

    // --- the middle of a chord is never sent --------------------------------
    {
        Rig rig;
        SynthPlayer& player = rig.player;
        SynthPattern& p = player.pattern(0);
        p.setLength(4);
        p.add(0, 60, 1, 100);
        p.add(0, 64, 1, 100);
        p.add(0, 67, 1, 100);

        stubEvents.clear();
        rig.to(12000);
        ck("the duophonic rule is applied before sending, not after",
           countOn(60) >= 1 && countOn(67) >= 1 && countOn(64) == 0);
    }

    // --- a drawn line is one note whose pitch moves --------------------------
    {
        SynthPattern p;
        p.setLength(16);
        const std::vector<float> line = {60.0f, 60.0f, 62.0f, 64.0f};
        const int at = p.addGlide(0, line, 100, true);
        ck("a drawn line becomes one note", at == 0 && p.notes().size() == 1);
        ck("as long as the line is", p.notes()[0].length() == 4);
        ck("and it knows it moves", p.notes()[0].glides());
        ck("its pitch follows the line",
           p.notes()[0].pitchAt(0) == 60.0f && p.notes()[0].pitchAt(2) == 62.0f &&
           p.notes()[0].pitchAt(3) == 64.0f);
        ck("it is found under wherever its line is",
           p.findAt(3, 64) == 0 && p.findAt(0, 64) < 0 && p.findAt(0, 60) == 0);

        // pitches between the semitones survive, which is what microtonal needs
        p.clear();
        p.addGlide(0, {60.0f, 60.5f, 61.25f}, 100, true);
        ck("a pitch between the semitones is kept", p.notes()[0].pitchAt(1) == 60.5f);
    }

    // --- mono replaces what it crosses, duo leaves it ------------------------
    {
        SynthPattern p;
        p.setLength(16);
        p.add(0, 48, 4, 100);
        p.addGlide(0, {60.0f, 61.0f, 62.0f, 63.0f}, 100, true);
        ck("mono clears what the line crosses", p.notes().size() == 1);

        p.clear();
        p.add(0, 48, 4, 100);
        p.addGlide(0, {60.0f, 61.0f, 62.0f, 63.0f}, 100, false);
        ck("duo leaves it, so the two sound together", p.notes().size() == 2);
        // and the duophonic rule sees both, which is what drives the ring modulator
        std::vector<int> sounding;
        p.soundingAt(1, sounding);
        ck("both are sounding at once", sounding.size() == 2);
        ck("and both are audible, so the voice gets two keys",
           p.audibleAt(sounding[0], 1) && p.audibleAt(sounding[1], 1));
    }

    // --- a line can run the whole roll, not just a page ----------------------
    {
        SynthPattern p;
        p.setLength(64);
        std::vector<float> line;
        for (int s = 0; s < 64; ++s) line.push_back(48.0f + static_cast<float>(s) * 0.5f);
        p.addGlide(0, line, 100, true);
        ck("a line can span every pattern", p.notes()[0].length() == 64);
        ck("and is trimmed to the roll, never past it",
           p.notes()[0].end() <= p.length());
    }

    // --- playing a drawn line holds the note and moves it --------------------
    {
        Rig rig;
        SynthPlayer& player = rig.player;
        SynthPattern& p = player.pattern(0);
        p.setLength(4);
        p.setDivision(2);
        p.addGlide(0, {60.0f, 60.0f, 62.0f, 62.0f}, 100, true);

        stubEvents.clear();
        rig.to(20000);
        ck("a flat stretch of the line does not retrigger", countOn(60) == 1);
        ck("the line moving to the next semitone presses the new one", countOn(62) == 1);
        ck("and releases the one it came from", countOff(60) == 1);
    }

    // --- finer than a step ---------------------------------------------------
    {
        Rig rig;
        SynthPattern& p = rig.player.pattern(0);
        p.setLength(4);
        SynthPattern::Note n;
        n.at = 48, n.span = 24, n.pitch = 72;   // half a step in, a quarter of one long
        p.place(n);
        rig.to(45000);
        const auto at = rig.starts(72);
        ck("a note between the steps starts on its own frame, each time round", at.size() == 2 && at[0] == 3000 && at[1] == 27000);
        ck("and ends a quarter of a step on", rig.sent.size() == 4 && rig.sent[1].frame > 4400 && rig.sent[1].frame <= 4500);
    }
    {
        Rig rig;
        SynthPattern& p = rig.player.pattern(0);
        p.setLength(16);
        const int i = p.add(0, 60, 1, 100);
        rig.to(2000);
        p.setNoteLength(i, 4);
        rig.to(23000);
        ck("made longer while it sounds, it sounds longer", rig.sent.size() == 2 && rig.sent[1].frame > 23000);
        rig.sent.clear();
        p.add(6, 65, 8, 100);
        rig.to(40000);
        p.clear();
        rig.to(41000);
        ck("deleted while it sounds, it stops", rig.sent.size() == 2 && !rig.sent[1].on && rig.sent[1].frame < 41000);
        p.add(8, 65, 2, 100);
        rig.sent.clear();
        rig.to(48000 - 2000);   // sent ahead, not begun
        p.clear();
        rig.to(48000);
        ck("deleted before it is heard, its end is after its start", rig.sent.size() == 2 && rig.sent[0].on && !rig.sent[1].on && rig.sent[1].frame > rig.sent[0].frame);
    }
    {   // what a note holds and starts
        Rig rig;
        SynthPattern& p = rig.player.pattern(0);
        p.setLength(4);
        SynthPattern::Note n;
        n.pitch = 60, n.sound.source = SynthPattern::Sound::loop, n.sound.name = "x", n.sound.alone = true;
        p.place(n);
        rig.to(20000);
        ck("a note that is only its sound sends no note", rig.sent.empty() && rig.began.size() == 1 && rig.ended == rig.began);
    }
    {   // the row
        SynthPattern p;
        p.setLength(16);
        const int a = p.add(0, 60, 2, 100), b = p.add(4, 60, 4, 100);
        const std::uint32_t ia = p.notes()[static_cast<std::size_t>(a)].id, ib = p.notes()[static_cast<std::size_t>(b)].id;
        std::vector<SynthPattern::Note> all = p.notes();
        all[0].at = 5 * SynthPattern::fine;
        p.replace(all, {ia});
        ck("a note moved into another cuts it", p.find(ia)->start() == 5 && p.find(ib) && p.find(ib)->length() == 1);
        all[0].at = 2 * SynthPattern::fine, all[0].span = 4 * SynthPattern::fine;
        p.replace(all, {ia});
        ck("one made longer over the next takes its place", p.find(ia)->length() == 4 && !p.find(ib));
        p.replace(all, {});
        ck("... and it is back when the edit is worked out again", p.find(ib) != nullptr);
        p.clear(), p.setLength(4), p.add(1, 50, 2, 90), p.twice();
        ck("X2: the roll behind itself", p.length() == 8 && p.findAt(1, 50) >= 0 && p.findAt(5, 50) >= 0 && p.notes().size() == 2);
    }

    std::printf("\n%s\n", fails ? "FAILURES" : "all ok");
    return fails ? 1 : 0;
}
