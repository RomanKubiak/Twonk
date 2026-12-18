#include "Geonkick.hpp"

extern "C" {
#include "geonkick.h"
}

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace {

/// @brief Where in the buffers geonkick starts writing. Upstream calls the argument "channel", but
///        its mixer adds it to each buffer pointer: it is a frame offset.
constexpr std::size_t fromFrame = 0;

/// @brief The one instrument a cell is: upstream is a kit of sixteen, a cell plays the first.
constexpr std::size_t ourInstrument = 0;

/// @brief A choice's index, as the core sends it, kept within @p count.
int choice(float value, int count)
{
    return std::clamp(static_cast<int>(std::lround(value)), 0, count - 1);
}

/// @brief A frequency in Hz, kept within what geonkick takes.
float hertz(float value) { return std::clamp(value, 20.0f, 20000.0f); }

/// @brief A 0..1 value.
float unit(float value) { return std::clamp(value, 0.0f, 1.0f); }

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
    // only an active instrument is synthesised and keyed; upstream's own app activates it when a
    // kit is loaded, which never happens here - and before synthesis starts, which looks for them
    geonkick_enable_instrument(kick, ourInstrument, true);
    geonkick_enable_synthesis(kick, true);
    geonkick_tune_audio_output(kick, ourInstrument, true);   // a key is a pitch: 69 as synthesised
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
        case gLength: geonkick_set_length(kick, std::clamp(value, 0.01f, 4.0f)); break;   // seconds
        case gAmplitude: geonkick_kick_set_amplitude(kick, unit(value)); break;
        case gLimiter: geonkick_set_limiter_value(kick, unit(value)); break;
        case gFilterOn: geonkick_kick_filter_enable(kick, value >= 0.5f); break;
        case gFilterType:
            geonkick_set_kick_filter_type(kick, static_cast<enum gkick_filter_type>(choice(value, 3)));
            break;
        case gFilterCutoff: geonkick_kick_set_filter_frequency(kick, hertz(value)); break;
        case gFilterQ: geonkick_kick_set_filter_factor(kick, 0.01f + unit(value) * 9.99f); break;
        case gDistortionOn: geonkick_distortion_enable(kick, value >= 0.5f); break;
        case gDistortionDrive: geonkick_distortion_set_drive(kick, unit(value) * 10.0f); break;
        case gDistortionIn: geonkick_distortion_set_in_limiter(kick, unit(value)); break;
        case gDistortionOut: geonkick_distortion_set_out_limiter(kick, unit(value)); break;
        case gPlaybackMode:
            geonkick_instrument_set_playback_mode(kick, ourInstrument,
                                                 static_cast<enum geonkick_playback_mode>(choice(value, 3)));
            break;
        case gHumanizeVelocity: geonkick_humanizer_set_velocity(kick, unit(value)); break;
        case gHumanizeTiming: geonkick_humanizer_set_timing(kick, unit(value)); break;
        default: break;
        }
        return;
    }

    if (index < static_cast<int>(oscBase)) {
        const int layer = (index - static_cast<int>(layerBase)) / static_cast<int>(layerStride);
        switch ((index - static_cast<int>(layerBase)) % static_cast<int>(layerStride)) {
        case lOn: geonkick_enable_group(kick, static_cast<std::size_t>(layer), value >= 0.5f); break;
        case lAmplitude:
            geonkick_group_set_amplitude(kick, static_cast<std::size_t>(layer), unit(value));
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
    case oFunction:   // SAMPLE (7) is left out: no sample is ever loaded, it would be silence
        geonkick_set_osc_function(kick, osc, static_cast<enum geonkick_osc_func_type>(choice(value, 7)));
        break;
    case oAmplitude: geonkick_set_osc_amplitude(kick, osc, unit(value)); break;
    case oFrequency: geonkick_set_osc_frequency(kick, osc, hertz(value)); break;
    case oPhase: geonkick_set_osc_phase(kick, osc, unit(value) * 2.0f * 3.14159265358979f); break;
    case oPitchShift: geonkick_set_osc_pitch_shift(kick, osc, std::clamp(value, -48.0f, 48.0f)); break;
    case oNoiseDensity: geonkick_set_osc_noise_density(kick, osc, unit(value)); break;
    case oFilterOn: geonkick_enbale_osc_filter(kick, osc, value >= 0.5f);   break;   // sic: upstream's spelling
    case oFilterType:
        geonkick_set_osc_filter_type(kick, osc, static_cast<enum gkick_filter_type>(choice(value, 3)));
        break;
    case oFilterCutoff: geonkick_set_osc_filter_cutoff_freq(kick, osc, hertz(value)); break;
    case oFilterQ: geonkick_set_osc_filter_factor(kick, osc, 0.01f + unit(value) * 9.99f); break;
    case oDistortionOn: geonkick_osc_distortion_enable(kick, osc, value >= 0.5f); break;
    case oDistortionDrive: geonkick_osc_distortion_set_drive(kick, osc, unit(value) * 10.0f); break;
    default: break;
    }
}

void Geonkick::hit(const cell::DrumHit& h)
{
    if (!kick) return;
    if (playingKey >= 0) geonkick_key_pressed(kick, false, playingKey, 0);
    playingKey = std::clamp(69 + static_cast<int>(std::lround(h.pitch)), 0, 127);
    const int velocity = std::clamp(static_cast<int>(std::lround(h.level * 127.0f)), 1, 127);
    geonkick_key_pressed(kick, true, playingKey, velocity);
}

void Geonkick::release()
{
    if (!kick || playingKey < 0) return;
    geonkick_key_pressed(kick, false, playingKey, 0);
    playingKey = -1;
}

void Geonkick::silence()
{
    release();
    sounding = false;
}

bool Geonkick::render(float* left, float* right, unsigned int frames)
{
    if (!kick) return false;

    // geonkick adds into the left channel (and copies it to the right), and the cell's output is
    // the shared block, which still holds the last one: so it starts from silence
    //
    // Its mixer writes each instrument to the pair of its channel, out[2 * channel] and the next,
    // the audition instrument included, which sits on the last channel: so every pair is handed
    // over. Ours is the first; the rest go to scratch and are not heard.
    std::fill_n(left, frames, 0.0f);
    std::fill_n(right, frames, 0.0f);
    float* out[2 * GEONKICK_MAX_CHANNELS];
    for (unsigned int done = 0; done < frames;) {
        const unsigned int n = std::min<unsigned int>(frames - done, static_cast<unsigned int>(scratch.size()));
        for (std::size_t c = 0; c < 2 * GEONKICK_MAX_CHANNELS; ++c) out[c] = scratch.data();
        out[0] = left + done;
        out[1] = right + done;
        if (geonkick_audio_process(kick, out, fromFrame, static_cast<std::size_t>(n)) != GEONKICK_OK)
            return false;
        done += n;
    }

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
