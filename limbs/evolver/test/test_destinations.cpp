// The modulation destinations past the first 50 - Env 3's amount, the envelopes' stage times,
// the left and right lowpass apart, the distortion - and the envelopes' velocity amounts: each
// set up as a program would (the mod wheel through slot 1), heard through the whole engine.
#include "Config.hpp"
#include "Engine.hpp"
#include "Program.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

using namespace evolver;

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-64s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

namespace {

float delayBuffer[voiceCount][48000];
float loopLeft[voiceCount][2048];
float loopRight[voiceCount][2048];

/// A plain program: one saw on each side (osc 1 left, osc 2 right), filter half open, the
/// amplifier on its envelope, nothing else - St1 so each side stays on its own output.
void plain(Engine& e)
{
    e.init(static_cast<float>(sampleRate));
    for (int v = 0; v < voiceCount; v++) e.setVoiceMemory(v, loopLeft[v], loopRight[v], 2048, delayBuffer[v], 48000);
    e.setChain(0);
    e.initProgram();
    const int set[][2] = {
        {0, 24}, {2, 0}, {3, 100},     // osc 1: saw, full
        {4, 24}, {6, 0}, {7, 100},     // osc 2: the same
        {11, 0}, {15, 0},              // the digital ones off
        {16, 70}, {17, 99}, {22, 0},   // filter: half open, no envelope, no resonance
        {24, 0}, {25, 100},            // amplifier: on its envelope
        {26, 0}, {27, 0}, {28, 100}, {29, 0},   // ... quick attack, full sustain, quick release
        {30, 0},                       // Output Pan: St1
        {31, 100},
        {36, 0}, {100, 0}, {102, 0},   // no delay
        {85, 15}, {86, 99}, {87, 0},   // slot 1: the mod wheel, amount 0 for now, nowhere
    };
    for (const auto& s : set) e.setProgramParam(s[0], s[1]);
    e.controller(ModSource::modWheel, 1.0f);
}

/// Route slot 1 (the mod wheel, held at full) to @p destination with a bipolar @p amount (-99 .. 99).
void route(Engine& e, int destination, int amount)
{
    e.setProgramParam(86, 99 + amount);
    e.setProgramParam(87, destination);
}

struct Level {
    double left = 0.0, right = 0.0;
};

/// RMS of each side over @p blocks.
Level run(Engine& e, int blocks)
{
    std::vector<float> l(audioBlock), r(audioBlock);
    Level out;
    long n = 0;
    for (int b = 0; b < blocks; b++) {
        e.renderBlock(l.data(), r.data());
        for (int i = 0; i < audioBlock; i++, n++) out.left += l[i] * l[i], out.right += r[i] * r[i];
    }
    out.left = std::sqrt(out.left / static_cast<double>(n));
    out.right = std::sqrt(out.right / static_cast<double>(n));
    return out;
}

double db(double a, double b) { return 20.0 * std::log10((a + 1e-12) / (b + 1e-12)); }

/// Blocks for @p ms.
int blocksFor(float ms) { return static_cast<int>(ms * 0.001f * static_cast<float>(sampleRate) / audioBlock) + 1; }

}  // namespace

