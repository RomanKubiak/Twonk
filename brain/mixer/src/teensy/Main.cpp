/// @file
/// @brief Teensy 4.1 entry point: the twonk mixer on two stacked 8x8 audio boards, and a
///        16 x 16 USB audio interface for the core.
///
/// 16 analogue inputs and outputs over one TDM link (pins 7 out, 8 in, 20 LRCLK, 21 BCLK, 23 MCLK;
/// 22 resets the codecs; I2C on 18/19 reaches them through each board's PCA9546 mux). The board
/// with the lower mux address carries channels 1 - 8; with one board, 9 - 16 are silent. USB
/// audio (../../scripture/brain/mixer/usbaudio.md): 16 channels from the core into strips 17 - 32, and outputs 17 - 32
/// to the core - analogue inputs 1 - 16 as they come in, by default. The Teensy's audio clock is
/// the master; the host follows it. The mixer (Mixer.hpp) runs in the audio interrupt; settings
/// arrive as SysEx over USB MIDI (Protocol.hpp), meters go back, and STORE keeps them in EEPROM
/// for the next power-on. The delay's memory is PSRAM (10 s stereo).
// The corrected TDM objects first: they share their include guards with the stock ones in
// Audio.h, so whichever comes first is the one built (the library's own examples do this)
#include "output_tdmA.h"
#include "input_tdmA.h"

#include <Arduino.h>
#include <Audio.h>
#include <EEPROM.h>
#include <Wire.h>

#include <cstdio>
#include <new>
#include <cstring>

#include "control_tlv320aic3104.h"

#include "Mixer.hpp"
#include "Protocol.hpp"

extern "C" uint8_t external_psram_size;   // MB of PSRAM found at start-up (the core's startup.c)

