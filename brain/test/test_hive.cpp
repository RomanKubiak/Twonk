// The HIVE's model: the outline's step counts, the metre functions against their published
// values, and the generators.
#include "NOTES/HIVE/Hive.hpp"

#include <cstdio>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const std::string& what)
{
    std::printf("%-72s %s\n", what.c_str(), ok ? "ok" : "FAIL");
    if (!ok) ++failures;
}

hive::Layout cells(std::initializer_list<std::pair<int, int>> at)
{
    hive::Layout l{};
    int i = 0;
    for (const auto& [c, r] : at) l[static_cast<std::size_t>(i++)] = {true, c, r};
    return l;
}

std::string bits(const hive::Pattern& p, int n)
{
    std::string s;
    for (int i = 0; i < n; ++i) s += p[static_cast<std::size_t>(i)] ? 'x' : '.';
    return s;
}

}  // namespace

int main()
{
    // the outline: one step a side on the outside
    check(hive::outline(cells({{1, 1}})).size() == 8, "one octagon: 8 steps");
    check(hive::outline(cells({{1, 1}, {2, 1}})).size() == 14, "two side by side: 14");
    check(hive::outline(cells({{0, 1}, {1, 1}, {2, 1}})).size() == 20, "three in a row: 20");
    check(hive::outline(cells({{1, 0}, {1, 1}, {2, 1}})).size() == 20, "three in an L: 20");
    check(hive::outline(cells({{0, 1}, {1, 1}, {2, 1}, {3, 1}})).size() == 26, "four in a row: 26");
    check(hive::outline(cells({{0, 1}, {1, 1}, {2, 1}, {1, 0}})).size() == 26, "four in a T: 26");
    check(hive::outline(cells({{1, 0}, {2, 0}, {1, 1}, {2, 1}})).size() == 20, "a 2 x 2 block: 20 (the middle gap's sides inside)");
    check(hive::outline(cells({{0, 0}, {2, 0}})).size() == 16, "two apart: two outlines, 16");
    {
        // walked clockwise from octagon 1's top: N, NE, E... for one octagon
        const auto o = hive::outline(cells({{1, 1}}));
        bool ok = true;
        for (int i = 0; i < 8; ++i) ok = ok && o[static_cast<std::size_t>(i)].side == (6 + i) % 8;
        check(ok, "one octagon's sides in order N, NE, E, SE ... clockwise");
        // two: the walk crosses to the second octagon and comes back, every side once
        const auto t = hive::outline(cells({{1, 1}, {2, 1}}));
        int first = 0, second = 0;
        for (const hive::Side& s : t) (s.octagon == 0 ? first : second)++;
        check(first == 7 && second == 7 && t[0].octagon == 0 && t[0].side == 6, "two: 7 sides each, from the first one's top");
    }
    check(hive::canPlace(cells({{1, 1}}), 2, 1) && !hive::canPlace(cells({{1, 1}}), 2, 2) && !hive::canPlace(cells({{1, 1}}), 1, 1),
          "placing: only beside the hive on a straight side, never on one");

    // Barlow's indispensability, 4/4 in sixteenths (his table)
    {
        const std::vector<int> want = {15, 0, 8, 4, 12, 2, 10, 6, 14, 1, 9, 5, 13, 3, 11, 7};
        check(hive::indispensability(16, false) == want, "indispensability of 2x2x2x2 is Barlow's 15 0 8 4 12 2 10 6 ...");
        const std::vector<int> three = hive::indispensability(3, false);
        check(three == std::vector<int>({2, 0, 1}), "of 3: 2 0 1");
        // every length a permutation of 0 .. n-1, the downbeat on top
        bool ok = true;
        for (int n = 1; n <= 64; ++n)
            for (bool twos : {false, true}) {
                std::vector<int> v = hive::indispensability(n, twos);
                std::vector<bool> seen(static_cast<std::size_t>(n), false);
                for (int x : v) if (x >= 0 && x < n) seen[static_cast<std::size_t>(x)] = true;
                for (bool s : seen) ok = ok && s;
                ok = ok && static_cast<int>(v.size()) == n && v[0] == n - 1;
            }
        check(ok, "every length 1..64: a permutation, the downbeat the highest");
    }
    // metric weight
    {
        const std::vector<int> w = hive::metricWeight(8, false);
        check(w == std::vector<int>({4, 1, 2, 1, 3, 1, 2, 1}), "metric weight of 8: 4 1 2 1 3 1 2 1");
        check(hive::strata(20, false) == std::vector<int>({5, 2, 2}) && hive::strata(20, true) == std::vector<int>({2, 2, 5}), "20: 5x2x2 or 2x2x5");
    }

    // the generators
    hive::Generator g;
    g.algorithm = hive::euclid;
    g.fill = 3;
    check(bits(hive::generate(g, 8, false), 8) == "x..x..x.", "E(3,8) x..x..x.");
    g.rotate = 1;
    check(bits(hive::generate(g, 8, false), 8) == ".x..x..x", "rotated one later");
    g = hive::Generator{};
    g.algorithm = hive::indisp;
    g.fill = 4;
    check(bits(hive::generate(g, 16, false), 16) == "x...x...x...x...", "INDISP 4 of 16: the four beats");
    g.fill = 2;
    check(bits(hive::generate(g, 16, false), 16) == "x.......x.......", "INDISP 2 of 16: one and three");
    g = hive::Generator{};
    g.algorithm = hive::metric;
    g.fill = 2;
    check(bits(hive::generate(g, 8, false), 8) == "x...x...", "METRIC 2 of 8");
    g = hive::Generator{};
    g.algorithm = hive::bitwise;
    g.op = hive::bitAnd;
    g.a = 3;
    g.b = 3;
    check(bits(hive::generate(g, 8, false), 8) == ".xxx.xxx", "BITWISE (i AND 3) & 3");
    g = hive::Generator{};
    g.algorithm = hive::modulo;
    g.a = 3;
    g.b = 8;
    g.fill = 3;
    check(bits(hive::generate(g, 8, false), 8) == "x..x..x.", "MODULO 3i % 8 < 3");
    // logic with a neighbour
    {
        const hive::Layout l = cells({{1, 1}, {2, 1}, {0, 0}});
        std::array<hive::Generator, hive::maxOctagons> gens{};
        gens[0].algorithm = hive::euclid, gens[0].fill = 4;                    // x.x.x.x. on 8
        gens[1].algorithm = hive::euclid, gens[1].fill = 2;                    // x...x...
        gens[0].logic = hive::logicNot;
        gens[2].logic = hive::logicAnd;                                        // touches nothing
        const auto p = hive::patterns(l, gens, 8, false);
        check(bits(p[0], 8) == "..x...x.", "NOT: its hits less its neighbour's");
        check(bits(p[2], 8) == bits(hive::generate(gens[2], 8, false), 8), "logic with no neighbour: its own pattern");
    }
    check(hive::describe(g, 8) == "3i%8<3", "described");

    std::printf(failures ? "%d FAILED\n" : "test_hive: ok\n", failures);
    return failures ? 1 : 0;
}
