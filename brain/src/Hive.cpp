#include "Hive.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <numeric>
#include <utility>

/// @file Hive.cpp
/// @brief The HIVE's layout, outline and patterns (see Hive.hpp).

namespace hive {

const char* clockName(int clock)
{
    static constexpr const char* names[clockCount] = {"HIVE", "SYNC", "FREE"};
    return clock >= 0 && clock < clockCount ? names[clock] : "HIVE";
}

const SyncDivision& syncDivision(int index)
{
    static constexpr SyncDivision table[syncDivisionCount] = {
        {"1/1", 96}, {"1/2.", 72}, {"1/2", 48}, {"1/4.", 36}, {"1/2T", 32}, {"1/4", 24}, {"1/8.", 18}, {"1/4T", 16},
        {"1/8", 12}, {"1/16.", 9}, {"1/8T", 8}, {"1/16", 6}, {"1/16T", 4}, {"1/32", 3}, {"1/32T", 2}, {"1/64T", 1}};
    return table[index < 0 ? 0 : (index >= syncDivisionCount ? syncDivisionCount - 1 : index)];
}


namespace {

constexpr int dx[8] = {1, 1, 0, -1, -1, -1, 0, 1};   // side j's direction, clockwise from E
constexpr int dy[8] = {0, 1, 1, 1, 0, -1, -1, -1};

int at(const Layout& layout, int col, int row)
{
    for (int i = 0; i < maxOctagons; ++i)
        if (layout[static_cast<std::size_t>(i)].on && layout[static_cast<std::size_t>(i)].col == col && layout[static_cast<std::size_t>(i)].row == row)
            return i;
    return -1;
}

/// @brief A vertex of octagon @p o, apothem 1, centres 2 apart: the corner at angle @p degrees.
std::pair<long long, long long> vertexKey(const Cell& c, double degrees)
{
    const double r = 1.0 / std::cos(3.14159265358979 / 8.0);
    const double a = degrees * 3.14159265358979 / 180.0;
    const double x = 2.0 * c.col + r * std::cos(a), y = 2.0 * c.row + r * std::sin(a);
    return {std::llround(x * 1000.0), std::llround(y * 1000.0)};
}

void factor(int n, std::vector<int>& out)
{
    for (int p = 2; p * p <= n; ++p)
        while (n % p == 0) {
            out.push_back(p);
            n /= p;
        }
    if (n > 1) out.push_back(n);
}

std::vector<int> indispensabilityOf(const std::vector<int>& st);

/// @brief A single stratum of @p p pulses: Barlow's for 2 and 3, an additive reading above.
std::vector<int> basic(int p)
{
    if (p <= 1) return {0};
    if (p == 2) return {1, 0};
    if (p == 3) return {2, 0, 1};
    // groups of three then twos (5 = 3+2, 7 = 3+2+2), their starts ranked as a metre of their own
    std::vector<int> sizes = {3};
    for (int left = p - 3; left > 0; left -= 2) sizes.push_back(2);
    const int g = static_cast<int>(sizes.size());
    std::vector<int> gst;
    factor(g, gst);
    std::sort(gst.rbegin(), gst.rend());
    const std::vector<int> gpsi = indispensabilityOf(gst);
    std::vector<int> psi(static_cast<std::size_t>(p), 0);
    struct Off { int sub, next, pos; };
    std::vector<Off> offs;
    int pos = 0;
    for (int k = 0; k < g; ++k) {
        const int size = sizes[static_cast<std::size_t>(k)];
        psi[static_cast<std::size_t>(pos)] = (p - g) + gpsi[static_cast<std::size_t>(k)];
        const std::vector<int> inner = basic(size);
        for (int s = 1; s < size; ++s)
            offs.push_back({inner[static_cast<std::size_t>(s)], gpsi[static_cast<std::size_t>((k + 1) % g)], pos + s});
        pos += size;
    }
    std::sort(offs.begin(), offs.end(), [](const Off& x, const Off& y) { return x.sub != y.sub ? x.sub < y.sub : x.next < y.next; });
    for (std::size_t i = 0; i < offs.size(); ++i) psi[static_cast<std::size_t>(offs[i].pos)] = static_cast<int>(i);
    return psi;
}

std::vector<int> indispensabilityOf(const std::vector<int>& st)
{
    if (st.empty()) return {0};
    const int p = st.back();
    const std::vector<int> coarse = indispensabilityOf(std::vector<int>(st.begin(), st.end() - 1));
    const int m = static_cast<int>(coarse.size());
    const std::vector<int> b = basic(p);
    std::vector<int> psi(static_cast<std::size_t>(m * p));
    for (int n = 0; n < m * p; ++n) {
        const int c = n / p, s = n % p;
        const int led = s == 0 ? c : (c + 1) % m;   // off the coarse grid: the pulse it leads into
        psi[static_cast<std::size_t>(n)] = m * b[static_cast<std::size_t>(s)] + coarse[static_cast<std::size_t>(led)];
    }
    return psi;
}

/// @brief The @p k positions ranked highest by @p rank (ties: the earlier).
Pattern strongest(const std::vector<int>& rank, int steps, int k)
{
    std::vector<int> order(static_cast<std::size_t>(steps));
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](int x, int y) { return rank[static_cast<std::size_t>(x)] > rank[static_cast<std::size_t>(y)]; });
    Pattern out{};
    for (int i = 0; i < std::min(k, steps); ++i) out[static_cast<std::size_t>(order[static_cast<std::size_t>(i)])] = true;
    return out;
}

}  // namespace

