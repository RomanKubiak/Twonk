#include "Engine.hpp"

#include "Sampler.hpp"
#include "SfzEngine.hpp"
#include "SpscQueue.hpp"

#include "miniaudio.h"
#include "RtMidi.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>

/// @file Engine.cpp
/// @brief Audio callback, lock-free trigger queue, sample clock and a synthesized demo kit.

namespace {

/// @brief A trigger crossing from the control thread to the audio thread through the queue.
struct NoteEvent {
    enum class Type { on, off };
    enum class Source { synth, sample };  ///< Which engine: the synth @ref Sampler or the SFZ @ref SfzEngine.
    Type type = Type::on;                 ///< Note on or off.
    Source source = Source::synth;        ///< Target engine.
    int slot = 0;                         ///< Sampler/SFZ slot.
    int key = 0;                          ///< SFZ: MIDI key (variation/pitch); unused for the synth.
    float velocity = 0.8f;                ///< Synth: gain [0,1]. SFZ: MIDI velocity as a float.
    float pitch = 1.0f;                   ///< Synth: playback rate multiplier (tune).
    float decay = 100.0f;                 ///< Synth: extra per-note amp decay in seconds.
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
    Sampler sampler;                        ///< The synthesized-drum engine.
    SfzEngine sfz;                          ///< The SFZ sample engine (liquidsfz), summed with the sampler.
    SpscQueue<NoteEvent, 1024> events;      ///< Control thread -> audio thread triggers.
    std::atomic<std::uint64_t> frames{0};   ///< Sample clock: frames rendered since start.
    std::vector<ma_device_info> playbackInfos;  ///< Last enumerated playback devices (stable ids).
    Engine::Config requested;               ///< Config the stream was opened with (for reopen).
    int audioIndex = -1;                     ///< Current audio device index; -1 = system default.
    int midiIndex = -1;                      ///< Current MIDI port index; -1 = none open.
    std::string configPath;                  ///< Persistence file, or empty to disable it.
    std::string audioName;                   ///< Chosen audio device name (empty = default).
    std::string midiName;                    ///< Chosen MIDI port name (empty = none).

    /// @brief Write the chosen audio/MIDI names to @ref configPath (no-op if it is empty).
    void save() const;

