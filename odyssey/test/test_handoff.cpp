// Host test for the cross-core control handoff: the queue, the fan-out, the
// clock tempo estimate, and that posting alone changes nothing until a block.
#include "Engine.hpp"
#include "Proto.hpp"
#include <cmath>
#include <cstdio>
using namespace odyssey;
static std::uint16_t raw(Param p) { return static_cast<std::uint16_t>(p); }

std::uint32_t fakeUs = 0;
static int fails = 0;
static void ck(const char* what, bool ok) {
    std::printf("%-54s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

static float blockPeak(Engine& e) {
    float l[audioBlock], r[audioBlock];
    e.renderBlock(l, r);
    float p = 0.0f;
    for (int i = 0; i < audioBlock; i++) {
        p = std::fmax(p, std::fabs(l[i]));
        p = std::fmax(p, std::fabs(r[i]));
    }
    return p;
}

int main() {
    Engine e;
    e.init();

    // --- posting does nothing until a block is rendered ----------------------
    e.noteOn(0, 60, 100);
    ck("note-on posted: no voice sounds before a block", e.activeVoices() == 0);
    float p = blockPeak(e);
    ck("after one block the note is applied and sounds", e.activeVoices() == 1 && p > 0.0f);

    // --- the channel fan-out still reaches only its own voice ---------------
    e.noteOn(2, 48, 100);
    blockPeak(e);
    ck("a second channel adds exactly one more voice", e.activeVoices() == 2);

    // --- note-off is ordered after note-on, not racing it -------------------
    e.noteOff(0, 60);
    e.noteOff(2, 48);
    int n = 0;
    while (e.activeVoices() != 0 && n < 4000) { blockPeak(e); n++; }
    std::printf("   (release took %d blocks = %.2f s)\n", n, n * 64.0 / 48000.0);
    ck("both notes released", e.activeVoices() == 0);

    // --- a parameter edit arrives as one command, never half-applied --------
    e.setParam(0, raw(Param::cutoff), 0);                 // 20 Hz: nearly shut
    e.setParam(0, raw(Param::reso), 0);
    e.noteOn(0, 60, 127);
    blockPeak(e);
    const float shut = blockPeak(e);
    e.setParam(0, raw(Param::cutoff), 65535);             // wide open
    blockPeak(e);
    const float open = blockPeak(e);
    std::printf("   (shut %.5f, open %.5f)\n", shut, open);
    ck("cutoff edit took effect through the queue", open > shut * 4.0f);
    e.noteOff(0, 60);
    // Bounded on purpose: a wait with no limit turns a wrong channel number into a
    // test that spins for ever instead of one that fails, and takes the machine
    // with it. Releases finish inside two seconds.
    for (int i = 0; i < 4000 && e.activeVoices() != 0; i++) blockPeak(e);
    ck("the voice released before the next test", e.activeVoices() == 0);

    // --- the clock tempo estimate survives block-boundary application -------
    // 120 BPM at 24 ppqn is a pulse every 20833 us. Feed pulses at that spacing
    // but post them at arbitrary points inside blocks.
    e.clockStart();
    blockPeak(e);
    const std::uint32_t step = 20833;
    for (int i = 0; i < 200; i++) {
        fakeUs += step;
        e.clockTick();
        for (int b = 0; b < 16; b++) blockPeak(e);        // ~21 ms of audio
    }
    std::printf("   (tempo detected %.2f BPM, want 120)\n", e.tempoBpm());
    ck("tempo estimate survives block-boundary application",
       e.tempoBpm() > 119.0f && e.tempoBpm() < 121.0f);

    // a tempo change is followed, and bursty arrival does not throw it off
    const std::uint32_t fast = 10416;                 // 240 BPM
    for (int i = 0; i < 300; i++) {
        fakeUs += fast;
        e.clockTick();
        if (i % 3 == 0) for (int b = 0; b < 24; b++) blockPeak(e);   // 3 pulses at once
    }
    for (int b = 0; b < 64; b++) blockPeak(e);
    std::printf("   (after a change: %.2f BPM, want 240)\n", e.tempoBpm());
    ck("follows a tempo change despite pulses arriving in bursts",
       e.tempoBpm() > 237.0f && e.tempoBpm() < 243.0f);

    e.clockStop();
    blockPeak(e);
    ck("stopped clock reports no tempo", e.tempoBpm() == 0.0f);

    // --- the queue must not have dropped anything ---------------------------
    ck("no commands dropped", e.droppedCommands() == 0);

    // --- a burst larger than one block's worth still fits -------------------
    for (int i = 0; i < 400; i++) e.setParam(0, raw(Param::cutoff), 30000);
    ck("a 400-command burst fits without dropping", e.droppedCommands() == 0);
    blockPeak(e);

    // --- overflow is counted, not silently ignored --------------------------
    for (int i = 0; i < 600; i++) e.setParam(0, raw(Param::cutoff), 30000);
    std::printf("   (dropped %u of 600)\n", e.droppedCommands());
    ck("overflow past the queue size is counted", e.droppedCommands() > 0);

    std::printf("\n%s\n", fails ? "FAILURES" : "all ok");
    return fails ? 1 : 0;
}
