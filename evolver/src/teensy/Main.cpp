/// @file
/// @brief Teensy 4.1 entry point: audio shield, MIDI, and the chain.
#include <Arduino.h>
#include <Audio.h>
#include <Wire.h>

#include <cstdio>
#include <MIDI.h>
#include <OpenAudio_ArduinoLibrary.h>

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
DMAMEM /// The float library takes its rate and block size here rather than from a
/// define, so this is the one place the engine's numbers reach it.
AudioSettings_F32 audioSettings(static_cast<float>(evolver::sampleRate), evolver::audioBlock);

evolver::Engine engine;
evolver::AudioAdapter adapter(engine);

/// Two Rev D shields through the quad classes: four in, four out, all of it
/// float on a 32-bit I2S link.
AudioInputI2SQuad_F32 audioIn(audioSettings);
AudioOutputI2SQuad_F32 audioOut(audioSettings);

/// One codec driver per board. They share the I2C bus, so the second board's
/// address strap has to be tied the other way - setAddress(HIGH) is 0x0B.
AudioControlSGTL5000 codecA;
AudioControlSGTL5000 codecB;

AudioConnection_F32 in0(audioIn, 0, adapter, 0);
AudioConnection_F32 in1(audioIn, 1, adapter, 1);
AudioConnection_F32 in2(audioIn, 2, adapter, 2);
AudioConnection_F32 in3(audioIn, 3, adapter, 3);
AudioConnection_F32 out0(adapter, 0, audioOut, 0);
AudioConnection_F32 out1(adapter, 1, audioOut, 1);
AudioConnection_F32 out2(adapter, 2, audioOut, 2);
AudioConnection_F32 out3(adapter, 3, audioOut, 3);

MIDI_CREATE_INSTANCE(HardwareSerial, Serial1, dinMidi);

/// What the codec said at start-up, reported on the serial status line.
bool codecEnabled = false;      ///< AudioControlSGTL5000::enable() succeeded
int codecId = -1;               ///< the SGTL5000's CHIP_ID register (0xA0nn), or -1: no answer
String i2cFound;                ///< everything answering on the audio board's I2C (pins 18/19)
long masterToggles[3] = {0, 0, 0};   ///< DIAGNOSTIC: LRCLK 20, BCLK 21, DOUT 8 edges with the codec as master

/// @brief Read one 16-bit SGTL5000 register at address 0x0A; -1 when it does not answer.
int readCodecRegister(std::uint16_t reg) {
    Wire.beginTransmission(0x0A);
    Wire.write(static_cast<std::uint8_t>(reg >> 8));
    Wire.write(static_cast<std::uint8_t>(reg & 0xFF));
    if (Wire.endTransmission(false) != 0) return -1;
    if (Wire.requestFrom(0x0A, 2) != 2) return -1;
    const int hi = Wire.read();
    const int lo = Wire.read();
    return (hi << 8) | lo;
}

/// Last time a note came in over MIDI, so the test sequence can stand aside for it.
elapsedMillis sinceMidiNote = 1000000;

#ifdef EVOLVER_TEST_SEQUENCE
/// @brief A repeating arpeggio, for checking the audio board with nothing plugged into the
/// MIDI. Built in only with -D EVOLVER_TEST_SEQUENCE; a note from MIDI silences it for 10 s.
void testSequence() {
    static constexpr std::uint8_t notes[] = {48, 55, 60, 63, 67, 63, 60, 55};   // C minor, up and down
    static constexpr unsigned stepMs = 125;                                     // 16ths at 120 BPM
    static elapsedMillis sinceStep;
    static int step = -1;
    static int sounding = -1;
    if (sinceMidiNote < 10000) {        // someone is playing: let go and wait
        if (sounding >= 0) { engine.noteOff(static_cast<std::uint8_t>(sounding)); sounding = -1; }
        return;
    }
    if (sinceStep < stepMs) return;
    sinceStep = 0;
    if (sounding >= 0) engine.noteOff(static_cast<std::uint8_t>(sounding));
    step = (step + 1) % static_cast<int>(sizeof notes);
    sounding = notes[step];
    engine.noteOn(static_cast<std::uint8_t>(sounding), 100);
}
#endif

