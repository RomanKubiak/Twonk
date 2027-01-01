#pragma once

/// @file Board.hpp
/// @brief The PPG Wave 2.3 up to its voice boards: a 6809 at 1.5 MHz with the instrument's own software (rom/, not in
///        the repository), and the sound board (PROZ) that software sets, sixteen oscillators reading a sound RAM.
///        Worked out from the service manual's schematics and from what the software writes where; see
///        scripture/brain/cells/ppg.md.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

#include "Mc6809.hpp"

namespace ppg {

constexpr int voiceCount = 8, oscillators = 16;
constexpr double cpuClock = 1.5e6;                ///< 6 MHz through four.
constexpr double frameRate = 25.0e6 / 8.0 / 17.0; ///< 183.8 kHz: a slot for each oscillator, and one for the processor.
constexpr int programs = 100, programSize = 51;   ///< In its 2.2 mode: one sound on all eight voices.

/// @brief An oscillator of the sound board as the processor left it.
struct Oscillator {
    std::uint32_t step = 0, phase = 0;   ///< Of 20 bits: the upper seven of the phase are the place in the wave.
    std::uint8_t position = 0;           ///< Which of 256 waves: bit 5 of B022 on B024's seven.
    std::uint8_t bank = 0;               ///< Which of 4 x 256 waves (bits 6, 7 of B022).
    std::uint8_t limit = 0, rest = 0;    ///< The last wave of a natural sound, and where it stays then.
    bool loop = false;                   ///< A sound of 64 waves, round and round.
    bool natural = false;                ///< A sound of up to 256 waves, once; then the wave it was told to stay on.
    bool on = false;
};

/// @brief What the processor holds on a voice board for one voice.
struct Cv {
    std::uint8_t vca = 0, vcf = 0xFF, resonance = 0;   ///< As the converters got them: the filter's is upside down.
    std::uint8_t ease = 0xF;                           ///< Resistors in the way: bits 0, 1 of the filter, 2, 3 of the VCA; 1 is none.
};

class Board {
public:
    /// @param rom 48 KB, from 0x4000: the chips 4, 6, 8, A, C, E.
    explicit Board(const std::uint8_t* rom) : waves(2 * 65536), cpu(*this) { std::memcpy(memory.data() + 0x4000, rom, 0xC000); }

    /// @brief Switched on, with what the battery kept: @p bank, 100 programs of 51 bytes.
    void boot(const std::uint8_t* bank)
    {
        std::fill_n(memory.begin(), 0x4000, std::uint8_t{0});
        std::memcpy(memory.data() + programsAt, bank, programs * programSize);
        memory[0x47] = 2;   // its 2.2 mode
        std::fill(waves.begin(), waves.end(), std::uint16_t{0x800});
        osc = {}, cv = {}, lcd.fill(' '), rx.clear(), rxAt = 0;
        now = 0, timerAt = -1, flags = enable = 0, rdrf = false, carry = 0.0;
        cpu.reset();
        for (int i = 0; i < 400 && !ready(); ++i) run(0.02);
        run(0.2);
        for (std::size_t v = 0; v < voiceCount; ++v) memory[0x39E8 + v + 0x310] = static_cast<std::uint8_t>(v);   // a voice that never played would set oscillator 0
        memory[0x0D] = tuned;
    }
    /// @brief Past the self test and in its main loop, with the first program's waves made.
    bool ready() const { return reads > 20; }

    void midi(std::uint8_t byte) { rx.push_back(byte); }
    bool midiWaits() const { return rxAt < rx.size() || rdrf; }
    /// @brief The sound RAM was written to a moment ago: a wavetable is being made.
    bool loading() const { return now - wroteAt < 75000; }

    /// @brief The processor runs @p seconds, its timer's; @p speed times as many instructions as it had.
    void run(double seconds, int speed = 1)
    {
        carry += seconds * cpuClock;
        while (carry > 0.0) {
            cpu.irqLine = (flags & enable & 0x7F) != 0 || rdrf;
            int c = cpu.step();
            if (speed > 1) spare += c, c = spare / speed, spare -= c * speed;
            carry -= c;
            now += c;
            if (timerAt >= 0 && now >= timerAt) timerAt = -1, flags |= timerFlag;
            if (!rdrf && rxAt < rx.size() && now >= rxNext) {
                rd = rx[rxAt++], rdrf = true, rxNext = now + 240;
                if (rxAt == rx.size()) rx.clear(), rxAt = 0;
            }
        }
    }

