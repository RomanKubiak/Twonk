#include "Engine.hpp"

#include "Sampler.hpp"
#include "SpscQueue.hpp"

#include "miniaudio.h"
#include "RtMidi.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <utility>

/// @file Engine.cpp
/// @brief Audio callback, lock-free trigger queue, sample clock and a synthesized demo kit.

namespace {

/// @brief A trigger crossing from the control thread to the audio thread through the queue.
struct NoteEvent {
    enum class Type { on, off };
    Type type = Type::on;  ///< Note on or off.
    int slot = 0;          ///< Sampler slot.
    float velocity = 0.8f; ///< Gain for note-on.
    float pitch = 1.0f;    ///< Playback rate multiplier for note-on.
};

/// @brief Deterministic xorshift noise in [-1, 1] for the synthesized kit.
float noise(std::uint32_t& state)
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return static_cast<float>(state) / 2147483647.5f - 1.0f;
}

/// @brief Synthesize a short drum-ish sample, a stand-in until the real WAV kits are loaded.
/// @param index Voice flavour (0 kick, 1 snare, 2 clap, 3 tom, 4 closed hat, 5 open hat, 6 perc, 7 fx).
/// @param rate  Output sample rate; the sample is rendered at it so playback needs no resampling.
Sample makeDrumSample(int index, unsigned int rate)
{
    constexpr float twoPi = 6.28318530718f;
    Sample sample;
    sample.sampleRate = rate;
    const auto seconds = [rate](float sec) { return static_cast<std::size_t>(sec * rate); };
    std::uint32_t rng = 0x9e3779b9u ^ (static_cast<std::uint32_t>(index) * 2654435761u);

    std::size_t length = seconds(0.25f);
    float phase = 0.0f;
    switch (index) {
    case 0:  // kick: pitch drop + fast amp decay
        length = seconds(0.28f);
        sample.frames.resize(length);
        for (std::size_t i = 0; i < length; ++i) {
            const float t = static_cast<float>(i) / rate;
            const float f = 45.0f + 75.0f * std::exp(-t / 0.03f);
            phase += twoPi * f / rate;
            sample.frames[i] = std::sin(phase) * std::exp(-t / 0.09f) * 0.9f;
        }
        break;
    case 1:  // snare: 180 Hz body + noise
        length = seconds(0.18f);
        sample.frames.resize(length);
        for (std::size_t i = 0; i < length; ++i) {
            const float t = static_cast<float>(i) / rate;
            const float body = std::sin(twoPi * 180.0f * t) * std::exp(-t / 0.05f);
            sample.frames[i] = (0.5f * body + 0.6f * noise(rng) * std::exp(-t / 0.08f)) * 0.8f;
        }
        break;
    case 2:  // clap: noise with an early amplitude wobble
        length = seconds(0.16f);
        sample.frames.resize(length);
        for (std::size_t i = 0; i < length; ++i) {
            const float t = static_cast<float>(i) / rate;
            const float ripple = t < 0.04f ? 0.5f + 0.5f * std::cos(twoPi * 60.0f * t) : 1.0f;
            sample.frames[i] = noise(rng) * std::exp(-t / 0.06f) * ripple * 0.7f;
        }
        break;
    case 3:  // tom: low sine with a slight drop
        length = seconds(0.25f);
        sample.frames.resize(length);
        for (std::size_t i = 0; i < length; ++i) {
            const float t = static_cast<float>(i) / rate;
            const float f = 80.0f + 40.0f * std::exp(-t / 0.05f);
            phase += twoPi * f / rate;
            sample.frames[i] = std::sin(phase) * std::exp(-t / 0.12f) * 0.85f;
        }
        break;
    case 4:  // closed hat: very short noise
        length = seconds(0.05f);
        sample.frames.resize(length);
        for (std::size_t i = 0; i < length; ++i) {
            const float t = static_cast<float>(i) / rate;
            sample.frames[i] = noise(rng) * std::exp(-t / 0.012f) * 0.5f;
        }
        break;
    case 5:  // open hat: longer noise
        length = seconds(0.3f);
        sample.frames.resize(length);
        for (std::size_t i = 0; i < length; ++i) {
            const float t = static_cast<float>(i) / rate;
            sample.frames[i] = noise(rng) * std::exp(-t / 0.12f) * 0.45f;
        }
        break;
    case 6:  // perc: two detuned squares
        length = seconds(0.15f);
        sample.frames.resize(length);
        for (std::size_t i = 0; i < length; ++i) {
            const float t = static_cast<float>(i) / rate;
            const float a = std::sin(twoPi * 540.0f * t) > 0.0f ? 1.0f : -1.0f;
            const float b = std::sin(twoPi * 800.0f * t) > 0.0f ? 1.0f : -1.0f;
            sample.frames[i] = (0.5f * a + 0.5f * b) * std::exp(-t / 0.06f) * 0.4f;
        }
        break;
    default:  // fx/clave: short high sine
        length = seconds(0.06f);
        sample.frames.resize(length);
        for (std::size_t i = 0; i < length; ++i) {
            const float t = static_cast<float>(i) / rate;
            sample.frames[i] = std::sin(twoPi * 1200.0f * t) * std::exp(-t / 0.02f) * 0.7f;
        }
        break;
    }

    // Fade the tail to zero so a one-shot never ends on a click.
    const std::size_t fade = std::min(length, seconds(0.002f));
    for (std::size_t k = 0; k < fade; ++k)
        sample.frames[length - 1 - k] *= static_cast<float>(k) / fade;
    return sample;
}

}  // namespace

