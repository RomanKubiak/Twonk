/// @file
/// @brief Teensy 4.1 entry point: two Evolvers, each on its own audio board and PSRAM chip.
///
/// The board runs two separate mono Evolvers:
///
/// | instance | MIDI channel | audio board | I2S data out / in | delay memory     |
/// |----------|--------------|-------------|-------------------|------------------|
/// | A        | 1            | first Rev D | pin 7 / pin 8     | PSRAM chip 1     |
/// | B        | 2            | second Rev D| pin 32 / pin 6    | PSRAM chip 2     |
///
/// Each takes its board's line in as its external input and plays out of the
/// same board's line out. The boards share MCLK (23), BCLK (21), LRCLK (20) and
/// the I2C bus (18, 19); the second board's codec answers at the other address,
/// which on the Rev D is its address pad bridged.
#include <Arduino.h>
#include <Audio.h>
#include <Wire.h>

#include <MIDI.h>
#include <OpenAudio_ArduinoLibrary.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "AudioAdapter.hpp"
#include "Config.hpp"
#include "Engine.hpp"
#include "FactoryPrograms.hpp"
#include "Params.hpp"
#include "SysEx.hpp"
#include "UserPrograms.hpp"

extern "C" uint8_t external_psram_size;   // MB of PSRAM found at start-up, from the core's startup.c

