#include "Geonkick.hpp"

extern "C" {
#include "geonkick.h"
}

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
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

/// @brief A filter's factor (its Q), as upstream's knob gives it.
float factor(float value) { return std::clamp(value, 0.01f, 1000.0f); }

/// @brief A distortion's drive, as upstream's knob gives it.
float drive(float value) { return std::clamp(value, 0.0f, 100.0f); }

// the built-in presets' shapes (tools/geonkick_presets.py)
struct ShapePoint {
    float x, y;
    bool control;
};
struct ShapeEnvelope {
    int owner;   ///< 0..8 an oscillator, 9 the kick
    int type;    ///< geonkick_envelope_type
    int apply;   ///< gkick_envelope_apply_type, -1 left as it is
    int first, count;
};
struct Shape {
    int firstEnvelope, envelopes;
    bool tuned;
    float fmK[Geonkick::oscillators];
    unsigned int seed[Geonkick::oscillators];
    int sample[Geonkick::oscillators];   ///< in shapeSamples, -1 none
};
#include "Shapes.inc"
constexpr int shapeCount = static_cast<int>(sizeof shapeTable / sizeof shapeTable[0]);
constexpr int kickOwner = 9;

/// @brief A sample as a preset keeps it: 32-bit floats, little-endian, in base64.
std::vector<float> decodeSample(const char* text)
{
    static const auto digit = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    std::vector<std::uint8_t> bytes;
    unsigned int bits = 0;
    int held = 0;
    for (const char* c = text; c && *c; ++c) {
        const int d = digit(*c);
        if (d < 0) continue;   // '=' and anything else
        bits = (bits << 6) | static_cast<unsigned int>(d);
        held += 6;
        if (held >= 8) {
            held -= 8;
            bytes.push_back(static_cast<std::uint8_t>((bits >> held) & 0xFFu));
        }
    }
    std::vector<float> out(bytes.size() / 4);
    for (std::size_t i = 0; i < out.size(); ++i) {
        const std::uint32_t word = static_cast<std::uint32_t>(bytes[4 * i]) | static_cast<std::uint32_t>(bytes[4 * i + 1]) << 8 |
                                   static_cast<std::uint32_t>(bytes[4 * i + 2]) << 16 | static_cast<std::uint32_t>(bytes[4 * i + 3]) << 24;
        std::memcpy(&out[i], &word, sizeof word);
    }
    return out;
}

/// @brief The envelopes a preset may set: the kick's, then each oscillator's.
constexpr int kickEnvelopes[] = {GEONKICK_AMPLITUDE_ENVELOPE, GEONKICK_FILTER_CUTOFF_ENVELOPE, GEONKICK_FILTER_Q_ENVELOPE,
                                 GEONKICK_DISTORTION_DRIVE_ENVELOPE, GEONKICK_DISTORTION_VOLUME_ENVELOPE};
constexpr int oscEnvelopes[] = {GEONKICK_AMPLITUDE_ENVELOPE, GEONKICK_FREQUENCY_ENVELOPE, GEONKICK_FILTER_CUTOFF_ENVELOPE,
                                GEONKICK_DISTORTION_DRIVE_ENVELOPE, GEONKICK_DISTORTION_VOLUME_ENVELOPE,
                                GEONKICK_PITCH_SHIFT_ENVELOPE, GEONKICK_FILTER_Q_ENVELOPE, GEONKICK_NOISE_DENSITY_ENVELOPE};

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
    // geonkick's own envelopes, which a preset's shape starts from (and shape 0 is)
    defaults.clear();
    const auto keep = [this](int owner, int type, gkick_envelope_point_info* points, std::size_t n) {
        Envelope e{owner, type, {}};
        for (std::size_t i = 0; i < n; ++i) {
            e.points.push_back(static_cast<float>(points[i].x));
            e.points.push_back(static_cast<float>(points[i].y));
            e.points.push_back(points[i].control_point ? 1.0f : 0.0f);
        }
        std::free(points);
        defaults.push_back(std::move(e));
    };
    for (const int type : kickEnvelopes) {
        gkick_envelope_point_info* points = nullptr;
        std::size_t n = 0;
        geonkick_kick_envelope_get_points(kick, static_cast<enum geonkick_envelope_type>(type), &points, &n);
        keep(oscillators, type, points, n);
    }
    for (int osc = 0; osc < oscillators; ++osc)
        for (const int type : oscEnvelopes) {
            gkick_envelope_point_info* points = nullptr;
            std::size_t n = 0;
            geonkick_osc_envelope_get_points(kick, static_cast<std::size_t>(osc), static_cast<std::size_t>(type), &points, &n);
            keep(osc, type, points, n);
        }
    shape = 0;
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
        case gAmplitude: geonkick_kick_set_amplitude(kick, std::clamp(value, 0.0f, 4.0f)); break;
        case gLimiter: geonkick_set_limiter_value(kick, std::clamp(value, 0.0f, 4.0f)); break;
        case gFilterOn: geonkick_kick_filter_enable(kick, value >= 0.5f); break;
        case gFilterType:
            geonkick_set_kick_filter_type(kick, static_cast<enum gkick_filter_type>(choice(value, 3)));
            break;
        case gFilterCutoff: geonkick_kick_set_filter_frequency(kick, hertz(value)); break;
        case gFilterQ: geonkick_kick_set_filter_factor(kick, factor(value)); break;
        case gDistortionOn: geonkick_distortion_enable(kick, value >= 0.5f); break;
        case gDistortionDrive: geonkick_distortion_set_drive(kick, drive(value)); break;
        case gDistortionIn: geonkick_distortion_set_in_limiter(kick, unit(value)); break;
        case gDistortionOut: geonkick_distortion_set_out_limiter(kick, std::clamp(value, 0.0f, 10.0f)); break;
        case gDistortionType:
            geonkick_distortion_set_type(kick, static_cast<enum gkick_distortion_type>(choice(value, 10)));
            break;
        case gPreset: loadShape(static_cast<int>(std::lround(value))); break;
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
    case oFunction:   // SAMPLE (7) plays the sample the preset's shape brought, silence without one
        geonkick_set_osc_function(kick, osc, static_cast<enum geonkick_osc_func_type>(choice(value, 8)));
        break;
    case oAmplitude: geonkick_set_osc_amplitude(kick, osc, std::clamp(value, 0.0f, 4.0f)); break;
    case oFrequency: geonkick_set_osc_frequency(kick, osc, hertz(value)); break;
    case oPhase: geonkick_set_osc_phase(kick, osc, unit(value) * 2.0f * 3.14159265358979f); break;
    case oPitchShift: geonkick_set_osc_pitch_shift(kick, osc, std::clamp(value, -48.0f, 48.0f)); break;
    case oNoiseDensity: geonkick_set_osc_noise_density(kick, osc, unit(value)); break;
    case oFilterOn: geonkick_enbale_osc_filter(kick, osc, value >= 0.5f);   break;   // sic: upstream's spelling
    case oFilterType:
        geonkick_set_osc_filter_type(kick, osc, static_cast<enum gkick_filter_type>(choice(value, 3)));
        break;
    case oFilterCutoff: geonkick_set_osc_filter_cutoff_freq(kick, osc, hertz(value)); break;
    case oFilterQ: geonkick_set_osc_filter_factor(kick, osc, factor(value)); break;
    case oDistortionOn: geonkick_osc_distortion_enable(kick, osc, value >= 0.5f); break;
    case oDistortionDrive: geonkick_osc_distortion_set_drive(kick, osc, drive(value)); break;
    case oFm: geonkick_osc_set_fm(kick, osc, value >= 0.5f); break;
    default: break;
    }
}