int main()
{
    static Engine e;

    // ---- the amplifier's attack (53): a slow attack made quick by the wheel ----------------
    {
        plain(e);
        e.setProgramParam(26, 70);   // some 735 ms
        e.noteOn(48, 100);
        const Level slow = run(e, blocksFor(60));
        e.noteOff(48);
        run(e, blocksFor(500));

        plain(e);
        e.setProgramParam(26, 70);
        route(e, 53, 99);            // up is quicker: 50 of the attack's steps off
        run(e, 1);                   // the matrix has its value (the times read last block's)
        e.noteOn(48, 100);
        const Level quick = run(e, blocksFor(60));
        std::printf("first 60 ms of a note, attack 70: %.4f, Env 2 Attack +99: %.4f\n", slow.left, quick.left);
        ck("Env 2 Attack +99 brings the note in sooner", quick.left > slow.left * 3.0);
        e.noteOff(48);
    }

    // ---- the amplifier's release (61): a quick release made long by the wheel ---------------
    {
        Level tail[2];
        for (int k = 0; k < 2; k++) {
            plain(e);
            if (k) route(e, 61, -70);
            e.noteOn(48, 100);
            run(e, blocksFor(100));
            e.noteOff(48);
            run(e, blocksFor(30));
            tail[k] = run(e, blocksFor(200));
        }
        std::printf("30 - 230 ms after the key: release 0: %.5f, Env 2 Release -70: %.5f\n", tail[0].left, tail[1].left);
        ck("Env 2 Release -70 lets the note ring on", tail[1].left > tail[0].left * 10.0 + 1e-4);
    }

    // ---- All Decay (59) reaches the amplifier too ----------------------------------------
    {
        Level held[2];
        for (int k = 0; k < 2; k++) {
            plain(e);
            e.setProgramParam(27, 20);   // decay 35 ms
            e.setProgramParam(28, 0);    // to nothing
            if (k) route(e, 59, -60);
            e.noteOn(48, 100);
            run(e, blocksFor(150));
            held[k] = run(e, blocksFor(100));
            e.noteOff(48);
        }
        std::printf("150 - 250 ms into a decaying note: %.5f, Env All Decay -60: %.5f\n", held[0].left, held[1].left);
        ck("Env All Decay -60 holds the note up longer", held[1].left > held[0].left * 10.0 + 1e-4);
    }

    // ---- Filter 1 Frequency (64) moves the left lowpass alone ------------------------------
    {
        plain(e);
        e.setProgramParam(16, 55);   // a darkish filter, both sides still heard
        e.noteOn(48, 100);
        run(e, blocksFor(50));
        const Level before = run(e, blocksFor(100));
        route(e, 64, 60);
        run(e, blocksFor(20));
        const Level after = run(e, blocksFor(100));
        std::printf("Filter 1 Freq +60: left %+.1f dB, right %+.1f dB\n", db(after.left, before.left), db(after.right, before.right));
        ck("Filter 1 Freq opens the left side", db(after.left, before.left) > 3.0);
        ck("...and leaves the right alone", std::fabs(db(after.right, before.right)) < 0.5);
        e.noteOff(48);
    }

    // ---- Filter 2 Frequency (65) the right ------------------------------------------------
    {
        plain(e);
        e.setProgramParam(16, 55);
        e.noteOn(48, 100);
        run(e, blocksFor(50));
        const Level before = run(e, blocksFor(100));
        route(e, 65, 60);
        run(e, blocksFor(20));
        const Level after = run(e, blocksFor(100));
        std::printf("Filter 2 Freq +60: left %+.1f dB, right %+.1f dB\n", db(after.left, before.left), db(after.right, before.right));
        ck("Filter 2 Freq opens the right side", db(after.right, before.right) > 3.0);
        ck("...and leaves the left alone", std::fabs(db(after.left, before.left)) < 0.5);
        e.noteOff(48);
    }

    // ---- Filter 1 / 2 Resonance (66, 67): one side rings, the other does not ----------------
    {
        plain(e);
        e.setProgramParam(16, 60);
        e.noteOn(48, 100);
        run(e, blocksFor(50));
        const Level before = run(e, blocksFor(100));
        route(e, 67, 99);
        run(e, blocksFor(20));
        const Level after = run(e, blocksFor(100));
        std::printf("Filter 2 Res +99: left %+.1f dB, right %+.1f dB\n", db(after.left, before.left), db(after.right, before.right));
        ck("Filter 2 Res changes the right side", std::fabs(db(after.right, before.right)) > 1.0);
        ck("...and not the left", std::fabs(db(after.left, before.left)) < 0.5);
        e.noteOff(48);
    }

    // ---- Distortion (68): from none, the wheel drives it ---------------------------------
    {
        plain(e);
        e.setProgramParam(3, 30);    // quiet oscillators, so the drive shows as gain
        e.setProgramParam(7, 30);
        e.noteOn(48, 100);
        run(e, blocksFor(50));
        const Level before = run(e, blocksFor(100));
        route(e, 68, 10);
        run(e, blocksFor(20));
        const Level after = run(e, blocksFor(100));
        std::printf("Distortion by modulation, +10: %+.1f dB\n", db(after.left, before.left));
        ck("the Distortion destination drives the signal", db(after.left, before.left) > 6.0);
        e.noteOff(48);
    }

    // ---- Env 3 Amount (50): an Env 3 at amount 0 opens the filter once the wheel adds to it ----
    {
        plain(e);
        e.setProgramParam(16, 30);   // nearly shut
        e.setProgramParam(48, 99);   // Env 3 amount 0
        e.setProgramParam(49, 20);   // ... onto the filter
        e.setProgramParam(50, 0);    // attack 0
        e.setProgramParam(52, 100);  // sustain full
        e.noteOn(48, 100);
        run(e, blocksFor(50));
        const Level before = run(e, blocksFor(100));
        route(e, 50, 50);
        run(e, blocksFor(20));
        const Level after = run(e, blocksFor(100));
        std::printf("Env 3 Amount +50 (Env 3 on the filter at 0): %+.1f dB\n", db(after.left, before.left));
        ck("Env 3 Amount adds to Env 3's own amount", db(after.left, before.left) > 6.0);
        e.noteOff(48);
    }

    // ---- Amp Env Velocity (89) and Env 3 Velocity (113) ----------------------------------
    {
        Level by[2];
        for (int k = 0; k < 2; k++) {
            plain(e);
            e.setProgramParam(25, 0);            // the envelope's amount 0: silent but for velocity
            e.setProgramParam(89, k ? 100 : 0);
            e.noteOn(48, 127);
            run(e, blocksFor(30));
            by[k] = run(e, blocksFor(100));
            e.noteOff(48);
        }
        std::printf("VCA envelope amount 0, velocity 127: Amp Velocity 0: %.5f, 100: %.4f\n", by[0].left, by[1].left);
        ck("Amp Env Velocity opens the amplifier with a hard note", by[1].left > 0.001 && by[0].left < 1e-5);

        Level env3[2];
        for (int k = 0; k < 2; k++) {
            plain(e);
            e.setProgramParam(16, 30);
            e.setProgramParam(48, 99);           // Env 3 amount 0, on the filter, held full
            e.setProgramParam(49, 20);
            e.setProgramParam(50, 0);
            e.setProgramParam(52, 100);
            e.setProgramParam(113, k ? 100 : 0);
            e.noteOn(48, 127);
            run(e, blocksFor(30));
            env3[k] = run(e, blocksFor(100));
            e.noteOff(48);
        }
        std::printf("Env 3 amount 0 on the filter, velocity 127: Env 3 Velocity 0 vs 100: %+.1f dB\n", db(env3[1].left, env3[0].left));
        ck("Env 3 Velocity adds to Env 3's amount", db(env3[1].left, env3[0].left) > 6.0);
    }

    // ---- the main parameters the Core sends: Master Transpose (3) and Master Volume (2) -------
    {
        // the pitch from the rising zero crossings of osc 1 alone, the filter open
        const auto pitch = [&](int transpose) {
            plain(e);
            e.setProgramParam(7, 0);
            e.setProgramParam(16, 164);
            e.setMasterTranspose(transpose);
            e.noteOn(48, 100);
            run(e, blocksFor(50));
            std::vector<float> l(audioBlock), r(audioBlock);
            int crossings = 0;
            float last = 0.0f;
            const int blocks = blocksFor(500);
            for (int b = 0; b < blocks; b++) {
                e.renderBlock(l.data(), r.data());
                for (float v : l) { crossings += last < 0.0f && v >= 0.0f; last = v; }
            }
            e.noteOff(48);
            return static_cast<double>(crossings) / (static_cast<double>(blocks * audioBlock) / sampleRate);
        };
        const double asPlayed = pitch(36), octaveUp = pitch(48);
        std::printf("note 48: %.1f Hz as played, %.1f Hz at Master Transpose +12\n", asPlayed, octaveUp);
        ck("Master Transpose +12 plays an octave up", std::fabs(octaveUp / asPlayed - 2.0) < 0.03);
        e.setMasterTranspose(36);

        Level full, half;
        for (int k = 0; k < 2; k++) {
            plain(e);
            e.setProgramParam(3, 40);
            e.setProgramParam(7, 40);
            e.setMasterVolume(k ? 50 : 100);
            e.noteOn(48, 100);
            run(e, blocksFor(30));
            (k ? half : full) = run(e, blocksFor(100));
            e.noteOff(48);
        }
        e.setMasterVolume(100);
        std::printf("Master Volume 50 against 100: %+.1f dB\n", db(half.left, full.left));
        ck("Master Volume 50 is half the level (-6 dB)", std::fabs(db(half.left, full.left) + 6.0) < 0.5);
    }

    // ---- the rules measured on the unit with evo_sound.py (parts2 - parts8) ----
    {
        std::printf("a delay's setting against its time: 80 %.2f ms, 100 %.2f, 110 %.2f, 125 %.2f\n", 1000 * delaySeconds(80),
                    1000 * delaySeconds(100), 1000 * delaySeconds(110), 1000 * delaySeconds(125));
        ck("Delay Time 80 / 100 / 110 / 125 are 654 / 2200 / 8000 / 23000 samples",
           std::fabs(delaySeconds(80) * 48000 - 653.8) < 0.5 && std::fabs(delaySeconds(100) * 48000 - 2200) < 0.5
               && std::fabs(delaySeconds(110) * 48000 - 8000) < 0.5 && std::fabs(delaySeconds(125) * 48000 - 23000) < 0.5);
        bool rising = true;
        for (float step = 0.5f; step <= 150.0f; step += 0.5f) rising = rising && delaySeconds(step) > delaySeconds(step - 0.5f);
        ck("a higher setting is always a longer delay", rising);
        ck("sustain's scale bends at 72: 50 is 0.39, 100 is 1", std::fabs(bentAmount(0.5f) - 0.3875f) < 0.001f && std::fabs(bentAmount(1.0f) - 1.0f) < 0.001f);

        // a level set 6 dB down is 6 dB down for a digital oscillator
        Level heard[2];
        for (int k = 0; k < 2; k++) {
            plain(e);
            e.setProgramParam(3, 0); e.setProgramParam(7, 0);
            e.setProgramParam(16, 164);
            e.setProgramParam(8, 36); e.setProgramParam(11, k ? 50 : 100);
            e.noteOn(48, 100);
            run(e, blocksFor(50));
            heard[k] = run(e, blocksFor(200));
            e.noteOff(48);
        }
        std::printf("osc 3 at 50 against 100: %+.1f dB\n", db(heard[1].left, heard[0].left));
        ck("Osc 3 Level 50 is 6 dB under 100", std::fabs(db(heard[1].left, heard[0].left) + 6.0) < 0.5);

        // Filter L/R Split: the left opens, the right closes
        plain(e);
        e.setProgramParam(16, 60);
        e.setProgramParam(83, 30);
        e.noteOn(48, 100);
        run(e, blocksFor(50));
        const Level split = run(e, blocksFor(200));
        e.noteOff(48);
        std::printf("Filter L/R Split 30 at cutoff 60: left %.4f, right %.4f\n", split.left, split.right);
        ck("Filter L/R Split opens the left and closes the right", split.left > split.right * 4.0);
    }

    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
