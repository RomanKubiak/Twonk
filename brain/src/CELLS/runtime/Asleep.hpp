#pragma once

#include <algorithm>
#include <array>

#include "Cell.hpp"

/// @file Asleep.hpp
/// @brief For a synth that rests when it is silent: only a note wakes it. A keyboard whose touch or wheel is never
///        quite still sends controllers for ever; the last of each is kept until there is a note for them.

namespace cell {

/// @brief Keeps the last of each controller, the touch and the bend while a synth rests, and hands them over when a
///        note wakes it. The thread that processes, only.
class Asleep {
public:
    /// @brief Whether @p e is a key going down.
    static bool plays(const MidiEvent& e) { return (e.bytes[0] & 0xF0) == 0x90 && e.bytes[2] > 0; }
    /// @brief Keep it, if it is a controller, the touch or the bend, in the place of its last.
    void keep(const MidiEvent& e)
    {
        const int kind = e.bytes[0] & 0xF0;
        const std::size_t at = kind == 0xB0 ? e.bytes[1] & 127u : kind == 0xD0 ? 128u : kind == 0xE0 ? 129u : last.size();
        if (at >= last.size() || (kind == 0xB0 && at >= 120)) return;   // nothing sounds that a "notes off" would end
        last[at] = e;
        any = true;
    }
    /// @brief Hand @p to what was kept, and forget it.
    template <class To>
    void tell(To&& to)
    {
        if (!any) return;
        any = false;
        for (MidiEvent& e : last)
            if (e.bytes[0] != 0) to(e), e = MidiEvent{};
    }
    void forget() { last.fill(MidiEvent{}), any = false; }   ///< @brief Drop what was kept without playing it.

private:
    std::array<MidiEvent, 130> last{};
    bool any = false;
};

}  // namespace cell