/// How many voices the units ahead of this board take.
///
/// One hardware Evolver upstream by default. Change it to match the chain, or build with
/// -D EVOLVER_UNITS_AHEAD=0 to play every note alone (as the load measurements do).
#ifndef EVOLVER_UNITS_AHEAD
#define EVOLVER_UNITS_AHEAD 1
#endif
constexpr int unitsAhead = EVOLVER_UNITS_AHEAD;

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
    AudioMemory_F32(40, audioSettings);
    codecEnabled = codec.enable();
    codecId = readCodecRegister(0x0000);   // CHIP_ID
    for (int address = 0x08; address < 0x78; address++) {
        Wire.beginTransmission(static_cast<std::uint8_t>(address));
        if (Wire.endTransmission() == 0) {
            char text[8];
            std::snprintf(text, sizeof text, " 0x%02X", address);
            i2cFound += text;
        }
    }
    codec.volume(0.75f);        // headphone out at 75%
    codec.lineOutLevel(29);
    // DIAGNOSTIC: the open mic input at full gain, so the ADC sends plenty of noise
    codec.inputSelect(AUDIO_INPUT_MIC);
    codec.micGain(63);
    // DIAGNOSTIC: the PLL on, fed from SYS_MCLK (11.2896 MHz x 16 = 180.6 MHz), only to read
    // its lock bit: locked means MCLK reaches the codec. The codec keeps clocking from MCLK.
    {
        const auto writeReg = [](std::uint16_t reg, std::uint16_t value) {
            Wire.beginTransmission(0x0A);
            Wire.write(static_cast<std::uint8_t>(reg >> 8));
            Wire.write(static_cast<std::uint8_t>(reg & 0xFF));
            Wire.write(static_cast<std::uint8_t>(value >> 8));
            Wire.write(static_cast<std::uint8_t>(value & 0xFF));
            Wire.endTransmission();
        };
        writeReg(0x0032, 16u << 11);                                            // CHIP_PLL_CTRL
        writeReg(0x0030, static_cast<std::uint16_t>(readCodecRegister(0x0030) | 0x0500));   // PLL + VCO amp up
        delay(10);

        // DIAGNOSTIC: the codec as I2S master for a moment, driving BCLK, LRCLK and DOUT
        // itself, while the Teensy only listens on those pins as plain inputs: a line that
        // never toggles is one that does not connect.
        const std::uint16_t i2sCtrl = static_cast<std::uint16_t>(readCodecRegister(0x0006));
        writeReg(0x0006, i2sCtrl | 0x0080);     // MS: master
        pinMode(20, INPUT);
        pinMode(21, INPUT);
        pinMode(8, INPUT);
        delay(5);
        int last[3] = {digitalReadFast(20), digitalReadFast(21), digitalReadFast(8)};
        for (long n = 0; n < 2000000; n++) {
            const int now[3] = {digitalReadFast(20), digitalReadFast(21), digitalReadFast(8)};
            for (int k = 0; k < 3; k++) {
                if (now[k] != last[k]) masterToggles[k]++;
                last[k] = now[k];
            }
        }
        writeReg(0x0006, i2sCtrl);              // slave again
        CORE_PIN20_CONFIG = 3;                  // and the pins back to SAI1
        CORE_PIN21_CONFIG = 3;
        CORE_PIN8_CONFIG = 3;
    }

    engine.init(static_cast<float>(evolver::sampleRate));
    for (int v = 0; v < evolver::voiceCount; v++)
        engine.setVoiceMemory(v, loopLeft[v], loopRight[v], loopFrames,
                              delayMemory[v], delayFrames);
    engine.setChain(unitsAhead);

    // A starting sound until a program arrives: the patch's own defaults leave every
    // oscillator at level 0, so the voices ran and rendered silence. The two analog
    // oscillators at half, as the hardware's basic program has them.
    for (int v = 0; v < evolver::voiceCount; v++) {
        evolver::Patch& patch = engine.voice(v).patch();
        patch.osc[0].level = 0.5f;
        patch.osc[1].level = 0.5f;
    }

    pinMode(LED_BUILTIN, OUTPUT);   // pin 13: the audio board's SD card clock, unused here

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
            sinceMidiNote = 0;
            engine.noteOn(note, velocity);
            echo(0x90, note, velocity);
        } else if (kind == midi::NoteOff) {
            engine.noteOff(note);
            echo(0x80, note, velocity);
        }
    }

    while (usbMIDI.read()) {
        const std::uint8_t kind = usbMIDI.getType();
        if (kind == usbMIDI.NoteOn) { sinceMidiNote = 0; engine.noteOn(usbMIDI.getData1(), usbMIDI.getData2()); }
        else if (kind == usbMIDI.NoteOff) engine.noteOff(usbMIDI.getData1());
        // CC 119 on any channel: start the peak load over, for a fresh measurement
        else if (kind == usbMIDI.ControlChange && usbMIDI.getData1() == 119) AudioProcessorUsageMaxReset();
    }

