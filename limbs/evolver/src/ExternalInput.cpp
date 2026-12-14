#include "ExternalInput.hpp"

#include "Distortion.hpp"

#include <cmath>

namespace evolver {

namespace {

/// How long the peak detector takes to fall back, in seconds.
constexpr float peakFallSeconds = 0.25f;
/// The envelope follower's time constant, in seconds.
constexpr float followerSeconds = 0.02f;

}  // namespace

void ExternalInput::init(float fsHz) {
    fs = fsHz;
    peakLevel = 0.0f;
    followerLevel = 0.0f;
    peakFall = 1.0f / (peakFallSeconds * fs);
    followerRise = 1.0f - std::exp(-1.0f / (followerSeconds * fs));
}

void ExternalInput::set(float volume, InputMode mode, int hackSteps) {
    gain = volume < 0.0f ? 0.0f : (volume > 1.0f ? 1.0f : volume);
    routing = mode;
    hack = hackSteps;
}

void ExternalInput::process(float leftIn, float rightIn, float* left, float* right) {
    float l = leftIn;
    float r = rightIn;
    if (routing == InputMode::leftToBoth) r = leftIn;
    else if (routing == InputMode::rightToBoth) l = rightIn;

    if (hack > 0) {
        Hack trash;
        trash.set(hack);
        l = trash.process(l);
        r = trash.process(r);
    }

    l *= gain;
    r *= gain;

    const float loudest = std::fmax(std::fabs(l), std::fabs(r));
    peakLevel = loudest > peakLevel ? loudest : std::fmax(0.0f, peakLevel - peakFall);
    followerLevel += followerRise * (loudest - followerLevel);

    *left = l;
    *right = r;
}

}  // namespace evolver
