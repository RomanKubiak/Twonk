#pragma once

#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <string_view>

/// @file ComputerKeys.hpp
/// @brief A computer's keyboard as a piano's.

/// @brief Two rows of keys, two and a half octaves: Z S X D C ... from a C, Q 2 W 3 E ... from the next.
///
/// A key is its USB usage number (HID page 7), which is SDL's scancode too. It goes by where a key lies, not by the letter on it, so it is the same on every layout.
class ComputerKeys {
public:
    /// @brief A note that starts or ends.
    struct Note { bool on; int note; };
    /// @brief The semitones @p code is over the lower row's C, or nothing: it is none of the piano's.
    static std::optional<int> semitones(int code)
    {
        // Z S X D C V G B H N J M , L . ; /   and   Q 2 W 3 E R 5 T 6 Y 7 U I 9 O 0 P [ = ]
        static constexpr std::array<int, 17> lower = {29, 22, 27, 7, 6, 25, 10, 5, 11, 17, 13, 16, 54, 15, 55, 51, 56};
        static constexpr std::array<int, 20> upper = {20, 31, 26, 32, 8, 21, 34, 23, 35, 28, 36, 24, 12, 38, 18, 39, 19, 47, 46, 48};
        if (const auto at = std::find(lower.begin(), lower.end(), code); at != lower.end()) return static_cast<int>(at - lower.begin());
        if (const auto at = std::find(upper.begin(), upper.end(), code); at != upper.end()) return 12 + static_cast<int>(at - upper.begin());
        return {};
    }
    /// @brief Key @p code went down. @return the note to start, if it is one.
    std::optional<Note> down(int code)
    {
        const auto over = semitones(code);
        if (!over || held.count(code)) return {};
        const int note = std::clamp(12 * (octave + 1) + *over, 0, 127);
        held[code] = note;
        return Note{true, note};
    }
    /// @brief Key @p code went up. @return the note to end: the one it started, whatever the octave is by now.
    std::optional<Note> up(int code)
    {
        const auto at = held.find(code);
        if (at == held.end()) return {};
        const int note = at->second;
        held.erase(at);
        for (const auto& [other, its] : held)
            if (its == note) return {};   // another key holds it still
        return Note{false, note};
    }
    void shift(int octaves) { octave = std::clamp(octave + octaves, 0, 7); }   ///< @brief The next keys that many octaves higher.

private:
    int octave = 3;   ///< the lower row's
    std::map<int, int> held;
};
