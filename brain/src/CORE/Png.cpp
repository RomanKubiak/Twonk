#include "Png.hpp"

#include <array>
#include <cstdlib>
#include <cstring>

/// @file Png.cpp
/// @brief Inflating and unpacking PNG pictures (Png.hpp).

namespace {

/// @brief Deflate (RFC 1951), into as many bytes as are expected.
class Inflate {
public:
    Inflate(const std::uint8_t* from, std::size_t size, std::size_t expected) : in(from), end(from + size), room(expected) { out.reserve(expected); }
    std::vector<std::uint8_t> out;
    bool run()
    {
        for (bool last = false; !last;) {
            last = bits(1) != 0;
            const int kind = bits(2);
            if (bad) return false;
            if (kind == 0) {
                hold = 0, held = 0;
                if (end - in < 4) return false;
                const std::size_t n = static_cast<std::size_t>(in[0] | in[1] << 8);
                in += 4;
                if (static_cast<std::size_t>(end - in) < n || out.size() + n > room) return false;
                out.insert(out.end(), in, in + n), in += n;
            } else if (kind == 1) {
                std::array<std::uint8_t, 288> l{};
                for (std::size_t i = 0; i < 288; ++i) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
                std::array<std::uint8_t, 30> d{};
                d.fill(5);
                if (!block(Codes(l.data(), 288), Codes(d.data(), 30))) return false;
            } else if (kind == 2) {
                const int nl = bits(5) + 257, nd = bits(5) + 1, nc = bits(4) + 4;
                static constexpr std::array<std::uint8_t, 19> order{16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
                std::array<std::uint8_t, 19> c{};
                for (int i = 0; i < nc; ++i) c[order[static_cast<std::size_t>(i)]] = static_cast<std::uint8_t>(bits(3));
                const Codes codes(c.data(), 19);
                std::array<std::uint8_t, 320> l{};
                for (int i = 0; i < nl + nd;) {
                    const int s = next(codes);
                    if (bad || s < 0) return false;
                    if (s < 16) { l[static_cast<std::size_t>(i++)] = static_cast<std::uint8_t>(s); continue; }
                    const std::uint8_t v = s == 16 ? (i > 0 ? l[static_cast<std::size_t>(i - 1)] : 0) : 0;
                    for (int n = s == 16 ? 3 + bits(2) : s == 17 ? 3 + bits(3) : 11 + bits(7); n-- > 0;) {
                        if (i >= nl + nd) return false;
                        l[static_cast<std::size_t>(i++)] = v;
                    }
                }
                if (!block(Codes(l.data(), nl), Codes(l.data() + nl, nd))) return false;
            } else return false;
        }
        return !bad;
    }

private:
    struct Codes {
        std::array<int, 16> count{};
        std::array<int, 320> symbol{};
        Codes(const std::uint8_t* length, int n)
        {
            for (int i = 0; i < n; ++i) ++count[length[i]];
            count[0] = 0;
            std::array<int, 16> at{};
            for (std::size_t i = 1; i < 16; ++i) at[i] = at[i - 1] + count[i - 1];
            for (int i = 0; i < n; ++i)
                if (length[i]) symbol[static_cast<std::size_t>(at[length[i]]++)] = i;
        }
    };
    int bits(int n)
    {
        while (held < n) {
            if (in >= end) return bad = true, 0;
            hold |= static_cast<std::uint32_t>(*in++) << held, held += 8;
        }
        const int v = static_cast<int>(hold & ((1u << n) - 1));
        hold >>= n, held -= n;
        return v;
    }
    int next(const Codes& c)
    {
        int code = 0, first = 0, index = 0;
        for (std::size_t len = 1; len < 16; ++len) {
            code |= bits(1);
            if (bad) return -1;
            if (code - first < c.count[len]) return c.symbol[static_cast<std::size_t>(index + code - first)];
            index += c.count[len], first = (first + c.count[len]) << 1, code <<= 1;
        }
        return -1;
    }
    bool block(const Codes& lengths, const Codes& distances)
    {
        static constexpr std::array<int, 29> lb{3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        static constexpr std::array<int, 29> le{0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
        static constexpr std::array<int, 30> db{1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
        for (;;) {
            const int s = next(lengths);
            if (s < 0) return false;
            if (s == 256) return true;
            if (s < 256) {
                if (out.size() >= room) return false;
                out.push_back(static_cast<std::uint8_t>(s));
                continue;
            }
            if (s > 285) return false;
            const std::size_t i = static_cast<std::size_t>(s - 257);
            const int n = lb[i] + bits(le[i]), d = next(distances);
            if (d < 0 || d > 29) return false;
            const std::size_t back = static_cast<std::size_t>(db[static_cast<std::size_t>(d)] + bits(d < 4 ? 0 : d / 2 - 1));
            if (bad || back > out.size() || out.size() + static_cast<std::size_t>(n) > room) return false;
            for (int k = 0; k < n; ++k) out.push_back(out[out.size() - back]);
        }
    }
    const std::uint8_t *in, *end;
    std::size_t room;
    std::uint32_t hold = 0;
    int held = 0;
    bool bad = false;
};

}  // namespace

Picture readPng(const std::string& bytes, std::string& why)
{
    const auto* b = reinterpret_cast<const std::uint8_t*>(bytes.data());
    const auto u32 = [&](std::size_t at) { return static_cast<std::uint32_t>(b[at]) << 24 | static_cast<std::uint32_t>(b[at + 1]) << 16 | static_cast<std::uint32_t>(b[at + 2]) << 8 | b[at + 3]; };
    const auto no = [&](const char* s) { why = s; return Picture{}; };
    if (bytes.size() < 45 || std::memcmp(b, "\x89PNG\r\n\x1a\n", 8) != 0) return no("not a PNG");
    std::uint32_t w = 0, h = 0;
    int depth = 0, kind = 0;
    std::vector<std::uint8_t> data;
    std::array<std::uint32_t, 256> palette{};
    palette.fill(0x000000FF);
    long clear[3] = {-1, -1, -1};
    for (std::size_t at = 8; at + 12 <= bytes.size();) {
        const std::size_t len = u32(at), in = at + 8;
        if (len > bytes.size() - in || in + len + 4 > bytes.size()) return no("cut short");
        if (std::memcmp(b + at + 4, "IHDR", 4) == 0 && len >= 13) {
            w = u32(in), h = u32(in + 4), depth = b[in + 8], kind = b[in + 9];
            if (b[in + 12] != 0) return no("interlaced");
        } else if (std::memcmp(b + at + 4, "PLTE", 4) == 0) {
            for (std::size_t i = 0; i < len / 3 && i < 256; ++i) palette[i] = static_cast<std::uint32_t>(b[in + 3 * i]) << 24 | static_cast<std::uint32_t>(b[in + 3 * i + 1]) << 16 | static_cast<std::uint32_t>(b[in + 3 * i + 2]) << 8 | 0xFF;
        } else if (std::memcmp(b + at + 4, "tRNS", 4) == 0) {
            if (kind == 3) for (std::size_t i = 0; i < len && i < 256; ++i) palette[i] = (palette[i] & ~0xFFu) | b[in + i];
            else for (std::size_t i = 0; i < 3 && 2 * i + 1 < len; ++i) clear[i] = b[in + 2 * i] << 8 | b[in + 2 * i + 1];
        } else if (std::memcmp(b + at + 4, "IDAT", 4) == 0) data.insert(data.end(), b + in, b + in + len);
        else if (std::memcmp(b + at + 4, "IEND", 4) == 0) break;
        at = in + len + 4;
    }
    if (w < 1 || h < 1 || w > static_cast<std::uint32_t>(Picture::most) || h > static_cast<std::uint32_t>(Picture::most)) return no("larger than 512 x 512");
    const std::size_t channels = kind == 0 || kind == 3 ? 1 : kind == 2 ? 3 : kind == 4 ? 2 : kind == 6 ? 4 : 0;
    if (channels == 0 || (depth != 8 && (channels != 1 || (depth != 1 && depth != 2 && depth != 4)))) return no("more than 8 bits a channel");
    const std::size_t row = (w * channels * static_cast<std::size_t>(depth) + 7) / 8;
    if (data.size() < 6) return no("no picture in it");
    Inflate z(data.data() + 2, data.size() - 2, (row + 1) * h);
    if (!z.run() || z.out.size() != (row + 1) * h) return no("damaged");
    const std::size_t back = std::max<std::size_t>(1, channels * static_cast<std::size_t>(depth) / 8);
    Picture p;
    p.w = static_cast<int>(w), p.h = static_cast<int>(h), p.dots.reserve(static_cast<std::size_t>(w) * h);
    std::vector<std::uint8_t> above(row, 0);
    for (std::size_t y = 0; y < h; ++y) {
        const std::uint8_t how = z.out[y * (row + 1)];
        std::uint8_t* line = &z.out[y * (row + 1) + 1];
        for (std::size_t i = 0; i < row; ++i) {
            const int a = i >= back ? line[i - back] : 0, up = above[i], c = i >= back ? above[i - back] : 0;
            const int pa = std::abs(up - c), pb = std::abs(a - c), pc = std::abs(a + up - 2 * c);
            const int guess = how == 0 ? 0 : how == 1 ? a : how == 2 ? up : how == 3 ? (a + up) / 2 : pa <= pb && pa <= pc ? a : pb <= pc ? up : c;
            line[i] = static_cast<std::uint8_t>(line[i] + guess);
        }
        std::memcpy(above.data(), line, row);
        for (std::size_t x = 0; x < w; ++x) {
            std::uint32_t v;
            if (channels == 1) {
                const std::size_t bit = x * static_cast<std::size_t>(depth);
                const int raw = line[bit / 8] >> (8 - static_cast<int>(bit % 8) - depth) & ((1 << depth) - 1);
                const std::uint32_t g = static_cast<std::uint32_t>(raw * 255 / ((1 << depth) - 1));
                v = kind == 3 ? palette[static_cast<std::size_t>(raw)] : g << 24 | g << 16 | g << 8 | (raw == clear[0] ? 0u : 255u);
            } else {
                const std::uint8_t* d = line + x * channels;
                if (channels == 2) v = static_cast<std::uint32_t>(d[0]) << 24 | static_cast<std::uint32_t>(d[0]) << 16 | static_cast<std::uint32_t>(d[0]) << 8 | d[1];
                else v = static_cast<std::uint32_t>(d[0]) << 24 | static_cast<std::uint32_t>(d[1]) << 16 | static_cast<std::uint32_t>(d[2]) << 8 | (channels == 4 ? d[3] : d[0] == clear[0] && d[1] == clear[1] && d[2] == clear[2] ? 0u : 255u);
            }
            p.dots.push_back(v);
        }
    }
    return p;
}