namespace {

constexpr int codecs = 8;   // four per board, two boards
constexpr float sampleRate = AUDIO_SAMPLE_RATE_EXACT;
constexpr std::size_t psramDelayFrames = static_cast<std::size_t>(10 * 48000);   // 10 s at up to 48 kHz
constexpr std::size_t fallbackDelayFrames = 16384;                                 // without PSRAM
/// The board's outputs come out phase-reversed (its notes say to swap the output pins): put
/// right here, so the wings are wired as labelled.
constexpr bool outputsInverted = true;

/// @brief The mixer as an audio library object: a block for each strip in, each output out.
class MixerNode : public AudioStream {
public:
    MixerNode() : AudioStream(gmix::stripCount, queue) {}
    gmix::Mixer* mixer = nullptr;   ///< nothing is mixed until it is set (setup() fills it first)
    void update() override
    {
        audio_block_t* in[gmix::stripCount];
        for (int i = 0; i < gmix::stripCount; ++i) in[i] = receiveReadOnly(i);
        if (mixer) {
            for (int c = 0; c < gmix::stripCount; ++c)
                for (int i = 0; i < AUDIO_BLOCK_SAMPLES; ++i) inF[c][i] = in[c] ? in[c]->data[i] * (1.0f / 32768.0f) : 0.0f;
            const float* ip[gmix::stripCount];
            float* op[gmix::outputCount];
            for (int c = 0; c < gmix::stripCount; ++c) ip[c] = inF[c];
            for (int o = 0; o < gmix::outputCount; ++o) op[o] = outF[o];
            mixer->process(ip, op, AUDIO_BLOCK_SAMPLES);
            for (int o = 0; o < gmix::outputCount; ++o) {
                audio_block_t* b = allocate();
                if (!b) continue;
                // the analogue outputs are put right (see outputsInverted); the USB ones are not inverted
                const float scale = o < gmix::analogCount && outputsInverted ? -32768.0f : 32768.0f;
                for (int i = 0; i < AUDIO_BLOCK_SAMPLES; ++i) {
                    const float v = outF[o][i] * scale;
                    b->data[i] = static_cast<int16_t>(v > 32767.0f ? 32767 : (v < -32768.0f ? -32768 : v));
                }
                transmit(b, o);
                release(b);
            }
        }
        for (auto* b : in) if (b) release(b);
    }
private:
    audio_block_t* queue[gmix::stripCount];
    float inF[gmix::stripCount][AUDIO_BLOCK_SAMPLES];
    float outF[gmix::outputCount][AUDIO_BLOCK_SAMPLES];
};

AudioInputTDM_A tdmIn;
AudioInputUSB usbIn;                      // the core's 16 channels
MixerNode node;
AudioOutputTDM_A tdmOut;
AudioOutputUSB usbOut(gmix::usbCount);    // 16 channels to the core
AudioConnection* cords[gmix::stripCount + gmix::outputCount];
AudioControlTLV320AIC3104 aic(codecs, true, AICMODE_TDM, static_cast<long>(sampleRate));

DMAMEM gmix::Mixer mixer;   // 200 KB (the reverb's lines): OCRAM
/// On the first PSRAM chip only (it starts at 0x70000000; the 3.84 MB fit in its 8 MB): this
/// Teensy's second chip fails, so nothing goes past 0x70800000 however much the core reports.
EXTMEM float psramDelay[2][psramDelayFrames];
static_assert(sizeof(psramDelay) <= (8u << 20), "the delay must stay on the first PSRAM chip");
DMAMEM float fallbackDelay[2][fallbackDelayFrames];

int boards = 0;
/// Every address that answered on the I2C bus after the reset (the muxes are 0x70 - 0x77): a
/// board missing tells apart from one at the wrong address or held in reset.
char i2cSeen[96] = "";
/// Whether the codecs came up: a board found and every codec answering its set-up. The LED
/// (pin 13, free of the TDM pins) says it without a serial port: a heartbeat when they did, a
/// fast blink when not.
bool initOk = false;
bool fromEeprom = false;
std::size_t delayFrames = 0;

/// @brief Whether the delay's PSRAM holds what is written: a pattern every 64 bytes, the cache
///        flushed so it is read back from the chip. A bad chip then costs the long delay, not
///        a delay full of noise.
bool psramWorks()
{
    auto* words = reinterpret_cast<volatile std::uint32_t*>(psramDelay);
    const std::size_t count = sizeof(psramDelay) / 4;
    for (std::size_t i = 0; i < count; i += 16) words[i] = static_cast<std::uint32_t>(i * 2654435761u);
    arm_dcache_flush_delete(psramDelay, sizeof(psramDelay));
    for (std::size_t i = 0; i < count; i += 16)
        if (words[i] != static_cast<std::uint32_t>(i * 2654435761u)) return false;
    return true;
}

// --- EEPROM: a magic word, then every parameter's 14-bit value in a fixed order --------------
constexpr std::uint32_t eepromMagic = 0x474D3032;   // "GM02": 32 strips and outputs

template <typename F> void eachParam(F f)
{
    for (int ch = 0; ch < gmix::stripCount; ++ch)
        for (int p = 0; p < gmix::inputParamCount; ++p) f(static_cast<std::uint8_t>(gmix::targetInput + ch), static_cast<std::uint8_t>(p));
    for (int p = 0; p < gmix::delayParamCount; ++p) f(gmix::targetDelay, static_cast<std::uint8_t>(p));
    for (int p = 0; p < gmix::reverbParamCount; ++p) f(gmix::targetReverb, static_cast<std::uint8_t>(p));
    for (int p = 0; p < gmix::masterParamCount; ++p) f(gmix::targetMaster, static_cast<std::uint8_t>(p));
    for (int o = 0; o < gmix::outputCount; ++o)
        for (int p = 0; p < gmix::outputParamCount; ++p) f(static_cast<std::uint8_t>(gmix::targetOutput + o), static_cast<std::uint8_t>(p));
}

void storeSettings()
{
    int at = 0;
    EEPROM.put(at, eepromMagic);
    at += 4;
    eachParam([&](std::uint8_t t, std::uint8_t i) {
        const auto v = static_cast<std::uint16_t>(mixer.raw(t, i));
        std::uint16_t old;
        EEPROM.get(at, old);
        if (old != v) EEPROM.put(at, v);   // only what changed: the flash wears
        at += 2;
    });
}

bool loadSettings()   // before the audio runs the mixer: applied directly
{
    std::uint32_t magic = 0;
    EEPROM.get(0, magic);
    if (magic != eepromMagic) return false;
    int at = 4;
    eachParam([&](std::uint8_t t, std::uint8_t i) {
        std::uint16_t v;
        EEPROM.get(at, v);
        mixer.apply(t, i, v);
        at += 2;
    });
    return true;
}

// --- the codecs' own settings ----------------------------------------------------------------

/// @brief Input @p ch's PGA (the codec's analogue gain) to what the mixer holds for it.
void applyPga(int ch)
{
    const float db = gmix::toValue(gmix::inputParams[gmix::inPga], mixer.raw(static_cast<std::uint8_t>(ch), gmix::inPga));
    aic.gain(db, static_cast<int8_t>(ch & 1), static_cast<int8_t>(ch / 2));   // channel 0 left, 1 right; codec = pair
}

// --- MIDI --------------------------------------------------------------------------------------

void sendSysEx(const std::uint8_t* bytes, std::size_t n) { usbMIDI.sendSysEx(static_cast<uint32_t>(n), bytes, true); }

void sendStatus()
{
    gmix::proto::Status s;
    s.boards = static_cast<std::uint8_t>(boards);
    s.kHz = static_cast<std::uint8_t>(std::lround(sampleRate / 1000.0f));
    s.cpu = static_cast<std::uint8_t>(std::min(127.0f, AudioProcessorUsageMax()));
    s.psramMb = static_cast<std::uint8_t>(std::min<int>(127, external_psram_size));
    s.stored = fromEeprom ? 1 : 0;
    std::uint8_t buf[16];
    sendSysEx(buf, gmix::proto::buildStatus(buf, s));
}

void setParam(std::uint8_t target, std::uint8_t index, int raw, bool echo)
{
    if (!gmix::spec(target, index)) return;
    mixer.post(target, index, raw);
    if (target < gmix::analogCount && index == gmix::inPga) {   // hardware: straight to the codec
        // the mixer's copy changes at its next block; the codec reads the value posted
        const float db = gmix::toValue(gmix::inputParams[gmix::inPga], raw);
        aic.gain(db, static_cast<int8_t>(target & 1), static_cast<int8_t>(target / 2));
    }
    if (echo) {
        std::uint8_t buf[12];
        sendSysEx(buf, gmix::proto::buildSet(buf, target, index, raw));
    }
}

/// When the core last sent a message: the meters go out only for 5 s after it.
elapsedMillis sinceHost = 1u << 30;

void onSysEx(const uint8_t* data, uint16_t length, bool complete)
{
    if (!complete) return;   // the messages are short: one piece each
    gmix::proto::Message m;
    if (!gmix::proto::parse(data, length, m)) return;
    sinceHost = 0;
    switch (m.command) {
        case gmix::proto::set: setParam(m.target, m.index, m.raw, true); break;
        case gmix::proto::dump: {
            std::uint8_t buf[12];
            eachParam([&](std::uint8_t t, std::uint8_t i) { sendSysEx(buf, gmix::proto::buildSet(buf, t, i, mixer.raw(t, i))); });
            sendStatus();
            break;
        }
        case gmix::proto::store: storeSettings(); fromEeprom = true; sendStatus(); break;
        case gmix::proto::hello: sendStatus(); break;
        default: break;
    }
}

/// Hands-on control from any MIDI controller: input n on MIDI channel n.
void onControlChange(uint8_t channel, uint8_t cc, uint8_t value)
{
    const auto target = static_cast<std::uint8_t>((channel - 1) & 15);
    const int raw = value * gmix::rawMax / 127;
    switch (cc) {
        case 7: setParam(target, gmix::inGain, raw, true); break;
        case 10: setParam(target, gmix::inPan, raw, true); break;
        case 91: setParam(target, gmix::inSendReverb, raw, true); break;
        case 93: setParam(target, gmix::inSendDelay, raw, true); break;
        default: break;
    }
}

}  // namespace