#ifdef EVOLVER_TEST_SEQUENCE
    testSequence();
#endif

    // The heartbeat: a short flash once a second while the engine keeps rendering blocks,
    // so a stalled audio chain leaves it dark rather than blinking as if all were well.
    static elapsedMillis sinceBeat;
    static std::uint32_t beatBlocks = 0;
    static bool audioAlive = false;
    if (sinceBeat >= 1000) {
        sinceBeat = 0;
        const std::uint32_t blocks = adapter.blocks();
        audioAlive = blocks != beatBlocks;
        beatBlocks = blocks;
    }
    // Half a second on, half off: the LED is dim with the audio board fitted (pin 13 is also
    // its SD socket's clock), and a short flash on it was easy to miss altogether.
    digitalWriteFast(LED_BUILTIN, audioAlive && sinceBeat < 500);

    // Once a second on the USB serial port: how much of the processor the audio takes,
    // now and at its worst, and how many audio blocks are in use. The CPU budget is what
    // decides how many voices, or Evolvers, one Teensy can run.
    static elapsedMillis sinceStatus;
    if (sinceStatus >= 1000) {
        sinceStatus = 0;
        Serial.printf("cpu %.1f%% max %.1f%% blocks %d/%d rendered %lu heartbeat %s\n",
                      static_cast<double>(AudioProcessorUsage()), static_cast<double>(AudioProcessorUsageMax()),
                      AudioMemoryUsage_F32(), AudioMemoryUsageMax_F32(),
                      static_cast<unsigned long>(adapter.blocks()), audioAlive ? "on" : "off");
        // pin 13's mux (5 = GPIO) and pad, and whether it is an output: what the LED is driven by
        Serial.printf("codec enable %s id 0x%04X i2c:%s | output peak %.3f\n", codecEnabled ? "ok" : "FAILED",
                      static_cast<unsigned>(codecId & 0xFFFF), i2cFound.length() ? i2cFound.c_str() : " nothing",
                      static_cast<double>(adapter.takePeak()));
        {
            float low, high;
            adapter.takeInputRange(low, high);
            // Every other second the codec sends back what it receives (SSS I2S_SELECT = I2S_IN)
            // instead of its ADC: the arpeggio arriving here proves the data line to the codec.
            static bool loopback = false;
            Serial.printf("codec as master, edges seen: LRCLK pin20 %ld  BCLK pin21 %ld  DOUT pin8 %ld\n",
                          masterToggles[0], masterToggles[1], masterToggles[2]);
            {
                const int status = readCodecRegister(0x0036);   // CHIP_ANA_STATUS
                Serial.printf("ana status %04X: PLL %s, headphone short L/R %s, centre %s\n", status & 0xFFFF,
                              (status & 0x10) ? "LOCKED (MCLK present)" : "not locked (no MCLK?)",
                              (status & 0x100) ? "yes" : "no", (status & 0x200) ? "yes" : "no");
            }
            Serial.printf("adc in: blocks %lu  left %g .. %g  (codec DOUT = %s)\n", static_cast<unsigned long>(adapter.inputBlockCount()),
                          static_cast<double>(low), static_cast<double>(high), loopback ? "its I2S input" : "ADC");
            loopback = !loopback;
            Wire.beginTransmission(0x0A);
            Wire.write(0x00);
            Wire.write(0x0A);           // CHIP_SSS_CTRL
            Wire.write(0x00);
            Wire.write(loopback ? 0x11 : 0x10);   // DAC from I2S_IN always; DOUT from I2S_IN or the ADC
            Wire.endTransmission();
        }
        // Whether the I2S lines leave the Teensy at all: each pin's pad sampled many times. A
        // pin given to the SAI only reads back once its input path is on (SION, mux bit 4),
        // which changes nothing about what it drives.
        {
            CORE_PIN7_CONFIG |= 0x10;
            CORE_PIN20_CONFIG |= 0x10;
            CORE_PIN21_CONFIG |= 0x10;
            CORE_PIN23_CONFIG |= 0x10;
            int ones[4] = {0, 0, 0, 0};
            constexpr int samples = 20000;
            for (int n = 0; n < samples; n++) {
                ones[0] += (CORE_PIN7_PINREG & CORE_PIN7_BITMASK) != 0;
                ones[1] += (CORE_PIN20_PINREG & CORE_PIN20_BITMASK) != 0;
                ones[2] += (CORE_PIN21_PINREG & CORE_PIN21_BITMASK) != 0;
                ones[3] += (CORE_PIN23_PINREG & CORE_PIN23_BITMASK) != 0;
            }
            const auto state = [](int count) { return count == 0 ? "low" : (count == samples ? "high" : "toggling"); };
            Serial.printf("i2s pins: TX7 %s  LRCLK20 %s  BCLK21 %s  MCLK23 %s\n", state(ones[0]), state(ones[1]),
                          state(ones[2]), state(ones[3]));
            // the mux of each: 3 is the SAI1 function (0x13 with SION); 5 would be a plain GPIO
            Serial.printf("i2s mux: TX7 %02lX  LRCLK20 %02lX  BCLK21 %02lX  MCLK23 %02lX  RX8 %02lX  SAI1 TCSR %08lX RCSR %08lX\n",
                          static_cast<unsigned long>(CORE_PIN7_CONFIG), static_cast<unsigned long>(CORE_PIN20_CONFIG),
                          static_cast<unsigned long>(CORE_PIN21_CONFIG), static_cast<unsigned long>(CORE_PIN23_CONFIG),
                          static_cast<unsigned long>(CORE_PIN8_CONFIG), static_cast<unsigned long>(I2S1_TCSR),
                          static_cast<unsigned long>(I2S1_RCSR));
        }
        // the codec's setup as it stands: power, routing, mutes, volumes, I2S format, clocks
        Serial.printf("sgtl DIG_POWER %04X CLK_CTRL %04X I2S_CTRL %04X SSS %04X ADCDAC %04X DAC_VOL %04X "
                      "HP_CTRL %04X ANA_CTRL %04X ANA_POWER %04X\n",
                      readCodecRegister(0x0002) & 0xFFFF, readCodecRegister(0x0004) & 0xFFFF,
                      readCodecRegister(0x0006) & 0xFFFF, readCodecRegister(0x000A) & 0xFFFF,
                      readCodecRegister(0x000E) & 0xFFFF, readCodecRegister(0x0010) & 0xFFFF,
                      readCodecRegister(0x0022) & 0xFFFF, readCodecRegister(0x0024) & 0xFFFF,
                      readCodecRegister(0x0030) & 0xFFFF);
        // "out" is what the pin is told, "level" what the pad actually reads back
        Serial.printf("pin13 mux %lu pad 0x%lx dir %lu out %lu level %lu\n", static_cast<unsigned long>(CORE_PIN13_CONFIG),
                      static_cast<unsigned long>(CORE_PIN13_PADCONFIG),
                      static_cast<unsigned long>((CORE_PIN13_DDRREG & CORE_PIN13_BITMASK) != 0),
                      static_cast<unsigned long>((CORE_PIN13_PORTREG & CORE_PIN13_BITMASK) != 0),
                      static_cast<unsigned long>((CORE_PIN13_PINREG & CORE_PIN13_BITMASK) != 0));
    }
}
