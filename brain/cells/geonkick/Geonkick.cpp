#include "Geonkick.hpp"

extern "C" {
#include "geonkick.h"
}

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

/// @brief Geonkick's own channel for a single instrument: the first stereo pair.
constexpr std::size_t ourChannel = 0;

/// @brief The one instrument a cell is: upstream is a kit of sixteen, a cell plays the first.
constexpr std::size_t ourInstrument = 0;

/// @brief Turns a control's 0..1 into one of @p count choices.
int choice(float value, int count)
{
    return std::clamp(static_cast<int>(value * static_cast<float>(count)), 0, count - 1);
}

/// @brief An exponential sweep from @p low to @p high Hz, which is how a cutoff should move.
float hertz(float value, float low, float high)
{
    return low * std::pow(high / low, std::clamp(value, 0.0f, 1.0f));
}

}  // namespace

Geonkick::Geonkick() { std::fill_n(held, static_cast<int>(controlCount), 0.0f); }

Geonkick::~Geonkick()
{
    if (kick) geonkick_free(&kick);
}

void Geonkick::prepare(unsigned int sampleRate)
{
    if (kick && rate == sampleRate) return;
    if (kick) geonkick_free(&kick);
    kick = nullptr;
    rate = sampleRate;
    if (geonkick_create(&kick, static_cast<int>(sampleRate)) != GEONKICK_OK) {
        kick = nullptr;
        return;
    }
    geonkick_enable_synthesis(kick, true);
    // the controls are passed again for the new synthesiser, since it starts at its own defaults
    known = false;
    playingKey = -1;
    sounding = false;
}

void Geonkick::set(int index, float value)
{
    if (!kick || index < 0 || index >= static_cast<int>(controlCount)) return;
    // Every setter re-synthesises the hit, so a value that has not moved must not be passed on: the
    // core writes all of them every block.
    if (known && held[index] == value) return;
    held[index] = value;
    if (known) apply(index, value);
    // the first block sets every control, once the whole array has been seen
    if (!known && index == static_cast<int>(controlCount) - 1) {
        known = true;
        for (int i = 0; i < static_cast<int>(controlCount); ++i) apply(i, held[i]);
    }
}

