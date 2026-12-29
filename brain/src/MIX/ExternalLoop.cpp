#include "ExternalLoop.hpp"

#include <algorithm>
#include <cmath>
#include <string>

/// @file ExternalLoop.cpp
/// @brief The EXTERNAL insert's audio, and MEASURE: see ExternalLoop.hpp.

namespace external {

namespace {

constexpr float gainFloor = -40.0f;       ///< dB: the bottom of SEND and RETURN is silence
constexpr float clickLevel = 0.7f;
constexpr float emptySeconds = 0.5f;      ///< what was sent before comes back within this
constexpr float quietSeconds = 0.15f;     ///< then the noise is listened to for this long
constexpr float clickSeconds = 0.001f;

float gainOf(float db) { return db <= gainFloor + 0.01f ? 0.0f : std::pow(10.0f, db / 20.0f); }

void raise(std::atomic<float>& peak, float v)
{
    if (v > peak.load(std::memory_order_relaxed)) peak.store(v, std::memory_order_relaxed);
}

}  // namespace

const FieldInfo& info(int field)
{
    static constexpr FieldInfo fields[fieldCount] = {
        {"on", "External On", 0, 1, 1, 1},
        {"send", "External Send To", 0, 36, 1, 0},   // ChannelMixer::outCodes - 1
        {"return", "External Return From", 0, static_cast<float>(backCodes - 1), 1, 0},
        {"sendgain", "External Send", gainFloor, 12, 0.5f, 0},
        {"returngain", "External Return", gainFloor, 12, 0.5f, 0},
        {"mix", "External Mix", 0, 1, 0.01f, 1},
        {"latency", "External Latency", 0, static_cast<float>(Loop::maxLatencyMs), 0.1f, 0},
        {"early", "External Play Early", 0, 1, 1, 1},
        {"device", "External Device", 0, 9999, 1, 0},
    };
    return fields[std::clamp(field, 0, static_cast<int>(fieldCount) - 1)];
}

const char* backName(int code)
{
    static const std::array<std::string, backCodes> names = [] {
        std::array<std::string, backCodes> list;
        list[0] = "OFF";
        std::size_t n = 1;
        for (const char* kind : {"IN ", "MXR "}) {
            for (int c = 1; c <= deviceInputs; ++c) list[n++] = kind + std::to_string(c);
            for (int c = 1; c <= deviceInputs; c += 2) list[n++] = kind + std::to_string(c) + "/" + std::to_string(c + 1);
        }
        return list;
    }();
    static_assert(deviceInputs == mixerInputs);
    return names[static_cast<std::size_t>(std::clamp(code, 0, backCodes - 1))].c_str();
}

Channels backChannels(int code)
{
    if (code <= 0 || code >= backCodes) return {};
    constexpr int kind = deviceInputs * 3 / 2;
    const int first = (code - 1) / kind * deviceInputs, n = (code - 1) % kind;
    if (n < deviceInputs) return {first + n, first + n};
    return {first + (n - deviceInputs) * 2, first + (n - deviceInputs) * 2 + 1};
}

Loop::Loop()
{
    for (int f = 0; f < fieldCount; ++f) values[static_cast<std::size_t>(f)].store(info(f).def);
    setRate(rate);
}

void Loop::setRate(float hz)
{
    rate = std::max(8000.0f, hz);
    const std::size_t room = static_cast<std::size_t>(rate * static_cast<float>(maxLatencyMs) / 1000.0f) + 2;
    dryLeft.assign(room, 0.0f);
    dryRight.assign(room, 0.0f);
    at = 0;
    running = false;
}

void Loop::set(int field, float value)
{
    if (field < 0 || field >= fieldCount) return;
    const FieldInfo& f = info(field);
    values[static_cast<std::size_t>(field)].store(std::clamp(value, f.min, f.max), std::memory_order_relaxed);
}

/// @brief The step a frame that takes @p r to @p to by the block's end; at once the first time.
float Loop::ramp(Ramp& r, float to, unsigned int frames)
{
    if (r.fresh) {
        r.fresh = false;
        r.now = to;
    }
    return (to - r.now) / static_cast<float>(std::max(1u, frames));
}

void Loop::listen(unsigned int frames, const float* inLeft, const float* inRight, float* outLeft, float* outRight)
{
    const unsigned int empty = static_cast<unsigned int>(emptySeconds * rate);
    const unsigned int quiet = empty + static_cast<unsigned int>(quietSeconds * rate);
    const unsigned int clickEnd = quiet + static_cast<unsigned int>(clickSeconds * rate);
    const unsigned int end = quiet + static_cast<unsigned int>(dryLeft.size()) - 2;
    for (unsigned int i = 0; i < frames; ++i, ++clock) {
        outLeft[i] = outRight[i] = running && clock >= quiet && clock < clickEnd ? clickLevel : 0.0f;
        if (!running) continue;
        const float heard = inLeft ? std::max(std::fabs(inLeft[i]), std::fabs(inRight[i])) : 0.0f;
        if (clock < quiet) {
            if (clock >= empty) noise = std::max(noise, heard);
            continue;
        }
        const float over = std::max(0.02f, 4.0f * noise);
        if (over > 0.8f) {
            result.store(tooNoisy);
            running = false;
        } else if (heard > over) {
            result.store(static_cast<int>(clock - quiet));
            running = false;
        } else if (clock >= end) {
            result.store(noReturn);
            running = false;
        }
    }
}

void Loop::process(float* left, float* right, unsigned int frames, const float* inLeft, const float* inRight, float* outLeft, float* outRight)
{
    if (clearing.exchange(false, std::memory_order_acquire)) {
        std::fill(dryLeft.begin(), dryLeft.end(), 0.0f);
        std::fill(dryRight.begin(), dryRight.end(), 0.0f);
        active = sending = coming = wet = Ramp{};
        running = false;
        if (!wanted.load()) result.store(noReturn);
    }
    if (wanted.exchange(false, std::memory_order_acquire)) {
        running = true;
        clock = 0;
        noise = 0.0f;
    }
    if (running) {   // nothing but the click goes out; the track is heard as it is
        listen(frames, inLeft, inRight, outLeft, outRight);
        active = Ramp{0.0f, false};   // and what the slot does fades in again after it
        return;
    }

    // until it goes somewhere and comes back from somewhere, the signal passes
    const bool patched = get(on) >= 0.5f && get(sendTo) >= 0.5f && get(backFrom) >= 0.5f;
    const float dActive = ramp(active, patched ? 1.0f : 0.0f, frames);
    const float dSend = ramp(sending, gainOf(get(sendGain)), frames);
    const float dComing = ramp(coming, gainOf(get(backGain)), frames);
    const float dWet = ramp(wet, get(mix), frames);
    const std::size_t room = dryLeft.size();
    const std::size_t late = std::min(static_cast<std::size_t>(std::lround(get(latency) * 0.001f * rate)), room - 1);
    float sent = 0.0f, came = 0.0f;
    for (unsigned int i = 0; i < frames; ++i) {
        active.now += dActive, sending.now += dSend, coming.now += dComing, wet.now += dWet;
        const float l = left[i], r = right[i];
        outLeft[i] = l * sending.now * active.now;
        outRight[i] = r * sending.now * active.now;
        dryLeft[at] = l, dryRight[at] = r;
        const std::size_t from = at >= late ? at - late : at + room - late;
        const float bl = inLeft ? inLeft[i] * coming.now : 0.0f, br = inRight ? inRight[i] * coming.now : 0.0f;
        const float ml = dryLeft[from] + (bl - dryLeft[from]) * wet.now, mr = dryRight[from] + (br - dryRight[from]) * wet.now;
        left[i] = l + (ml - l) * active.now;
        right[i] = r + (mr - r) * active.now;
        if (++at == room) at = 0;
        sent = std::max({sent, std::fabs(outLeft[i]), std::fabs(outRight[i])});
        came = std::max({came, std::fabs(bl), std::fabs(br)});
    }
    raise(sendPeak, sent);
    raise(backPeak, came);
}

}  // namespace external