namespace {

/// MIDI channels of the instances, 1-based. Override with -D EVOLVER_CHANNEL_A=n etc.
#ifndef EVOLVER_CHANNEL_A
#define EVOLVER_CHANNEL_A 1
#endif
#ifndef EVOLVER_CHANNEL_B
#define EVOLVER_CHANNEL_B 2
#endif
constexpr std::uint8_t channels[evolver::instanceCount] = {EVOLVER_CHANNEL_A, EVOLVER_CHANNEL_B};

/// The tuned loop's longest length is its lowest note, F0, at about 23 ms.
constexpr int loopFrames = 1600;   // the tuned loop's lowest note, C1 (32.7 Hz), is 1468 samples

/// Delay memory per instance. The hardware's longest delay is a second; two
/// seconds of mono float is 375 KB, nothing to an 8 MB PSRAM chip and far more
/// than internal RAM could give two instances.
constexpr std::size_t psramDelayFrames = 2 * evolver::sampleRate;
/// Without PSRAM (a Teensy 4.0) each instance's line is in internal RAM as 16-bit, as the
/// unit's own delay memory is: the hardware's second with a quarter to spare, 120 KB each.
constexpr std::size_t fallbackDelayFrames = evolver::sampleRate + evolver::sampleRate / 4;

/// Where each chip starts: the core maps the first at 0x70000000 and the second
/// straight after it, 8 MB on.
constexpr std::uintptr_t psramChip[evolver::instanceCount] = {0x70000000u, 0x70800000u};
constexpr std::size_t psramChipBytes = 8u << 20;

/// Buffers in OCRAM, which start-up does not clear: setup() clears what it hands out.
DMAMEM std::int16_t fallbackDelay[evolver::instanceCount][fallbackDelayFrames];
DMAMEM float loopLeft[evolver::instanceCount][loopFrames];
DMAMEM float loopRight[evolver::instanceCount][loopFrames];

/// The float library takes its rate and block size here rather than from a
/// define, so this is the one place the engine's numbers reach it.
AudioSettings_F32 audioSettings(static_cast<float>(evolver::sampleRate), evolver::audioBlock);

/// The instances, about 100 KB each with their waveshape banks, in the tightly coupled
/// RAM: it is the fastest, and it is cleared at start-up. DMAMEM is not - an engine
/// there started from whatever the RAM held, which left one instance near silent and
/// the other rendering garbage until its phases ran away.
evolver::Engine engines[evolver::instanceCount];
evolver::AudioAdapter adapter(engines);

/// Two Rev D shields through the quad classes: four in, four out, float on a 32-bit link.
AudioInputI2SQuad_F32 audioIn(audioSettings);
AudioOutputI2SQuad_F32 audioOut(audioSettings);

/// One codec driver per board. They share the I2C bus; the second answers at 0x2A.
AudioControlSGTL5000 codecs[evolver::instanceCount];

AudioConnection_F32 in0(audioIn, 0, adapter, 0);
AudioConnection_F32 in1(audioIn, 1, adapter, 1);
AudioConnection_F32 in2(audioIn, 2, adapter, 2);
AudioConnection_F32 in3(audioIn, 3, adapter, 3);
AudioConnection_F32 out0(adapter, 0, audioOut, 0);
AudioConnection_F32 out1(adapter, 1, audioOut, 1);
AudioConnection_F32 out2(adapter, 2, audioOut, 2);
AudioConnection_F32 out3(adapter, 3, audioOut, 3);

/// The DIN port, with room for a whole edit-buffer dump (226 bytes) in one SysEx message.
struct DinSettings : public midi::DefaultSettings {
    static const unsigned SysExMaxSize = 256;
};
MIDI_CREATE_CUSTOM_INSTANCE(HardwareSerial, Serial1, dinMidi, DinSettings);

/// What start-up found, for the status line.
bool codecOk[evolver::instanceCount] = {};
bool psramOk[evolver::instanceCount] = {};
/// What a failed PSRAM test saw, for the status line: the word, what went in, what came back.
struct PsramFault { bool tested = false; std::uint32_t word = 0, wrote = 0, read = 0; };
PsramFault psramFault[evolver::instanceCount];   ///< one per chip
int psramChipOf[evolver::instanceCount] = {-1, -1};   ///< the chip each instance's delay is on, or -1
/// Every address that answered on the I2C bus at start-up (the codecs are 0x0A and 0x2A).
char i2cSeen[96] = "";
std::size_t delayFrames[evolver::instanceCount] = {};

/// Last time a note came in over MIDI, so the test sequence can stand aside for it.
elapsedMillis sinceMidiNote = 1000000;

/// The poly link: on A's channel, a note A is busy with goes to B - so a hardware Evolver
/// in front (playing what it can and passing on the rest, as a DSI poly chain does), A and
/// B make one three-voice instrument. B still answers its own port alone. Off at start-up (two
/// separate instruments); CC 102 to A turns it on (any value but 0) or off (0) - the panel's
/// POLY CHAIN switch.
bool polyLink = false;
constexpr std::uint8_t polyLinkCc = 102;
/// Which instance plays each note that came on A's channel (-1: none).
std::int8_t noteOwner[128];
/// Each instance's Bank Select (CC 0 or 32): the factory bank a Program Change loads from, 0 - 3.
int bankOf[evolver::instanceCount] = {};

/// The programs stored on the board, over the factory set (both instances share them).
evolver::UserPrograms userPrograms;
/// Each instance's program as last chosen (Program Change), so a dump into that very slot is heard.
int programOf[evolver::instanceCount] = {};
/// Main parameter 7 (MIDI Clock): whether the instance takes MIDI clock, Start, Stop and Continue.
/// On until told otherwise, so a host that never sets it still drives the sequencers.
bool clockIn[evolver::instanceCount] = {true, true};

/// @brief Program @p slot of @p bank as the board holds it: the stored one, else the factory's.
/// @return false when there is neither (an out-of-range place).
bool programAt(int bank, int slot, std::uint8_t* out) {
    if (userPrograms.read(bank, slot, out)) return true;
    const std::uint8_t* bytes = evolver::factoryProgram(bank, slot);
    if (!bytes) return false;
    std::memcpy(out, bytes, evolver::programByteCount);
    return true;
}

/// @brief Program @p program of instance @p i's selected bank into it (Program Change).
void loadProgram(int i, int program) {
    std::uint8_t bytes[evolver::programByteCount];
    if (!programAt(bankOf[i], program, bytes)) return;
    engines[i].loadProgram(bytes);
    programOf[i] = program;
}

/// @brief Whether 8 MB of PSRAM at @p base holds what is written to it: a pattern at
///        the start, the middle and the end of the chip, so a missing or badly soldered
///        chip shows up as such rather than as a delay full of noise.
bool testPsram(std::uintptr_t base, PsramFault& fault) {
    fault.tested = true;
    volatile std::uint32_t* const words = reinterpret_cast<volatile std::uint32_t*>(base);
    constexpr std::size_t count = psramChipBytes / 4;
    constexpr std::size_t probes[] = {0, 1, 2, 3, count / 2, count / 2 + 1, count - 2, count - 1};
    for (std::size_t i : probes) words[i] = 0xA5C30000u ^ static_cast<std::uint32_t>(i);
    arm_dcache_flush_delete(reinterpret_cast<void*>(base), 64);
    arm_dcache_flush_delete(reinterpret_cast<void*>(base + psramChipBytes / 2), 64);
    arm_dcache_flush_delete(reinterpret_cast<void*>(base + psramChipBytes - 64), 64);
    for (std::size_t i : probes) {
        const std::uint32_t want = 0xA5C30000u ^ static_cast<std::uint32_t>(i), got = words[i];
        if (got != want) {
            fault.word = static_cast<std::uint32_t>(i);
            fault.wrote = want;
            fault.read = got;
            return false;
        }
    }
    return true;
}

/// @brief One SysEx message for instance @p i: a Program or Sequence Parameter message
///        (what a panel sends as a knob turns), an edit-buffer dump, or a request for
///        one, which is answered through @p reply.
///
/// The Evolver's SysEx carries no channel, so an instance is told apart by the port the
/// message comes in on: USB cable 1 is A, cable 2 is B - each looks like an Evolver of its
/// own to the host - and the DIN port is A's.
template <typename Reply>
void sysex(int i, const std::uint8_t* msg, std::size_t len, Reply reply) {
    if (i < 0 || i >= evolver::instanceCount) return;
    evolver::Engine& engine = engines[i];
    int number = 0, value = 0;
    const int kind = evolver::parseParameter(msg, len, number, value);
    if (evolver::parseMainParameter(msg, len, number, value)) {
        // the global settings this board has (the Core's EVOLVER page sends these three)
        switch (number) {
            case 2: engine.setMasterVolume(value); break;
            case 3: engine.setMasterTranspose(value); break;
            case 7: clockIn[i] = value >= 2; break;   // 0 its own clock, 1 sends it, 2 / 3 takes MIDI clock
            default: break;   // others not held here
        }
        return;
    }
    if (kind == static_cast<int>(evolver::SysExKind::programParameter)) {
        engine.setProgramParam(number, value);
    } else if (kind == static_cast<int>(evolver::SysExKind::sequenceParameter)) {
        engine.setSequenceStep(number, value);
    } else if (evolver::isEditBufferRequest(msg, len)) {
        static std::uint8_t dump[evolver::editBufferMessageLength];
        const std::size_t n = evolver::buildEditBufferDump(engine.program(), dump);
        reply(dump, n);
    } else if (std::uint8_t wantBank = 0, wantSlot = 0; evolver::isProgramRequest(msg, len, wantBank, wantSlot)) {
        // Request Program Dump: the slot as the board holds it, as Program Data
        std::uint8_t program[evolver::programByteCount];
        if (!programAt(wantBank, wantSlot, program)) return;
        static std::uint8_t dump[evolver::programMessageLength];
        reply(dump, evolver::buildProgramDump(wantBank, wantSlot, program, dump));
    } else {
        // Program Data (with a bank and number) is stored there - and heard if it is the
        // instance's program now; an Edit Buffer dump only replaces what plays
        std::uint8_t program[evolver::programByteCount + 8];
        std::uint8_t bank = 0xFF, slot = 0xFF;
        if (!evolver::parseProgramDump(msg, len, program, &bank, &slot)) return;
        if (bank == 0xFF) {
            engine.loadProgram(program);
        } else {
            const bool stored = userPrograms.write(bank, slot, program);
            Serial.printf("program %d-%d %s\n", bank + 1, slot + 1, stored ? "stored" : "NOT stored (no program memory)");
            if (bank == bankOf[i] && slot == programOf[i]) engine.loadProgram(program);
        }
    }
}

/// @brief Instance of a MIDI channel (1-based), or -1 when none listens on it.
int instanceOf(std::uint8_t channel) {
    for (int i = 0; i < evolver::instanceCount; i++)
        if (channels[i] == channel) return i;
    return -1;
}

/// @brief One channel message for instance @p i (0 = A, 1 = B), whatever its channel.
void handle(int i, std::uint8_t kind, std::uint8_t data1, std::uint8_t data2) {
    if (i < 0 || i >= evolver::instanceCount) return;
    evolver::Engine& engine = engines[i];
    const bool linked = polyLink && i == 0 && evolver::instanceCount > 1;
    const std::uint8_t note = data1 & 0x7F;
    if (kind == 0x90 && data2 == 0) kind = 0x80;
    switch (kind) {
        case 0x90:
            sinceMidiNote = 0;
            if (linked) {   // A if it is free, B if A is busy and B is not, else A again
                const int to = engines[0].keysHeld() == 0 ? 0 : (engines[1].keysHeld() == 0 ? 1 : 0);
                if (noteOwner[note] >= 0) engines[noteOwner[note]].noteOff(note);
                noteOwner[note] = static_cast<std::int8_t>(to);
                engines[to].noteOn(note, data2);
            } else {
                engine.noteOn(note, data2);
            }
            break;
        case 0x80:
            if (linked && noteOwner[note] >= 0) {
                engines[noteOwner[note]].noteOff(note);
                noteOwner[note] = -1;
            } else {
                engine.noteOff(note);
            }
            break;
        case 0xB0:
            if (data1 == 120 || data1 == 123) {   // all sound off, all notes off
                engine.allNotesOff();
                if (linked) {
                    engines[1].allNotesOff();
                    for (std::int8_t& o : noteOwner) o = -1;
                }
            } else if (data1 == 1 || data1 == 2 || data1 == 4 || data1 == 11) {   // wheel, breath, foot, expression
                const evolver::ModSource src = data1 == 1 ? evolver::ModSource::modWheel
                                             : data1 == 2 ? evolver::ModSource::breath
                                             : data1 == 4 ? evolver::ModSource::foot : evolver::ModSource::expression;
                engine.controller(src, static_cast<float>(data2) / 127.0f);
                if (linked) engines[1].controller(src, static_cast<float>(data2) / 127.0f);
            } else if (data1 == 119) {
                AudioProcessorUsageMaxReset();   // start the peak load over
            } else if (data1 == 0 || data1 == 32) {   // Bank Select: the factory banks 1 - 4
                bankOf[i] = data2 % evolver::factoryBanks;
                if (linked) bankOf[1] = bankOf[0];
            } else if (data1 == polyLinkCc && i == 0) {
                polyLink = data2 != 0;
                for (int n = 0; n < 128; n++)
                    if (noteOwner[n] >= 0) engines[noteOwner[n]].noteOff(static_cast<std::uint8_t>(n)), noteOwner[n] = -1;
            }
            break;
        case 0xD0:   // channel pressure
            engine.controller(evolver::ModSource::pressure, static_cast<float>(data1 & 0x7F) / 127.0f);
            if (linked) engines[1].controller(evolver::ModSource::pressure, static_cast<float>(data1 & 0x7F) / 127.0f);
            break;
        case 0xE0: {   // pitch bend, 14 bits about 8192
            const float bend = static_cast<float>(((data2 & 0x7F) << 7 | (data1 & 0x7F)) - 8192) / 8192.0f;
            engine.controller(evolver::ModSource::pitchBend, bend);
            if (linked) engines[1].controller(evolver::ModSource::pitchBend, bend);
            break;
        }
        case 0xC0:   // Program Change: the board's program (stored, else factory), on B too while linked
            loadProgram(i, data1 & 0x7F);
            if (linked) loadProgram(1, data1 & 0x7F);
            break;
        default:
            break;
    }
}

/// @brief A realtime message for instance @p i's sequencer: MIDI clock, Start, Continue, Stop.
void realtime(int i, std::uint8_t status) {
    if (i < 0 || i >= evolver::instanceCount || !clockIn[i]) return;
    evolver::Sequencer& seq = engines[i].sequencer();
    switch (status) {
        case 0xF8: seq.midiClock(); break;
        case 0xFA: seq.midiStart(); break;
        case 0xFB: seq.midiContinue(); break;
        case 0xFC: seq.midiStop(); break;
        default: break;
    }
}

#ifdef EVOLVER_TEST_SEQUENCE
/// @brief A repeating arpeggio on both instances, B a fifth above A, for checking the boards
///        with nothing plugged into the MIDI. Built in only with -D EVOLVER_TEST_SEQUENCE; a
///        note from MIDI silences it for 10 s.
void testSequence() {
    static constexpr std::uint8_t notes[] = {48, 55, 60, 63, 67, 63, 60, 55};   // C minor, up and down
    static constexpr unsigned stepMs = 125;                                     // 16ths at 120 BPM
    static elapsedMillis sinceStep;
    static int step = -1;
    static int sounding = -1;
    const auto off = [] {
        if (sounding < 0) return;
        engines[0].noteOff(static_cast<std::uint8_t>(sounding));
        engines[1].noteOff(static_cast<std::uint8_t>(sounding + 7));
        sounding = -1;
    };
    if (sinceMidiNote < 10000) { off(); return; }   // someone is playing: let go and wait
    if (sinceStep < stepMs) return;
    sinceStep = 0;
    off();
    step = (step + 1) % static_cast<int>(sizeof notes);
    sounding = notes[step];
    engines[0].noteOn(static_cast<std::uint8_t>(sounding), 100);
    engines[1].noteOn(static_cast<std::uint8_t>(sounding + 7), 100);
}
#endif

}  // namespace

