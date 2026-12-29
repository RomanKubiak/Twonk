#include "NoteSampler.hpp"

#include <algorithm>
#include <cmath>

/// @file NoteSampler.cpp
/// @brief The voices that play sounds linked to notes.

void NoteSampler::start(const Start& s, std::shared_ptr<const void> keep)
{
    if (!s.left || !s.right || s.frames < 4 || s.rack < 0 || s.rack >= racks) return;
    held[s.key] = std::move(keep);   // before the audio thread can hear of it
    Command c;
    c.s = s;
    c.s.from = std::min(s.from, s.frames - 4);
    if (!commands.push(c)) held.erase(s.key);
}

void NoteSampler::stop(std::uint64_t key, std::uint64_t frame)
{
    if (!playing(key)) return;
    Command c;
    c.kind = Command::stopIt;
    c.s.key = key, c.s.frame = frame;
    commands.push(c);
}

void NoteSampler::stopAll()
{
    Command c;
    c.kind = Command::stopEvery;
    commands.push(c);
}

void NoteSampler::poll()
{
    std::uint64_t key = 0;
    while (done.pop(key)) held.erase(key);
}

void NoteSampler::finish(Voice& v)
{
    v.on = false;
    done.push(v.s.key);
}

void NoteSampler::begin(std::uint64_t blockStart, double sampleRate)
{
    block = blockStart;
    if (sampleRate > 0.0) rate = sampleRate;
    Command c;
    while (commands.pop(c)) {
        if (c.kind == Command::startIt) {
            Voice* to = nullptr;
            for (Voice& v : voices)
                if (!v.on) { to = &v; break; }
            if (!to) {   // the quietest of those let go, else the one that started first
                for (Voice& v : voices)
                    if (!to || (v.letGo && (!to->letGo || v.level < to->level)) || (!to->letGo && !v.letGo && v.s.frame < to->s.frame)) to = &v;
                finish(*to);
            }
            *to = Voice{};
            to->s = c.s;
            to->at = c.s.from;
            to->on = true;
        } else {
            for (Voice& v : voices)
                if (v.on && (c.kind == Command::stopEvery || v.s.key == c.s.key)) v.endAt = std::min(v.endAt, std::max(c.s.frame, block));
        }
    }
}

bool NoteSampler::render(int rack, float* left, float* right, unsigned int frames)
{
    bool any = false;
    for (Voice& v : voices) {
        if (!v.on || v.s.rack != rack) continue;
        any = true;
        const Start& s = v.s;
        const float up = 1.0f / std::max(1.0f, static_cast<float>(s.attack * rate)), sustain = std::clamp(s.sustain, 0.0f, 1.0f);
        const float down = 1.0f - std::exp(-4.0f / std::max(1.0f, static_cast<float>(s.decay * rate)));   // there after its time, near enough
        const float out = 1.0f - std::exp(-5.0f / std::max(48.0f, static_cast<float>(s.release * rate)));
        const double last = static_cast<double>(s.frames) - 1.0;
        for (unsigned int i = 0; i < frames; ++i) {
            const std::uint64_t now = block + i;
            if (now < s.frame) continue;
            if (!v.letGo && now >= v.endAt) v.letGo = true, v.stage = 2;
            if (v.stage == 0) {
                v.level += up;
                if (v.level >= 1.0f) v.level = 1.0f, v.stage = 1;
            } else if (v.stage == 1) {
                v.level += (sustain - v.level) * down;
            } else {
                v.level -= (v.level + 0.0005f) * out;
                if (v.level <= 0.0005f) { finish(v); break; }
            }
            if (v.at >= last) {
                if (!s.around) { finish(v); break; }
                v.at = s.from + std::fmod(v.at - s.from, std::max(1.0, last - s.from));
            }
            const auto k = static_cast<std::uint32_t>(v.at);
            const float t = static_cast<float>(v.at - k);
            float g = v.level * s.gain;
            // where it is cut - its start inside the sound, its end - a millisecond's fade, so neither clicks
            const float edge = static_cast<float>(0.001 * rate * s.rate);
            if (s.from > 0) g *= std::min(1.0f, static_cast<float>(v.at - s.from + 1.0) / edge);
            g *= std::min(1.0f, static_cast<float>(last - v.at) / edge);
            left[i] += g * (s.left[k] + t * (s.left[k + 1] - s.left[k]));
            right[i] += g * (s.right[k] + t * (s.right[k + 1] - s.right[k]));
            v.at += s.rate;
        }
    }
    return any;
}
