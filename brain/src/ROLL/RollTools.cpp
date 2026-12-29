#include "RollTools.hpp"

#include "DRUMS/Groove.hpp"

#include <algorithm>
#include <cmath>

/// @file RollTools.cpp
/// @brief The piano roll's tools worked out: QUANTIZE, HUMANIZE, GROOVE, GENERATE, CHOP, legato.

namespace rolltools {

namespace {
constexpr int fine = SynthPattern::fine;

/// 0..1, the same for the same numbers.
float chance(int seed, int a, int b = 0)
{
    std::uint32_t x = static_cast<std::uint32_t>(seed) * 0x9E3779B1u ^ static_cast<std::uint32_t>(a) * 0x85EBCA77u ^ static_cast<std::uint32_t>(b) * 0xC2B2AE3Du;
    x ^= x >> 15, x *= 0x2C1B3C6Du, x ^= x >> 12, x *= 0x297A2D39u, x ^= x >> 15;
    return static_cast<float>(x >> 8) / 16777216.0f;
}
/// Around 0, mostly small, within -1..1.
float uneven(int seed, int a, int b) { return (chance(seed, a, b) + chance(seed, a, b + 64) + chance(seed, a, b + 128)) / 1.5f - 1.0f; }

int rounded(double v) { return static_cast<int>(std::lround(v)); }
/// How late a preset's swing plays step @p step, in fine parts.
double late(int preset, int step) { return step % 2 != 0 ? (groove::presetSwing(preset) - 50) / 50.0 * fine : 0.0; }
}  // namespace

bool in(const Ids& ids, std::uint32_t id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); }

Notes quantize(const Notes& notes, const Ids& ids, const Quantize& q)
{
    Notes out = notes;
    const int grid = std::max(1, q.grid);
    const double off = (std::clamp(q.swing, 50, 75) - 50) / 50.0 * grid;
    const auto nearest = [&](int at) {   // among the lines as the swing puts them
        const int k = rounded(static_cast<double>(at) / grid);
        double best = 0.0, far = 1e9;
        for (int i = std::max(0, k - 1); i <= k + 1; ++i) {
            const double line = i * static_cast<double>(grid) + (i % 2 != 0 ? off : 0.0);
            if (std::fabs(line - at) < far) far = std::fabs(line - at), best = line;
        }
        return best;
    };
    for (Note& n : out) {
        if (!in(ids, n.id)) continue;
        const int finish = n.finish();
        if (q.starts) n.at = rounded(n.at + (nearest(n.at) - n.at) * q.strength);
        if (!q.ends) continue;
        const double to = std::max(nearest(finish), n.at + static_cast<double>(std::min(grid, fine)) * 0.5);
        n.span = std::max(SynthPattern::shortest, rounded(finish + (to - finish) * q.strength) - n.at);
    }
    return out;
}

Notes humanize(const Notes& notes, const Ids& ids, const Humanize& h)
{
    Notes out = notes;
    for (Note& n : out) {
        if (!in(ids, n.id)) continue;
        const int id = static_cast<int>(n.id);
        n.at = std::max(0, n.at + rounded(uneven(h.seed, id, 1) * h.time * 0.5f * fine));
        n.velocity = std::clamp(n.velocity + rounded(uneven(h.seed, id, 2) * h.velocity * 60.0f), 1, 127);
        n.span = std::max(SynthPattern::shortest, rounded(n.span * (1.0f + uneven(h.seed, id, 3) * h.length * 0.8f)));
    }
    return out;
}

Notes feel(const Notes& notes, const Ids& ids, const Feel& f, int ticksPerStep)
{
    Notes out = notes;
    if (f.preset <= 0) return out;
    for (Note& n : out) {
        if (!in(ids, n.id)) continue;
        const int step = n.start();
        const groove::Point c = groove::curve(f.preset, step, ticksPerStep);
        n.velocity = std::clamp(rounded(n.velocity * (1.0f + (c.level - 1.0f) * f.level)), 1, 127);
        n.at = std::max(0, n.at + rounded((c.time * fine + late(f.preset, step)) * f.time));
        n.span = std::max(SynthPattern::shortest, rounded(n.span * (1.0f + c.decay * f.length)));
    }
    return out;
}

