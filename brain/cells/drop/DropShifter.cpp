#include "DropShifter.hpp"

#include <algorithm>
#include <cmath>

/// @file DropShifter.cpp
/// @brief The DROP insert's pitch shifter; see DropShifter.hpp.

namespace drop {

namespace {

constexpr float nearest = 4.0f;        ///< The head never comes closer to the writing, frames (the interpolation's reach).
constexpr int coarseStep = 4;          ///< Frames in one sample of the search's first look.
constexpr float compareSeconds = 0.008f;   ///< How much of the wave the search compares.

}  // namespace

float toneHz(float tone) { return 400.0f * std::pow(40.0f, std::clamp(tone, 0.0f, 1.0f)); }

void Shifter::prepare(float sampleRate)
{
    rate = sampleRate > 0.0f ? sampleRate : 48000.0f;
    // the longest window, the longest jump back from it and the stretch compared there
    const std::size_t need = static_cast<std::size_t>(rate * (0.002f * maxWindow + 2.0f * compareSeconds)) + 64;
    std::size_t size = 1024;
    while (size < need) size *= 2;
    for (auto& line : lines) line.assign(size, 0.0f);
    coarse.assign(size / coarseStep, 0.0f);
    mask = size - 1;
    coarseMask = coarse.size() - 1;
    spliceCount = 0;
    reset();
}

void Shifter::reset()
{
    for (auto& line : lines) std::fill(line.begin(), line.end(), 0.0f);
    std::fill(coarse.begin(), coarse.end(), 0.0f);
    write = 0;
    coarseSum = 0.0f;
    head = oldHead = nearest;
    fade = 0;
    started = false;
    through = 1.0f;
    still = static_cast<int>(rate);   // settled: a cell that starts off passes the input from the first frame
    clock = 1.0f;
    held = {};
    low = {};
}

/// @brief The line @p delay frames behind the newest sample (Hermite, four points).
float Shifter::read(const std::vector<float>& line, float delay) const
{
    const int whole = static_cast<int>(delay);
    const float t = delay - static_cast<float>(whole);   // towards the older sample
    const std::size_t newest = write - 1 - static_cast<std::size_t>(whole);
    const float a = line[(newest + 1) & mask], b = line[newest & mask], c = line[(newest - 1) & mask], d = line[(newest - 2) & mask];
    const float c1 = 0.5f * (c - a);
    const float c2 = a - 2.5f * b + 2.0f * c - 0.5f * d;
    const float c3 = 0.5f * (d - a) + 1.5f * (b - c);
    return ((c3 * t + c2) * t + c1) * t + b;
}

/// @brief How alike the stretches of @p length frames up to two places in the line are, -1..1.
float Shifter::match(float from, float to, int length) const
{
    const std::size_t a = write - 1 - static_cast<std::size_t>(from), b = write - 1 - static_cast<std::size_t>(to);
    float ab = 0.0f, aa = 1e-9f, bb = 1e-9f;
    for (int i = 0; i < length; i += 2) {
        const std::size_t k = static_cast<std::size_t>(i);
        const float x = lines[0][(a - k) & mask] + lines[1][(a - k) & mask];
        const float y = lines[0][(b - k) & mask] + lines[1][(b - k) & mask];
        ab += x * y;
        aa += x * x;
        bb += y * y;
    }
    return ab / std::sqrt(aa * bb);
}

/// @brief The jump between @p least and @p most frames after which the wave goes on best: towards
///        the newest with @p ahead, else into the past.
float Shifter::findJump(float least, float most, bool ahead) const
{
    const float sign = ahead ? -1.0f : 1.0f;
    const int length = static_cast<int>(rate * compareSeconds);
    // first look: every fourth frame, on the sums of four
    const std::size_t newest = write / coarseStep - 1;
    const std::size_t a = newest - static_cast<std::size_t>(head) / coarseStep;
    const int first = static_cast<int>(std::ceil(least / coarseStep)), last = static_cast<int>(most / coarseStep);
    const int points = length / coarseStep;
    float best = -2.0f;
    int bestAt = first;
    for (int j = first; j <= last; ++j) {
        const std::size_t b = ahead ? a + static_cast<std::size_t>(j) : a - static_cast<std::size_t>(j);
        float ab = 0.0f, aa = 1e-9f, bb = 1e-9f;
        for (int i = 0; i < points; ++i) {
            const float x = coarse[(a - static_cast<std::size_t>(i)) & coarseMask], y = coarse[(b - static_cast<std::size_t>(i)) & coarseMask];
            ab += x * y;
            aa += x * x;
            bb += y * y;
        }
        const float m = ab / std::sqrt(aa * bb);
        if (m > best) best = m, bestAt = j;
    }
    // then to the frame, around it
    float jump = std::clamp(static_cast<float>(bestAt * coarseStep), least, most);
    const float around = jump;
    best = -2.0f;
    for (int j = -coarseStep; j <= coarseStep; ++j) {
        const float by = around + static_cast<float>(j);
        if (by < least || by > most) continue;
        const float m = match(head, head + sign * by, length);
        if (m > best) best = m, jump = by;
    }
    return jump;
}

void Shifter::splice(float jump, int fadeFrames)
{
    oldHead = head;
    head += jump;
    fade = fadeLength = std::max(fadeFrames, 1);
    ++spliceCount;
}

void Shifter::process(float* left, float* right, unsigned int frames, const float* v)
{
    if (lines[0].empty() || frames == 0) return;
    const float window = std::clamp(v[pWindow], minWindow, maxWindow) * 0.001f * rate;
    const int fadeFrames = static_cast<int>(window * 0.2f);
    const bool smart = v[pSplice] < 0.5f;
    float shift = std::clamp(v[pShift], minShift, maxShift);
    if (v[pStep] < 0.5f) shift = std::round(shift);
    const float target = v[pOn] > 0.5f ? shift + std::clamp(v[pFine], -50.0f, 50.0f) * 0.01f : 0.0f;
    if (!started) at = target, started = true;

    // GLIDE: the time an octave takes; none still takes the block, so a moved knob does not click
    const float glide = std::clamp(v[pGlide], 0.0f, 1.0f);
    const float n = static_cast<float>(frames);
    const float seconds = glide * glide * maxGlide;
    const float most = seconds > 0.0f ? 12.0f * n / (seconds * rate) : 100.0f;
    const float next = at + std::clamp(target - at, -most, most);
    const float speedFrom = std::exp2(at / 12.0f), speedTo = std::exp2(next / 12.0f);
    const bool none = std::fabs(at) < 1e-4f && std::fabs(next) < 1e-4f;
    at = next;

    const float crushRate = std::clamp(v[pRate], minRate, maxRate);
    const float tick = crushRate >= maxRate ? 1.0f : std::min(crushRate * 1000.0f / rate, 1.0f);
    const float bits = std::clamp(v[pBits], minBits, maxBits);
    const float levels = bits >= maxBits ? 0.0f : std::exp2(bits - 1.0f);
    const float pole = 1.0f - std::exp(-6.2831853f * std::min(toneHz(v[pTone]), rate * 0.45f) / rate);
    const float mix = std::clamp(v[pMix], 0.0f, 1.0f);
    const float throughStep = 1.0f / (0.01f * rate);
    const int settle = static_cast<int>(0.05f * rate);

    for (unsigned int i = 0; i < frames; ++i) {
        const float in[2] = {left[i], right[i]};
        // the converter: a sample held for its tick, in steps of its bits
        clock += tick;
        if (clock >= 1.0f) {
            clock -= std::floor(clock);
            for (std::size_t c = 0; c < 2; ++c) held[c] = levels > 0.0f ? std::round(in[c] * levels) / levels : in[c];
        }
        lines[0][write & mask] = held[0];
        lines[1][write & mask] = held[1];
        coarseSum += held[0] + held[1];
        ++write;
        if (write % coarseStep == 0) {
            coarse[(write / coarseStep - 1) & coarseMask] = coarseSum;
            coarseSum = 0.0f;
        }

        const float speed = speedFrom + (speedTo - speedFrom) * (static_cast<float>(i) + 1.0f) / n;
        const float drift = 1.0f - speed;   // how far the head falls behind each frame
        head = std::max(head + drift, 2.0f);
        if (fade > 0) oldHead = std::max(oldHead + drift, 2.0f);
        if (fade == 0) {
            const float lead = nearest + std::max(-drift, 0.0f) * static_cast<float>(fadeFrames);
            if (drift >= 0.0f && head > nearest + window) {
                const float far = std::min(head - nearest, window);
                splice(-(smart ? findJump(0.4f * far, far, true) : far), fadeFrames);
            } else if (drift < 0.0f && head < lead) {
                splice(smart ? findJump(0.4f * window, window, false) : window, fadeFrames);
            }
        }

        // no shift for a while (off, or 0): the input itself, without the line's delay
        still = none ? std::min(still + 1, settle) : 0;
        through = std::clamp(through + (still >= settle ? throughStep : -throughStep), 0.0f, 1.0f);

        float* out[2] = {left, right};
        const float share = fade > 0 ? static_cast<float>(fade) / static_cast<float>(fadeLength) : 0.0f;
        for (std::size_t c = 0; c < 2; ++c) {
            float wet = read(lines[c], head);
            if (fade > 0) wet += (read(lines[c], oldHead) - wet) * share;
            low[c][0] += pole * (wet - low[c][0]);
            low[c][1] += pole * (low[c][0] - low[c][1]);
            const float shifted = in[c] + (low[c][1] - in[c]) * mix;
            out[c][i] = through >= 1.0f ? in[c] : shifted + (in[c] - shifted) * through;
        }
        if (fade > 0) --fade;
    }
}

}  // namespace drop
