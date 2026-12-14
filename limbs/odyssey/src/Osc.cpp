#include "Osc.hpp"

#include "Fast.hpp"

#include <cmath>

namespace odyssey {

namespace {

/// @brief PolyBLEP residual for a discontinuity at phase @p t with step @p dt.
float polyBlep(float t, float dt) {
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}


}  // namespace

void Osc::init(float) {
    phase = 0.0f;
    wrapped = false;
    lastPulse = 0.0f;
}

float Osc::advance(float inc) {
    const float dt = inc;
    phase += dt;
    wrapped = false;
    if (phase >= 1.0f) {
        phase -= 1.0f;
        wrapped = true;
    }
    return dt;
}

float Osc::render(float inc, OscWave wave, float mix, float pw) {
    float dt = advance(inc);
    float t = phase;

    float saw = 2.0f * t - 1.0f;
    saw -= polyBlep(t, dt);

    if (pw < 0.05f) pw = 0.05f;
    if (pw > 0.95f) pw = 0.95f;
    float pulse = (t < pw) ? 1.0f : -1.0f;
    pulse += polyBlep(t, dt);
    float t2 = t - pw;
    if (t2 < 0.0f) t2 += 1.0f;
    pulse -= polyBlep(t2, dt);
    lastPulse = pulse;          // kept for the ring modulator, whatever wave is selected

    switch (wave) {
        case OscWave::tri:  return 2.0f * std::fabs(saw) - 1.0f;
        case OscWave::sine: return fast::sinTurns(t);
        case OscWave::saw:
        case OscWave::pulse:
            break;      // saw and pulse are the endpoints of the morph below
    }
    return saw * (1.0f - mix) + pulse * mix;
}

float Osc::square(float inc) {
    float dt = advance(inc);
    float t = phase;
    float sq = (t < 0.5f) ? 1.0f : -1.0f;
    sq += polyBlep(t, dt);
    float t2 = t - 0.5f;
    if (t2 < 0.0f) t2 += 1.0f;
    sq -= polyBlep(t2, dt);
    return sq;
}

void Osc::syncFrom(const Osc& master) {
    if (master.wrapped) phase = 0.0f;
}

}  // namespace odyssey
