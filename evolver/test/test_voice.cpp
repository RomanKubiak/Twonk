// The voice and the engine: that they make sound, that the sound stops, and
// that the stereo path really is two paths.
#include "Config.hpp"
#include "Engine.hpp"
#include "Voice.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

using namespace evolver;

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-58s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

/// @brief Peak of a block run of the engine.
static float peakOf(Engine& engine, int blocks)
{
    std::vector<float> l(audioBlock), r(audioBlock);
    float peak = 0.0f;
    for (int b = 0; b < blocks; b++) {
        engine.renderBlock(l.data(), r.data());
        for (int i = 0; i < audioBlock; i++) {
            peak = std::fmax(peak, std::fabs(l[i]));
            peak = std::fmax(peak, std::fabs(r[i]));
        }
    }
    return peak;
}

int main()
{
    static Engine engine;
    engine.init(static_cast<float>(sampleRate));

    static float delayBuffer[voiceCount][4096];
    static float loopLeft[voiceCount][2048];
    static float loopRight[voiceCount][2048];
    for (int v = 0; v < voiceCount; v++)
        engine.setVoiceMemory(v, loopLeft[v], loopRight[v], 2048, delayBuffer[v], 4096);
    engine.setChain(0);     // this board is the whole chain, for the test

    // every voice: an analog sawtooth, open filter, quick envelope
    for (int v = 0; v < voiceCount; v++) {
        Patch& p = engine.voice(v).patch();
        p.osc[0].level = 0.8f;
        p.osc[0].wave = AnalogWave::sawtooth;
        p.osc[1].level = 0.8f;
        p.osc[1].wave = AnalogWave::sawtooth;
        p.filter.semitone = 120.0f;
        p.filter.resonance = 0.1f;
        p.vcaEnv.attack = 0.001f;
        p.vcaEnv.decay = 0.05f;
        p.vcaEnv.sustain = 0.8f;
        p.vcaEnv.release = 0.02f;
    }

    // ---- it makes a sound and stops making it ------------------------------
    {
        ck("silent before a note", peakOf(engine, 8) == 0.0f);
        engine.noteOn(60, 100);
        const float sounding = peakOf(engine, 40);
        std::printf("peak while a note is held: %.3f\n", sounding);
        ck("a note produces output", sounding > 0.05f);
        ck("one voice is counted as active", engine.activeVoices() == 1);

        engine.noteOff(60);
        peakOf(engine, 200);
        ck("the voice frees itself once released", engine.activeVoices() == 0);
        ck("and goes quiet", peakOf(engine, 8) < 1e-4f);
    }

    // ---- the output never leaves the rails ---------------------------------
    {
        for (int v = 0; v < voiceCount; v++) {
            Patch& p = engine.voice(v).patch();
            for (int o = 0; o < oscCount; o++) p.osc[o].level = 1.0f;
            p.filter.resonance = 0.95f;
            p.vcaLevel = 1.0f;
            p.programVolume = 1.0f;
        }
        for (int v = 0; v < voiceCount; v++)
            engine.noteOn(static_cast<std::uint8_t>(48 + v * 5), 127);
        const float peak = peakOf(engine, 120);
        std::printf("peak with every voice and oscillator up: %.3f\n", peak);
        ck("the loud case stays inside full scale", peak <= 1.0f);
        ck("...without reaching the clipping point", peak < 0.99f);
        ck("...and is not silence", peak > 0.1f);
        engine.allNotesOff();
        peakOf(engine, 300);
    }

    // ---- the stereo path is two paths, not one -----------------------------
    // Panning a voice hard left has to empty the right channel; if the sides
    // were summed anywhere this would fail.
    {
        Patch& p = engine.voice(0).patch();
        p.pan = -1.0f;
        p.osc[0].level = 0.8f;
        p.osc[1].level = 0.8f;
        p.filter.resonance = 0.1f;
        for (int t = 0; t < delayTapCount; t++) p.delay.tap[t].level = 0.0f;

        std::vector<float> l(audioBlock), r(audioBlock);
        engine.noteOn(60, 100);
        float leftPeak = 0.0f, rightPeak = 0.0f;
        for (int b = 0; b < 60; b++) {
            engine.renderBlock(l.data(), r.data());
            for (int i = 0; i < audioBlock; i++) {
                leftPeak = std::fmax(leftPeak, std::fabs(l[i]));
                rightPeak = std::fmax(rightPeak, std::fabs(r[i]));
            }
        }
        std::printf("panned hard left: left %.3f, right %.3f\n", leftPeak, rightPeak);
        ck("panning hard left fills the left channel", leftPeak > 0.01f);
        ck("...and empties the right", rightPeak < leftPeak * 0.05f);
        engine.allNotesOff();
    }

    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
