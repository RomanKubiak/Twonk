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

#include "Diagnostics.hpp"

#include "Mixer.hpp"
#include "Protocol.hpp"

extern "C" uint8_t external_psram_size;   // MB of PSRAM found at start-up (the core's startup.c)

namespace {

diag::Levels levels;             // the serial port's LEVELS command
volatile int toneOutput = -1;    // ... and TONE: the analogue output that plays the test tone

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
        if (levels.running)
            for (int c = 0; c < gmix::analogCount; ++c) levels.add(c, in[c] ? in[c]->data : nullptr, AUDIO_BLOCK_SAMPLES);
        if (mixer) {
            for (int c = 0; c < gmix::stripCount; ++c)
                for (int i = 0; i < AUDIO_BLOCK_SAMPLES; ++i) inF[c][i] = in[c] ? in[c]->data[i] * (1.0f / 32768.0f) : 0.0f;
            const float* ip[gmix::stripCount];
            float* op[gmix::outputCount];
            for (int c = 0; c < gmix::stripCount; ++c) ip[c] = inF[c];
            for (int o = 0; o < gmix::outputCount; ++o) op[o] = outF[o];
            mixer->process(ip, op, AUDIO_BLOCK_SAMPLES);
            if (const int t = toneOutput; t >= 0)   // 440 Hz at -20 dBFS instead of what it plays
                for (int i = 0; i < AUDIO_BLOCK_SAMPLES; ++i) {
                    outF[t][i] = 0.1f * sinf(tonePhase);
                    tonePhase += 2.0f * 3.14159265f * 440.0f / sampleRate;
                    if (tonePhase > 6.2831853f) tonePhase -= 6.2831853f;
                }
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
    float tonePhase = 0.0f;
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
int codecsOk = 0;         ///< codecs that answer and hold the set-up they were given
unsigned muxesSeen = 0;   ///< the boards that answered at the last look, a bit each from 0x70
bool statusOn = true;     ///< the status line every 5 s
/// Whether the codecs came up: a board found and every codec holding its set-up, read back (the
/// library's own enable() says true whatever happens). The LED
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

void applyPga(int ch);

/// @brief Find the boards and set their codecs up, saying what is found on the way. At the start,
///        and again on the serial port's RESET (the outputs drop out meanwhile).
void setUpCodecs()
{
    diag::resetBoards();
    diag::scan(400000);
    diag::scan(100000);   // a marginal bus (weak pull-ups, long wires) works here and not at 400
    diag::muxes();
    // the library asks each address once and believes a glitch: again until it finds what answers
    const int real = __builtin_popcount(diag::muxesNow());
    for (int i = 0; i < 10; ++i)
        if ((boards = aic.begin()) == real) break;   // the boards, the lowest address the first
    if (boards != real) {
        Serial.printf("setup: the library finds %d board(s), %d answer reliably\n", boards, real);
        boards = std::min(boards, real);
    }
    diag::giveBack(aic);
    aic.inputMode(AIC_DIFF);   // differential for single-ended sources too: the board notes say so
    if (boards > 0) aic.enable();   // always true: what came of it is read back below
    aic.volume(1.0f, CH_BOTH, AIC_ALL_CODECS);   // enable() leaves the DACs muted; levels are the mixer's
    aic.adcHPF(10);                               // DC out of the inputs (10 Hz)
    for (int ch = 0; ch < gmix::analogCount; ++ch) applyPga(ch);
    delay(20);   // the converters power up
    codecsOk = diag::registers(aic, std::min(boards * 4, codecs), true);
    muxesSeen = diag::muxesNow();
    initOk = boards > 0 && codecsOk == boards * 4;
    Serial.printf("setup: %s - %d board(s), %d of %d codecs up\n", initOk ? "ok" : "FAILED", boards, codecsOk, boards * 4);
    if (boards == 1)
        Serial.println("setup: one board only. A second one that is plugged in has the same address (they then look like one), an open address jumper, or no power");
}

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

/// @brief The Teensy's serial number, as its USB name has it.
std::uint32_t teensySerial()
{
    const std::uint32_t n = HW_OCOTP_MAC0 & 0xFFFFFFu;
    return n < 10000000u ? n * 10u : n;
}

void setup()
{
    pinMode(LED_BUILTIN, OUTPUT);
    digitalWriteFast(LED_BUILTIN, HIGH);   // on through the set-up
    Serial.begin(115200);
    // a moment for the port to be opened, so the start-up lines (and why the last run ended)
    // are seen; with nobody listening it goes on after 2 s
    while (!Serial && millis() < 2000) {}
    Serial.printf("\nsetup: twonk mixer, built " __DATE__ " " __TIME__ ", Teensy %lu, %lu MHz, %.0f C\n", static_cast<unsigned long>(teensySerial()),
                  static_cast<unsigned long>(F_CPU_ACTUAL / 1000000u), static_cast<double>(tempmonGetTemp()));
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

    Serial.println("setup: boards and codecs");
    diag::lines();
    Wire.begin();
    Wire.setClock(400000);
    setUpCodecs();

    Serial.println("setup: audio connections");
    int cord = 0;
    for (int i = 0; i < gmix::analogCount; ++i) cords[cord++] = new AudioConnection(tdmIn, i, node, i);
    for (int i = 0; i < gmix::usbCount; ++i) cords[cord++] = new AudioConnection(usbIn, i, node, gmix::analogCount + i);
    for (int o = 0; o < gmix::analogCount; ++o) cords[cord++] = new AudioConnection(node, o, tdmOut, o);
    for (int o = 0; o < gmix::usbCount; ++o) cords[cord++] = new AudioConnection(node, gmix::analogCount + o, usbOut, o);
    node.mixer = &mixer;   // from here the interrupt mixes

    usbMIDI.setHandleSystemExclusive(onSysEx);
    usbMIDI.setHandleControlChange(onControlChange);
    Serial.printf("setup: done: %d board(s), %.0f Hz, psram %u MB, delay %.1f s, settings %s\n", boards, static_cast<double>(sampleRate),
                  static_cast<unsigned>(external_psram_size), static_cast<double>(delayFrames) / sampleRate,
                  fromEeprom ? "from EEPROM" : "defaults");
    Serial.println("setup: send ? for the debug commands");
}

/// @brief The serial port's commands, a line each: the whole word or its first letter, "t3" for a
///        tone. Anything else is passed over in silence: a terminal in echo mode (Linux opens a
///        port so) sends back every line printed here.
void command(const char* line)
{
    int number = 0;
    char what = 0;
    for (const char* word : {"scan", "codecs", "levels", "reset", "quiet", "?"})
        if (strcasecmp(line, word) == 0 || (tolower(line[0]) == word[0] && line[1] == 0)) what = word[0];
    if (tolower(line[0]) == 't' && isdigit(static_cast<unsigned char>(line[1])) && std::strlen(line) <= 3) {
        what = 't';
        number = atoi(line + 1);
    }
    if (!what) return;
    Serial.printf("> %s\n", line);
    switch (what) {
        case 's':   // the bus, the boards: the audio goes on
            Wire.end();
            diag::lines();
            Wire.begin();
            diag::scan(400000);
            diag::scan(100000);
            diag::muxes();
            diag::giveBack(aic);   // (a line that is down has the boards reset to test it: r sets them up)
            break;
        case 'c': codecsOk = diag::registers(aic, std::min(boards * 4, codecs), true); break;
        case 'l': levels.start(); break;   // printed by loop() when a second is gathered
        case 't':
            if (number < 1 || number > gmix::analogCount) {
                Serial.println("tone: t1 to t16");
                break;
            }
            Serial.printf("tone: 440 Hz at -20 dBFS on output %d for 3 s, and the inputs meanwhile\n", number);
            toneOutput = number - 1;
            break;
        case 'r':
            Serial.println("reset: the boards, all set up again");
            setUpCodecs();
            break;
        case 'q':
            statusOn = !statusOn;
            Serial.printf("status line %s\n", statusOn ? "on" : "off");
            break;
        default:
            Serial.println("commands: s(can) the I2C bus and boards | c(odecs) registers | l(evels) of the inputs | t<n> test tone on output n | "
                           "r(eset) the boards and set them up again | q(uiet) the status line on/off");
    }
}

/// @brief Take the commands as they come, and finish what takes time (a second of levels, a tone).
void serialPort()
{
    static char line[24];
    static std::size_t length = 0;
    static bool tooLong = false;
    static elapsedMillis sinceByte;
    while (Serial.available()) {
        const int b = Serial.read();
        sinceByte = 0;
        if (b == '\n' || b == '\r') {
            line[length] = 0;
            if (length && !tooLong) command(line);
            length = 0;
            tooLong = false;
        } else if (length + 1 >= sizeof line) {
            tooLong = true;   // no command: passed over to its end
            line[0] = ' ';
        } else if (b >= ' ' && b < 127) {
            line[length++] = static_cast<char>(b);
        }
    }
    if (length && sinceByte > 500) {   // a terminal that sends no line end
        line[length] = 0;
        length = 0;
        if (!tooLong) command(line);
        tooLong = false;
    }
    static elapsedMillis sinceStart;
    static bool gathering = false;
    static int tone = -1;
    if (toneOutput != tone) {   // a tone began: half a second for it to settle, then the levels
        tone = toneOutput;
        sinceStart = 0;
        gathering = false;
    }
    if (tone >= 0 && !levels.running && sinceStart > 500 && sinceStart < 1500) levels.start();
    if (levels.running && !gathering) {
        gathering = true;
        if (tone < 0) sinceStart = 0;
    }
    if (gathering && sinceStart > (tone >= 0 ? 2500u : 1000u)) {
        gathering = false;
        levels.print(boards);
    }
    if (tone >= 0 && sinceStart > 3000) {
        toneOutput = tone = -1;
        Serial.println("tone: off");
    }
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
    serialPort();

    static elapsedMillis meterClock, statusClock;
    if (meterClock >= 33 && sinceHost < 5000) {   // the meters, about 30 a second, while the core asks
        meterClock = 0;
        float in[gmix::stripCount], out[gmix::outputCount], gr[gmix::stripCount];
        for (int i = 0; i < gmix::stripCount; ++i) { in[i] = mixer.inputPeak(i); gr[i] = mixer.gainReduction(i); }
        for (int o = 0; o < gmix::outputCount; ++o) out[o] = mixer.outputPeak(o);
        std::uint8_t buf[gmix::proto::metersLength];
        sendSysEx(buf, gmix::proto::buildMeters(buf, in, out, gr));
    }
    if (statusClock >= 5000) {
        statusClock = 0;
        // the boards now: one that comes loose, or answers late, is said at once
        const unsigned now = diag::muxesNow();
        for (int m = 0; m < diag::muxCount; ++m)
            if ((now ^ muxesSeen) >> m & 1u)
                Serial.printf("board 0x%02X %s\n", diag::firstMux + m, now >> m & 1u ? "answers now: r sets it up" : "STOPPED ANSWERING");
        muxesSeen = now;
        if (statusOn && Serial) {   // only to an open port: nothing queued for nobody
            char there[8 * 5 + 1] = "";
            for (int m = 0; m < diag::muxCount; ++m)
                if (now >> m & 1u) std::snprintf(there + std::strlen(there), sizeof there - std::strlen(there), " 0x%02X", diag::firstMux + m);
            Serial.printf("cpu %.1f%% max %.1f%%  blocks %d/%d  boards %d (now:%s)  codecs %d/%d %s  usb buffered: from the core %.0f, to it %.0f samples\n",
                          static_cast<double>(AudioProcessorUsage()), static_cast<double>(AudioProcessorUsageMax()), AudioMemoryUsage(),
                          AudioMemoryUsageMax(), boards, there[0] ? there : " none", codecsOk, boards * 4, initOk ? "ok" : "FAILED",
                          static_cast<double>(usbIn.getBufferedSamplesSmooth()), static_cast<double>(usbOut.getBufferedSamplesSmooth()));
        }
    }
}
