// The step sequencer: its clocks, its rows, and Trigger Select deciding who gates the envelopes.
#include "Config.hpp"
#include "Engine.hpp"
#include "FactoryPrograms.hpp"
#include "Sequencer.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

using namespace evolver;

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-62s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

/// @brief Run @p seconds in blocks; count the gate-ons and the steps of row 1 seen.
struct Run {
    int gateOns = 0, gateOffs = 0, steps = 0;
};
static Run run(Sequencer& s, double seconds, float fs = 48000.0f)
{
    Run r;
    const int blocks = static_cast<int>(seconds * fs / audioBlock);
    for (int b = 0; b < blocks; b++) {
        const Sequencer::Events e = s.advance(audioBlock, fs);
        r.gateOns += e.gateOn;
        r.gateOffs += e.gateOff;
        r.steps += e.stepped;
    }
    return r;
}

int main()
{
    // --- the tempo clock: 120 BPM, 16ths: 8 steps a second -----------------------------
    {
        Sequencer s;
        s.setTempo(120);
        s.setDivide(6);   // 16n
        for (int i = 0; i < 16; i++) s.setStep(i, static_cast<std::uint8_t>(i * 5));
        Run idle = run(s, 1.0);
        ck("stopped: nothing triggers", idle.gateOns == 0 && !s.running());
        s.midiStart();
        Run r = run(s, 1.0);
        ck("Start at 120 BPM 16ths: 8 or 9 triggers in a second", r.gateOns >= 8 && r.gateOns <= 9);
        ck("each trigger's gate closes again", r.gateOffs >= r.gateOns - 1);
        s.midiStop();
        Run after = run(s, 0.5);
        ck("Stop: no more triggers", after.gateOns == 0 && !s.running());
    }
    // --- a rest on row 1, and a row that starts over early ------------------------------
    {
        Sequencer s;
        s.setTempo(120);
        s.setDivide(6);
        for (int i = 0; i < 16; i++) s.setStep(i, i % 2 ? Sequencer::rest : 50);   // every other step a rest
        s.setStep(16 + 3, Sequencer::reset);   // row 2: three steps long
        s.midiStart();
        Run r = run(s, 2.0);
        ck("rests on row 1: half the steps trigger", r.gateOns >= 7 && r.gateOns <= 9);
        bool shortRow = true;
        for (int b = 0; b < 400; b++) {
            s.advance(audioBlock, 48000.0f);
            shortRow = shortRow && s.position(1) < 3;
        }
        ck("RST on row 2's 4th step: that row loops over three", shortRow);
    }
    // --- MIDI clock drives it: 6 ticks a 16th ---------------------------------------------
    {
        Sequencer s;
        s.setDivide(6);
        for (int i = 0; i < 16; i++) s.setStep(i, 10);
        s.midiStart();
        int ons = 0;
        for (int k = 0; k < 24 * 4; k++) {   // four beats of clock, a tick a block
            s.midiClock();
            ons += s.advance(audioBlock, 48000.0f).gateOn;
        }
        ck("MIDI clock: four beats of 16ths, 16 triggers", ons >= 16 && ons <= 17);
    }
    // --- Trigger Select ---------------------------------------------------------------------
    {
        Sequencer s;
        s.setTrigger(static_cast<int>(Trigger::midi));
        ck("MIDI: a key gates", s.keyDown());
        s.keyUp();
        s.midiStart();
        for (int i = 0; i < 16; i++) s.setStep(i, 20);
        ck("MIDI: the running steps do not", run(s, 1.0).gateOns == 0);
        s.setTrigger(static_cast<int>(Trigger::seq));
        ck("Seq: a key does not gate", !s.keyDown());
        s.keyUp();
    }
    {
        Sequencer s;
        s.setTrigger(static_cast<int>(Trigger::combo));
        for (int i = 0; i < 16; i++) s.setStep(i, 30);
        s.midiStart();
        ck("Combo, no key: nothing", run(s, 1.0).gateOns == 0);
        s.keyDown();
        Run held = run(s, 1.0);
        ck("Combo, a key held: the steps trigger", held.gateOns >= 7);
        s.keyUp();
        run(s, 0.05);
        ck("Combo, the key up: it stops", run(s, 1.0).gateOns == 0 && !s.running());
    }
    {
        Sequencer s;
        s.setTrigger(static_cast<int>(Trigger::seqOnce));
        for (int i = 0; i < 16; i++) s.setStep(i, 40);
        s.setStep(4, Sequencer::reset);   // row 1: four steps
        s.keyDown();
        Run r = run(s, 2.0);
        ck("Seq 1x: one pass of four steps, then it stops", r.gateOns == 4 && !s.running());
    }
    {
        Sequencer s;
        s.setTrigger(static_cast<int>(Trigger::keyStep));
        for (int i = 0; i < 16; i++) s.setStep(i, static_cast<std::uint8_t>(i));
        int ons = 0;
        for (int k = 0; k < 3; k++) {
            s.keyDown();
            ons += s.advance(audioBlock, 48000.0f).gateOn;
            s.keyUp();
        }
        ck("Key 1x: three keys, three steps on, three triggers", ons == 3 && s.position(0) == 3);
    }
    // --- through the engine: a row on OscAll Freq moves the pitch a semitone a step --------
    {
        Engine engine;
        engine.init(48000.0f);
        engine.setProgramParam(54, static_cast<int>(Trigger::seq));
        engine.setProgramParam(56, 5);   // Seq 1 Destination: OscAll Freq
        engine.setProgramParam(66, 120);
        engine.setProgramParam(67, 6);
        engine.setProgramParam(16, 164);   // the filter open: the steps are heard whatever their pitch
        for (int i = 0; i < 16; i++) engine.setSequenceStep(i, i % 2 ? 12 : 0);   // an octave up on every other step
        std::vector<float> l(audioBlock), r(audioBlock);
        float peakStopped = 0.0f;
        for (int b = 0; b < 200; b++) {
            engine.renderBlock(l.data(), r.data());
            for (float v : l) peakStopped = std::fmax(peakStopped, std::fabs(v));
        }
        ck("Seq mode, stopped, no key: silent", peakStopped < 1e-4f);
        engine.sequencer().midiStart();
        float peak = 0.0f;
        for (int b = 0; b < 400; b++) {
            engine.renderBlock(l.data(), r.data());
            for (float v : l) peak = std::fmax(peak, std::fabs(v));
        }
        ck("Seq mode, started: the steps play notes", peak > 0.01f);
    }
    // --- the MIDI destinations: notes and controllers out, as the steps go by ------------------
    {
        Engine engine;
        engine.init(48000.0f);
        engine.setProgramParam(54, static_cast<int>(Trigger::seq));
        engine.setProgramParam(56, 70);   // Seq 1: MIDI Note
        engine.setProgramParam(57, 71);   // Seq 2: MIDI Velocity
        engine.setProgramParam(58, 72);   // Seq 3: MIDI Mod Wheel
        engine.setProgramParam(66, 120);
        engine.setProgramParam(67, 6);    // sixteenths: 125 ms a step
        for (int i = 0; i < 16; i++) {
            engine.setSequenceStep(i, 48 + i);                    // C4 and up
            engine.setSequenceStep(16 + i, 100);                  // velocity 127
            engine.setSequenceStep(32 + i, i < 8 ? 0 : 100);      // the wheel down, then up half way
        }
        engine.setSequenceStep(2, Sequencer::rest);               // a rest: no note on step 3
        std::vector<float> l(audioBlock), r(audioBlock);
        Engine::MidiOut m;
        int stoppedOut = 0;
        for (int b = 0; b < 100; b++) {
            engine.renderBlock(l.data(), r.data());
            while (engine.takeMidiOut(m)) stoppedOut++;
        }
        ck("MIDI Note row: nothing out while stopped", stoppedOut == 0);
        engine.sequencer().midiStart();
        std::vector<Engine::MidiOut> out;
        const int blocks = static_cast<int>(48000.0f * 1.95f / audioBlock);   // the 16 steps, not the wrap to 1
        for (int b = 0; b < blocks; b++) {
            engine.renderBlock(l.data(), r.data());
            while (engine.takeMidiOut(m)) out.push_back(m);
        }
        int ons = 0, offs = 0, wheel = 0, sounding = -1;
        bool paired = true, velocityOk = true, sawRestNote = false;
        std::uint8_t firstNote = 0, wheelValue = 0;
        for (const auto& x : out) {
            if (x.status == 0x90) {
                if (ons == 0) firstNote = x.data1;
                paired = paired && sounding < 0;
                sounding = x.data1;
                ons++;
                velocityOk = velocityOk && x.data2 == 127;
                sawRestNote = sawRestNote || x.data1 == 50;
            } else if (x.status == 0x80) {
                paired = paired && sounding == x.data1;
                sounding = -1;
                offs++;
            } else if (x.status == 0xB0 && x.data1 == 1) {
                wheel++;
                wheelValue = x.data2;
            }
        }
        std::printf("16 steps of the sequencer: %d note-ons, %d note-offs, %d mod wheel messages\n", ons, offs, wheel);
        ck("MIDI Note: a note a step (but the rest), each ended before the next", ons == 15 && paired && !sawRestNote);
        ck("...starting from step 1's value, C4", firstNote == 48);
        ck("MIDI Velocity: the row's 100 is velocity 127", velocityOk);
        ck("MIDI Mod Wheel: sent when its value changes, 0 then 127", wheel == 2 && wheelValue == 127);
        engine.sequencer().midiStop();
        for (int b = 0; b < 4; b++) {
            engine.renderBlock(l.data(), r.data());
            while (engine.takeMidiOut(m)) out.push_back(m), offs += m.status == 0x80;
        }
        ck("MIDI Stop: the sounding note is ended", offs == ons);
    }
    // --- Tempo (69): a row adds its value to the program's tempo --------------------------------
    {
        const auto stepsIn = [](int tempoRow) {
            Engine engine;
            engine.init(48000.0f);
            engine.setProgramParam(54, static_cast<int>(Trigger::seq));
            engine.setProgramParam(57, tempoRow ? 69 : 0);   // Seq 2: Tempo
            engine.setProgramParam(66, 60);
            engine.setProgramParam(67, 6);
            for (int i = 0; i < 16; i++) engine.setSequenceStep(16 + i, 60);   // +60: 120 bpm
            engine.sequencer().midiStart();
            std::vector<float> l(audioBlock), r(audioBlock);
            int moved = 0, last = 0;
            for (int b = 0; b < static_cast<int>(48000.0f / audioBlock); b++) {   // a second
                engine.renderBlock(l.data(), r.data());
                if (engine.sequencer().position(0) != last) moved++, last = engine.sequencer().position(0);
            }
            return moved;
        };
        const int plain = stepsIn(0), faster = stepsIn(1);
        std::printf("steps in a second at tempo 60: %d; with a Tempo row at +60: %d\n", plain, faster);
        ck("Tempo row +60 doubles the tempo", plain >= 3 && plain <= 5 && faster >= 7 && faster <= 9);
    }
    // --- the factory set: every program is built in, and bank 1 program 1 (the default) plays ----
    {
        bool all = true;
        for (int b = 0; b < factoryBanks; b++)
            for (int p = 0; p < factoryProgramsPerBank; p++) all = all && factoryProgram(b, p) != nullptr;
        ck("512 factory programs built in", all && factoryProgram(4, 0) == nullptr);
        Engine engine;
        engine.init(48000.0f);
        engine.loadProgram(factoryProgram(0, 0));
        bool same = true;
        for (std::size_t k = 0; k < programByteCount; k++) same = same && engine.program()[k] == factoryProgram(0, 0)[k];
        ck("bank 1 program 1 loads unchanged", same);
        engine.noteOn(48, 110);
        std::vector<float> l(audioBlock), r(audioBlock);
        float peak = 0.0f;
        for (int b = 0; b < 300; b++) {
            engine.renderBlock(l.data(), r.data());
            for (float v : l) peak = std::fmax(peak, std::fabs(v));
        }
        ck("bank 1 program 1 plays a note", peak > 0.01f);
        // every program, out-of-range values (a few have them) included: finite, bounded output
        bool finite = true;
        for (int b = 0; b < factoryBanks; b++)
            for (int p = 0; p < factoryProgramsPerBank; p++) {
                Engine e;
                e.init(48000.0f);
                e.loadProgram(factoryProgram(b, p));
                e.noteOn(60, 100);
                for (int n = 0; n < 24; n++) {
                    e.renderBlock(l.data(), r.data());
                    for (float v : l) finite = finite && std::isfinite(v) && std::fabs(v) < 8.0f;
                }
                if (!finite) {
                    std::printf("  bank %d program %d misbehaves\n", b + 1, p + 1);
                    b = factoryBanks;
                    break;
                }
            }
        ck("all 512 factory programs render finite audio", finite);
    }
    std::printf(fails ? "%d FAILED\n" : "test_sequencer: ok\n", fails);
    return fails ? 1 : 0;
}