int neighbour(const Layout& layout, int octagon, int side)
{
    if (octagon < 0 || octagon >= maxOctagons || side % 2 != 0) return -1;
    const Cell& c = layout[static_cast<std::size_t>(octagon)];
    if (!c.on) return -1;
    return at(layout, c.col + dx[side & 7], c.row + dy[side & 7]);
}

bool inside(const Layout& layout, int octagon, int side)
{
    side &= 7;
    if (side % 2 == 0) return neighbour(layout, octagon, side) >= 0;
    const Cell& c = layout[static_cast<std::size_t>(octagon)];
    return at(layout, c.col + dx[side], c.row) >= 0 && at(layout, c.col, c.row + dy[side]) >= 0 &&
           at(layout, c.col + dx[side], c.row + dy[side]) >= 0;
}

std::vector<Side> outline(const Layout& layout)
{
    struct Seg { Side s; std::pair<long long, long long> from, to; bool used; };
    std::vector<Seg> segs;
    std::map<std::pair<long long, long long>, std::size_t> starting;
    for (int o = 0; o < maxOctagons; ++o) {
        const Cell& c = layout[static_cast<std::size_t>(o)];
        if (!c.on) continue;
        for (int j = 0; j < 8; ++j) {
            if (inside(layout, o, j)) continue;
            // walked clockwise on screen: from the corner before the side's middle to the one after
            segs.push_back({{o, j}, vertexKey(c, 45.0 * j - 22.5), vertexKey(c, 45.0 * j + 22.5), false});
            starting[segs.back().from] = segs.size() - 1;
        }
    }
    std::vector<Side> out;
    for (;;) {
        // the next outline starts at the first unused side, octagon by octagon, from the top
        std::size_t start = segs.size();
        for (int o = 0; o < maxOctagons && start == segs.size(); ++o)
            for (int k = 0; k < 8 && start == segs.size(); ++k)
                for (std::size_t i = 0; i < segs.size(); ++i)
                    if (!segs[i].used && segs[i].s.octagon == o && segs[i].s.side == (6 + k) % 8) {
                        start = i;
                        break;
                    }
        if (start == segs.size()) break;
        std::size_t cur = start;
        while (!segs[cur].used) {
            segs[cur].used = true;
            out.push_back(segs[cur].s);
            const auto next = starting.find(segs[cur].to);
            if (next == starting.end()) break;
            cur = next->second;
        }
    }
    return out;
}

bool canPlace(const Layout& layout, int col, int row)
{
    if (col < 0 || col >= cols || row < 0 || row >= rows || at(layout, col, row) >= 0) return false;
    bool any = false;
    for (const Cell& c : layout) any = any || c.on;
    if (!any) return true;
    for (int j = 0; j < 8; j += 2)
        if (at(layout, col + dx[j], row + dy[j]) >= 0) return true;
    return false;
}

std::vector<int> strata(int steps, bool twosOnTop)
{
    std::vector<int> st;
    factor(std::max(1, steps), st);
    if (twosOnTop) std::sort(st.begin(), st.end());
    else std::sort(st.rbegin(), st.rend());
    return st;
}

std::vector<int> indispensability(int steps, bool twosOnTop)
{
    return indispensabilityOf(strata(steps, twosOnTop));
}

std::vector<int> metricWeight(int steps, bool twosOnTop)
{
    const std::vector<int> st = strata(steps, twosOnTop);
    std::vector<int> w(static_cast<std::size_t>(std::max(1, steps)), 1);
    int period = 1;
    for (auto it = st.rbegin(); it != st.rend(); ++it) {   // the finest level up
        period *= *it;
        for (int n = 0; n < steps; n += period) ++w[static_cast<std::size_t>(n)];
    }
    return w;
}

const char* algorithmName(int a)
{
    static const char* names[] = {"EUCLID", "METRIC", "INDISP", "BITWISE", "MODULO"};
    return names[std::clamp(a, 0, algorithmCount - 1)];
}