const char* orderName(int order)
{
    static constexpr const char* names[Generate::orders] = {"UP", "DOWN", "UP DOWN", "RANDOM", "BASS + TOP", "CHORDS"};
    return names[std::clamp(order, 0, Generate::orders - 1)];
}

Notes generate(const Notes& notes, const Ids& ids, const Generate& g, int from, int to, int ticksPerStep, int& made)
{
    made = 0;
    std::vector<int> pitches;
    Note like;   // what the new notes have besides: the first one's events and sound
    bool any = false;
    int loud = 0;
    for (const Note& n : notes) {
        if (!in(ids, n.id)) continue;
        if (!any) like = n, any = true;
        pitches.push_back(n.pitch);
        loud = std::max(loud, n.velocity);
    }
    const int first = from / fine, steps = to / fine - first;
    if (!any || steps <= 0) return notes;
    std::sort(pitches.begin(), pitches.end());
    pitches.erase(std::unique(pitches.begin(), pitches.end()), pitches.end());
    like.glide.clear();

    Notes out;
    for (const Note& n : notes)
        if (!in(ids, n.id)) out.push_back(n);
    // which steps are hit: those the preset plays loudest, with chance in it; a bar at a time, each like the first but for VARY
    const int bar = std::max(1, groove::barTicks / std::max(1, ticksPerStep));
    std::vector<int> hit;
    for (int b = 0; b * bar < steps; ++b) {
        const int size = std::min(bar, steps - b * bar), want = std::clamp(rounded(g.density * size), 1, size);
        std::vector<std::pair<float, int>> weight;
        for (int s = 0; s < size; ++s) {
            const int own = b > 0 && chance(g.seed, s, 700 + b) < g.vary ? b : 0;
            const float level = groove::curve(std::max(1, g.preset), first + b * bar + s, ticksPerStep).level;
            weight.emplace_back(level + 0.55f * chance(g.seed, s, 10 + own), s);
        }
        std::sort(weight.begin(), weight.end(), [](const auto& a, const auto& b2) { return a.first != b2.first ? a.first > b2.first : a.second < b2.second; });
        std::vector<int> mine;
        for (int k = 0; k < want; ++k) mine.push_back(b * bar + weight[static_cast<std::size_t>(k)].second);
        std::sort(mine.begin(), mine.end());
        hit.insert(hit.end(), mine.begin(), mine.end());
    }
    const int count = static_cast<int>(pitches.size());
    for (std::size_t k = 0; k < hit.size(); ++k) {
        const int s = hit[k], b = s / bar, in16 = s % bar, step = first + s, turn = static_cast<int>(k);
        const int own = b > 0 && chance(g.seed, in16, 800 + b) < g.vary ? b : 0;
        const groove::Point c = groove::curve(std::max(1, g.preset), step, ticksPerStep);
        const int next = k + 1 < hit.size() ? hit[k + 1] : steps;
        std::vector<int> play;
        switch (g.order) {
        case Generate::up: play = {pitches[static_cast<std::size_t>(turn % count)]}; break;
        case Generate::down: play = {pitches[static_cast<std::size_t>(count - 1 - turn % count)]}; break;
        case Generate::upDown: {
            const int round = std::max(1, 2 * count - 2), at = turn % round;
            play = {pitches[static_cast<std::size_t>(at < count ? at : round - at)]};
            break;
        }
        case Generate::bassTop:   // the lowest on what is accented, one of the others between
            play = {c.level > 0.7f || count == 1 ? pitches.front() : pitches[static_cast<std::size_t>(1 + std::min(count - 2, static_cast<int>(chance(g.seed, in16, 30 + own) * static_cast<float>(count - 1))))]};
            break;
        case Generate::chord: play = pitches; break;
        default: play = {pitches[static_cast<std::size_t>(std::min(count - 1, static_cast<int>(chance(g.seed, in16, 30 + own) * static_cast<float>(count))))]}; break;
        }
        const int jump = chance(g.seed, in16, 50 + own) < g.octaves ? (chance(g.seed, in16, 60 + own) < 0.5f ? -12 : 12) : 0;
        for (const int p : play) {
            Note n = like;
            n.id = 0;
            n.pitch = p + jump >= SynthPattern::lowestPitch && p + jump <= SynthPattern::highestPitch ? p + jump : p;
            n.velocity = std::clamp(rounded(static_cast<float>(loud) * (0.25f + 0.75f * c.level)), 1, 127);
            n.at = std::max(0, step * fine + rounded(c.time * fine + late(g.preset, step)));
            n.span = std::max(SynthPattern::shortest, rounded((next - s) * fine * std::clamp(g.gate, 0.05f, 1.0f)));
            out.push_back(std::move(n));
            ++made;
        }
    }
    return out;
}