    // What the processor's bus reaches.
    std::uint8_t read(std::uint16_t at)
    {
        if ((at & 0xF000) != 0xB000) return memory[at];
        const int o = at & 0xFF;
        if (o < 0x04) {   // the panel's PIA: no key is down; PA7 is tied low on a 2.3
            if (o == 0) return panelControl & 4 ? panel & 0x7F : 0xFF;
            if (o == 2) { ++reads; return 0xFF; }
            return o == 1 ? panelControl : 0;
        }
        switch (o) {
        case 0x18: return static_cast<std::uint8_t>(2 | (rdrf ? 0x81 : 0));
        case 0x19: rdrf = false; return rd;
        case 0x28: return bus & 4 ? busOut : 0xFF;
        case 0x29: return bus & 0x3F;
        case 0x2A: return 0xFF;   // nothing on the communication bus
        case 0x2B: return strobe & 0x3F;
        case 0x51: return 0;      // the sequencer's clock stands
        case 0x60: case 0x62: return 0;   // the keyboard's: no key
        case 0x61: case 0x63: return 4;
        case 0x68: return 128;    // the knobs: never turned
        case 0x70: return static_cast<std::uint8_t>(via[0] | 12);   // bit 3 is the pedal, and it is up
        case 0x78: flags &= static_cast<std::uint8_t>(~timerFlag); return 0;
        case 0x7D: return static_cast<std::uint8_t>(flags & enable & 0x7F ? flags | 0x80 : flags);
        case 0x7E: return enable | 0x80;
        default: return o >= 0x70 && o < 0x80 ? via[o & 15] : 0xFF;
        }
    }
    void write(std::uint16_t at, std::uint8_t x)
    {
        if (at < 0x4000) {
            // Two things it knows from its own keyboard only: how hard the keys are pressed, and how hard a voice's
            // key was a moment after it went down (388 on; 380 on counts to that moment): MIDI's velocity instead.
            if (at == 0x37) x = pressure;
            else if (at >= 0x388 && at < 0x390) x = memory[at - 8u] == 2 ? memory[0x3C3F] >> 3 : memory[at];
            memory[at] = x;
            return;
        }
        if ((at & 0xF000) != 0xB000) return;
        const int o = at & 0xFFF;
        if (o >= 0x20 && o < 0x28) return sound(o & 7, x);
        switch (o) {
        case 0x00: if (panelControl & 4) panel = x; return;
        case 0x01: panelControl = x; return;
        case 0x06:
            if (x & 0x80) cursor = x & 0x7F;
            else if (x == 1) lcd.fill(' '), cursor = 0;
            else if (x < 4) cursor = 0;
            return;
        case 0x07:
            lcd[static_cast<std::size_t>(cursor & 0x7F)] = static_cast<char>(x);
            cursor = cursor == 39 ? 64 : (cursor + 1) & 0x7F;
            return;
        case 0x28: if (bus & 4) busOut = x; return;
        case 0x29: bus = x; return;
        case 0x2A: if ((strobe & 0x3C) == 0x2C) store(busOut); return;
        case 0x2B: strobe = x; return;
        case 0x34: case 0x3C: holds[o >> 3 & 1] = x; hold(); return;
        case 0x40: case 0x44: case 0x48: case 0x4C: {
            const std::size_t v = static_cast<std::size_t>(o - 0x40) / 2;
            cv[v].ease = x & 15, cv[v + 1].ease = x >> 4;
            return;
        }
        case 0x6A: dacVca = x; hold(); return;
        case 0x6C: dacVcf = x; hold(); return;
        case 0x6E: dacRes = x; hold(); return;
        case 0x79: via[9] = x, timerAt = now + (x << 8 | via[8]) + 2, flags &= static_cast<std::uint8_t>(~timerFlag); return;
        case 0x7D: flags &= static_cast<std::uint8_t>(~x); return;
        case 0x7E: enable = static_cast<std::uint8_t>(x & 0x80 ? enable | (x & 0x7F) : enable & ~x); return;
        default: if (o >= 0x70 && o < 0x80) via[o & 15] = x; return;
        }
    }

    /// @brief @p n frames of the sound board's: @p to gets each voice's converter, -1 to 1, the voices of @p wanted
    ///        (bits) only; the others' oscillators just go on. Oscillator 1 of a voice has the converter for eight
    ///        slots, oscillator 2 for nine; one that is off leaves the other's there.
    void frames(float (*to)[voiceCount], int n, unsigned int wanted)
    {
        for (std::size_t v = 0; v < voiceCount; ++v) {
            Oscillator &a = osc[v], &b = osc[v + 8];
            if (!(wanted >> v & 1)) {
                a.phase = (a.phase + a.step * static_cast<std::uint32_t>(n)) & 0xFFFFF, b.phase = (b.phase + b.step * static_cast<std::uint32_t>(n)) & 0xFFFFF;
                continue;
            }
            const float unit = 1.0f / 2048.0f, one = b.on ? a.on ? 8.0f / 17.0f * unit : 0.0f : a.on ? unit : 0.0f, two = a.on ? b.on ? 9.0f / 17.0f * unit : 0.0f : b.on ? unit : 0.0f;
            for (int i = 0; i < n; ++i) to[i][v] = 0.0f;
            if (a.on) play(a, &to[0][v], n, one);
            else a.phase = (a.phase + a.step * static_cast<std::uint32_t>(n)) & 0xFFFFF;
            if (b.on) play(b, &to[0][v], n, two);
            else b.phase = (b.phase + b.step * static_cast<std::uint32_t>(n)) & 0xFFFFF;
        }
    }

