#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

/// @file CcLocks.hpp
/// @brief Parameter locks over the sampler's controllers.

/// @brief The sampler's controllers with parameter locks over them: what each slot's was set to last, and the locks
///        that hold; the newest is the one heard, and once none is left, what was set meanwhile. The audio thread's.
template <int slots>
class CcLocks {
public:
    /// @brief Controller @p cc of @p slot is set to @p value. @return what it is to be.
    int set(int slot, int cc, int value)
    {
        if (!valid(slot, cc)) return value;
        base[static_cast<std::size_t>(slot)][static_cast<std::size_t>(cc)] = static_cast<std::uint8_t>(std::clamp(value, 0, 127));
        return now(slot, cc);
    }
    /// @brief Lock @p id holds it at @p value from now on. @return what it is to be.
    int hold(int slot, int cc, int value, std::uint32_t id)
    {
        if (!valid(slot, cc)) return value;
        if (count < held.size()) held[count++] = {slot, cc, value, id};   // full: its end finds nothing
        return now(slot, cc);
    }
    /// @brief Lock @p id is over. @return what its controller is to be.
    int free(int slot, int cc, std::uint32_t id)
    {
        for (std::size_t i = 0; i < count; ++i)
            if (held[i].id == id) {
                std::copy(held.begin() + static_cast<std::ptrdiff_t>(i) + 1, held.begin() + static_cast<std::ptrdiff_t>(count), held.begin() + static_cast<std::ptrdiff_t>(i));
                --count;
                break;
            }
        return valid(slot, cc) ? now(slot, cc) : 0;
    }
    /// @brief What the controller is to be: the newest lock that holds, else as it was set. @p slot and @p cc are not checked.
    int now(int slot, int cc) const
    {
        for (std::size_t i = count; i-- > 0;)
            if (held[i].slot == slot && held[i].cc == cc) return held[i].value;
        return base[static_cast<std::size_t>(slot)][static_cast<std::size_t>(cc)];
    }

private:
    static bool valid(int slot, int cc) { return slot >= 0 && slot < slots && cc >= 0 && cc < 128; }
    struct Held { int slot, cc, value; std::uint32_t id; };
    std::array<Held, 256> held{};
    std::size_t count = 0;
    std::array<std::array<std::uint8_t, 128>, static_cast<std::size_t>(slots)> base{};
};