void setup() {
    for (std::int8_t& o : noteOwner) o = -1;
    // a moment for the serial monitor, and what killed the last run if something did
    while (!Serial && millis() < 2000) {}
    if (CrashReport) Serial.print(CrashReport);
    Serial.println("setup: audio memory");
    AudioMemory_F32(40, audioSettings);
    Serial.println("setup: codecs");
    // who is on the bus, so a missing board tells apart from one at the wrong address
    Wire.begin();
    for (std::uint8_t a = 1; a < 127; a++) {
        Wire.beginTransmission(a);
        if (Wire.endTransmission() == 0 && std::strlen(i2cSeen) + 6 < sizeof i2cSeen) {
            char one[8];
            std::snprintf(one, sizeof one, " 0x%02X", a);
            std::strcat(i2cSeen, one);
        }
    }

    // The codecs: the first at the default address, the second with its address pad bridged.
    codecs[1].setAddress(HIGH);
    for (int i = 0; i < evolver::instanceCount; i++) {
        codecOk[i] = codecs[i].enable();
        if (!codecOk[i]) continue;
        codecs[i].inputSelect(AUDIO_INPUT_LINEIN);
        codecs[i].lineInLevel(0);        // 3.12 V p-p, the most the line in takes
        codecs[i].lineOutLevel(29);      // 1.29 V p-p
        codecs[i].volume(0.75f);         // the headphone socket
    }

    Serial.printf("setup: psram %u MB\n", static_cast<unsigned>(external_psram_size));
    // The delays go only on chips that pass the test: each instance its own chip when both
    // do; both on the one that works, half each, when only one does (a chip the core found
    // at start-up can still be badly soldered and hold nothing); internal RAM with none.
#ifdef EVOLVER_NO_PSRAM
    const std::size_t psramBytes = 0;   // a test: every delay in internal RAM
#else
    const std::size_t psramBytes = static_cast<std::size_t>(external_psram_size) << 20;
#endif
    const int chipsFound = static_cast<int>(std::min<std::size_t>(psramBytes / psramChipBytes, evolver::instanceCount));
    int working[evolver::instanceCount];
    int workingCount = 0;
    for (int c = 0; c < chipsFound; c++) {   // every chip tested before any delay is put on one
        const bool ok = testPsram(psramChip[c], psramFault[c]);
        Serial.printf("setup: psram chip %d %s\n", c + 1, ok ? "ok" : "FAILED its test");
        if (ok) working[workingCount++] = c;
    }
    for (int i = 0; i < evolver::instanceCount; i++) {
        float* delay = nullptr;   // PSRAM's, when there is a chip for it; else the 16-bit line
        delayFrames[i] = fallbackDelayFrames;
        std::memset(fallbackDelay[i], 0, sizeof fallbackDelay[i]);
        std::memset(loopLeft[i], 0, sizeof loopLeft[i]);
        std::memset(loopRight[i], 0, sizeof loopRight[i]);
        if (workingCount > 0) {
            const bool own = workingCount >= evolver::instanceCount;
            const int chip = own ? working[i] : working[0];
            const std::uintptr_t base = psramChip[chip] + (own ? 0 : static_cast<std::uintptr_t>(i) * (psramChipBytes / 2));
            psramOk[i] = true;
            psramChipOf[i] = chip;
            delay = reinterpret_cast<float*>(base);
            delayFrames[i] = psramDelayFrames;
            std::memset(delay, 0, psramDelayFrames * sizeof(float));
        }
        Serial.printf("setup: instance %c delay on %s\n", 'A' + i, psramOk[i] ? (psramChipOf[i] == 0 ? "psram chip 1" : "psram chip 2") : "internal RAM, 16-bit");
        engines[i].init(static_cast<float>(evolver::sampleRate));
        for (int v = 0; v < evolver::voiceCount; v++)
            if (delay) engines[i].setVoiceMemory(v, loopLeft[i], loopRight[i], loopFrames, delay, delayFrames[i]);
            else engines[i].setVoiceMemory(v, loopLeft[i], loopRight[i], loopFrames, fallbackDelay[i], delayFrames[i]);
        engines[i].setChain(0);   // an instance of its own, not a link in a chain: every note on its channel is its
        engines[i].initProgram();   // the basic program, until the memory gives the first
    }

    // the program memory, then each instance's first program (bank 1, program 1) from it
    Serial.println("setup: program memory");
    const bool memory = userPrograms.begin();
    Serial.printf("setup: program memory %s, %d stored\n", memory ? "ready" : "FAILED (factory programs only)", userPrograms.count());
    for (int i = 0; i < evolver::instanceCount; i++) loadProgram(i, 0);

    pinMode(LED_BUILTIN, OUTPUT);   // pin 13: the audio board's SD card clock, unused here
    Serial.println("setup: midi");
    dinMidi.begin(MIDI_CHANNEL_OMNI);
    dinMidi.turnThruOff();
    usbMIDI.begin();
    adapter.start();   // only now: the engines have their memory
    Serial.println("setup: done");
}

