/// @file
/// @brief Teensy 4.1 entry point: audio shield, MIDI, and the chain.
#include <Arduino.h>
#include <Audio.h>
#include <MIDI.h>

#include "AudioAdapter.hpp"
#include "Config.hpp"
#include "Engine.hpp"
#include "PolyChain.hpp"

namespace {

/// How much delay memory to take from the Teensy's own RAM.
///
/// Two seconds of stereo float is 706 KB, which the 4.1 does not have spare, so
/// the line starts short. Fitting PSRAM is what makes a long one possible; see
/// the README.
/// Delay memory per voice. The line is mono, as the hardware's is, so a voice
/// needs one buffer rather than two - but every voice needs its own, which is
/// what keeps this short. A longer delay is the first thing PSRAM buys.
constexpr std::size_t delayFrames = 8192;       ///< about 0.19 s at 44.1 kHz

/// The tuned loop's longest length is its lowest note, F0, at about 23 ms.
constexpr int loopFrames = 1200;

DMAMEM float delayMemory[evolver::voiceCount][delayFrames];
DMAMEM float loopLeft[evolver::voiceCount][loopFrames];
DMAMEM float loopRight[evolver::voiceCount][loopFrames];

/// The engine carries both waveshape banks, so it goes in OCRAM rather than
/// the tightly coupled memory the stack and the audio library want.
DMAMEM evolver::Engine engine;
evolver::AudioAdapter adapter(engine);
AudioOutputI2S output;
AudioControlSGTL5000 codec;

AudioConnection patchLeft(adapter, 0, output, 0);
AudioConnection patchRight(adapter, 1, output, 1);

MIDI_CREATE_INSTANCE(HardwareSerial, Serial1, dinMidi);

/// How many voices the units ahead of this board take.
///
/// One hardware Evolver upstream by default. Change it to match the chain.
constexpr int unitsAhead = 1;

/// @brief Pass a message on to the MIDI out jack, as a chained unit does.
/// @param status the status byte.
/// @param data1 the first data byte.
/// @param data2 the second data byte.
void echo(std::uint8_t status, std::uint8_t data1, std::uint8_t data2) {
    if (!evolver::PolyChain::echoes(status, evolver::ChainMode::echoNotes)) return;
    Serial1.write(status);
    Serial1.write(data1);
    Serial1.write(data2);
}

}  // namespace

void setup() {
    AudioMemory(40);
    codec.enable();
    codec.volume(0.6f);
    codec.lineOutLevel(29);

    engine.init(static_cast<float>(evolver::sampleRate));
    for (int v = 0; v < evolver::voiceCount; v++)
        engine.setVoiceMemory(v, loopLeft[v], loopRight[v], loopFrames,
                              delayMemory[v], delayFrames);
    engine.setChain(unitsAhead);

    dinMidi.begin(MIDI_CHANNEL_OMNI);
    dinMidi.turnThruOff();      // the chain decides what is passed on, not the port
    usbMIDI.begin();
}

void loop() {
    while (dinMidi.read()) {
        const auto kind = dinMidi.getType();
        const std::uint8_t note = dinMidi.getData1();
        const std::uint8_t velocity = dinMidi.getData2();
        if (kind == midi::NoteOn) {
            engine.noteOn(note, velocity);
            echo(0x90, note, velocity);
        } else if (kind == midi::NoteOff) {
            engine.noteOff(note);
            echo(0x80, note, velocity);
        }
    }

    while (usbMIDI.read()) {
        const std::uint8_t kind = usbMIDI.getType();
        if (kind == usbMIDI.NoteOn) engine.noteOn(usbMIDI.getData1(), usbMIDI.getData2());
        else if (kind == usbMIDI.NoteOff) engine.noteOff(usbMIDI.getData1());
    }
}