void setup()
{
    pinMode(LED_BUILTIN, OUTPUT);
    digitalWriteFast(LED_BUILTIN, HIGH);   // on through the set-up
    Serial.begin(115200);
    // a moment for the port to be opened, so the start-up lines (and why the last run ended)
    // are seen; with nobody listening it goes on after 2 s
    while (!Serial && millis() < 2000) {}
    // why this run started, always (CrashReport only speaks when a fault handler left data: a CPU
    // lockup, a watchdog or a power dip leave none). Read before CrashReport, which may clear it.
    const std::uint32_t srsr = SRC_SRSR, gpr5 = SRC_GPR5;
    Serial.printf("setup: reset cause 0x%03lX:%s%s%s%s%s\n", static_cast<unsigned long>(srsr),
                  (srsr & 1u) ? " power-on or reset pin (a supply dip shows as this)" : "",
                  (srsr & SRC_SRSR_LOCKUP_SYSRESETREQ) ? (gpr5 == 0x0BAD00F1 ? " reboot after a fault" : " software reset or CPU lockup") : "",
                  (srsr & SRC_SRSR_WDOG_RST_B) ? " watchdog 1/2" : "", (srsr & SRC_SRSR_WDOG3_RST_B) ? " watchdog 3" : "",
                  (srsr & SRC_SRSR_TEMPSENSE_RST_B) ? " temperature" : "");
    SRC_SRSR = srsr;   // write-1-to-clear: the next run reports only its own cause
    if (CrashReport) Serial.print(CrashReport);
    Serial.println("setup: audio memory");
    // 32 strips in, 32 outputs, the TDM drivers' own, and the USB rings (a few blocks a channel each way)
    AudioMemory(64 + gmix::usbCount * (USBAudioInInterface::ringRxBufferSize + USBAudioOutInterface::ringTxBufferSize));

    // the delay on PSRAM when there is some (a chip the core found at start-up)
    Serial.printf("setup: psram %u MB, testing\n", static_cast<unsigned>(external_psram_size));
    float* dl = fallbackDelay[0];
    float* dr = fallbackDelay[1];
    delayFrames = fallbackDelayFrames;
    const bool psramOk = external_psram_size >= 8 && psramWorks();
    if (!psramOk && external_psram_size >= 8) Serial.println("setup: PSRAM failed its test - the short delay instead");
    if (psramOk) {
        dl = psramDelay[0];
        dr = psramDelay[1];
        delayFrames = psramDelayFrames;
    }
    Serial.println("setup: mixer");
    // DMAMEM is not loaded at boot: an object placed there starts as whatever the RAM held, its
    // member initialisers never applied (the delay read a garbage time and faulted). Build it here.
    new (&mixer) gmix::Mixer;
    mixer.init(sampleRate, dl, dr, delayFrames);   // clears the delay memory, sets every default
    fromEeprom = loadSettings();

    Serial.println("setup: codecs (reset on pin 22, the muxes)");
    Wire.begin();
    Wire.setClock(400000);
    boards = aic.begin();   // resets the codecs and muxes (pin 22), finds the boards
    for (std::uint8_t a = 1; a < 127; a++) {   // who answers after the reset, for the status line
        Wire.beginTransmission(a);
        if (Wire.endTransmission() == 0 && std::strlen(i2cSeen) + 6 < sizeof i2cSeen) {
            char one[8];
            std::snprintf(one, sizeof one, " 0x%02X", a);
            std::strcat(i2cSeen, one);
        }
    }
    Serial.printf("setup: %d board(s) found, i2c:%s\n", boards, i2cSeen[0] ? i2cSeen : " nothing");
    aic.listMuxes();
    Serial.println("setup: codecs enable");
    aic.inputMode(AIC_DIFF);   // differential for single-ended sources too: the board notes say so
    initOk = boards > 0;
    if (!aic.enable()) {
        Serial.println("setup: a codec did not answer");
        initOk = false;
    }
    aic.volume(1.0f, CH_BOTH, AIC_ALL_CODECS);   // enable() leaves the DACs muted; levels are the mixer's
    aic.adcHPF(10);                               // DC out of the inputs (10 Hz)
    for (int ch = 0; ch < gmix::analogCount; ++ch) applyPga(ch);

    Serial.println("setup: audio connections");
    int cord = 0;
    for (int i = 0; i < gmix::analogCount; ++i) cords[cord++] = new AudioConnection(tdmIn, i, node, i);
    for (int i = 0; i < gmix::usbCount; ++i) cords[cord++] = new AudioConnection(usbIn, i, node, gmix::analogCount + i);
    for (int o = 0; o < gmix::analogCount; ++o) cords[cord++] = new AudioConnection(node, o, tdmOut, o);
    for (int o = 0; o < gmix::usbCount; ++o) cords[cord++] = new AudioConnection(node, gmix::analogCount + o, usbOut, o);
    node.mixer = &mixer;   // from here the interrupt mixes

    usbMIDI.setHandleSystemExclusive(onSysEx);
    usbMIDI.setHandleControlChange(onControlChange);
    Serial.printf("setup: %s\n", initOk ? "ok" : "FAILED (no board, or a codec did not answer)");
    Serial.printf("setup: %d board(s), %.0f Hz, psram %u MB, delay %.1f s, settings %s\n", boards, static_cast<double>(sampleRate),
                  static_cast<unsigned>(external_psram_size), static_cast<double>(delayFrames) / sampleRate,
                  fromEeprom ? "from EEPROM" : "defaults");
}

