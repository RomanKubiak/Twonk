#pragma once

/// @file Waves.hpp
/// @brief The wave memory the JD-990's firmware finds, 6 MiB: from its own three ROMs, or put together from the
///        JD-800's three, or empty.
///
/// The JD-990 has the JD-800's 108 waves as its first, then 87 of its own. The two machines keep them the
/// same way - eight bit samples whose exponents stand elsewhere in the bank, scrambled in the chip alike -
/// so the JD-800's three megabytes go into the first three as they are. Only the directory differs: the
/// JD-800 has one in each ROM, and the order of the waves in its program; the JD-990 has one for all, and
/// says how a sample is played in another way. So one is written for it in the fourth megabyte, which the
/// JD-800's leave free.
///
/// A sample in the JD-800's directory, 16 bytes: volume; start (3); length (4); loop's length (2); 0 loops,
/// 1 loops both ways, 2 does not; key; two tunings (2 each, 1024 is none, a tenth of a cent a step).
/// In the JD-990's, 18 bytes: volume; start, loop, end (3 each); two bytes that change nothing heard; the
/// loop as above; key; tuning (2); two more bytes. Both measured on the running firmware; the pitch of
/// every loop comes out right with the two tunings added.
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

#include "jade/jadeLib/rom.h"

namespace jd {

struct Waves {
    std::vector<std::uint8_t> memory;   ///< What the tone generator addresses.
    int count = 0;                      ///< The waves there are: 195, 108 or none.
};

/// @brief The JD-800's waves in its order: 64 times the ROM, and which wave in that ROM.
inline constexpr std::uint8_t orderOf800[108] = {
    152, 156, 85, 20, 21, 147, 146, 22, 82, 131, 99, 98, 15, 87, 65, 160, 155, 26, 30, 32, 92, 159, 2, 76, 91, 93, 96,
    36, 142, 23, 80, 86, 154, 158, 130, 11, 12, 75, 8, 161, 95, 73, 66, 1, 68, 7, 149, 19, 150, 129, 77, 84, 79, 81,
    132, 69, 0, 145, 90, 143, 144, 78, 25, 70, 148, 97, 135, 136, 88, 31, 64, 128, 34, 94, 5, 17, 83, 89, 27, 33, 35,
    16, 71, 67, 138, 18, 153, 28, 157, 29, 162, 141, 3, 133, 6, 10, 24, 4, 9, 13, 151, 74, 140, 72, 14, 139, 134, 137};

inline Waves wavesOf(const std::uint8_t* rom, std::size_t size)
{
    constexpr std::size_t mega = 0x100000;
    constexpr int all = 195;
    Waves w;
    if (size == jadeLib::WaveRom::Size) {   // the JD-990's own
        std::array<std::vector<std::uint8_t>, jadeLib::WaveRom::ChipCount> chips;
        for (std::size_t i = 0; i < chips.size(); ++i) chips[i].assign(rom + i * jadeLib::WaveRom::ChipSize, rom + (i + 1) * jadeLib::WaveRom::ChipSize);
        const jadeLib::WaveRom own(chips);
        if (own.isValid()) {
            w.memory = own.getData();
            w.count = all;
            return w;
        }
    }
    w.memory.assign(jadeLib::WaveRom::Size, 0);
    std::vector<std::uint8_t>& m = w.memory;
    const auto get = [&m](std::size_t at, int bytes) { std::uint32_t x = 0; for (int i = 0; i < bytes; ++i) x = x << 8 | m[at + static_cast<std::size_t>(i)]; return x; };
    const auto put = [&m](std::size_t at, int bytes, std::uint32_t x) { for (int i = 0; i < bytes; ++i) m[at + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(x >> 8 * (bytes - 1 - i)); };
    if (size == 3 * mega)
        for (std::size_t i = 0; i < 3; ++i) jadeLib::WaveRom::unscramble(rom + i * mega, mega, m.data() + i * mega, mega);

    // the directory: 60 bytes a wave (name, the highest key of each of its samples, which samples), then the samples
    constexpr std::size_t waves = 3 * mega, samples = waves + 60 * all + 60;
    static const std::uint8_t head[] = {'1', '1', '2', '6', '_', '1', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, '1', '9', '9', '0', '-', '1', '1', '-', '2', '6'};
    std::memcpy(&m[0x20], head, sizeof head);
    put(0x40, 2, 0x01B9);
    m[0x44] = 8;
    put(0x50, 4, 0x02010001);   // 2: a directory as the JD-990 has it
    for (std::size_t k = 0; k < all; ++k) {
        std::memset(&m[waves + 60 * k], ' ', 12);
        std::memset(&m[waves + 60 * k + 12], 0x7F, 16);
        std::memset(&m[waves + 60 * k + 28], 0xFF, 32);
    }
    std::uint32_t count = 0;
    if (size == 3 * mega) {
        std::array<std::uint32_t, 3> first{};
        for (std::size_t i = 0; i < 3; ++i) {
            first[i] = count;
            const std::uint32_t base = static_cast<std::uint32_t>(i * mega), from = base + get(base + 0x80, 4), n = get(base + 0x60, 2);
            for (std::uint32_t k = 0; k < n; ++k, ++count) {
                const std::size_t e = from + 16 * k, to = samples + 18 * count;
                const std::uint32_t start = get(e + 1, 3) + base, length = get(e + 4, 4), loop = get(e + 8, 2);
                m[to] = m[e];
                put(to + 1, 3, start);
                put(to + 4, 3, start + length - (loop < length ? loop : 0));
                put(to + 7, 3, start + length);
                put(to + 10, 2, 1024);
                m[to + 12] = m[e + 10];
                m[to + 13] = m[e + 11];
                put(to + 14, 2, get(e + 12, 2) + get(e + 14, 2) - 1024);
                put(to + 16, 2, 1024);
            }
        }
        for (std::size_t k = 0; k < std::size(orderOf800); ++k) {
            const std::size_t i = orderOf800[k] / 64, base = i * mega, e = base + get(base + 0x84, 4) + 60 * (orderOf800[k] % 64u), to = waves + 60 * k;
            std::memcpy(&m[to], &m[e], 28);
            for (std::size_t s = 28; s < 60; s += 2)
                if (const std::uint32_t n = get(e + s, 2); n != 0xFFFF) put(to + s, 2, n + first[i]);
        }
        w.count = static_cast<int>(std::size(orderOf800));
    }
    put(0x60, 2, count);
    put(0x62, 2, all);
    put(0x80, 4, samples);
    put(0x84, 4, waves);
    return w;
}

}  // namespace jd