void loop() {
    while (dinMidi.read()) {
        const auto kind = dinMidi.getType();
        if (kind == midi::NoteOn || kind == midi::NoteOff || kind == midi::ControlChange || kind == midi::ProgramChange ||
            kind == midi::PitchBend || kind == midi::AfterTouchChannel)
            // the DIN port carries both instances: told apart by channel
            handle(instanceOf(dinMidi.getChannel()), static_cast<std::uint8_t>(kind), dinMidi.getData1(), dinMidi.getData2());
        else if (kind == midi::SystemExclusive)
            sysex(0, dinMidi.getSysExArray(), dinMidi.getSysExArrayLength(),
                  [](const std::uint8_t* data, std::size_t n) { dinMidi.sendSysEx(n, data, true); });
        else if (kind == midi::Clock || kind == midi::Start || kind == midi::Continue || kind == midi::Stop)
            realtime(0, static_cast<std::uint8_t>(kind));   // the DIN port is A's
    }
    while (usbMIDI.read()) {
        const std::uint8_t kind = usbMIDI.getType();
        if (kind == usbMIDI.NoteOn || kind == usbMIDI.NoteOff || kind == usbMIDI.ControlChange || kind == usbMIDI.ProgramChange ||
            kind == usbMIDI.PitchBend || kind == usbMIDI.AfterTouchChannel) {
            // over USB each port is one instance (port 1 A, port 2 B) on any channel, as SysEx
            // and clock already are: two Evolvers of their own to the host, never crossing
            handle(usbMIDI.getCable(), kind, usbMIDI.getData1(), usbMIDI.getData2());
        } else if (kind == usbMIDI.Clock || kind == usbMIDI.Start || kind == usbMIDI.Continue || kind == usbMIDI.Stop) {
            // each instance keeps time from its own port: the host clocks all four, and taking
            // every one would run a sequencer four times too fast
            realtime(usbMIDI.getCable(), kind);
        } else if (kind == usbMIDI.SystemExclusive) {
            const std::uint8_t cable = usbMIDI.getCable();   // cable 0 (port 1) is A, 1 is B
            sysex(cable, usbMIDI.getSysExArray(), usbMIDI.getSysExArrayLength(),
                  [cable](const std::uint8_t* data, std::size_t n) { usbMIDI.sendSysEx(n, data, true, cable); });
        }
    }

    // what the sequencers send (their MIDI destinations): out of the instance's own USB port and
    // the DIN out, on the instance's channel - the hardware's MIDI OUT, to play another synth
    for (int i = 0; i < evolver::instanceCount; i++) {
        evolver::Engine::MidiOut m;
        while (engines[i].takeMidiOut(m)) {
            usbMIDI.send(m.status, m.data1, m.data2, channels[i], static_cast<std::uint8_t>(i));
            dinMidi.send(static_cast<midi::MidiType>(m.status), m.data1, m.data2, channels[i]);
        }
    }

#ifdef EVOLVER_TEST_SEQUENCE
    testSequence();
#endif

    // The heartbeat: half a second on, half off while the audio keeps rendering blocks, so a
    // stalled audio chain leaves it dark rather than blinking as if all were well. (Dim with
    // the audio board fitted: pin 13 is also its SD socket's clock.)
    static elapsedMillis sinceBeat;
    static std::uint32_t beatBlocks = 0;
    static bool audioAlive = false;
    if (sinceBeat >= 1000) {
        sinceBeat = 0;
        const std::uint32_t blocks = adapter.blocks();
        audioAlive = blocks != beatBlocks;
        beatBlocks = blocks;
    }
    digitalWriteFast(LED_BUILTIN, audioAlive && sinceBeat < 500);

    // Once a second on the USB serial port: the processor's load now and at worst (what
    // decides how much one Teensy can run), memory, and each instance's state.
    static elapsedMillis sinceStatus;
    if (sinceStatus >= 1000) {
        sinceStatus = 0;
        Serial.printf("cpu %.1f%% max %.1f%%  blocks %d/%d  psram %u MB  audio %s  programs %d stored%s\n",
                      static_cast<double>(AudioProcessorUsage()), static_cast<double>(AudioProcessorUsageMax()),
                      AudioMemoryUsage_F32(), AudioMemoryUsageMax_F32(), static_cast<unsigned>(external_psram_size),
                      audioAlive ? "running" : "STALLED", userPrograms.count(), userPrograms.ready() ? "" : " (NO MEMORY)");
        for (int i = 0; i < evolver::instanceCount; i++)
            Serial.printf("  %c: ch %u  codec %s  delay %s %.2f s  voices %d  in %.3f  out %.3f  seq %s %d%s\n", 'A' + i,
                          static_cast<unsigned>(channels[i]), codecOk[i] ? "ok" : "MISSING",
                          psramOk[i] ? (psramChipOf[i] == 0 ? "psram1" : "psram2") : "ram",
                          static_cast<double>(delayFrames[i]) / evolver::sampleRate, engines[i].activeVoices(),
                          static_cast<double>(adapter.takeInputPeak(i)), static_cast<double>(adapter.takePeak(i)),
                          engines[i].sequencer().running() ? "run" : "stop", engines[i].sequencer().position(0) + 1,
                          i == 1 && polyLink ? "  linked to A" : "");
        Serial.printf("  i2c:%s\n", i2cSeen[0] ? i2cSeen : " nothing");
        for (int c = 0; c < evolver::instanceCount; c++)
            if (psramFault[c].tested && psramFault[c].wrote != psramFault[c].read)
                Serial.printf("  psram chip %d failed its test at word %lu: wrote %08lx read %08lx\n", c + 1,
                              static_cast<unsigned long>(psramFault[c].word), static_cast<unsigned long>(psramFault[c].wrote),
                              static_cast<unsigned long>(psramFault[c].read));
    }
}