/// @brief The LED: a heartbeat (two short pulses a second) when the set-up succeeded, a fast
///        blink (5 a second) when it did not.
void blinkLed()
{
    const std::uint32_t t = millis();
    bool on;
    if (initOk) {
        const std::uint32_t p = t % 1000;
        on = p < 60 || (p >= 200 && p < 260);
    } else {
        on = (t % 200) < 100;
    }
    digitalWriteFast(LED_BUILTIN, on ? HIGH : LOW);
}

void loop()
{
    while (usbMIDI.read()) {}
    blinkLed();

    static elapsedMillis meterClock, statusClock;
    if (meterClock >= 33 && sinceHost < 5000) {   // the meters, about 30 a second, while the core asks
        meterClock = 0;
        float in[gmix::stripCount], out[gmix::outputCount], gr[gmix::stripCount];
        for (int i = 0; i < gmix::stripCount; ++i) { in[i] = mixer.inputPeak(i); gr[i] = mixer.gainReduction(i); }
        for (int o = 0; o < gmix::outputCount; ++o) out[o] = mixer.outputPeak(o);
        std::uint8_t buf[gmix::proto::metersLength];
        sendSysEx(buf, gmix::proto::buildMeters(buf, in, out, gr));
    }
    if (statusClock >= 5000 && Serial) {   // only to an open port: nothing queued for nobody
        statusClock = 0;
        Serial.printf("cpu %.1f%% max %.1f%%  blocks %d/%d  boards %d %s  i2c:%s  usb buffered: from the core %.0f, to it %.0f samples\n",
                      static_cast<double>(AudioProcessorUsage()), static_cast<double>(AudioProcessorUsageMax()), AudioMemoryUsage(),
                      AudioMemoryUsageMax(), boards, initOk ? "ok" : "FAILED", i2cSeen[0] ? i2cSeen : " nothing",
                      static_cast<double>(usbIn.getBufferedSamplesSmooth()), static_cast<double>(usbOut.getBufferedSamplesSmooth()));
    }
}