void Geonkick::loadShape(int number)
{
    if (!kick) return;
    number = std::clamp(number, 0, shapeCount);
    shape = number;
    // from geonkick's own, so what this shape leaves out is as a fresh synthesiser has it
    for (const Envelope& e : defaults) {
        std::vector<gkick_envelope_point_info> points(e.points.size() / 3);
        for (std::size_t i = 0; i < points.size(); ++i)
            points[i] = {e.points[3 * i], e.points[3 * i + 1], e.points[3 * i + 2] != 0.0f};
        if (points.empty()) continue;
        if (e.owner == oscillators)
            geonkick_kick_envelope_set_points(kick, static_cast<enum geonkick_envelope_type>(e.type), points.data(), points.size());
        else
            geonkick_osc_envelope_set_points(kick, static_cast<std::size_t>(e.owner), static_cast<std::size_t>(e.type), points.data(),
                                             points.size());
    }
    // upstream's app sets the frequency's and the filters' apply type with every preset (linear
    // when it does not say), and an FM amount of 1 where a preset has none
    geonkick_kick_env_set_apply_type(kick, GEONKICK_FILTER_CUTOFF_ENVELOPE, GEONKICK_ENVELOPE_APPLY_LINEAR);
    for (int osc = 0; osc < oscillators; ++osc) {
        const auto o = static_cast<std::size_t>(osc);
        geonkick_osc_envelope_set_apply_type(kick, o, GEONKICK_FREQUENCY_ENVELOPE, GEONKICK_ENVELOPE_APPLY_LINEAR);
        geonkick_osc_envelope_set_apply_type(kick, o, GEONKICK_FILTER_CUTOFF_ENVELOPE, GEONKICK_ENVELOPE_APPLY_LINEAR);
        geonkick_osc_set_fm_k(kick, o, number > 0 ? shapeTable[number - 1].fmK[osc] : 1.0f);
        geonkick_set_osc_seed(kick, o, number > 0 ? shapeTable[number - 1].seed[osc] : 100u);   // 100: a fresh oscillator's
        if (number > 0 && shapeTable[number - 1].sample[osc] >= 0) {
            const std::vector<float> data = decodeSample(shapeSamples[shapeTable[number - 1].sample[osc]]);
            if (!data.empty()) geonkick_set_osc_sample(kick, o, data.data(), data.size());
        }
    }
    // the output tuned or not: a preset that is not plays its own pitch whatever the key
    geonkick_tune_audio_output(kick, ourInstrument, number > 0 ? shapeTable[number - 1].tuned : true);
    if (number == 0) return;

    const Shape& sh = shapeTable[number - 1];
    for (int k = 0; k < sh.envelopes; ++k) {
        const ShapeEnvelope& e = shapeEnvelopes[sh.firstEnvelope + k];
        std::vector<gkick_envelope_point_info> points(static_cast<std::size_t>(e.count));
        for (int i = 0; i < e.count; ++i) {
            const ShapePoint& p = shapePoints[e.first + i];
            points[static_cast<std::size_t>(i)] = {p.x, p.y, p.control};
        }
        const auto type = static_cast<enum geonkick_envelope_type>(e.type);
        if (e.owner == kickOwner) {
            geonkick_kick_envelope_set_points(kick, type, points.data(), points.size());
            if (e.apply >= 0) geonkick_kick_env_set_apply_type(kick, type, static_cast<enum gkick_envelope_apply_type>(e.apply));
        } else {
            const auto o = static_cast<std::size_t>(e.owner);
            geonkick_osc_envelope_set_points(kick, o, static_cast<std::size_t>(e.type), points.data(), points.size());
            if (e.apply >= 0)
                geonkick_osc_envelope_set_apply_type(kick, o, type, static_cast<enum gkick_envelope_apply_type>(e.apply));
        }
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
