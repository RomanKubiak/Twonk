#pragma once

#include <Arduino.h>
#include <Wire.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "control_tlv320aic3104.h"

/// @file Diagnostics.hpp
/// @brief What the mixer says about its boards on the serial port: the I2C lines, who answers on
///        the bus and how often, each board's mux, each codec's registers, the input levels.
///
/// The probes talk to the bus themselves and leave every mux closed; the codec library remembers
/// which mux channel it last opened, so @ref diag::giveBack has to follow them.
namespace diag {

constexpr std::uint8_t firstMux = 0x70, muxCount = 8;   ///< PCA9546: 0x70 + its A2 A1 A0 jumpers
constexpr std::uint8_t codecAddress = 0x18;             ///< every TLV320AIC3104, behind its mux channel
constexpr int sdaPin = 18, sclPin = 19, resetPin = 22;
constexpr int tries = 20;

/// @brief How many of @p n tries address @p a acknowledges.
inline int answers(std::uint8_t a, int n)
{
    int got = 0;
    for (int i = 0; i < n; ++i) {
        Wire.beginTransmission(a);
        if (Wire.endTransmission() == 0) ++got;
        delayMicroseconds(5);
    }
    return got;
}

/// @brief The boards' muxes that answer now, as bits (bit 0: 0x70): all of three tries.
inline unsigned muxesNow()
{
    unsigned bits = 0;
    for (int m = 0; m < muxCount; ++m)
        if (answers(static_cast<std::uint8_t>(firstMux + m), 3) == 3) bits |= 1u << m;
    return bits;
}

/// @brief The voltage the Teensy's 22k pull-up lifts @p pin to.
inline float liftedTo(int pin)
{
    pinMode(pin, INPUT_PULLUP);
    delay(2);
    analogReadResolution(12);
    return static_cast<float>(analogRead(pin)) * 3.3f / 4095.0f;
}

/// @brief One I2C line at rest, as a voltage against the Teensy's own 100k pull-down, and how
///        long it takes to rise after it is let go.
inline void line(const char* name, int pin)
{
    pinMode(pin, INPUT_PULLDOWN);
    delay(1);
    analogReadResolution(12);
    float low = 4.0f, high = 0.0f;
    for (int i = 0; i < 200; ++i) {
        const float v = static_cast<float>(analogRead(pin)) * 3.3f / 4095.0f;
        low = std::min(low, v);
        high = std::max(high, v);
    }
    pinMode(pin, OUTPUT_OPENDRAIN);
    digitalWriteFast(pin, LOW);
    delayMicroseconds(20);
    noInterrupts();
    const std::uint32_t from = ARM_DWT_CYCCNT;
    digitalWriteFast(pin, HIGH);   // let go
    while (!digitalReadFast(pin) && ARM_DWT_CYCCNT - from < F_CPU_ACTUAL / 20000u) {}
    const std::uint32_t took = ARM_DWT_CYCCNT - from;
    interrupts();
    const bool rose = digitalReadFast(pin);
    pinMode(pin, INPUT);
    const double ns = static_cast<double>(took) * 1e9 / static_cast<double>(F_CPU_ACTUAL);
    Serial.printf("i2c lines: %s (pin %d) rests at %.2f - %.2f V, ", name, pin, static_cast<double>(low), static_cast<double>(high));
    if (rose) Serial.printf("rises in %.0f ns", ns);
    else Serial.print("does not rise in 50 us");
    Serial.println(low > 3.0f ? ": pulled up, as with a powered board" : (high < 0.5f ? ": NOT PULLED UP" : ": WEAK or disturbed"));
    if (low > 3.0f) return;
    // open, or held? The Teensy's own 22k pull-up lifts an open line all the way, and one that is
    // held or shorted to ground hardly at all; a chip that holds it lets go in reset
    const float up = liftedTo(pin);
    digitalWriteFast(resetPin, LOW);
    const float reset = liftedTo(pin);
    digitalWriteFast(resetPin, HIGH);
    delay(5);
    pinMode(pin, INPUT);
    Serial.printf("i2c lines: %s with the Teensy's own pull-up: %.2f V, and with the boards in reset: %.2f V: %s\n", name, static_cast<double>(up),
                  static_cast<double>(reset),
                  up > 3.0f ? "OPEN - the pin reaches no pull-up: a bad contact or joint, or R4 (SCL) / R6 (SDA) missing"
                            : (reset > 3.0f ? "HELD LOW by a chip on a board (it lets go in reset)"
                                            : "HELD LOW - a short to ground, or a chip without power (or this pin of the Teensy)"));
}

/// @brief Both lines. Takes the pins from Wire: begin it again after.
inline void lines()
{
    pinMode(resetPin, OUTPUT);
    digitalWriteFast(resetPin, HIGH);
    line("SDA", sdaPin);
    line("SCL", sclPin);
}

/// @brief Pulse the boards' reset (pin 22), and say whether it reaches them: a mux held in reset
///        does not answer.
inline void resetBoards()
{
    pinMode(resetPin, OUTPUT);
    digitalWriteFast(resetPin, HIGH);
    delay(2);
    const unsigned before = muxesNow();
    digitalWriteFast(resetPin, LOW);
    delay(1);
    const unsigned held = muxesNow();
    digitalWriteFast(resetPin, HIGH);
    delay(5);
    const unsigned after = muxesNow();
    for (int m = 0; m < muxCount; ++m) {
        const unsigned bit = 1u << m;
        if (!((before | held | after) & bit)) continue;
        Serial.printf("reset: mux 0x%02X %s before, %s while held (pin 22 low), %s after%s\n", firstMux + m, before & bit ? "answers" : "silent",
                      held & bit ? "ANSWERS" : "silent", after & bit ? "answers" : "SILENT", held & bit ? " - the reset does not reach this board" : "");
    }
    if (!(before | held | after)) Serial.println("reset: no mux answers, before or after");
}

/// @brief Ask every address, then each that answered @ref tries times: a device answers every
///        time, a glitch once.
inline void scan(std::uint32_t hz)
{
    Wire.setClock(hz);
    Serial.printf("i2c scan at %lu kHz:", static_cast<unsigned long>(hz / 1000));
    int found = 0, glitches = 0;
    for (std::uint8_t a = 1; a < 127; ++a) {
        if (answers(a, 2) == 0) continue;
        const int got = answers(a, tries);
        if (got <= tries / 10) {
            ++glitches;
            continue;
        }
        Serial.printf(" 0x%02X %d/%d%s", a, got, tries, got == tries ? "" : " (UNRELIABLE)");
        ++found;
    }
    if (!found) Serial.print(" nothing answers");
    if (glitches) Serial.printf(", %d addresses answered once by chance: SDA is disturbed", glitches);
    Serial.println();
    Wire.setClock(400000);
}

/// @brief Every board address: whether its mux answers and takes a channel mask, and which of
///        the four codecs answer behind it. Leaves every mux closed.
inline void muxes()
{
    for (int m = 0; m < muxCount; ++m) {   // all closed first: one codec at a time on the bus
        Wire.beginTransmission(static_cast<std::uint8_t>(firstMux + m));
        Wire.write(static_cast<std::uint8_t>(0));
        Wire.endTransmission();
    }
    for (int m = 0; m < muxCount; ++m) {
        const auto a = static_cast<std::uint8_t>(firstMux + m);
        const int got = answers(a, tries);
        if (got == 0) {
            if (m < 2) Serial.printf("board 0x%02X (A2 A1 A0 = 0 0 %d): no answer\n", a, m);
            continue;
        }
        Serial.printf("board 0x%02X (A2 A1 A0 = %d %d %d): mux %d/%d", a, m >> 2 & 1, m >> 1 & 1, m & 1, got, tries);
        for (int c = 0; c < 4; ++c) {
            const auto mask = static_cast<std::uint8_t>(1u << c);
            Wire.beginTransmission(a);
            Wire.write(mask);
            const bool took = Wire.endTransmission() == 0;
            delayMicroseconds(50);
            const int back = Wire.requestFrom(a, static_cast<std::uint8_t>(1)) == 1 ? Wire.read() & 0x0F : -1;
            const int codec = answers(codecAddress, tries);
            Serial.printf(", codec %d %s", c + 1, codec == tries ? "ok" : (codec == 0 ? "NO ANSWER" : "UNRELIABLE"));
            if (codec != tries) Serial.printf(" (%d/%d)", codec, tries);
            if (!took || back != mask) Serial.printf(" [the mux did not open: read back %d, wrote %d]", back, mask);
        }
        Wire.beginTransmission(a);
        Wire.write(static_cast<std::uint8_t>(0));
        Wire.endTransmission();
        delayMicroseconds(50);
        if (const int open = answers(codecAddress, 3)) Serial.printf(", a codec answers with the mux closed (%d/3)", open);
        Serial.println();
    }
}

/// @brief Make the codec library open a mux channel again, whatever it remembers.
inline void giveBack(AudioControlTLV320AIC3104& aic)
{
    aic.muxDecode(0);
    aic.muxDecode(1);
}

/// @brief Each codec's registers as they are now, and what they say. @return how many of the
///        @p count answer and hold the TDM slot they were given.
inline int registers(AudioControlTLV320AIC3104& aic, int count, bool print)
{
    int good = 0;
    for (int c = 0; c < count; ++c) {
        const auto n = static_cast<std::uint8_t>(c);
        const int slot = aic.readRegister(10, n);
        const int want = (c * 2 * 16 + AIC_FIRST_SLOT + AIC_TDM_OFFSET) & 0xFF;
        const bool ok = slot == want;
        if (ok) ++good;
        if (!print) continue;
        Serial.printf("codec %d (ch %2d-%2d): ", c + 1, c * 2 + 1, c * 2 + 2);
        if (slot < 0) {
            Serial.println("NO ANSWER");
            continue;
        }
        const auto r = [&](std::uint8_t reg) { return aic.readRegister(reg, n) & 0xFF; };
        const int adc = r(36), power = r(94);
        Serial.printf("TDM offset %d%s, ADC L %s R %s, DAC L %s R %s, PGA L %s%.1f R %s%.1f dB\n", slot, ok ? "" : " (WRONG)",
                      adc & 0x40 ? "on" : "OFF", adc & 0x04 ? "on" : "OFF", power & 0x80 ? "on" : "OFF", power & 0x40 ? "on" : "OFF",
                      r(15) & 0x80 ? "muted " : "", static_cast<double>(r(15) & 0x7F) * 0.5, r(16) & 0x80 ? "muted " : "",
                      static_cast<double>(r(16) & 0x7F) * 0.5);
        Serial.print("   regs");
        for (const std::uint8_t reg : {2, 3, 7, 8, 9, 10, 12, 15, 16, 19, 22, 36, 37, 43, 44, 94, 95, 101, 102}) Serial.printf(" %d:%02X", reg, r(reg));
        Serial.println();
    }
    return good;
}

/// @brief The analogue inputs as the TDM link delivers them, gathered in the audio interrupt
///        while it is running - the peak, the mean, the power; and whether the slot moves at all.
struct Levels {
    static constexpr int channels = 16;
    volatile bool running = false;
    std::int32_t low[channels], high[channels];
    std::int64_t sum[channels];
    std::uint64_t square[channels];
    std::uint32_t count[channels], missing;

