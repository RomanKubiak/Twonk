#include "HivePlayer.hpp"

#include <algorithm>
#include <cmath>

/// @file HivePlayer.cpp
/// @brief The HIVE's patterns from its settings, and its octagons played.

HiveState::HiveState(const HiveSettings& settings) : HiveSettings(settings)
{
    // two octagons on one cell (a hand-edited session): the later one is left out
    for (std::size_t o = 1; o < layout.size(); ++o)
        for (std::size_t e = 0; e < o; ++e)
            if (layout[o].on && layout[e].on && layout[o].col == layout[e].col && layout[o].row == layout[e].row) layout[o].on = false;
    outline = hive::outline(layout);
    sides = static_cast<int>(outline.size());
    length = sides == 0 ? 0 : std::clamp(sides + offset, 1, hive::maxSteps);
    for (Voice& v : voices)
        if (v.clock == hive::clockHive) v.ticksPerStep = ticksPerStep;
    if (length > 0) {
        patterns = hive::patterns(layout, gens, length, twosOnTop);
        weight = hive::indispensability(length, twosOnTop);
    }
}

void HivePlayer::transport(bool running, std::int64_t, Seq1601::NoteSink&)
{
    if (!running) {
        rest(~std::uint32_t{0});
        return;
    }
    const HiveState now(settings);
    settings.layout = now.layout;
    length = now.length;
    patterns = now.patterns;
    for (std::size_t k = 0; k < weight.size(); ++k) weight[k] = k < now.weight.size() ? now.weight[k] : 0;
}

void HivePlayer::rest(std::uint32_t lanes)
{
    for (std::size_t o = 0; o < shown.size(); ++o)
        if ((lanes >> o) & 1u) {
            shown[o] = -1;
            freeRunning[o] = false;
        }
    for (std::size_t k = 0; k < queue.size();)
        if ((lanes >> queue[k].octagon) & 1u) queue.erase(&queue[k]);
        else ++k;
}

bool HivePlayer::startLanes(std::uint32_t which, std::uint32_t, std::int64_t from)
{
    rest(which);
    for (std::size_t o = 0; o < origin.size(); ++o)
        if ((which >> o) & 1u) origin[o] = from;
    return true;
}

void HivePlayer::play(int o, int step, double stepSeconds, double stepFrames, std::uint64_t frame, Seq1601::NoteSink& notes)
{
    const std::size_t k = static_cast<std::size_t>(o);
    if (frame == 0) shown[k] = step;
    else queue.push_back({frame, o, step});
    const HiveSettings::Voice& v = settings.voices[k];
    if (v.mute || v.target == 0 || !patterns[k][static_cast<std::size_t>(step)]) return;
    const float w = length > 1 ? static_cast<float>(weight[static_cast<std::size_t>(step)]) / static_cast<float>(length - 1) : 1.0f;
    Seq1601::NoteSink::Hit h;
    h.lane = o;
    h.target = v.target;
    h.note = v.note;
    h.velocity = std::clamp(static_cast<int>(std::lround(static_cast<float>(v.velocity) * (1.0f - v.accent + v.accent * w))), 1, 127);
    h.gate = v.gate;
    h.stepSeconds = stepSeconds;
    h.stepFrames = stepFrames;
    h.frame = frame;
    notes.lane(o);
    notes.hit(h);
}

void HivePlayer::playTick(std::int64_t tick, std::uint64_t frame, double framesPerTick, std::uint32_t lanes, Seq1601::NoteSink& notes)
{
    if (length <= 0) return;
    for (int o = 0; o < hive::maxOctagons; ++o) {
        const std::size_t k = static_cast<std::size_t>(o);
        if (!((lanes >> o) & 1u) || !settings.layout[k].on || settings.voices[k].clock == hive::clockFree || tick < origin[k]) continue;
        const std::int64_t at = tick - origin[k], tps = ticksOf(o);
        if (at % tps != 0) continue;
        const double stepFrames = framesPerTick * static_cast<double>(tps);
        play(o, static_cast<int>((at / tps) % length), stepFrames / rate, stepFrames, frame, notes);
    }
}

void HivePlayer::playFree(std::int64_t now, std::int64_t horizon, double framesASecond, std::uint32_t lanes, bool atOnce, Seq1601::NoteSink& notes)
{
    rate = framesASecond;
    for (int o = 0; o < hive::maxOctagons; ++o) {
        const std::size_t k = static_cast<std::size_t>(o);
        const HiveSettings::Voice& v = settings.voices[k];
        if (length <= 0 || !((lanes >> o) & 1u) || !settings.layout[k].on || v.clock != hive::clockFree) {
            freeRunning[k] = false;
            continue;
        }
        const double stepFrames = framesASecond * 60.0 / std::max(1, v.bpm) / 4.0;   // a 16th
        if (!freeRunning[k] || freeNext[k] < static_cast<double>(now) - framesASecond) {
            freeRunning[k] = true;
            freeNext[k] = static_cast<double>(now);
            freeStep[k] = 0;
        }
        while (freeNext[k] <= static_cast<double>(horizon)) {
            play(o, static_cast<int>(freeStep[k] % length), stepFrames / framesASecond, stepFrames,
                 atOnce ? 0 : static_cast<std::uint64_t>(std::max(1.0, std::round(freeNext[k]))), notes);
            freeNext[k] += stepFrames;
            ++freeStep[k];
        }
    }
}

void HivePlayer::showUpTo(std::uint64_t frame)
{
    for (std::size_t k = 0; k < queue.size();)
        if (queue[k].frame <= frame) {
            shown[static_cast<std::size_t>(queue[k].octagon)] = queue[k].step;
            queue.erase(&queue[k]);
        } else {
            ++k;
        }
}
