#pragma once

#include "cell/Abi.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

/// @file cell/Drum.hpp
/// @brief A drum hit, from the core to a drum cell (src/CELLS/runtime/Drum.hpp), over the MIDI ring.
///
/// A step of a DRUMSYNTH track plays more than a note: a level, a pitch, offsets of the cutoff, the
/// resonance and the decays, and how long the sustain holds. Each of those goes as a control change
/// on the hit's own frame, then the note-on that strikes with them:
///
///     B0 <field> <high 7 bits> <low 7 bits>   ... one per field that is not at its rest value
///     90 60 <velocity>                        the hit
///
/// Fourteen bits a value, in the event's fourth byte as well as its third: the ring carries four
/// bytes an event and the core and the cell are the only ones to read them. The fields are
/// controller numbers MIDI leaves undefined (102 to 107), so a plain MIDI note still plays a drum
/// cell - as a hit of its velocity, pitched by its distance from @ref restNote - and a cell that does
/// not know them ignores them. What a note-on does not find set is at rest: the fields go back to it
/// after every hit.

namespace cell {

/// @brief One hit, as DrumSynth::Hit has it.
struct DrumHit {
    float level = 1.0f;      ///< 0 to 1
    float pitch = 0.0f;      ///< semitones, within +-@ref drumPitchRange
    float cutoff = 0.0f;     ///< -1 to 1 of the cutoff's range
    float reso = 0.0f;       ///< -1 to 1 of the resonance's
    float decay = 0.0f;      ///< -1 to 1 of the decays'
    std::uint32_t gate = 0;  ///< frames the sustain holds for
};

constexpr std::uint8_t drumRestNote = 60;     ///< the note a hit is struck with: pitch 0
constexpr float drumPitchRange = 48.0f;       ///< semitones either way a hit's pitch can go
constexpr std::uint32_t drumGateUnit = 16;    ///< a gate is sent in steps of this many frames (5.4 s at 48 kHz at most)

/// @brief The control numbers of the fields.
enum DrumField : std::uint8_t {
    drumLevel = 102, drumPitch, drumCutoff, drumReso, drumDecay, drumGate,
};

namespace detail {
constexpr int full = 16383;   ///< The largest value fourteen bits carry.
/// @brief 0 to 1 as fourteen bits; what lies outside is clamped.
inline int quantise(float unit) { return std::clamp(static_cast<int>(std::lround(unit * static_cast<float>(full))), 0, full); }
/// @brief The fourteen bits of @p e back to 0 to 1.
inline float unit(const MidiEvent& e) { return static_cast<float>((e.bytes[2] << 7) | e.bytes[3]) / static_cast<float>(full); }
/// @brief The control change that sets field @p f to @p value (0 to @ref full) at @p frame of the block.
inline MidiEvent field(std::uint32_t frame, DrumField f, int value)
{
    MidiEvent e{};
    e.frame = frame;
    e.bytes[0] = 0xB0;
    e.bytes[1] = f;
    e.bytes[2] = static_cast<std::uint8_t>((value >> 7) & 0x7F);
    e.bytes[3] = static_cast<std::uint8_t>(value & 0x7F);
    return e;
}
/// @brief 0 to 1 spread over -1 to 1.
inline float bipolar(float unit) { return unit * 2.0f - 1.0f; }
}  // namespace detail

constexpr int maxDrumHitEvents = 7;   ///< the events one hit takes at most

/// @brief Writes @p hit at @p frame into @p out (room for @ref maxDrumHitEvents). @return how many.
inline int encodeDrumHit(const DrumHit& hit, std::uint32_t frame, MidiEvent* out)
{
    using namespace detail;
    int n = 0;
    const auto bi = [](float v) { return quantise((std::clamp(v, -1.0f, 1.0f) + 1.0f) * 0.5f); };
    if (hit.level != 1.0f) out[n++] = field(frame, drumLevel, quantise(std::clamp(hit.level, 0.0f, 1.0f)));
    if (hit.pitch != 0.0f) out[n++] = field(frame, drumPitch, bi(hit.pitch / drumPitchRange));
    if (hit.cutoff != 0.0f) out[n++] = field(frame, drumCutoff, bi(hit.cutoff));
    if (hit.reso != 0.0f) out[n++] = field(frame, drumReso, bi(hit.reso));
    if (hit.decay != 0.0f) out[n++] = field(frame, drumDecay, bi(hit.decay));
    if (hit.gate != 0) out[n++] = field(frame, drumGate, std::min<int>(static_cast<int>((hit.gate + drumGateUnit - 1) / drumGateUnit), full));
    MidiEvent& on = out[n++];
    on = MidiEvent{};
    on.frame = frame;
    on.bytes[0] = 0x90;
    on.bytes[1] = drumRestNote;
    on.bytes[2] = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(hit.level * 127.0f)), 1, 127));
    return n;
}

/// @brief The cell's side: the fields as they come, and the hit when its note-on does.
class DrumHitReader {
public:
    /// @brief Takes @p e. @return true when it struck: @p hit is then the hit to play.
    bool take(const MidiEvent& e, DrumHit& hit)
    {
        using namespace detail;
        const std::uint8_t kind = e.bytes[0] & 0xF0;
        if (kind == 0xB0) {
            switch (e.bytes[1]) {
            case drumLevel: pending.level = unit(e); seenLevel = true; break;
            case drumPitch: pending.pitch = bipolar(unit(e)) * drumPitchRange; break;
            case drumCutoff: pending.cutoff = bipolar(unit(e)); break;
            case drumReso: pending.reso = bipolar(unit(e)); break;
            case drumDecay: pending.decay = bipolar(unit(e)); break;
            case drumGate: pending.gate = static_cast<std::uint32_t>(((e.bytes[2] << 7) | e.bytes[3])) * drumGateUnit; break;
            default: break;
            }
            return false;
        }
        if (kind != 0x90 || e.bytes[2] == 0) return false;
        hit = pending;
        if (!seenLevel) hit.level = static_cast<float>(e.bytes[2]) / 127.0f;   // a plain MIDI note: its velocity
        if (e.bytes[1] != drumRestNote) hit.pitch += static_cast<float>(static_cast<int>(e.bytes[1]) - drumRestNote);
        pending = DrumHit{};
        seenLevel = false;
        return true;
    }

private:
    DrumHit pending;
    bool seenLevel = false;
};

}  // namespace cell
