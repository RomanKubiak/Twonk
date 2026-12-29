#pragma once

#include <array>
#include <string>
#include <vector>

/// @file Hive.hpp
/// @brief The HIVE page's rhythm generators, apart from any screen or engine: the octagons'
///        layout, the outline that sets the step count, and the patterns.
///
/// Up to eight octagons on a small grid, joined edge to edge as the truncated square tiling
/// joins them: on their four straight sides (N, E, S, W); the diagonal sides face the small
/// square gaps. The hive's outline - the sides on its outside, walked clockwise - is the
/// pattern: one step a side, so one octagon is 8 steps, two are 14, three in a row 20, a 2 x 2
/// block 20 (the four sides round its middle gap are inside). Every octagon runs that many
/// steps, give or take the page's LENGTH offset; each makes its own pattern, and one that
/// touches others can combine its pattern with theirs (AND, OR, XOR, NOT).
namespace hive {

constexpr int maxOctagons = 8;      ///< octagons a hive can have
constexpr int cols = 4, rows = 3;   ///< the grid they sit on
constexpr int maxSteps = 64;        ///< the longest pattern, LENGTH reckoned in

/// @brief How an octagon is clocked: with the hive (the page's STEP), at a division of its own
///        locked to the transport, or free at a tempo of its own.
enum Clock { clockHive, clockSync, clockFree, clockCount };
/// @brief "HIVE", "SYNC" or "FREE".
const char* clockName(int clock);
/// @brief SYNC's divisions, coarse to fine: straight, dotted and triplet, each a whole number of
///        the transport's 24-a-beat ticks.
struct SyncDivision {
    const char* label;   ///< "1/16T"
    int ticks;           ///< a step's length, 24 a beat
};
constexpr int syncDivisionCount = 16;   ///< how many there are
/// @brief Division @p index, held to 0 .. syncDivisionCount - 1.
const SyncDivision& syncDivision(int index);
constexpr int defaultSyncDivision = 11;   ///< 1/16

/// @brief Where an octagon is.
struct Cell {
    bool on = false;   ///< whether the octagon is in the hive
    int col = 0, row = 0;   ///< its square of the grid, 0 .. cols - 1 and 0 .. rows - 1
};
/// @brief Where each octagon is, by its number from 0.
using Layout = std::array<Cell, maxOctagons>;

/// @brief A side of an octagon: 0 E, 1 SE, 2 S, 3 SW, 4 W, 5 NW, 6 N, 7 NE (clockwise on screen).
struct Side {
    int octagon = 0;   ///< its number, from 0
    int side = 0;   ///< 0..7 as above
};

/// @brief The octagon touching @p octagon across straight side @p side (0, 2, 4, 6), or -1.
int neighbour(const Layout& layout, int octagon, int side);
/// @brief Whether side @p side of @p octagon is inside the hive: shared with another, or round
///        a gap the hive closes in (a diagonal side with octagons on its three other corners).
bool inside(const Layout& layout, int octagon, int side);
/// @brief The outside sides, walked clockwise from octagon 1's top (each closed outline in turn
///        if the hive is in pieces). Its size is the hive's step count.
std::vector<Side> outline(const Layout& layout);
/// @brief Whether a new octagon may go at (@p col, @p row): on the grid, free, and touching
///        the hive on a straight side (anywhere, when the hive is empty).
bool canPlace(const Layout& layout, int col, int row);

/// @brief The metre's strata for @p steps, coarsest first: its prime factors, the odd ones on
///        top (20: 5 x 2 x 2, five beats of four) or the twos (20: 2 x 2 x 5).
std::vector<int> strata(int steps, bool twosOnTop);
/// @brief Clarence Barlow's indispensability of every pulse (0 the least, steps - 1 the
///        downbeat), stratum by stratum: a pulse on the coarser grid takes the coarser
///        metre's value above every pulse off it; a pulse off it is ranked by its place in its
///        group and then by the coarser pulse it leads into. 2 and 3 as Barlow gives them; a
///        larger prime is read additively (5 = 3 + 2, 7 = 3 + 2 + 2), its groups' starts first.
std::vector<int> indispensability(int steps, bool twosOnTop);
/// @brief Lerdahl & Jackendoff's metric weight: on how many levels of the metre a pulse is a
///        beat (1 for every pulse, more on the beats, the most on the downbeat).
std::vector<int> metricWeight(int steps, bool twosOnTop);

/// @brief What an octagon generates.
enum Algorithm { euclid, metric, indisp, bitwise, modulo, algorithmCount };
const char* algorithmName(int algorithm);   ///< "INDISP", for the screen
/// @brief BITWISE: r = i OP A, a hit where r & B is not zero.
enum BitOp { bitAnd, bitOr, bitXor, bitShiftXor, bitMul, bitOpCount };
const char* bitOpName(int op);   ///< "i XOR A"
/// @brief How an octagon takes the patterns of the octagons it touches (their OR).
enum Logic { logicNone, logicAnd, logicOr, logicXor, logicNot, logicCount };
const char* logicName(int logic);   ///< "AND"; "OWN" for none

/// @brief One octagon's settings.
struct Generator {
    int algorithm = euclid;   ///< an @ref Algorithm
    int fill = 3;      ///< EUCLID's pulses; METRIC's / INDISP's strongest; MODULO's threshold
    int rotate = 0;    ///< the pattern later by this many steps
    int a = 1, b = 1;  ///< BITWISE's operands, MODULO's multiplier and modulus
    int op = bitAnd;   ///< BITWISE's operation
    int logic = logicNone;   ///< a @ref Logic
};

/// @brief Which steps are hits. Only the first ones, as many as the pattern has steps, count.
using Pattern = std::array<bool, maxSteps>;
/// @brief @p g's own pattern over @p steps (rotated, before any logic).
Pattern generate(const Generator& g, int steps, bool twosOnTop);
/// @brief Every octagon's pattern, its logic applied with the raw patterns of those it touches.
std::array<Pattern, maxOctagons> patterns(const Layout& layout, const std::array<Generator, maxOctagons>& gens, int steps, bool twosOnTop);
/// @brief A short description: "E(3,14) +2", "INDISP 5", "i XOR 3 & 1"...
std::string describe(const Generator& g, int steps);

}  // namespace hive