/// @brief Opaque backend state: miniaudio context/device, the sampler, the trigger queue, the clock.
struct Engine::Impl {
    ma_context context{};                   ///< miniaudio context (bound to the ALSA backend).
    ma_device device{};                     ///< Playback device driving the callback.
    bool contextReady = false;              ///< Whether @ref context needs uninit.
    bool deviceReady = false;               ///< Whether @ref device needs uninit.
    std::unique_ptr<RtMidiOut> midiOut;     ///< MIDI out to the Teensy/RP2350 (opened later).
    Sampler sampler;                        ///< The polyphonic sampler rendered by the callback.
    SpscQueue<NoteEvent, 1024> events;      ///< Control thread -> audio thread triggers.
    std::atomic<std::uint64_t> frames{0};   ///< Sample clock: frames rendered since start.

    /// @brief miniaudio realtime callback: drain triggers, render the sampler, advance the clock.
    static void callback(ma_device* device, void* output, const void* input, ma_uint32 frameCount);
};

void Engine::Impl::callback(ma_device* device, void* output, const void* input, ma_uint32 frameCount)
{
    (void)input;
    auto* impl = static_cast<Impl*>(device->pUserData);

    NoteEvent event;
    while (impl->events.pop(event)) {
        if (event.type == NoteEvent::Type::on)
            impl->sampler.noteOn(event.slot, event.velocity, event.pitch);
        else
            impl->sampler.noteOff(event.slot);
    }

    impl->sampler.render(static_cast<float*>(output), frameCount, device->playback.channels);
    impl->frames.fetch_add(frameCount, std::memory_order_relaxed);
}

Engine::Engine() : impl(std::make_unique<Impl>()) {}

Engine::~Engine()
{
    stop();
}

bool Engine::start()
{
    return start(Config{});
}

bool Engine::start(const Config& config)
{
    if (running)
        return true;

    // ALSA only (the backend set is fixed to ALSA in CMakeLists): talk straight to the card
    // instead of through PulseAudio/PipeWire, for the lowest, most deterministic latency.
    ma_backend backends[] = {ma_backend_alsa};
    ma_context_config contextConfig = ma_context_config_init();
    if (ma_context_init(backends, 1, &contextConfig, &impl->context) != MA_SUCCESS) {
        std::fprintf(stderr, "engine: ma_context_init failed\n");
        return false;
    }
    impl->contextReady = true;

    ma_device_config deviceConfig = ma_device_config_init(ma_device_type_playback);
    deviceConfig.playback.format = ma_format_f32;
    deviceConfig.playback.channels = config.channels;
    deviceConfig.sampleRate = config.sampleRate;
    deviceConfig.performanceProfile = ma_performance_profile_low_latency;
    deviceConfig.dataCallback = &Impl::callback;
    deviceConfig.pUserData = impl.get();
    if (ma_device_init(&impl->context, &deviceConfig, &impl->device) != MA_SUCCESS) {
        std::fprintf(stderr, "engine: ma_device_init failed\n");
        stop();
        return false;
    }
    impl->deviceReady = true;

    activeSampleRate = impl->device.sampleRate;
    activeChannels = impl->device.playback.channels;

    // Prepare the sampler before the callback can run: set the rate and seed a synthesized demo
    // kit (slots 0..7). Real WAV kits from samples/ replace these later through loadSample().
    impl->sampler.setOutputSampleRate(activeSampleRate);
    for (int slot = 0; slot < 8; ++slot)
        impl->sampler.setSample(slot, makeDrumSample(slot, activeSampleRate));

    if (ma_device_start(&impl->device) != MA_SUCCESS) {
        std::fprintf(stderr, "engine: ma_device_start failed\n");
        stop();
        return false;
    }

    // Construct the MIDI output now so a missing ALSA sequencer surfaces at startup rather than
    // mid-set. Opening a specific port (and the sender thread feeding it) comes later.
    try {
        impl->midiOut = std::make_unique<RtMidiOut>(RtMidi::LINUX_ALSA, "groovecan");
    } catch (const RtMidiError& error) {
        std::fprintf(stderr, "engine: RtMidiOut unavailable: %s\n", error.getMessage().c_str());
    }

    running = true;
    std::printf("engine: audio %u Hz, %u ch (miniaudio ALSA)\n", activeSampleRate, activeChannels);
    return true;
}

void Engine::stop()
{
    impl->midiOut.reset();
    if (impl->deviceReady) {
        ma_device_uninit(&impl->device);
        impl->deviceReady = false;
    }
    if (impl->contextReady) {
        ma_context_uninit(&impl->context);
        impl->contextReady = false;
    }
    running = false;
    activeSampleRate = 0;
    activeChannels = 0;
}

void Engine::loadSample(int slot, Sample sample)
{
    impl->sampler.setSample(slot, std::move(sample));
}

void Engine::noteOn(int slot, float velocity, float pitch)
{
    impl->events.push(NoteEvent{NoteEvent::Type::on, slot, velocity, pitch});
}

void Engine::noteOff(int slot)
{
    impl->events.push(NoteEvent{NoteEvent::Type::off, slot, 0.0f, 1.0f});
}

uint64_t Engine::framesRendered() const
{
    return impl->frames.load(std::memory_order_relaxed);
}