void Geonkick::apply(int index, float value)
{
    if (!kick) return;

    if (index < static_cast<int>(layerBase)) {
        switch (index - static_cast<int>(globalBase)) {
        case gLength: geonkick_set_length(kick, std::clamp(value, 0.01f, 4.0f)); break;
        case gAmplitude: geonkick_kick_set_amplitude(kick, std::clamp(value, 0.0f, 1.0f)); break;
        case gLimiter: geonkick_set_limiter_value(kick, std::clamp(value, 0.0f, 1.0f)); break;
        case gFilterOn: geonkick_kick_filter_enable(kick, value >= 0.5f); break;
        case gFilterType:
            geonkick_set_kick_filter_type(kick, static_cast<enum gkick_filter_type>(choice(value, 3)));
            break;
        case gFilterCutoff: geonkick_kick_set_filter_frequency(kick, hertz(value, 20.0f, 20000.0f)); break;
        case gFilterQ: geonkick_kick_set_filter_factor(kick, 0.01f + std::clamp(value, 0.0f, 1.0f) * 9.99f); break;
        case gDistortionOn: geonkick_distortion_enable(kick, value >= 0.5f); break;
        case gDistortionDrive: geonkick_distortion_set_drive(kick, std::clamp(value, 0.0f, 1.0f) * 10.0f); break;
        case gDistortionIn: geonkick_distortion_set_in_limiter(kick, std::clamp(value, 0.0f, 1.0f)); break;
        case gDistortionOut: geonkick_distortion_set_out_limiter(kick, std::clamp(value, 0.0f, 1.0f)); break;
        case gPlaybackMode:
            geonkick_instrument_set_playback_mode(kick, ourInstrument,
                                                 static_cast<enum geonkick_playback_mode>(choice(value, 3)));
            break;
        case gHumanizeVelocity: geonkick_humanizer_set_velocity(kick, std::clamp(value, 0.0f, 1.0f)); break;
        case gHumanizeTiming: geonkick_humanizer_set_timing(kick, std::clamp(value, 0.0f, 1.0f)); break;
        default: break;
        }
        return;
    }

    if (index < static_cast<int>(oscBase)) {
        const int layer = (index - static_cast<int>(layerBase)) / static_cast<int>(layerStride);
        switch ((index - static_cast<int>(layerBase)) % static_cast<int>(layerStride)) {
        case lOn: geonkick_enable_group(kick, static_cast<std::size_t>(layer), value >= 0.5f); break;
        case lAmplitude:
            geonkick_group_set_amplitude(kick, static_cast<std::size_t>(layer), std::clamp(value, 0.0f, 1.0f));
            break;
        default: break;
        }
        return;
    }

    const auto osc = static_cast<std::size_t>((index - static_cast<int>(oscBase)) / static_cast<int>(oscStride));
    switch ((index - static_cast<int>(oscBase)) % static_cast<int>(oscStride)) {
    // upstream enables and disables through two calls rather than a flag
    case oOn:
        if (value >= 0.5f) geonkick_enable_oscillator(kick, osc);
        else geonkick_disable_oscillator(kick, osc);
        break;
    case oFunction:
        geonkick_set_osc_function(kick, osc, static_cast<enum geonkick_osc_func_type>(choice(value, 8)));
        break;
    case oAmplitude: geonkick_set_osc_amplitude(kick, osc, std::clamp(value, 0.0f, 1.0f)); break;
    case oFrequency: geonkick_set_osc_frequency(kick, osc, hertz(value, 20.0f, 20000.0f)); break;
    case oPhase: geonkick_set_osc_phase(kick, osc, std::clamp(value, 0.0f, 1.0f) * 2.0f * 3.14159265358979f); break;
    case oPitchShift: geonkick_set_osc_pitch_shift(kick, osc, (std::clamp(value, 0.0f, 1.0f) - 0.5f) * 48.0f); break;
    case oNoiseDensity: geonkick_set_osc_noise_density(kick, osc, std::clamp(value, 0.0f, 1.0f)); break;
    case oFilterOn: geonkick_enbale_osc_filter(kick, osc, value >= 0.5f);   break;   // sic: upstream's spelling
    case oFilterType:
        geonkick_set_osc_filter_type(kick, osc, static_cast<enum gkick_filter_type>(choice(value, 3)));
        break;
    case oFilterCutoff: geonkick_set_osc_filter_cutoff_freq(kick, osc, hertz(value, 20.0f, 20000.0f)); break;
    case oFilterQ: geonkick_set_osc_filter_factor(kick, osc, 0.01f + std::clamp(value, 0.0f, 1.0f) * 9.99f); break;
    case oDistortionOn: geonkick_osc_distortion_enable(kick, osc, value >= 0.5f); break;
    case oDistortionDrive: geonkick_osc_distortion_set_drive(kick, osc, std::clamp(value, 0.0f, 1.0f) * 10.0f); break;
    default: break;
    }
}

void Geonkick::noteOn(std::uint8_t note, std::uint8_t velocity)
{
    if (!kick || !on.load(std::memory_order_relaxed)) return;
    playingKey = note;
    geonkick_key_pressed(kick, true, note, velocity);
}

void Geonkick::noteOff(std::uint8_t note)
{
    if (!kick) return;
    geonkick_key_pressed(kick, false, note, 0);
    if (playingKey == note) playingKey = -1;
}

void Geonkick::allNotesOff()
{
    if (!kick) return;
    if (playingKey >= 0) geonkick_key_pressed(kick, false, playingKey, 0);
    playingKey = -1;
    sounding = false;
}

void Geonkick::setTransport(double, double, bool) {}

bool Geonkick::render(float* left, float* right, unsigned int frames)
{
    if (!kick) return false;

    float* out[2] = {left, right};
    if (geonkick_audio_process(kick, out, ourChannel, static_cast<std::size_t>(frames)) != GEONKICK_OK)
        return false;

    // Geonkick does not say whether it put anything there, so the block itself is the answer: a hit
    // that has played out leaves silence, and the cell runtime can stop mixing it.
    for (unsigned int i = 0; i < frames; ++i)
        if (left[i] != 0.0f || right[i] != 0.0f) {
            sounding = true;
            return true;
        }
    sounding = false;
    return false;
}
