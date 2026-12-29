#include "Engine.hpp"

#include "Program.hpp"
#include "ProgramSpec.hpp"

namespace evolver {

namespace {

/// Headroom for the summed voices.
///
/// Learned on the other synth in this repository rather than here: a bus that
/// is hard clamped turns every level control above the clipping point into a
/// switch, because clamping a signal already over the rail returns the same
/// rail however much gain preceded it. Voices are summed, so the sum runs hot
/// long before any one voice does.
constexpr float outputTrim = 0.5f;

/// Transparent below the knee, asymptotic to one above it.
constexpr float limitKnee = 0.75f;

/// @brief Round off anything past @ref limitKnee instead of clipping it.
/// @param x the sample.
/// @return the limited sample.
float softLimit(float x) {
    const float magnitude = x < 0.0f ? -x : x;
    if (magnitude <= limitKnee) return x;
    const float over = (magnitude - limitKnee) / (1.0f - limitKnee);
    const float shaped = limitKnee + (1.0f - limitKnee) * (over / (1.0f + over));
    return x < 0.0f ? -shaped : shaped;
}

}  // namespace

void Engine::init(float fsHz) {
    fs = fsHz;
    bank.initPlaceholders();
    ppg.initPlaceholders();
    for (Voice& v : voices) v.init(fs, &bank, &ppg);
    // A DSI poly chain passes on only the notes a unit cannot play, so whatever arrives here
    // is this board's: nothing is skipped for the units upstream.
    chain.configure(0, voiceCount);
    // Everything to the master and nowhere else, until something says otherwise.
    for (int v = 0; v < voiceCount; v++) { voicePair[v] = -1; voiceToMaster[v] = 1.0f; }
    initProgram();
}

void Engine::setProgramParam(int number, int value) {
    if (number < 0 || number >= spec::paramCount) return;
    const spec::Param& info = spec::params[number];
    const int v = value < info.min ? info.min : (value > info.max ? info.max : value);
    programBytes[number] = static_cast<std::uint8_t>(v);
    for (Voice& voice : voices) applyProgramParam(voice.patch(), number, v);
    switch (number) {   // what the sequencer reads itself
        case 54: seq.setTrigger(v); break;
        case 71: keyMode = v < 0 ? 0 : (v > 5 ? 5 : v); break;
        case 66: programTempo = v; seq.setTempo(v); break;
        case 56: case 57: case 58: case 59: seqDest[number - 56] = v; break;
        case 67: seq.setDivide(v); break;
        default: break;
    }
}

void Engine::setMasterVolume(int value) {
    // linear in the steps, 100 the level the engine had before (0.8 into the output trim)
    masterLevel = 0.8f * static_cast<float>(value < 0 ? 0 : (value > 100 ? 100 : value)) / 100.0f;
}

void Engine::setMasterTranspose(int value) {
    const int v = value < 0 ? 0 : (value > 72 ? 72 : value);
    for (Voice& voice : voices) voice.setTranspose(static_cast<float>(v - 36));
}

void Engine::setSequenceStep(int step, int value) {
    if (step < 0 || step >= 64) return;
    programBytes[spec::paramCount + step] = static_cast<std::uint8_t>(value);
    seq.setStep(step, static_cast<std::uint8_t>(value));
}

void Engine::loadProgram(const std::uint8_t* bytes) {
    for (int n = 0; n < spec::paramCount; n++) setProgramParam(n, bytes[n]);
    for (int s = 0; s < 64; s++) setSequenceStep(s, bytes[spec::paramCount + s]);
}

void Engine::initProgram() {
    for (int n = 0; n < spec::paramCount; n++) setProgramParam(n, spec::params[n].def);
    for (int s = 0; s < 64; s++) setSequenceStep(s, 0);
}

void Engine::setVoiceMemory(int index, float* loopLeft, float* loopRight, int loopFrames,
                            float* delayBuffer, std::size_t delayFrames) {
    if (index < 0 || index >= voiceCount) return;
    voices[index].setMemory(loopLeft, loopRight, loopFrames, delayBuffer, delayFrames);
}

void Engine::setVoiceMemory(int index, float* loopLeft, float* loopRight, int loopFrames,
                            std::int16_t* delayBuffer, std::size_t delayFrames) {
    if (index < 0 || index >= voiceCount) return;
    voices[index].setMemory(loopLeft, loopRight, loopFrames, delayBuffer, delayFrames);
}

void Engine::routeVoice(int index, int pair, float toMaster) {
    if (index < 0 || index >= voiceCount) return;
    voicePair[index] = pair;
    voiceToMaster[index] = toMaster < 0.0f ? 0.0f : (toMaster > 1.0f ? 1.0f : toMaster);
}

void Engine::runSequencer() {
    const Sequencer::Events e = seq.advance(audioBlock, fs);
    // a stopped sequencer applies nothing - on the unit a step's value moves its destination only
    // while the rows run; stopped, step 1's value is not held there
    // (measured: Seq 1 on OscAll Freq, step 1 at 6 - 100, the pitch does not move)
    const bool applying = seq.running();
    for (Voice& v : voices)
        for (int r = 0; r < Sequencer::rows; r++)
            v.setController(static_cast<ModSource>(static_cast<int>(ModSource::sequence1) + r), applying ? seq.value(r) : 0.0f);
    sequencerMidi(e, applying);
    if (!e.gateOn && !e.gateOff) return;
    // a step plays the note the keys last gave (or middle C) on the voices sounding it, or the first
    bool any = false;
    for (Voice& v : voices) any = any || v.active();
    for (int i = 0; i < voiceCount; i++) {
        Voice& v = voices[i];
        if (any ? !v.active() : i != 0) continue;
        if (e.gateOn) {
            v.noteOn(noKey ? 0 : v.note(), lastVelocity);
            v.setKeyless(noKey);
        } else {
            v.noteOff(v.note());   // one gate for keys and steps: a step's end closes it under a held key too
        }
    }
}

void Engine::queueMidi(std::uint8_t status, std::uint8_t data1, std::uint8_t data2) {
    if (midiWritten - midiRead >= midiQueueSize) return;   // the loop has fallen behind: dropped
    midiQueue[midiWritten % midiQueueSize] = MidiOut{status, static_cast<std::uint8_t>(data1 & 0x7F), static_cast<std::uint8_t>(data2 & 0x7F)};
    midiWritten = midiWritten + 1;
}

bool Engine::takeMidiOut(MidiOut& out) {
    if (midiRead == midiWritten) return false;
    out = midiQueue[midiRead % midiQueueSize];
    midiRead = midiRead + 1;
    return true;
}

void Engine::sequencerMidi(const Sequencer::Events& e, bool applying) {
    // Tempo (69): the row's value adds to the program's tempo, a beat a minute a step (as the
    // panel shows it, "+v bpm"; not measured on the unit) - back to the program's when stopped
    int tempo = programTempo;
    for (int r = 0; r < Sequencer::rows; r++)
        if (applying && seqDest[r] == 69 && seq.stepValue(r) <= 100) tempo += seq.stepValue(r);
    seq.setTempo(tempo > 250 ? 250 : tempo);

    const auto noteOff = [&] {
        if (noteOut >= 0) queueMidi(0x80, static_cast<std::uint8_t>(noteOut), 0);
        noteOut = -1;
    };
    if (!applying) {
        if (wasRunning) noteOff();
        wasRunning = false;
        return;
    }
    wasRunning = true;
    if (e.gateOff) noteOff();
    if (!e.stepped) return;

    // MIDI Note (70): the step's value is the note (0 C0 ... 100 E8, as the panel names it),
    // sounding while row 1's step does - a rest on row 1 sends none; MIDI Velocity (71) gives its
    // velocity (the step's 0 - 100 to 0 - 127), else the last key's
    int velocity = lastVelocity;
    for (int r = 0; r < Sequencer::rows; r++)
        if (seqDest[r] == 71 && seq.stepValue(r) <= 100) velocity = seq.stepValue(r) * 127 / 100;
    if (velocity < 1) velocity = 1;
    for (int r = 0; r < Sequencer::rows; r++) {
        if (seqDest[r] != 70) continue;
        noteOff();
        const std::uint8_t v = seq.stepValue(r);
        if (v <= 100 && seq.stepValue(0) != Sequencer::rest && seq.stepValue(0) != Sequencer::reset) {
            queueMidi(0x90, v, static_cast<std::uint8_t>(velocity));
            noteOut = v;
        }
        break;   // one note row: the first
    }

    // Mod Wheel, Pressure, Breath, Foot (72 - 75): sent as the step changes them, 0 - 100 to 0 - 127
    for (int r = 0; r < Sequencer::rows; r++) {
        const int d = seqDest[r];
        if (d < 72 || d > 75 || seq.stepValue(r) > 100) continue;
        const int value = seq.stepValue(r) * 127 / 100;
        int& last = ccOut[d - 72];
        if (value == last) continue;
        last = value;
        switch (d) {
            case 72: queueMidi(0xB0, 1, static_cast<std::uint8_t>(value)); break;
            case 73: queueMidi(0xD0, static_cast<std::uint8_t>(value), 0); break;
            case 74: queueMidi(0xB0, 2, static_cast<std::uint8_t>(value)); break;
            default: queueMidi(0xB0, 4, static_cast<std::uint8_t>(value)); break;
        }
    }
}

void Engine::renderChannels(float* const* channels) {
    runSequencer();
    for (int c = 0; c < outputChannels; c++)
        if (channels[c] != nullptr)
            for (int n = 0; n < audioBlock; n++) channels[c][n] = 0.0f;

    const bool processingInput = externalLeft != nullptr;
    for (int v = 0; v < voiceCount; v++) {
        Voice& voice = voices[v];
        if (!voice.active() && !processingInput) continue;
        voice.renderBlock(mixLeft, mixRight, externalLeft, externalRight, audioBlock);

        // Its own pair takes it whole; the master takes as much as it is sent.
        const int pair = voicePair[v];
        if (pair >= 0 && pair < outputPairs && pair != masterPair) {
            float* l = channels[pair * 2];
            float* r = channels[pair * 2 + 1];
            for (int n = 0; n < audioBlock; n++) {
                if (l != nullptr) l[n] += mixLeft[n];
                if (r != nullptr) r[n] += mixRight[n];
            }
        }
        const float send = voiceToMaster[v];
        if (send > 0.0f && masterPair >= 0 && masterPair < outputPairs) {
            float* l = channels[masterPair * 2];
            float* r = channels[masterPair * 2 + 1];
            for (int n = 0; n < audioBlock; n++) {
                if (l != nullptr) l[n] += mixLeft[n] * send;
                if (r != nullptr) r[n] += mixRight[n] * send;
            }
        }
    }

    for (int c = 0; c < outputChannels; c++) {
        if (channels[c] == nullptr) continue;
        for (int n = 0; n < audioBlock; n++)
            channels[c][n] = clampUnit(softLimit(channels[c][n] * masterLevel * outputTrim));
    }
}

void Engine::setExternalInput(const float* left, const float* right) {
    externalLeft = left;
    externalRight = right;
}

int Engine::chooseKey() const {
    if (heldCount == 0) return -1;
    int pick = held[static_cast<std::size_t>(heldCount - 1)];   // the last played
    if (keyMode <= 1)
        for (int i = 0; i < heldCount; ++i) pick = std::min<int>(pick, held[static_cast<std::size_t>(i)]);
    else if (keyMode <= 3)
        for (int i = 0; i < heldCount; ++i) pick = std::max<int>(pick, held[static_cast<std::size_t>(i)]);
    return pick;
}

void Engine::noteOn(std::uint8_t note, std::uint8_t velocity) {
    if (velocity == 0) { noteOff(note); return; }
    const int at = chain.assign(note, velocity);
    if (at < 0 || at >= voiceCount) return;
    lastVelocity = velocity;
    noKey = false;
    const bool keys = seq.keyDown();   // counts the key, and says whether keys gate the envelopes
    if (voiceCount == 1) {   // a mono voice: Key Mode picks which held key it plays
        for (int i = 0; i < heldCount; ++i)
            if (held[static_cast<std::size_t>(i)] == note) {   // already held (a repeat): to the top
                for (int k = i; k + 1 < heldCount; ++k) held[static_cast<std::size_t>(k)] = held[static_cast<std::size_t>(k + 1)],
                                                         heldVelocity[static_cast<std::size_t>(k)] = heldVelocity[static_cast<std::size_t>(k + 1)];
                --heldCount;
                seq.keyUp();   // the same key counts once
                break;
            }
        if (heldCount < static_cast<int>(held.size())) {
            held[static_cast<std::size_t>(heldCount)] = note;
            heldVelocity[static_cast<std::size_t>(heldCount)] = velocity;
            ++heldCount;
        }
        const int want = chooseKey();
        if (heldCount > 1) {   // keys already down: legato unless the mode retriggers
            if (want == voices[0].note() && want != note) return;   // the priority key stays
            if (keyMode % 2 == 1 && keys) voices[0].noteOn(static_cast<std::uint8_t>(want), velocity);
            else voices[0].setNote(static_cast<std::uint8_t>(want), velocity);
            return;
        }
    }
    // Trigger Select: the key gates the envelopes, or only gives the steps their note
    if (keys) voices[at].noteOn(note, velocity);
    else voices[at].setNote(note, velocity);
}

void Engine::noteOff(std::uint8_t note) {
    int at = chain.release(note);
    if (voiceCount == 1) {   // the chain knows only the last of the keys on a voice; the list knows them all
        int i = 0;
        while (i < heldCount && held[static_cast<std::size_t>(i)] != note) ++i;
        if (i < heldCount) at = 0;
        if (at != 0) return;
        if (i < heldCount) {
            for (int k = i; k + 1 < heldCount; ++k) held[static_cast<std::size_t>(k)] = held[static_cast<std::size_t>(k + 1)],
                                                     heldVelocity[static_cast<std::size_t>(k)] = heldVelocity[static_cast<std::size_t>(k + 1)];
            --heldCount;
        }
        if (heldCount > 0) {   // keys still down: back to the one Key Mode wants, if this was it
            seq.keyUp();
            if (note != voices[0].note()) return;
            const int want = chooseKey();
            std::uint8_t vel = lastVelocity;
            for (int k = 0; k < heldCount; ++k) if (held[static_cast<std::size_t>(k)] == want) vel = heldVelocity[static_cast<std::size_t>(k)];
            if ((keyMode == 1 || keyMode == 3) && seq.keysTrigger())   // Last Retrig only slides back, as the unit does
                voices[0].noteOn(static_cast<std::uint8_t>(want), vel);
            else voices[0].setNote(static_cast<std::uint8_t>(want), vel);
            return;
        }
    }
    if (at < 0 || at >= voiceCount) return;
    seq.keyUp();
    if (seq.keysTrigger()) voices[at].noteOff(note);   // otherwise the step's gate ends it
}

void Engine::allNotesOff() {
    noKey = voiceCount == 1;   // the unit forgets the key: the steps then play the oscillators' own frequency
    heldCount = 0;
    for (Voice& v : voices) v.noteOff(v.note());
    chain.reset();
    seq.keysReleased();
}

void Engine::controller(ModSource source, float value) {
    for (Voice& v : voices) v.setController(source, value);
}

Voice& Engine::voice(int index) {
    return voices[index >= 0 && index < voiceCount ? index : 0];
}

int Engine::activeVoices() const {
    int count = 0;
    for (const Voice& v : voices) if (v.active()) count++;
    return count;
}

void Engine::renderBlock(float* left, float* right) {
    runSequencer();
    for (int n = 0; n < audioBlock; n++) left[n] = right[n] = 0.0f;

    const bool processingInput = externalLeft != nullptr;
    for (Voice& v : voices) {
        if (!v.active() && !processingInput) continue;
        v.renderBlock(mixLeft, mixRight, externalLeft, externalRight, audioBlock);
        for (int n = 0; n < audioBlock; n++) {
            left[n] += mixLeft[n];
            right[n] += mixRight[n];
        }
    }

    for (int n = 0; n < audioBlock; n++) {
        left[n] = clampUnit(softLimit(left[n] * masterLevel * outputTrim));
        right[n] = clampUnit(softLimit(right[n] * masterLevel * outputTrim));
    }
}

}  // namespace evolver