Notes chop(const Notes& notes, const Ids& ids, const Chop& c, int& made)
{
    made = 0;
    Notes out, parts;
    for (const Note& n : notes) {
        const int count = std::min(c.parts, n.span / SynthPattern::shortest);
        if (!in(ids, n.id) || count < 2) {
            out.push_back(n);
            continue;
        }
        const double power = std::pow(2.0, c.speed * 1.2);
        const auto edge = [&](int i) { return 1.0 - std::pow(1.0 - static_cast<double>(i) / count, power); };
        for (int i = 0; i < count; ++i) {
            const double a = edge(i) * n.span, b = edge(i + 1) * n.span;
            const groove::Point g = c.preset > 0 ? groove::curve(c.preset, i, 6) : groove::Point{};
            if (c.preset > 0 && i > 0 && g.level < c.thin) continue;
            Note p = n;
            p.id = 0;
            p.glide.clear();
            p.pitch = std::clamp(static_cast<int>(std::lround(n.pitchIn(rounded(a) / fine))) + c.climb * i, SynthPattern::lowestPitch, SynthPattern::highestPitch);
            p.at = std::max(0, n.at + rounded(a + (g.time + (c.preset > 0 ? late(c.preset, i) / fine : 0.0)) * (b - a) * c.amount));
            p.at = std::min(p.at, n.finish() - SynthPattern::shortest);
            p.span = std::max(SynthPattern::shortest, rounded((b - a) * std::clamp(c.gate, 0.05f, 1.0f)));
            const double x = count > 1 ? static_cast<double>(i) / (count - 1) : 0.0;
            const double fade = c.ramp >= 0.0f ? 1.0 - c.ramp * (1.0 - x) : 1.0 + c.ramp * x;
            p.velocity = std::clamp(rounded(n.velocity * (1.0 + (g.level - 1.0) * c.amount) * (0.05 + 0.95 * fade)), 1, 127);
            if (c.walk && p.sound.on()) p.sound.start = static_cast<float>(n.sound.start + (1.0 - n.sound.start) * a / n.span);
            parts.push_back(std::move(p));
        }
    }
    made = static_cast<int>(parts.size());
    out.insert(out.end(), parts.begin(), parts.end());
    return out;
}

Notes legato(const Notes& notes, const Ids& ids, int fineLength)
{
    Notes out = notes;
    for (Note& n : out) {
        if (!in(ids, n.id)) continue;
        int next = fineLength;
        for (const Note& o : notes)
            if (in(ids, o.id) && o.at > n.at + fine / 4) next = std::min(next, o.at);   // nearer than that it is the same chord
        n.span = std::max(SynthPattern::shortest, next - n.at);
    }
    return out;
}

}  // namespace rolltools