    /// @brief miniaudio realtime callback: drain triggers, render the sampler, advance the clock.
    static void callback(ma_device* device, void* output, const void* input, ma_uint32 frameCount);
};

void Engine::Impl::save() const
{
    if (configPath.empty())
        return;
    std::FILE* file = std::fopen(configPath.c_str(), "w");
    if (!file)
        return;
    std::fprintf(file, "audio=%s\n", audioName.c_str());
    std::fprintf(file, "midi=%s\n", midiName.c_str());
    std::fclose(file);
}

void Engine::Impl::callback(ma_device* device, void* output, const void* input, ma_uint32 frameCount)
{
    (void)input;
    auto* impl = static_cast<Impl*>(device->pUserData);

    impl->sfz.applyPendingLoads();  // swap in new SFZ instruments before routing this block's notes

    NoteEvent event;
    while (impl->events.pop(event)) {
        const bool noteOn = event.type == NoteEvent::Type::on;
        if (event.source == NoteEvent::Source::synth) {
            if (noteOn)
                impl->sampler.noteOn(event.slot, event.velocity, event.pitch, event.decay);
            else
                impl->sampler.noteOff(event.slot);
        } else {
            if (noteOn)
                impl->sfz.noteOn(event.slot, event.key, static_cast<int>(event.velocity));
            else
                impl->sfz.noteOff(event.slot, event.key);
        }
    }

    float* out = static_cast<float*>(output);
    const ma_uint32 channels = device->playback.channels;
    impl->sampler.render(out, frameCount, channels);   // synthesized drums
    impl->sfz.render(out, frameCount, channels);        // SFZ samples, summed on top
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
    impl->requested = config;
    impl->audioIndex = -1;

    // Prepare the sampler before the callback can run: set the rate and seed a synthesized demo
    // kit (slots 0..7). Real WAV kits from samples/ replace these later through loadSample().
    impl->sampler.setOutputSampleRate(activeSampleRate);
    impl->sfz.setOutputSampleRate(activeSampleRate);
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
    applyPersistedSelection();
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

void Engine::noteOn(int slot, float velocity, float pitch, float decaySeconds)
{
    impl->events.push(NoteEvent{NoteEvent::Type::on, NoteEvent::Source::synth, slot, 0, velocity,
                                pitch, decaySeconds});
}

void Engine::noteOff(int slot)
{
    impl->events.push(NoteEvent{NoteEvent::Type::off, NoteEvent::Source::synth, slot, 0, 0.0f, 1.0f, 100.0f});
}

bool Engine::loadSfz(int slot, const std::string& sfzPath)
{
    return impl->sfz.loadInstrument(slot, sfzPath);
}

void Engine::sampleNoteOn(int slot, int key, int velocity)
{
    impl->events.push(NoteEvent{NoteEvent::Type::on, NoteEvent::Source::sample, slot, key,
                                static_cast<float>(velocity), 1.0f});
}

void Engine::sampleNoteOff(int slot, int key)
{
    impl->events.push(NoteEvent{NoteEvent::Type::off, NoteEvent::Source::sample, slot, key, 0.0f, 1.0f});
}

uint64_t Engine::framesRendered() const
{
    return impl->frames.load(std::memory_order_relaxed);
}

std::vector<Engine::AudioDevice> Engine::audioDevices()
{
    std::vector<AudioDevice> result;
    impl->playbackInfos.clear();
    if (!impl->contextReady)
        return result;

    ma_device_info* playback = nullptr;
    ma_uint32 count = 0;
    if (ma_context_get_devices(&impl->context, &playback, &count, nullptr, nullptr) != MA_SUCCESS)
        return result;

    result.reserve(count);
    for (ma_uint32 i = 0; i < count; ++i) {
        // Keep real hardware cards only. miniaudio's ALSA ids are ":card,dev" for hw devices and a
        // plain word for the virtual PCMs (null, default, pulse, jack, rate converters, up/downmix,
        // ...), which are noise in a device picker. playbackInfos stays in sync with the result so
        // setAudioDevice()'s index is valid.
        if (playback[i].id.alsa[0] != ':')
            continue;
        impl->playbackInfos.push_back(playback[i]);  // copy for a stable id across frames
        result.push_back({playback[i].name, playback[i].isDefault != 0});
    }
    return result;
}

bool Engine::setAudioDevice(int index)
{
    if (!running)
        return false;

    ma_device_uninit(&impl->device);
    impl->deviceReady = false;

    ma_device_config deviceConfig = ma_device_config_init(ma_device_type_playback);
    deviceConfig.playback.format = ma_format_f32;
    deviceConfig.playback.channels = impl->requested.channels;
    deviceConfig.sampleRate = impl->requested.sampleRate;
    deviceConfig.performanceProfile = ma_performance_profile_low_latency;
    deviceConfig.dataCallback = &Impl::callback;
    deviceConfig.pUserData = impl.get();
    const bool pick = index >= 0 && index < static_cast<int>(impl->playbackInfos.size());
    deviceConfig.playback.pDeviceID = pick ? &impl->playbackInfos[index].id : nullptr;

    if (ma_device_init(&impl->context, &deviceConfig, &impl->device) != MA_SUCCESS) {
        // Fall back to the default device so audio is not left dead.
        deviceConfig.playback.pDeviceID = nullptr;
        if (ma_device_init(&impl->context, &deviceConfig, &impl->device) != MA_SUCCESS) {
            std::fprintf(stderr, "engine: setAudioDevice reopen failed\n");
            running = false;
            return false;
        }
        index = -1;
    }
    impl->deviceReady = true;
    activeSampleRate = impl->device.sampleRate;
    activeChannels = impl->device.playback.channels;
    impl->sampler.setOutputSampleRate(activeSampleRate);

    if (ma_device_start(&impl->device) != MA_SUCCESS) {
        std::fprintf(stderr, "engine: setAudioDevice start failed\n");
        return false;
    }
    impl->audioIndex = index;
    impl->audioName = index >= 0 ? impl->playbackInfos[index].name : std::string();
    impl->save();
    std::printf("engine: audio device -> %s (%u Hz, %u ch)\n",
                index >= 0 ? impl->playbackInfos[index].name : "default", activeSampleRate, activeChannels);
    return true;
}

int Engine::currentAudioDevice() const
{
    return impl->audioIndex;
}

std::vector<std::string> Engine::midiPorts()
{
    std::vector<std::string> result;
    if (!impl->midiOut)
        return result;
    try {
        const unsigned int count = impl->midiOut->getPortCount();
        result.reserve(count);
        for (unsigned int i = 0; i < count; ++i)
            result.push_back(impl->midiOut->getPortName(i));
    } catch (const RtMidiError& error) {
        std::fprintf(stderr, "engine: midiPorts: %s\n", error.getMessage().c_str());
    }
    return result;
}

bool Engine::setMidiPort(int index)
{
    if (!impl->midiOut)
        return false;
    try {
        if (impl->midiOut->isPortOpen())
            impl->midiOut->closePort();
        if (index >= 0)
            impl->midiOut->openPort(static_cast<unsigned int>(index), "groovecan out");
        impl->midiIndex = index;
        impl->midiName = index >= 0 ? impl->midiOut->getPortName(static_cast<unsigned int>(index)) : std::string();
        impl->save();
        return true;
    } catch (const RtMidiError& error) {
        std::fprintf(stderr, "engine: setMidiPort: %s\n", error.getMessage().c_str());
        return false;
    }
}

int Engine::currentMidiPort() const
{
    return impl->midiIndex;
}

void Engine::setConfigPath(std::string path)
{
    impl->configPath = std::move(path);
}

void Engine::applyPersistedSelection()
{
    if (impl->configPath.empty())
        return;
    std::FILE* file = std::fopen(impl->configPath.c_str(), "r");
    if (!file)
        return;

    std::string audioWanted;
    std::string midiWanted;
    char line[512];
    while (std::fgets(line, sizeof line, file)) {
        std::string text(line);
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r'))
            text.pop_back();
        if (text.rfind("audio=", 0) == 0)
            audioWanted = text.substr(6);
        else if (text.rfind("midi=", 0) == 0)
            midiWanted = text.substr(5);
    }
    std::fclose(file);

    // Match by name, not index: the device list order changes as USB cards come and go.
    if (!audioWanted.empty()) {
        const std::vector<AudioDevice> devices = audioDevices();
        for (std::size_t i = 0; i < devices.size(); ++i) {
            if (devices[i].name == audioWanted) {
                setAudioDevice(static_cast<int>(i));
                break;
            }
        }
    }
    if (!midiWanted.empty()) {
        const std::vector<std::string> ports = midiPorts();
        for (std::size_t i = 0; i < ports.size(); ++i) {
            if (ports[i] == midiWanted) {
                setMidiPort(static_cast<int>(i));
                break;
            }
        }
    }
}