    /// @brief One of a wave's 128 samples, -1 to 1; @p place is 0 to 255 in its bank.
    float sample(int bank, int place, int i) const { return static_cast<float>(waves[static_cast<std::size_t>(bank) << 15 | static_cast<std::size_t>(place) << 7 | static_cast<std::size_t>(i)] - 2048) / 2048.0f; }

    static constexpr std::uint8_t tuned = 40;   ///< TTUNE: what comes after the 4 of 440 Hz.
    static constexpr std::size_t programsAt = 0x0400;
    std::uint8_t pressure = 0;          ///< On its own keyboard, which is not there: MIDI's touch the software does not know. 0 to some 48.
    std::array<std::uint8_t, 65536> memory{};
    std::vector<std::uint16_t> waves;   ///< The sound RAM: 2 x 64 K of 12 bits.
    std::array<Oscillator, oscillators> osc{};
    std::array<Cv, voiceCount> cv{};
    std::array<char, 128> lcd{};
    std::uint32_t refused() const { return cpu.illegal; }

private:
    static constexpr std::uint8_t timerFlag = 0x20;

    void play(Oscillator& o, float* to, int n, float gain)
    {
        const std::uint16_t* wave = waves.data() + (static_cast<std::size_t>(o.bank) << 15);
        const std::uint16_t* now = wave + (static_cast<std::size_t>(o.position) << 7);
        std::uint32_t phase = o.phase;
        for (int i = 0; i < n; ++i) {
            to[i * voiceCount] += static_cast<float>(now[phase >> 13] - 2048) * gain;
            phase += o.step;
            if (phase >> 20) {
                phase &= 0xFFFFF;
                if (o.natural) {
                    ++o.position;
                    if (o.position > o.limit || o.position == 0) o.natural = false, o.position = o.rest;
                } else if (o.loop) {
                    o.position = static_cast<std::uint8_t>((o.position & 0xC0) | ((o.position + 1) & 0x3F));
                } else {
                    continue;
                }
                now = wave + (static_cast<std::size_t>(o.position) << 7);
            }
        }
        o.phase = phase;
    }
    void sound(int r, std::uint8_t x)
    {
        latch[static_cast<std::size_t>(r)] = x;
        if (r == 7) fill = static_cast<std::uint32_t>(busOut) << 8 | (latch[2] & 0x10u) << 12, second = false;
        if (r != 3) return;
        Oscillator& o = osc[latch[2] & 15];
        o.step = static_cast<std::uint32_t>(latch[0] & 0x7F) << 8 | latch[1];
        o.loop = !(latch[0] & 0x80);
        o.bank = latch[2] >> 6;
        o.limit = latch[5];
        const bool start = latch[4] & 0x80;
        o.natural = start || (o.natural && o.position <= o.limit);
        if (start || !o.natural) o.position = static_cast<std::uint8_t>((latch[2] << 2 & 0x80) | (latch[4] & 0x7F)), o.rest = o.position;
        else o.rest = static_cast<std::uint8_t>((latch[2] << 2 & 0x80) | (latch[4] & 0x7F));
        o.on = x & 1;
    }
    /// @brief Twelve bits come in two goes, the lower eight first.
    void store(std::uint8_t x)
    {
        wroteAt = now;
        if (!second) lower = x;
        else waves[fill & 0x1FFFF] = static_cast<std::uint16_t>((x & 15) << 8 | lower), fill = (fill & 0x10000) | ((fill + 1) & 0xFFFF);
        second = !second;
    }
    void hold()
    {
        for (std::size_t v = 0; v < voiceCount; ++v)
            if (holds[v >> 2] >> (v & 3) & 1) cv[v].vca = dacVca, cv[v].vcf = dacVcf, cv[v].resonance = dacRes;
    }

    Mc6809<Board> cpu;
    std::int64_t now = 0, timerAt = -1, wroteAt = -1000000, rxNext = 0;
    double carry = 0.0;
    int spare = 0;
    std::uint8_t flags = 0, enable = 0, rd = 0;
    bool rdrf = false, second = false;
    std::vector<std::uint8_t> rx;
    std::size_t rxAt = 0;
    std::array<std::uint8_t, 16> via{};
    std::array<std::uint8_t, 8> latch{};
    std::uint32_t fill = 0;
    int cursor = 0, reads = 0;
    std::uint8_t panel = 0xFF, panelControl = 0, bus = 0, strobe = 0, busOut = 0, lower = 0;
    std::uint8_t dacVca = 0, dacVcf = 0xFF, dacRes = 0;
    std::array<std::uint8_t, 2> holds{};
};

}  // namespace ppg
