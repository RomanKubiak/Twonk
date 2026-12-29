#pragma once

/// @file Hit.hpp
/// @brief A drum machine's hit with its step's own settings: how they come to its cell, and what they do to a voice.
///
/// A step's PITCH, DECAY, CUTOFF and RESO (Track::Step) go to the cell of a drum machine as four controllers
/// right before the note, on the note's frame, and count for that one hit; a hit without them comes alone.
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "Cell.hpp"

namespace hit {

/// @brief What a step asks of the voice it plays. All zero: as the machine plays it.
struct Shape {
    float pitch = 0.0f;    ///< Semitones, -12 to 12.
    float decay = 0.0f;    ///< -1 (a tick) to 1 (its tail held up).
    float cutoff = 0.0f;   ///< Below 0 a low-pass closing down to 100 Hz, above it a high-pass opening up to 5 kHz.
    float reso = 0.0f;     ///< Up from 0: that filter's resonance.
    bool plain() const { return pitch == 0.0f && decay == 0.0f && cutoff == 0.0f && reso == 0.0f; }   ///< Whether it asks nothing.
};

constexpr int firstController = 20;   ///< Pitch, decay, cutoff, reso.
/// @brief -1 to 1 as a controller's value, 1 to 127 with 64 for 0.
inline std::uint8_t to7(float x) { return static_cast<std::uint8_t>(std::clamp(64 + static_cast<int>(std::lround(x * 63.0f)), 1, 127)); }
/// @brief ... and back.
inline float from7(std::uint8_t v) { return std::clamp(static_cast<float>(v) - 64.0f, -63.0f, 63.0f) / 63.0f; }

/// @brief Hand @p send the messages of a hit: {status, data 1, data 2}, the note last.
template <class Send>
void write(const Shape& s, int note, int velocity, Send send)
{
    if (!s.plain()) {
        const float v[4] = {s.pitch, s.decay, s.cutoff, s.reso};
        for (int i = 0; i < 4; ++i)   // the pitch in its semitones, whole or not to a fifth of one
            send(std::uint8_t{0xB0}, static_cast<std::uint8_t>(firstController + i),
                 i == 0 ? static_cast<std::uint8_t>(std::clamp(64 + static_cast<int>(std::lround(v[0] * 5.0f)), 4, 124)) : to7(v[i]));
    }
    send(std::uint8_t{0x90}, static_cast<std::uint8_t>(note), static_cast<std::uint8_t>(velocity));
}

/// @brief The other end: collects the controllers until their note.
class Reader {
public:
    /// @brief Take one message. @return whether it was a note, whose shape @p shape then is.
    bool take(const cell::MidiEvent& e, Shape& shape)
    {
        const std::uint8_t kind = e.bytes[0] & 0xF0;
        if (kind == 0xB0) {
            switch (e.bytes[1] - firstController) {
            case 0: next.pitch = (static_cast<float>(e.bytes[2]) - 64.0f) / 5.0f; break;
            case 1: next.decay = from7(e.bytes[2]); break;
            case 2: next.cutoff = from7(e.bytes[2]); break;
            case 3: next.reso = from7(e.bytes[2]); break;
            default: break;
            }
            return false;
        }
        if (kind != 0x90 || e.bytes[2] == 0) return false;
        shape = next;
        next = {};
        return true;
    }

private:
    Shape next;
};

/// @brief A voice's own envelope and filter, over what the machine makes of it. Plain, it is passed by.
class Voice {
public:
    /// @brief A hit begins: at @p rate samples a second.
    void start(const Shape& s, float rate)
    {
        const bool was = shaped;
        shaped = s.decay != 0.0f || s.cutoff != 0.0f || s.reso > 0.0f;
        if (!shaped) {
            gain = 1.0f;
            return;
        }
        // DECAY: less of it a falling envelope, 0.6 s to 9 ms; more, one that rises against the sound's own fall
        const float d = std::clamp(s.decay, -1.0f, 1.0f);
        const float seconds = d < 0.0f ? 0.6f * std::exp2(6.0f * d) : d > 0.0f ? 0.35f / d : 0.0f;
        factor = seconds == 0.0f ? 1.0f : std::exp((d < 0.0f ? -1.0f : 1.0f) / (seconds * rate));
        gain = 1.0f;
        // the filter, a state variable one
        const float c = std::clamp(s.cutoff, -1.0f, 1.0f);
        high = c > 0.0f;
        const float hz = high ? 20.0f * std::exp2(8.0f * c) : 18000.0f * std::exp2(7.5f * c);
        const float g = std::tan(3.14159265f * std::min(hz, 0.42f * rate) / rate);
        k = 1.0f / (0.707f + 9.0f * std::clamp(s.reso, 0.0f, 1.0f));
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
        if (!was) z1 = z2 = 0.0f;
    }
    /// @brief Whether the last hit asked for anything: if not, the sound need not go through @ref process.
    bool active() const { return shaped; }
    /// @brief One sample through the filter and the envelope.
    float process(float x)
    {
        const float v3 = x - z2, v1 = a1 * z1 + a2 * v3, v2 = z2 + a2 * z1 + a3 * v3;
        z1 = 2.0f * v1 - z1;
        z2 = 2.0f * v2 - z2;
        const float y = high ? x - k * v1 - v2 : v2;
        const float out = y * gain;
        gain = std::min(gain * factor, 4.0f);   // 12 dB of rise at most
        return out;
    }

private:
    bool shaped = false, high = false;
    float gain = 1.0f, factor = 1.0f;
    float k = 1.0f, a1 = 1.0f, a2 = 0.0f, a3 = 0.0f, z1 = 0.0f, z2 = 0.0f;
};

}  // namespace hit