const char* bitOpName(int op)
{
    static const char* names[] = {"i AND A", "i OR A", "i XOR A", "i XOR i>>A", "i x A"};
    return names[std::clamp(op, 0, bitOpCount - 1)];
}

const char* logicName(int l)
{
    static const char* names[] = {"OWN", "AND", "OR", "XOR", "NOT"};
    return names[std::clamp(l, 0, logicCount - 1)];
}

Pattern generate(const Generator& g, int steps, bool twosOnTop)
{
    Pattern raw{};
    steps = std::clamp(steps, 0, maxSteps);
    if (steps == 0) return raw;
    switch (g.algorithm) {
    case euclid: {
        const int k = std::clamp(g.fill, 0, steps);
        for (int i = 0; i < steps; ++i) raw[static_cast<std::size_t>(i)] = (i * k) % steps < k;
        break;
    }
    case metric: raw = strongest(metricWeight(steps, twosOnTop), steps, g.fill); break;
    case indisp: raw = strongest(indispensability(steps, twosOnTop), steps, g.fill); break;
    case bitwise:
        for (int i = 0; i < steps; ++i) {
            int r = 0;
            switch (g.op) {
            case bitAnd: r = i & g.a; break;
            case bitOr: r = i | g.a; break;
            case bitXor: r = i ^ g.a; break;
            case bitShiftXor: r = i ^ (i >> std::clamp(g.a, 0, 30)); break;
            default: r = i * g.a; break;
            }
            raw[static_cast<std::size_t>(i)] = (r & g.b) != 0;
        }
        break;
    default: {   // MODULO
        const int m = std::max(1, g.b);
        for (int i = 0; i < steps; ++i) raw[static_cast<std::size_t>(i)] = (i * g.a) % m < g.fill;
        break;
    }
    }
    Pattern out{};
    const int r = ((g.rotate % steps) + steps) % steps;
    for (int i = 0; i < steps; ++i) out[static_cast<std::size_t>((i + r) % steps)] = raw[static_cast<std::size_t>(i)];
    return out;
}

std::array<Pattern, maxOctagons> patterns(const Layout& layout, const std::array<Generator, maxOctagons>& gens, int steps, bool twosOnTop)
{
    std::array<Pattern, maxOctagons> raw{}, out{};
    for (int o = 0; o < maxOctagons; ++o)
        if (layout[static_cast<std::size_t>(o)].on) raw[static_cast<std::size_t>(o)] = generate(gens[static_cast<std::size_t>(o)], steps, twosOnTop);
    for (int o = 0; o < maxOctagons; ++o) {
        const std::size_t k = static_cast<std::size_t>(o);
        out[k] = raw[k];
        const int logic = gens[k].logic;
        if (!layout[k].on || logic == logicNone) continue;
        Pattern them{};
        bool any = false;
        for (int j = 0; j < 8; j += 2)
            if (const int n = neighbour(layout, o, j); n >= 0) {
                any = true;
                for (int i = 0; i < maxSteps; ++i) them[static_cast<std::size_t>(i)] = them[static_cast<std::size_t>(i)] || raw[static_cast<std::size_t>(n)][static_cast<std::size_t>(i)];
            }
        if (!any) continue;   // nothing touches it: its own pattern
        for (int i = 0; i < steps; ++i) {
            const bool a = raw[k][static_cast<std::size_t>(i)], b = them[static_cast<std::size_t>(i)];
            out[k][static_cast<std::size_t>(i)] = logic == logicAnd ? (a && b) : logic == logicOr ? (a || b) : logic == logicXor ? (a != b) : (a && !b);
        }
    }
    return out;
}

std::string describe(const Generator& g, int steps)
{
    char t[64];
    switch (g.algorithm) {
    case euclid: std::snprintf(t, sizeof t, "E(%d,%d)", std::min(g.fill, steps), steps); break;
    case metric: std::snprintf(t, sizeof t, "METRIC %d", g.fill); break;
    case indisp: std::snprintf(t, sizeof t, "INDISP %d", g.fill); break;
    case bitwise: {
        std::string op = bitOpName(g.op);
        const auto p = op.rfind('A');
        if (p != std::string::npos) op.replace(p, 1, std::to_string(g.a));
        std::snprintf(t, sizeof t, "(%s)&%d", op.c_str(), g.b);
        break;
    }
    default: std::snprintf(t, sizeof t, "%di%%%d<%d", g.a, std::max(1, g.b), g.fill); break;
    }
    std::string s = t;
    if (g.rotate % std::max(1, steps) != 0) s += " >" + std::to_string(g.rotate % std::max(1, steps));
    return s;
}

}  // namespace hive