    void start()
    {
        running = false;
        for (int c = 0; c < channels; ++c) {
            low[c] = 32767;
            high[c] = -32768;
            sum[c] = 0;
            square[c] = 0;
            count[c] = 0;
        }
        missing = 0;
        running = true;
    }
    /// @brief A block of channel @p c (null: the link gave none).
    void add(int c, const std::int16_t* x, int n)
    {
        if (!x) {
            ++missing;
            return;
        }
        for (int i = 0; i < n; ++i) {
            const std::int32_t v = x[i];
            if (v < low[c]) low[c] = v;
            if (v > high[c]) high[c] = v;
            sum[c] += v;
            square[c] += static_cast<std::uint64_t>(v * v);
        }
        count[c] += static_cast<std::uint32_t>(n);
    }
    /// @brief Stop, and print a line for each channel of the @p boards there are and of any that moves.
    void print(int boards)
    {
        running = false;
        if (missing) Serial.printf("levels: %lu blocks missing from the TDM link\n", static_cast<unsigned long>(missing));
        int still = 0;
        for (int c = 0; c < channels; ++c) {
            if (count[c] == 0) {
                Serial.printf("in %2d: no data from the TDM link\n", c + 1);
                continue;
            }
            const double n = count[c], mean = static_cast<double>(sum[c]) / n;
            const double power = std::max(0.0, static_cast<double>(square[c]) / n - mean * mean);
            const std::int32_t top = std::max(std::abs(low[c]), std::abs(high[c]));
            const auto db = [](double v) { return 20.0 * std::log10(std::max(v, 0.03) / 32768.0); };
            if (low[c] == high[c]) {   // a codec that converts always has a little noise
                ++still;
                if (c < boards * 8) Serial.printf("in %2d: STILL at %ld - nothing drives this slot\n", c + 1, static_cast<long>(low[c]));
                continue;
            }
            Serial.printf("in %2d: peak %6.1f dB, rms %6.1f dB, dc %+.1f%s\n", c + 1, db(top), db(std::sqrt(power)), mean,
                          c >= boards * 8 ? " - moves, though no board was found for it" : "");
        }
        if (still) Serial.printf("levels: %d of %d slots do not move\n", still, channels);
    }
};

}  // namespace diag
